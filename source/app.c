/* SPDX-License-Identifier: GPL-3.0-only */
/* Copyright (C) 2026 giacintop89 */
#ifdef __linux__
#define _GNU_SOURCE /* the core and the page faults of the audio thread */
#endif
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include "synth.h"
#include "control.h"
#include "perform.h"
#include "midi_queue.h"
#include "audio.h"
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <math.h>
#include <poll.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sched.h>
#ifdef __linux__
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <time.h>
#endif

#define SPECTRUM 188  /* columns, four pixels each */
#define VU 25         /* segments of the level meter, 2 dB each: from -50 dB to full scale */
#define SCOPE 4096    /* samples of the spectrum */
/* What the screen needs from the audio side. The callback copies it on request, so drawing
   never holds the audio lock. */
typedef struct {
    float p[BT_PARAMS],peak;
    int pads_preset; /* of the pads: -1 when they sound as the keys */
    int voices,preset,pad_in,pad_out,pad_velocity,arp_count,slot[2];
    Uint32 last_cc_ms,last_midi,last_pad_ms;
    uint8_t notes[128],keys[128],arp[BT_HELD],pads[16];
    int last_key,playing,writing,entering,at,phrase_revision;
    BTPhrase phrase;
    BTControls controls;
} Snapshot;
/* A piece of audio that was late or slow, and what the thread was doing meanwhile. If cpu is close to wall it was working,
   or an interrupt was on its core; otherwise it waited: for the card (major faults), for memory (minor), for others. */
#define STALLS 16
typedef struct { double at; unsigned frames,wall_us,cpu_us,gap_us;long major,minor,slept,pushed;int midi,voices; } Stall;
#define TIMES 8 /* below 0.5, 1, 2, 4, 8, 16, 32 ms, and above */
/* Preset manager: folders on the left, their presets on the right, or a name being typed. */
enum { CLOSED, BROWSING, TYPING };
enum { NAME_FOLDER_NEW, NAME_FOLDER, NAME_PRESET, NAME_PHRASE };
typedef struct {
    int mode,column,folder,item,key,naming,confirm,moving,revision,pads; /* moving: preset looking for a folder, or -1; pads: opened to choose their sound */
    char text[BT_PHRASE_NAME];
} Manager;
typedef struct {
    BTSynth *synth,*pads; /* pads: plays a stored preset under the pads while the keys keep theirs; see perform.h */
    SDL_AudioDeviceID audio;
    atomic_int quit, callbacks, idle_callbacks, midi_messages, connected, stick_x, stick_y, touch[4];
    atomic_int snapshot_state; /* 0 idle, 1 requested, 2 ready */
    Snapshot snapshot;
    pthread_mutex_t device_lock; /* only the name of the MIDI device */
    int realtime;
    int cursor_pad; /* pad under the cursor on the PAD page, -1 when it is on the parameters */
    int page, selected, dirty, loading;
    int play,play_bank; /* on the PAD page, after L3: the console plays the pads; bank B while L1 is held */
    int phrase,phrase_saved,wipe; /* file being played + 1, 0: the unsaved one; its revision then; L2 pressed once */
    BTPhrase draft;
    Manager manager;
    /* Spectrum: the callback only leaves its samples here while the EQ page asks for them. */
    _Atomic float level[2]; /* left and right output: rises at once, falls 30 dB per second */
    atomic_int scope_on, load; /* load: tenths of a percent of the audio period spent computing */
    atomic_uint scope_at;_Atomic float scope[2*SCOPE];atomic_uchar spectrum[SPECTRUM];SDL_sem *analyse;
    int band; /* of the equalizer, being edited */
    BTControls controls;
    BTPerform perform;
    BTMidiQueue midi_queue;
    SDL_AudioSpec audio_spec;
    Uint64 performance_frequency, previous_callback;
    atomic_ullong max_dsp_us, max_callback_gap_us, max_midi_wait_us, dsp_over_budget, callback_gaps, dsp_us;
    atomic_uint dropouts,last_dropout; /* times the output ran dry, and when it last did, in ms */
    int dropped,keep_core0;
    int long_gap,pairs,since_pair,quiet,realign,underruns,expected;atomic_uint paired,realigned; /* callbacks two at a time, and the times they were put right */
    atomic_uint stalls,took[TIMES],waited[TIMES];Stall stall[STALLS];unsigned stalls_told;
#ifdef __linux__
    struct rusage usage; /* of the audio thread, at the end of the last callback */
#endif
    atomic_int program; /* of the MiniLab: 1 ARTURIA or USER, 2 DAW, 0 not known yet; a change counts by 4 on top */
    int cpu,heat,heat_most; /* percent of that time in the last second; degrees of the hottest part of the chip, or 0 */
    Uint32 last_cc_ms;
    Uint32 last_midi, last_pad_ms;
    char device[96], port[256], message[96]; /* port: where the MiniLab's display is written; same lock */
} App;
static App app;
#define PAGES 12
#define UI_BUFFER BT_PARAMS /* audio buffer: on the SET page, but not part of the synth */
enum { UI_PHRASE=UI_BUFFER+1, UI_GRID, UI_STEPS, UI_ROOT, UI_DISPLAY, UI_BAND, UI_SPECTRUM, UI_PADS, UI_PADS_LEVEL, UI_FIRST, UI_TOUCH, UI_SLIDE }; /* the first ones belong to the phrase */
enum { PAGE_WAVE, PAGE_OSC, PAGE_AMP, PAGE_FILTER, PAGE_MOD, PAGE_MOD2, PAGE_FX, PAGE_EQ, PAGE_ARP, PAGE_SEQ, PAGE_PAD, PAGE_SETUP };
static const int page_param[PAGES][12]={{TABLE_A,TABLE_B,UNISON,GLIDE},{WT_A,WT_B,MIX_B,DETUNE,SUB,NOISE},
    {ATTACK,DECAY,SUSTAIN,RELEASE,VELOCITY,PAN},{CUTOFF,RESONANCE,FENV_ATTACK,FENV_DECAY,FENV_SUSTAIN,FENV_RELEASE,FENV_AMOUNT,FILTER_KIND},
    {LFO_RATE,LFO_SYNC,LFO_SHAPE,LFO_SIDE,LFO_DEPTH,LFO_DEST},{LFO2_RATE,LFO2_SYNC,LFO2_SHAPE,LFO2_SIDE,LFO2_DEPTH,LFO2_DEST},{DRIVE,DRIVE_KIND,COMP,CHORUS,ECHO_MIX,ECHO_TIME,ECHO_FEEDBACK,ECHO_SYNC,REVERB,REVERB_TIME,VOLUME,WIDTH},
    {UI_BAND,EQ_ON,EQ_BAND,EQ_BAND+1,EQ_BAND+2,EQ_BAND+3,UI_SPECTRUM,EQ_LEVEL},
    {ARP_MODE,ARP_RATE,ARP_OCTAVES,ARP_GATE,ARP_HOLD,SHUFFLE},{UI_PHRASE,SEQ_ON,SEQ_FOLLOW,SEQ_AGAIN,UI_ROOT,UI_GRID,SEQ_GATE,UI_STEPS},{UI_FIRST,PAD_SCALE,PAD_CHORD,PAD_NEAR,UI_TOUCH,UI_SLIDE,UI_PADS,UI_PADS_LEVEL},
    {ARP_BPM,TRANSPOSE,MIDI_CHANNEL,UI_BUFFER,PAD_INPUT,PAD_BASE,UI_DISPLAY,TUNING}};
static const int page_size[PAGES]={4,6,6,8,6,6,12,8,6,8,8,8};
/* The rows of the EQ page are those of the band being edited. */
static int param_at(int page,int row,int band){int param=page_param[page][row];return page==PAGE_EQ&&param>=EQ_BAND&&param<EQ_BAND+BT_EQ_VALUES?param+BT_EQ_VALUES*band:param;}
static int selected_param(void){return app.page==PAGE_PAD&&app.cursor_pad>=0?PAD_KIND+app.cursor_pad:param_at(app.page,app.selected,app.band);}
static const char *pages[PAGES]={"WAVE","OSC","AMP","FILT","MOD1","MOD2","FX","EQ","ARP","SEQ","PAD","SET"};
static SDL_Renderer *renderer;
static SDL_Color bg={17,20,23,255},panel={29,34,38,255},ink={228,234,228,255},
                 muted={135,150,151,255},lime={173,229,104,255},amber={245,187,86,255},red={240,84,72,255};

typedef struct { char letter; unsigned char rows[7]; } Glyph;
static const Glyph font[]={
 {'A',{14,17,17,31,17,17,17}},{'B',{30,17,17,30,17,17,30}},
 {'C',{14,17,16,16,16,17,14}},{'D',{30,17,17,17,17,17,30}},
 {'E',{31,16,16,30,16,16,31}},{'F',{31,16,16,30,16,16,16}},
 {'G',{14,17,16,23,17,17,15}},{'H',{17,17,17,31,17,17,17}},
 {'I',{14,4,4,4,4,4,14}},{'J',{7,2,2,2,18,18,12}},
 {'K',{17,18,20,24,20,18,17}},{'L',{16,16,16,16,16,16,31}},
 {'M',{17,27,21,21,17,17,17}},{'N',{17,25,25,21,19,19,17}},
 {'O',{14,17,17,17,17,17,14}},{'P',{30,17,17,30,16,16,16}},
 {'Q',{14,17,17,17,21,18,13}},{'R',{30,17,17,30,20,18,17}},
 {'S',{15,16,16,14,1,1,30}},{'T',{31,4,4,4,4,4,4}},
 {'U',{17,17,17,17,17,17,14}},{'V',{17,17,17,17,17,10,4}},
 {'W',{17,17,17,21,21,21,10}},{'X',{17,17,10,4,10,17,17}},
 {'Y',{17,17,10,4,4,4,4}},{'Z',{31,1,2,4,8,16,31}},
 {'0',{14,17,19,21,25,17,14}},{'1',{4,12,4,4,4,4,14}},
 {'2',{14,17,1,2,4,8,31}},{'3',{30,1,1,14,1,1,30}},
 {'4',{2,6,10,18,31,2,2}},{'5',{31,16,16,30,1,1,30}},
 {'6',{14,16,16,30,17,17,14}},{'7',{31,1,2,4,8,8,8}},
 {'8',{14,17,17,14,17,17,14}},{'9',{14,17,17,15,1,1,14}},
 {'-',{0,0,0,31,0,0,0}},{'+',{0,4,4,31,4,4,0}},
 {'.',{0,0,0,0,0,12,12}},{':',{0,12,12,0,12,12,0}},
 {'/',{1,1,2,4,8,16,16}},{'%',{17,2,4,8,17,0,0}},
 {'!',{4,4,4,4,4,0,4}},{'?',{14,17,1,2,4,0,4}},
 {'(',{2,4,8,8,8,4,2}},{')',{8,4,2,2,2,4,8}},
 {'[',{14,8,8,8,8,8,14}},{']',{14,2,2,2,2,2,14}},
 {'=',{0,31,0,31,0,0,0}},{'#',{10,10,31,10,31,10,10}},
 {'>',{8,4,2,1,2,4,8}},
 {'{',{0,4,8,31,8,4,0}},{'}',{0,4,2,31,2,4,0}}, /* arrows of the d-pad */
 {'^',{4,14,21,4,4,4,4}},{'~',{4,4,4,4,21,14,4}}
};
static double present_ms; /* of the time drawing takes, what goes into showing it */
static void present(void){Uint64 begun=SDL_GetPerformanceCounter();SDL_RenderPresent(renderer);present_ms+=(SDL_GetPerformanceCounter()-begun)*1000./SDL_GetPerformanceFrequency();}
static void color(SDL_Color c){SDL_SetRenderDrawColor(renderer,c.r,c.g,c.b,c.a);}
static void rect(int x,int y,int w,int h,SDL_Color c){SDL_Rect r={x,y,w,h};color(c);SDL_RenderFillRect(renderer,&r);}
static void text(int x,int y,const char *s,int scale,SDL_Color c){
    /* One batch per string, with horizontal runs merged: far fewer fills than one per pixel. */
    SDL_Rect run[256];int count=0;color(c);
    for(;*s;s++,x+=6*scale){
        int ch=toupper((unsigned char)*s);const unsigned char *rows=NULL;
        for(unsigned i=0;i<sizeof(font)/sizeof(font[0]);i++)if(font[i].letter==ch){rows=font[i].rows;break;}
        if(!rows)continue;
        if(count>256-21){SDL_RenderFillRects(renderer,run,count);count=0;}
        for(int r=0;r<7;r++)for(int col=0;col<5;){
            if(!(rows[r]&(1<<(4-col)))){col++;continue;}
            int from=col;while(col<5&&(rows[r]&(1<<(4-col))))col++;
            run[count++]=(SDL_Rect){x+from*scale,y+r*scale,(col-from)*scale,scale};
        }
    }
    if(count)SDL_RenderFillRects(renderer,run,count);
}
static Uint64 locked_at,locked_most; /* only the main thread locks */
static void lock_audio(void){if(app.audio){SDL_LockAudioDevice(app.audio);locked_at=SDL_GetPerformanceCounter();}}
static void unlock_audio(void){if(app.audio){Uint64 held=SDL_GetPerformanceCounter()-locked_at;if(held>locked_most)locked_most=held;SDL_UnlockAudioDevice(app.audio);}}
static void update_max(atomic_ullong *value,unsigned long long n){
    unsigned long long old=atomic_load(value);
    while(n>old&&!atomic_compare_exchange_weak(value,&old,n)){}
}
static void flush_denormals(void){ /* fading filters and echoes must not hit slow denormal maths */
#if defined(__aarch64__)
    uint64_t mode;__asm__ volatile("mrs %0, fpcr":"=r"(mode));
    if(!(mode&(1u<<24)))__asm__ volatile("msr fpcr, %0"::"r"(mode|(1u<<24)));
#endif
}
/* Real-time priority: nothing else on the console may delay the sound. */
static int realtime(int priority){
#ifdef __linux__
    struct sched_param p={.sched_priority=priority};
    return pthread_setschedparam(pthread_self(),SCHED_FIFO,&p)==0?1:-1;
#else
    (void)priority;return -1;
#endif
}
/* The audio thread, once: real time, its stack in memory, and away from the first core, where the interrupts usually go. */
static int audio_thread(int keep_core0){
    int ok=realtime(60);
#ifdef __linux__
    volatile char stack[48*1024];for(size_t i=0;i<sizeof(stack);i+=4096)stack[i]=0;
    cpu_set_t cores;CPU_ZERO(&cores);long count=sysconf(_SC_NPROCESSORS_CONF); /* also the ones that are off now: refused when only the first is on */
    for(int i=1;i<count&&i<CPU_SETSIZE;i++)CPU_SET(i,&cores);
    if(!keep_core0&&count>1)sched_setaffinity(0,sizeof(cores),&cores);
#else
    (void)keep_core0;
#endif
    return ok;
}
#ifdef __linux__
/* The code the sound needs stays in memory: reading it back from the card would take longer than a buffer lasts. */
static void lock_code(void){
    static const char *const want[]={"/bricktable","/libm-","/libm.so","/libc-","/libc.so","/libpthread","/libSDL2","/libasound","/ld-"};
    unsigned long from[64],to[64],a,b;int n=0,refused=0;char line[512],mode[5];FILE *f=fopen("/proc/self/maps","r");if(!f)return;
    while(n<64&&fgets(line,sizeof(line),f)){ /* all of them first: locking changes the list */
        const char *path=strchr(line,'/');if(!path||sscanf(line,"%lx-%lx %4s",&a,&b,mode)!=3||mode[0]!='r')continue;
        for(unsigned i=0;i<sizeof(want)/sizeof(want[0]);i++)if(strstr(path,want[i])){from[n]=a;to[n++]=b;break;}
    }
    fclose(f);for(int i=0;i<n;i++)refused+=mlock((void*)from[i],to[i]-from[i])!=0;
    refused+=mlock(&app,sizeof(app))!=0;fprintf(stderr,"Memory: %d parts locked, %d refused\n",n+1-refused,refused);
}
static double thread_us(void){struct timespec t;clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t);return t.tv_sec*1e6+t.tv_nsec*1e-3;}
#else
static double thread_us(void){return 0;}
#endif
static double uptime(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec*1e-9;} /* the clock of dmesg */
static int bucket(unsigned long long us){int i=0;for(unsigned long long top=500;i<TIMES-1&&us>=top;top*=2)i++;return i;}
static void take_snapshot(App *a){
    Snapshot *o=&a->snapshot;const BTSynth *s=a->synth;memset(o,0,sizeof(*o));
    memcpy(o->p,s->p,sizeof(o->p));o->peak=a->perform.peak;o->voices=bt_active(s);o->preset=s->preset;o->pads_preset=-1;o->slot[0]=s->slot[0];o->slot[1]=s->slot[1];
    o->pad_in=a->perform.last_pad_in;o->pad_out=a->perform.last_pad_out;o->pad_velocity=a->perform.last_pad_velocity;
    o->last_cc_ms=a->last_cc_ms;o->last_midi=a->last_midi;o->last_pad_ms=a->last_pad_ms;o->controls=a->controls;
    for(int i=0;i<BT_VOICES;i++)if(s->voice[i].active)o->notes[s->voice[i].note]=1;
    if(a->perform.apart)o->pads_preset=a->pads->preset;
    if(a->pads){o->voices+=bt_active(a->pads);for(int i=0;i<BT_VOICES;i++)if(a->pads->voice[i].active)o->notes[a->pads->voice[i].note]=1;}
    o->arp_count=bt_arp_notes(&a->perform,s->p,o->arp);
    o->phrase=a->perform.phrase;o->playing=bt_seq_playing(&a->perform);o->writing=a->perform.writing;o->entering=a->perform.writing&&a->perform.chord_open;o->at=a->perform.at;o->phrase_revision=(int)a->perform.revision;
    o->last_key=a->perform.last_key;for(int i=0;i<a->perform.count;i++)if(!a->perform.held[i].pad)o->keys[a->perform.held[i].source_note]=1;
    int base=bt_choice(PAD_BASE,s->p[PAD_BASE]);
    for(int i=0;i<a->perform.count;i++){int at=a->perform.held[i].source_note+a->perform.held[i].raised-(a->perform.held[i].source_channel==BT_CONSOLE?0:base);if(at>15&&a->perform.held[i].raised)at-=8;if(a->perform.held[i].pad&&at>=0&&at<16)o->pads[at]=1;}
}
/* The MiniLab says which program it is in, when it changes (0x62) and when it is asked (0x01). The controls say it too. */
static void program_is(int program,int entered){
    int old=atomic_load(&app.program);if((old&3)!=program||entered)atomic_store(&app.program,((old>>2)+1)<<2|program);
}
static void level_feed(App *a,const float *out,unsigned frames,int rate){
    float fall=powf(10,-1.5f*frames/rate);
    for(int ch=0;ch<2;ch++){
        float level=atomic_load_explicit(&a->level[ch],memory_order_relaxed)*fall;
        for(unsigned i=0;i<frames;i++)level=fmaxf(level,fabsf(out[i*2+ch]));
        atomic_store_explicit(&a->level[ch],level<.0001f?0:level,memory_order_relaxed);
    }
}
static void audio_callback(void *user,Uint8 *stream,int length){
    flush_denormals();
    App *a=user;
    if(!a->realtime){
        a->realtime=audio_thread(a->keep_core0);
#ifdef __linux__
        getrusage(RUSAGE_THREAD,&a->usage);
#endif
    }
    Uint64 begin=SDL_GetPerformanceCounter();double cpu=thread_us();unsigned long long gap=0;int messages=atomic_load(&a->midi_messages);
    unsigned frames=(unsigned)length/(sizeof(Sint16)*2);
    unsigned long long budget=(unsigned long long)frames*1000000u/a->audio_spec.freq;
    if(a->previous_callback){
        gap=(begin-a->previous_callback)*1000000u/a->performance_frequency;
        update_max(&a->max_callback_gap_us,gap);atomic_fetch_add(&a->waited[bucket(gap)],1);
        if(gap>budget*2)atomic_fetch_add(&a->callback_gaps,1);
        /* A short wait after a long one, again and again: the blocks are written off the period boundaries, see below. */
        int was_long=a->long_gap;a->long_gap=gap>budget*3/2;
        if(was_long&&gap<budget*3/4){atomic_fetch_add(&a->paired,1);a->since_pair=0;if(++a->pairs>=4)a->realign=1;}
        else if(++a->since_pair>256)a->pairs=0;
    }
    a->previous_callback=begin;
    if(atomic_exchange(&a->midi_queue.panic,0)){bt_queue_flush(&a->midi_queue);bt_perform_panic(&a->perform);bt_panic(a->synth);}
    a->perform.pad_shift=a->controls.shift;a->perform.pad_raise=a->play&&a->play_bank;a->perform.pad_slide=bt_controls_slide(&a->controls,a->synth->p);
    unsigned end=bt_queue_snapshot(&a->midi_queue);BTMidiEvent event;
    while(bt_queue_pop_until(&a->midi_queue,end,&event)){
        if(begin>event.counter)update_max(&a->max_midi_wait_us,(begin-event.counter)*1000000u/a->performance_frequency);
        a->last_midi=event.milliseconds;
        if((event.status&0xf0)==0xb0&&!bt_controls_is_shift(event.a)){a->last_cc_ms=event.milliseconds;int from=bt_controls_program(event.a);if(from)program_is(from,0);}
        if((event.status&0xf0)==0x90&&event.b&&bt_pad_is_pad(a->synth->p,event.status&15,event.a))a->last_pad_ms=event.milliseconds;
        bt_controls_midi(&a->controls,&a->perform,a->synth,event.status,event.a,event.b);
        atomic_fetch_add(&a->midi_messages,1);
    }
    BTSynth *under=a->play&&a->perform.apart?a->pads:a->synth,*other=under==a->synth?a->pads:a->synth; /* the sticks move what the hands play */
    under->stick[0]=atomic_load(&a->stick_x)/32768.f;under->stick[1]=atomic_load(&a->stick_y)/32768.f;
    for(int i=0;i<4;i++)under->touch[i]=atomic_load(&a->touch[i])/32767.f*(i?1:a->controls.bend);
    if(other){memset(other->stick,0,sizeof(other->stick));memset(other->touch,0,sizeof(other->touch));}
    float scratch[128*2];Sint16 *output=(Sint16*)stream;
    for(unsigned offset=0;offset<frames;){
        unsigned n=frames-offset;if(n>128)n=128;
        bt_perform_render(&a->perform,a->synth,scratch,(int)n);
        for(unsigned i=0;i<n*2;i++)output[offset*2+i]=(Sint16)(scratch[i]*32767.f) /* bt_render is bounded to +-0.95 */;
        level_feed(a,scratch,n,a->audio_spec.freq);
        if(atomic_load_explicit(&a->scope_on,memory_order_relaxed)){
            unsigned at=atomic_load_explicit(&a->scope_at,memory_order_relaxed);
            for(unsigned i=0;i<n;i++)atomic_store_explicit(&a->scope[(at+i)&(2*SCOPE-1)],scratch[i*2]+scratch[i*2+1],memory_order_relaxed);
            atomic_store_explicit(&a->scope_at,at+n,memory_order_release);
        }
        offset+=n;
    }
    if(atomic_load(&a->snapshot_state)==1){take_snapshot(a);atomic_store(&a->snapshot_state,2);}
    Uint64 done=SDL_GetPerformanceCounter();
    unsigned long long elapsed=(done-begin)*1000000u/a->performance_frequency;
    int load=atomic_load(&a->load);atomic_store(&a->load,load+((int)(elapsed*1000/(budget?budget:1))-load)/8);
    update_max(&a->max_dsp_us,elapsed);atomic_fetch_add(&a->dsp_us,elapsed);
    atomic_fetch_add(&a->took[bucket(elapsed)],1);if(elapsed>budget)atomic_fetch_add(&a->dsp_over_budget,1);
    /* ALSA says when the output ran dry, while the previous block was being written. Elsewhere it is an estimate: two buffers
       are ready in advance, and the callback after a late one is late because of the recovery, and does not count. */
    int dry=bt_audio_underruns(),dropped;
    if(dry>=0){
        dropped=dry-a->underruns>a->expected;a->underruns=dry;a->expected=0;
        if(dropped)a->realign=1;
    }else {dropped=!a->dropped&&gap+elapsed>2*budget;a->dropped=dropped;}
    if(dropped){atomic_fetch_add(&a->dropouts,1);atomic_store(&a->last_dropout,SDL_GetTicks()|1);}
#ifdef __linux__
    struct rusage usage;getrusage(RUSAGE_THREAD,&usage);
    if(dropped||elapsed>budget){
        unsigned at=atomic_load(&a->stalls);const struct rusage *was=&a->usage;
        a->stall[at%STALLS]=(Stall){uptime(),frames,(unsigned)elapsed,(unsigned)(thread_us()-cpu),(unsigned)gap,usage.ru_majflt-was->ru_majflt,usage.ru_minflt-was->ru_minflt,
            usage.ru_nvcsw-was->ru_nvcsw,usage.ru_nivcsw-was->ru_nivcsw,atomic_load(&a->midi_messages)-messages,bt_active(a->synth)+(a->pads?bt_active(a->pads):0)};
        atomic_store(&a->stalls,at+1);
    }
    a->usage=usage;
#else
    (void)cpu;(void)messages;
#endif
    int silent=a->synth->idle&&(!a->perform.apart||a->pads->idle);
    atomic_fetch_add(&a->callbacks,1);if(silent)atomic_fetch_add(&a->idle_callbacks,1);
#ifdef __linux__
    /* After an underrun that caught a block half written, SDL writes only the rest of it, and every block after that ends
       off the period boundaries. When the distance is shorter than a callback lasts, ALSA wakes the thread every second
       period: callbacks in pairs, less than half the reserve, notes up to one period later. Only a fresh start puts it
       right: once everything waiting is silence the output is left to run dry, and ALSA starts again from a whole block. */
    a->quiet=silent?a->quiet+1:0;
    if(a->realign&&a->quiet>=4){
        a->realign=a->pairs=a->long_gap=0;a->previous_callback=0;a->expected=1;atomic_fetch_add(&a->realigned,1);
        SDL_Delay((Uint32)(2*budget/1000+3));
    }
#endif
}
/* The spectrum is worked out by a thread of its own, which runs only when nothing else on the console wants the
   processor, ten times per second and only while its page is open. It never takes the audio lock. */
static void lowest_priority(void){
#ifdef __linux__
    struct sched_param p={.sched_priority=0};pthread_setschedparam(pthread_self(),5 /* SCHED_IDLE */,&p);
#endif
}
static void analyse(float rate){
    static float re[SCOPE],im[SCOPE],window[SCOPE],turn[SCOPE/2][2],level[SPECTRUM];static int order[SCOPE],ready;
    if(!ready){
        for(int i=0;i<SCOPE;i++){window[i]=.5f-.5f*cosf(6.2831853f*i/SCOPE);int r=0;for(int b=1,k=i;b<SCOPE;b*=2,k/=2)r=r*2+(k&1);order[i]=r;}
        for(int i=0;i<SCOPE/2;i++){turn[i][0]=cosf(6.2831853f*i/SCOPE);turn[i][1]=-sinf(6.2831853f*i/SCOPE);}
        ready=1;
    }
    unsigned at=atomic_load_explicit(&app.scope_at,memory_order_acquire)-SCOPE;
    for(int i=0;i<SCOPE;i++){re[order[i]]=.5f*window[i]*atomic_load_explicit(&app.scope[(at+(unsigned)i)&(2*SCOPE-1)],memory_order_relaxed);im[i]=0;}
    for(int half=1,step=SCOPE/2;half<SCOPE;half*=2,step/=2)for(int from=0;from<SCOPE;from+=2*half)for(int k=0;k<half;k++){
        int a=from+k,b=a+half;float c=turn[k*step][0],s=turn[k*step][1],x=re[b]*c-im[b]*s,y=re[b]*s+im[b]*c;
        re[b]=re[a]-x;im[b]=im[a]-y;re[a]+=x;im[a]+=y;
    }
    for(int i=0;i<SPECTRUM;i++){ /* 20 Hz..20 kHz; 3 dB per octave are added, so that music looks level */
        float low=20*powf(1000,i/(float)SPECTRUM),high=low*powf(1000,1.f/SPECTRUM),a=low*SCOPE/rate,b=high*SCOPE/rate,most=0;
        if(b-a<1){int k=(int)a;float t=a-k,p=re[k]*re[k]+im[k]*im[k],q=re[k+1]*re[k+1]+im[k+1]*im[k+1];most=p+(q-p)*t;}
        else for(int k=(int)a+1;k<=(int)b&&k<SCOPE/2;k++)most=fmaxf(most,re[k]*re[k]+im[k]*im[k]);
        float db=10*log10f(most*16/((float)SCOPE*SCOPE)+1e-12f)+3*log2f(low/1000),to=fminf(1,fmaxf(0,(db+72)/66));
        level[i]=to>level[i]?level[i]+(to-level[i])*.7f:fmaxf(to,level[i]-.05f);
        atomic_store_explicit(&app.spectrum[i],(unsigned char)(level[i]*41),memory_order_relaxed);
    }
}
static void *spectrum_thread(void *arg){
    (void)arg;lowest_priority();flush_denormals();
    while(SDL_SemWait(app.analyse)==0&&!atomic_load(&app.quit))analyse((float)app.audio_spec.freq);
    return NULL;
}
static double table_ms;static int tables_read;
static void load_table(BTSynth *s,int entry){
    BTSynth *other=s==app.synth?app.pads:app.synth;int there=other?other->slot_of[entry]:-1;
    Uint64 begun=SDL_GetPerformanceCounter();lock_audio();int slot=bt_slot_reserve(s);unlock_audio();
    int ok=there==-2?0:1;
    if(there>=0)memcpy(s->table[slot],other->table[there],sizeof(s->table[slot]));else if(ok)ok=bt_library_read(s,entry,slot); /* the card only when neither has it */
    lock_audio();bt_slot_publish(s,entry,slot,ok);unlock_audio();
    double took=(SDL_GetPerformanceCounter()-begun)*1000./SDL_GetPerformanceFrequency();if(took>table_ms)table_ms=took;
    tables_read++;
    if(!ok)snprintf(app.message,sizeof(app.message),"TABLE NOT VALID - THE PREVIOUS ONE STAYS");
}
/* Loads the library table each oscillator asks for. A new preset gets it at once; a table being
   scrolled by hand only once the choice has settled, because hundreds of names must not read
   hundreds of files. At rest it prepares the presets next to this one, so that stepping
   through them is immediate. Only this thread writes slots. Returns 1 while a table in use is still missing. */
typedef struct{int seen[2],preset;Uint32 since;}Tables;
static int load_tables_of(BTSynth *s,Tables *t,int at_once){
    int entry=-1,changed=0,preset=s->preset,news=preset!=t->preset;
    for(int i=0;i<2;i++){int want=bt_choice(TABLE_A+i,s->p[TABLE_A+i]);news|=want!=t->seen[i]||s->slot_of[want]==-1;}
    if(news){ /* only then is it worth making the sound wait */
        lock_audio();
        preset=s->preset;
        for(int i=1;i>=0;i--){
            int want=bt_choice(TABLE_A+i,s->p[TABLE_A+i]);
            if(want!=t->seen[i]){t->seen[i]=want;changed=1;}
            if(s->slot_of[want]==-1)entry=want;
        }
        unlock_audio();
    }
    if(changed||preset!=t->preset)t->since=SDL_GetTicks();
    if(preset!=t->preset){t->preset=preset;at_once=1;}
    if(entry>=0){if(at_once||SDL_GetTicks()-t->since>=180)load_table(s,entry);return 1;}
    if(SDL_GetTicks()-t->since<250||(app.play&&SDL_GetTicks()-app.last_pad_ms<1000))return 0; /* the buttons are read by this thread: the hands come first */
    int count=bt_preset_count(),near[4]={(preset+1)%count,(preset+count-1)%count,bt_preset_jump(preset,1),bt_preset_jump(preset,-1)};
    for(int i=0;i<4;i++){int need[2];bt_preset_tables(near[i],need); /* one file per turn */
        for(int k=0;k<2;k++)if(s->slot_of[need[k]]==-1){load_table(s,need[k]);return 0;}}
    return 0;
}
static void load_tables(int at_once){
    static Tables keys={{-1,-1},-1,0},pads={{-1,-1},-1,0};
    int missing=load_tables_of(app.synth,&keys,at_once);
    if(app.perform.apart)missing|=load_tables_of(app.pads,&pads,at_once);
    app.loading=missing;
}
/* The pads take a stored preset, or go back to the sound of the keys: -1. With the audio locked. */
static void pads_take(int preset){
    if(!app.pads)return;
    if(preset>=0)bt_preset(app.pads,preset);
    bt_perform_apart(&app.perform,app.synth,preset>=0);
}
/* Their level against the keys: of the mix, the preset stays as it is. */
static void pads_level(int db){
    db=db<BT_PADS_LEAST?BT_PADS_LEAST:db>BT_PADS_MOST?BT_PADS_MOST:db;
    app.controls.pads_level=db;app.perform.pads_gain=db?powf(10,db/20.f):1;
}
/* What changes the list of the presets moves them: the pads stay on theirs, or go back to the keys when it is deleted. */
static unsigned pads_before(void){return app.perform.apart?bt_preset_id(app.pads->preset):0;}
static void pads_after(unsigned id){
    if(!id)return;
    int at=bt_preset_of(id);if(at>=0)app.pads->preset=at;else pads_take(-1);
}
static void save_settings(void){
    float p[BT_PARAMS];int preset;BTControls controls;
    lock_audio();memcpy(p,app.synth->p,sizeof(p));preset=app.synth->preset;controls=app.controls;
    snprintf(controls.pads,sizeof(controls.pads),"%s",app.perform.apart?bt_preset_name(app.pads->preset):"");unlock_audio();
    int result=bt_controls_save(&controls,p,preset,"settings.cfg.tmp");
    if(result==0&&rename("settings.cfg.tmp","settings.cfg")==0){
        app.dirty=0;
    }else fprintf(stderr,"Settings not written\n");
}
static void load_settings(void){
    int version=bt_controls_load(&app.controls,app.synth,"settings.cfg");
    pads_level(app.controls.pads_level);
    if(*app.controls.pads)pads_take(bt_preset_find(app.controls.pads));
    if(version==1){
        fprintf(stderr,"Settings v1 migrated to MiniLab 3 profile v2; custom overrides preserved\n");
        FILE *src=fopen("settings.cfg","rb");FILE *dst=fopen("settings-v1.cfg.bak","wb");
        if(src&&dst){char data[2048];size_t n;while((n=fread(data,1,sizeof(data),src)))fwrite(data,1,n,dst);}
        if(src)fclose(src);if(dst)fclose(dst);
        save_settings();
    }
}
static void enqueue_midi(void *user,uint8_t status,uint8_t a,uint8_t b){
    App *state=user;
    BTMidiEvent event={SDL_GetPerformanceCounter(),SDL_GetTicks(),status,a,b};
    bt_queue_push(&state->midi_queue,event);
}
typedef struct{int fd;char path[256];BTMidiParser parser;} Port;
static void listen_program(unsigned char byte){
    static const unsigned char start[]={0xf0,0,0x20,0x6b,0x7f,0x42,2,0,0x40};static int at,kind; /* only the MIDI thread is here */
    if(byte>=0xf8)return; /* a clock may fall in between */
    if(byte==0xf0)at=0;
    if(at<(int)sizeof(start)){at=at>=0&&byte==start[at]?at+1:-1;return;}
    if(at<0)return;
    if(at++==(int)sizeof(start)){kind=byte;return;}
    if(kind==0x62)program_is(byte==2?2:1,1); /* entered now */
    else if(kind==1)program_is(byte==1?2:1,0);
    at=-1;
}
static void *midi_thread(void *arg){
    App *a=arg;Port ports[8];for(int i=0;i<8;i++){memset(&ports[i],0,sizeof(ports[i]));ports[i].fd=-1;}
    Uint32 scan=0;realtime(55);
    while(!atomic_load(&a->quit)){
        Uint32 now=SDL_GetTicks();
        if(now-scan>=2000||!scan){
            scan=now;glob_t paths;memset(&paths,0,sizeof(paths));
            const char *pattern=getenv("BRICKTABLE_MIDI_IN");if(!pattern)pattern="/dev/snd/midiC*D*";
            if(glob(pattern,0,NULL,&paths)==0)for(size_t n=0;n<paths.gl_pathc;n++){
                int used=0,free_slot=-1;
                for(int i=0;i<8;i++){if(ports[i].fd>=0&&!strcmp(ports[i].path,paths.gl_pathv[n]))used=1;if(ports[i].fd<0)free_slot=i;}
                if(used||free_slot<0)continue;
                int fd=open(paths.gl_pathv[n],O_RDONLY|O_NONBLOCK);if(fd<0)continue;
                Port *p=&ports[free_slot];p->fd=fd;memset(&p->parser,0,sizeof(p->parser));
                snprintf(p->path,sizeof(p->path),"%s",paths.gl_pathv[n]);
                atomic_fetch_add(&a->connected,1);pthread_mutex_lock(&a->device_lock);snprintf(a->device,sizeof(a->device),"USB MIDI: %s",strrchr(p->path,'/')?strrchr(p->path,'/')+1:p->path);snprintf(a->port,sizeof(a->port),"%s",p->path);pthread_mutex_unlock(&a->device_lock);
                fprintf(stderr,"MIDI connected: %s\n",p->path);
            }
            globfree(&paths);
        }
        struct pollfd fds[8];int index[8],count=0;
        for(int i=0;i<8;i++)if(ports[i].fd>=0){fds[count]=(struct pollfd){ports[i].fd,POLLIN,0};index[count++]=i;}
        int available=poll(fds,(nfds_t)count,250); /* data wakes it at once; the timeout only serves quit and hotplug */
        if(available<=0)continue;
        for(int j=0;j<count;j++){
            Port *p=&ports[index[j]];int removed=(fds[j].revents&(POLLERR|POLLHUP|POLLNVAL))!=0;
            if(fds[j].revents&POLLIN){
                unsigned char data[256];ssize_t n=read(p->fd,data,sizeof(data));
                if(n>0){for(ssize_t k=0;k<n;k++){bt_midi_feed(&p->parser,data[k],enqueue_midi,a);listen_program(data[k]);}}
                else if(n==0||(n<0&&errno!=EAGAIN&&errno!=EINTR))removed=1;
            }
            if(removed){pthread_mutex_lock(&a->device_lock);if(!strcmp(a->port,p->path))a->port[0]=0;pthread_mutex_unlock(&a->device_lock);close(p->fd);p->fd=-1;atomic_store(&a->midi_queue.panic,1);atomic_fetch_sub(&a->connected,1);}
        }
    }
    for(int i=0;i<8;i++)if(ports[i].fd>=0)close(ports[i].fd);
    return NULL;
}
static void waveform(int x,int y,int width,int height,int entry,int bank,float position,const char *name,SDL_Color accent){
    char label[40];snprintf(label,sizeof(label),"%s / %.*s",name,width<300?10:20,bt_library_name(entry));
    rect(x,y,width,height,panel);text(x+16,y+14,label,2,muted);
    SDL_Point line[512];int count=width-32;if(count>512)count=512;
    for(int i=0;i<count;i++){
        float sample=fmaxf(-1.1f,fminf(1.1f,bt_wave(app.synth,bank,1,position,i/(float)count)));
        line[i]=(SDL_Point){x+16+i,y+height/2+12-(int)(sample*(height/2-28))};
    }
    color(accent);SDL_RenderDrawLines(renderer,line,count);
}
static SDL_Color dim(SDL_Color c,float amount){ /* towards the panel */
    return (SDL_Color){(Uint8)(panel.r+(c.r-panel.r)*amount),(Uint8)(panel.g+(c.g-panel.g)*amount),(Uint8)(panel.b+(c.b-panel.b)*amount),255};
}
/* The whole wavetable in perspective, first shape in front, and the shape being played in full colour.
   Going from front to back, each column remembers how high it is covered: what lies behind stays hidden. */
#define SPAN 224
static void wavetable_view(int x,int y,int width,int height,int entry,int bank,float position,const char *name,SDL_Color accent){
    enum { SHAPES=15, ACROSS=112, RISE=70, FALL=24, TALL=28 }; /* the eight shapes and those halfway */
    char label[40];int cover[SPAN+ACROSS],left=x+(width-SPAN-ACROSS)/2,low=y+height-12-FALL-TALL;
    snprintf(label,sizeof(label),"%s / %.20s",name,bt_library_name(entry));
    rect(x,y,width,height,panel);text(x+16,y+14,label,2,muted);
    for(int i=0;i<SPAN+ACROSS;i++)cover[i]=y+height;
    for(int n=0;n<=SHAPES;n++){
        int played=n==SHAPES,count=0,before=0;float at=played?position:n/(float)(SHAPES-1);
        int shift=(int)lrintf(at*ACROSS),base=low-(int)lrintf(at*RISE);SDL_Rect piece[SPAN];
        for(int i=0;i<SPAN;i++){
            float sample=fmaxf(-1.1f,fminf(1.1f,bt_wave(app.synth,bank,2,at,i/(float)SPAN)));
            int here=base+i*FALL/SPAN-(int)lrintf(sample*TALL),top,bottom;if(!i)before=here;
            top=here<before?here:before;bottom=here>before?here:before;before=here;
            if(played)bottom++;
            else {int *hidden=&cover[shift+i];if(bottom>=*hidden)bottom=*hidden-1;if(top<*hidden)*hidden=top;}
            if(bottom>=top)piece[count++]=(SDL_Rect){left+shift+i,top,1,bottom-top+1};
        }
        color(played?accent:dim(accent,.5f-.28f*at));SDL_RenderFillRects(renderer,piece,count);
    }
    snprintf(label,sizeof(label),"POSITION %.0f %%",position*100);text(x+width-16-6*(int)strlen(label),y+height-19,label,1,muted);
}
/* Four cycles of an LFO over the zero line: shape, direction and depth at a glance. */
static void lfo_view(int x,int y,int width,int height,const float *p,int which){
    static const float random[5]={-.35f,.8f,-.75f,.45f,-.2f};int depth=which?LFO2_DEPTH:LFO_DEPTH;
    char label[16];snprintf(label,sizeof(label),"LFO%d",which+1);rect(x,y,width,height,panel);text(x+16,y+14,label,2,muted);
    int count=width-32,middle=y+height/2+12;SDL_Point line[720];if(count>720)count=720;
    rect(x+16,middle,count,1,muted);
    for(int i=0;i<count;i++){
        float at=i*4/(float)count;int cycle=(int)at;
        line[i]=(SDL_Point){x+16+i,middle-(int)(bt_lfo_curve(p,which,at-cycle,random[cycle],random[cycle+1])*p[depth]*(height/2-20))};
    }
    color(p[depth]>0?lime:muted);SDL_RenderDrawLines(renderer,line,count);
}
/* Response of the low-pass from 20 Hz to 20 kHz, +18 to -42 dB: at rest, and faintly where its envelope takes it. */
static void filter_view(int x,int y,int width,int height,const float *p){
    static const int mark[3]={100,1000,10000};static const char *name[3]={"100","1K","10K"};
    int count=width-32,top=y+36,tall=height-54;SDL_Point line[512];if(count>512)count=512;
    rect(x,y,width,height,panel);text(x+16,y+14,"FILTER",2,muted);
    for(int i=0;i<3;i++){int at=x+16+(int)(log10f(mark[i]/20.f)/3*count);rect(at,top,1,tall,dim(muted,.3f));text(at-3*(int)strlen(name[i]),y+height-13,name[i],1,muted);}
    rect(x+16,top+tall*18/60,count,1,dim(muted,.3f));
    float moved=(p[FENV_AMOUNT]-.5f)*10;
    for(int pass=fabsf(moved)>.05f?0:1;pass<2;pass++){
        float cutoff=bt_cutoff(p)*(pass?1:exp2f(moved));
        for(int i=0;i<count;i++){
            float db=bt_filter_response(p,20*powf(1000,i/(float)count)/cutoff);
            line[i]=(SDL_Point){x+16+i,top+(int)(tall*(18-fmaxf(-42,fminf(18,db)))/60)};
        }
        color(dim(lime,pass?1:.4f));SDL_RenderDrawLines(renderer,line,count);
    }
}
/* An envelope, of the volume or of the filter: its stages are as wide as their knobs are turned, the held note takes what
   is left. */
static void envelope_view(int x,int y,int width,int height,const float *p,int filter){
    static const int stage[2][4]={{ATTACK,DECAY,SUSTAIN,RELEASE},{FENV_ATTACK,FENV_DECAY,FENV_SUSTAIN,FENV_RELEASE}};
    const int *at=stage[filter];int count=width-32,top=y+40,tall=height-58,most=(count-60)/3;SDL_Point line[720];if(count>720)count=720;
    int rise=4+(int)(p[at[0]]*(most-4)),fall=4+(int)(p[at[1]]*(most-4)),out=4+(int)(p[at[3]]*(most-4)),start[4]={0,rise,rise+fall,count-out};
    int used=!filter||fabsf(p[FENV_AMOUNT]-.5f)>.005f;float hold=p[at[2]]; /* faint while it moves nothing */
    rect(x,y,width,height,panel);text(x+16,y+14,!filter?"VOLUME ENVELOPE":used?"FILTER ENVELOPE":"ENVELOPE AT 0 %",2,muted);
    for(int i=0;i<4;i++){char letter[2]={"ADSR"[i],0};if(i)rect(x+16+start[i],top,1,tall,dim(muted,.3f));text(x+16+start[i],y+height-13,letter,1,muted);}
    for(int i=0;i<count;i++){
        float level=i<rise?1-expf(-5.f*i/rise):i<rise+fall?hold+(1-hold)*expf(-5.f*(i-rise)/fall):i<count-out?hold:hold*expf(-5.f*(i-count+out)/out);
        line[i]=(SDL_Point){x+16+i,top+(int)((1-level)*tall)};
    }
    color(dim(filter?lime:amber,used?1:.4f));SDL_RenderDrawLines(renderer,line,count);
}
static void note_name(int note,char *out,int size){
    static const char *names[12]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
    snprintf(out,size,"%s%d",names[note%12],note/12-2); /* Arturia naming: C3 = 60 */
}
/* Hottest part of the chip, in degrees; 0 where it cannot be read. The battery has its own sensor, and does not count. */
static int read_heat(void){
    int most=0;
#ifdef __linux__
    static int file[8],count=-1;
    if(count<0){
        count=0;
        for(int i=0;i<16&&count<8;i++){
            char path[64],type[48]="";snprintf(path,sizeof(path),"/sys/class/thermal/thermal_zone%d/type",i);
            FILE *f=fopen(path,"r");if(!f)continue;
            if(!fgets(type,sizeof(type),f))type[0]=0;
            fclose(f);if(strstr(type,"battery"))continue;
            snprintf(path,sizeof(path),"/sys/class/thermal/thermal_zone%d/temp",i);
            int fd=open(path,O_RDONLY|O_CLOEXEC);if(fd>=0)file[count++]=fd;
        }
    }
    for(int i=0;i<count;i++){char value[16];ssize_t n=pread(file[i],value,sizeof(value)-1,0);if(n<=0)continue;value[n]=0;int t=(atoi(value)+500)/1000;if(t>most&&t<150)most=t;}
#endif
    return most;
}
static void measure(void){ /* once per second */
    static Uint32 last;static unsigned long long busy;static int callbacks;Uint32 now=SDL_GetTicks();
    if(!app.audio||now-last<1000)return;
    unsigned long long b=atomic_load(&app.dsp_us);int c=atomic_load(&app.callbacks);
    double time=(double)(c-callbacks)*app.audio_spec.samples*1e6/app.audio_spec.freq;
    if(time>0)app.cpu=(int)ceil((b-busy)*100/time);
    busy=b;callbacks=c;last=now;app.heat=read_heat();if(app.heat>app.heat_most)app.heat_most=app.heat;
}
/* Everything the screen shows. Equal views mean equal pixels, so nothing is drawn. */
typedef struct {
    float p[BT_PARAMS];
    int cursor_pad,buffer,rate,play,play_bank,bend,slide,shift,display;
    int preset,pads_preset,pads_level,page,selected,learn,connected,voices,meter,cc_hot,pad_hot,midi_hot,pad_in,pad_out,pad_velocity,arp_count,last_key;
    uint8_t keys[128];
    int arp_next,last_cc,last_value,last_channel,last_destination,last_ignored,last_encoder,refused,slot[2],loading;
    char label[12][8];
    Manager manager;
    uint8_t notes[128],arp[BT_HELD],pads[16];
    char device[96],message[96];
    BTPhrase phrase;int playing,writing,at,modified,phrase_at,phrases; /* on the SEQ page */
    int cpu,heat,heat_most,overload,dropouts,minilab_shift;
    int vu[2],vu_top[2]; /* on the AMP page: lit segments, and the highest of the last second */
    int band,analysing,strained;uint8_t spectrum[SPECTRUM]; /* on the EQ page */
} View;
static void capture(View *v){
    static Snapshot live;static int valid;
    if(!app.audio||!valid){lock_audio();take_snapshot(&app);live=app.snapshot;unlock_audio();valid=1;atomic_store(&app.snapshot_state,0);}
    else if(atomic_load(&app.snapshot_state)==2){
        if(app.snapshot.last_cc_ms!=live.last_cc_ms&&app.snapshot.controls.last_encoder!=2)app.message[0]=0; /* choosing a phrase leaves its name */
        live=app.snapshot;atomic_store(&app.snapshot_state,0);
        if(live.entering)app.message[0]=0; /* a key is being written: the line shows the step again */
    }
    static Uint32 seen_pad; /* while editing pads, hitting one puts the cursor on it */
    int hit=live.pad_in-bt_choice(PAD_BASE,live.p[PAD_BASE]);
    if(live.last_pad_ms!=seen_pad){seen_pad=live.last_pad_ms;if(app.cursor_pad>=0&&hit>=0&&hit<16)app.cursor_pad=hit;}
    const BTControls *c=&live.controls;Uint32 now=SDL_GetTicks();
    memset(v,0,sizeof(*v));
    memcpy(v->p,live.p,sizeof(v->p));v->voices=live.voices;v->preset=live.preset;v->pads_preset=live.pads_preset;v->pads_level=app.controls.pads_level;
    v->page=app.page;v->selected=app.selected;v->cursor_pad=app.page==PAGE_PAD?app.cursor_pad:-1;v->buffer=app.audio?app.audio_spec.samples:256;v->rate=app.audio?app.audio_spec.freq:48000;v->manager=app.manager;v->play=app.play;v->play_bank=app.play&&app.play_bank;v->bend=app.controls.bend;v->slide=app.controls.slide;v->shift=app.controls.shift;v->display=app.controls.display;v->loading=app.loading;memcpy(v->slot,live.slot,sizeof(v->slot));v->learn=c->learn;v->connected=atomic_load(&app.connected);
    v->minilab_shift=c->minilab_shift;v->arp_next=c->arp_mode;v->last_cc=c->last_cc;v->last_value=c->last_value;v->last_channel=c->last_channel;v->last_destination=c->last_destination;
    v->last_ignored=c->last_ignored;v->last_encoder=c->last_encoder;v->refused=c->refused;
    for(int i=0;i<page_size[v->page];i++)if(param_at(v->page,i,app.band)<BT_PARAMS)bt_controls_label(c,param_at(v->page,i,app.band),v->label[i],sizeof(v->label[i]));
    v->cc_hot=now-live.last_cc_ms<1000&&live.last_cc_ms;v->pad_hot=now-live.last_pad_ms<1500&&live.last_pad_ms;
    v->pad_in=live.pad_in;v->pad_out=live.pad_out;v->pad_velocity=live.pad_velocity;v->last_key=live.last_key;memcpy(v->keys,live.keys,sizeof(v->keys));
    pthread_mutex_lock(&app.device_lock);memcpy(v->device,app.device,sizeof(v->device));pthread_mutex_unlock(&app.device_lock);
    snprintf(v->message,sizeof(v->message),"%s",app.message);
    memcpy(v->notes,live.notes,sizeof(v->notes));
    if(v->page==PAGE_ARP){v->arp_count=live.arp_count;memcpy(v->arp,live.arp,sizeof(v->arp));}
    v->writing=live.writing&&v->page==PAGE_SEQ;v->at=v->writing?live.at:0;if(v->page==PAGE_SEQ){v->phrase=live.phrase;v->playing=live.playing;v->modified=live.phrase_revision!=app.phrase_saved;v->phrase_at=app.phrase;v->phrases=bt_phrase_count();}
    v->cpu=app.cpu;v->heat=app.heat;v->heat_most=app.heat_most;v->dropouts=(int)atomic_load(&app.dropouts);{unsigned last=atomic_load(&app.last_dropout);v->overload=last&&now-last<5000;}
    if(v->page==PAGE_AMP){
        static int top[2];static Uint32 since[2];
        for(int ch=0;ch<2;ch++){
            float level=atomic_load_explicit(&app.level[ch],memory_order_relaxed);
            int lit=level>0?(int)ceilf(VU+10*log10f(level)):0;lit=lit<0?0:lit>VU?VU:lit;
            if(lit>=top[ch]||now-since[ch]>1000){top[ch]=lit;since[ch]=now;}
            v->vu[ch]=lit;v->vu_top[ch]=top[ch];
        }
    }
    v->analysing=app.controls.spectrum;
    if(v->page==PAGE_EQ){
        v->band=app.band;v->strained=app.audio&&v->analysing&&atomic_load(&app.load)>500; /* the sound comes first */
        if(v->analysing&&!v->strained)for(int i=0;i<SPECTRUM;i++)v->spectrum[i]=atomic_load_explicit(&app.spectrum[i],memory_order_relaxed);
    }
    if(v->page==PAGE_PAD)memcpy(v->pads,live.pads,sizeof(v->pads));
    v->meter=(int)ceilf(15*fminf(live.peak*2,1)); /* 15 segments: small level changes cost no redraw */
    v->midi_hot=v->connected&&!v->message[0]&&now-live.last_midi<180;
}
/* Output level, left and right. Above -12 dB the output starts to round the peaks off, above -6 dB it does so clearly. */
static void draw_vu(const View *v){
    int x=24,y=135,top=y+12;rect(x,y,112,130,panel);
    for(int ch=0;ch<2;ch++){
        int left=x+14+ch*32;
        for(int i=0;i<VU;i++){
            SDL_Color tone=i>=VU-3?red:i>=VU-6?amber:lime;int on=i<v->vu[ch]||i+1==v->vu_top[ch];
            rect(left,top+(VU-1-i)*4,24,3,on?tone:dim(tone,.16f));
        }
        text(left+9,y+117,ch?"R":"L",1,muted);
    }
    for(int i=0;i<4;i++){static const int mark[4]={0,-12,-24,-48};char db[8];snprintf(db,sizeof(db),"%d",mark[i]);text(x+82,top-mark[i]*2-(i?3:0),db,1,muted);}
}
static void draw_arp(const View *v){
    rect(24,135,368,130,panel);rect(408,135,368,130,panel);
    text(40,149,"KEYS",2,muted);text(424,149,"SEQUENCE",2,muted);
    int mode=bt_choice(ARP_MODE,v->p[ARP_MODE]);
    if(bt_choice(SEQ_ON,v->p[SEQ_ON])){text(40,190,"THE KEYS PLAY SEQ",2,ink);text(40,220,"ENCODER: BACK TO ARP",2,muted);return;}
    if(!mode){text(40,190,"ARPEGGIATOR OFF",2,ink);text(40,220,"CHOOSE ARP MODE",2,muted);return;}
    if(!v->arp_count){text(40,190,"PLAY A CHORD",2,ink);text(40,220,"THE PADS STAY DIRECT",2,muted);return;}
    for(int i=0;i<v->arp_count&&i<10;i++){char name[8];note_name(v->arp[i],name,sizeof(name));text(40+(i%5)*68,185+(i/5)*34,name,3,lime);}
    int octaves=bt_choice(ARP_OCTAVES,v->p[ARP_OCTAVES])+1,total=v->arp_count*octaves,low=127,high=0;
    int steps=mode==6?octaves:mode==3&&total>1?2*total-2:total;if(steps>40)steps=40;
    for(int i=0;i<v->arp_count;i++){if(v->arp[i]<low)low=v->arp[i];if(v->arp[i]>high)high=v->arp[i];}
    high+=12*(octaves-1);int width=336/steps;if(width>24)width=24;
    for(int i=0;i<steps;i++)for(int k=0;k<(mode==6?v->arp_count:1);k++){
        int at=mode==6?i*v->arp_count+k:bt_arp_index(mode,i,total),note=v->arp[at%v->arp_count]+12*(at/v->arp_count);
        rect(424+i*width,246-(high>low?(note-low)*66/(high-low):33),width>4?width-3:width,6,amber);
    }
}
/* The phrase as a piano roll: bars, base key, notes, the step being heard and the one being written. */
static void draw_phrase(const View *v){
    const BTPhrase *f=&v->phrase;int low=127,high=0,beat=(int)lroundf(1/bt_grid_beats(f->grid));
    rect(24,135,752,130,panel);
    for(int i=0;i<f->steps;i++)for(int k=0;k<f->step[i].count;k++){int n=f->step[i].note[k];if(n<low)low=n;if(n>high)high=n;}
    if(low>high)low=high=f->root;
    if(f->root<low&&low-f->root<=12)low=f->root;
    if(f->root>high&&f->root-high<=12)high=f->root;
    while(high-low<11){if(high<127)high++;if(high-low<11&&low)low--;}
    int rows=high-low+1,tall=108/rows;if(tall<1)tall=1;
    if(tall>9)tall=9;
    int bottom=142+(108+tall*rows)/2;
#define ACROSS(i) (32+(i)*736/f->steps)
#define ABOVE(n) (bottom-((n)-low+1)*tall)
    for(int i=0;i<=f->steps;i+=beat)rect(ACROSS(i),139,1,114,i%(4*beat)?bg:muted);
    if(f->root>=low&&f->root<=high)rect(32,ABOVE(f->root)+tall/2,736,1,muted);
    int here=v->writing?v->at:v->playing;
    if(here>=0&&here<f->steps)rect(ACROSS(here),v->writing?139:255,ACROSS(here+1)-ACROSS(here),v->writing?122:6,v->writing?bg:amber);
    for(int i=0;i<f->steps;i++){
        const BTStep *s=&f->step[i];int now=here>=i&&here<i+s->length,wide=ACROSS(i+s->length)-ACROSS(i);
        for(int k=0;k<s->count;k++)rect(ACROSS(i)+1,ABOVE(s->note[k]),wide>5?wide-3:wide>1?wide-1:1,tall>3?tall-1:tall,now?amber:s->velocity>=BT_ACCENT?ink:lime); /* accents are white */
    }
    if(v->writing)rect(ACROSS(here),255,ACROSS(here+1)-ACROSS(here),6,amber);
    if(bt_phrase_empty(f)&&!v->writing)text(150,190,"EMPTY PHRASE: L3 TO WRITE IT",2,muted);
#undef ACROSS
#undef ABOVE
}
/* The equalizer: response of all the bands, that of the one being edited, and what is being heard behind them. */
#define EQ_POINTS 377
static int eq_active(const float *p){for(int b=0;b<BT_EQ_BANDS;b++)if(bt_choice(EQ_BAND+BT_EQ_VALUES*b,p[EQ_BAND+BT_EQ_VALUES*b]))return bt_choice(EQ_ON,p[EQ_ON]);return bt_choice(EQ_LEVEL,p[EQ_LEVEL])!=24&&bt_choice(EQ_ON,p[EQ_ON]);}
static int eq_y(float db){return 200-(int)lroundf(fminf(19,fmaxf(-19,db))*3.2f);}
static void eq_line(const SDL_Point *line,SDL_Color c){
    SDL_Point under[EQ_POINTS];for(int i=0;i<EQ_POINTS;i++)under[i]=(SDL_Point){line[i].x,line[i].y+1};
    color(c);SDL_RenderDrawLines(renderer,line,EQ_POINTS);SDL_RenderDrawLines(renderer,under,EQ_POINTS);
}
static void draw_eq(const View *v){
    static const struct{int hz;const char *name;}mark[]={{50,"50"},{100,"100"},{200,"200"},{500,"500"},{1000,"1K"},{2000,"2K"},{5000,"5K"},{10000,"10K"}};
    static SDL_Point all[EQ_POINTS],one[EQ_POINTS];static float known[EQ_BAND_LAST-EQ_ON+1],known_level=-1;static int known_band=-1,known_rate;
    const float *p=v->p;int on=bt_choice(EQ_ON,p[EQ_ON]);
    if(known_band!=v->band||known_rate!=v->rate||known_level!=p[EQ_LEVEL]||memcmp(known,p+EQ_ON,sizeof(known))){ /* worked out again only when it changes */
        for(int i=0;i<EQ_POINTS;i++){
            float hz=20*powf(1000,i/(float)(EQ_POINTS-1));int x=24+i*2-(i==EQ_POINTS-1);
            all[i]=(SDL_Point){x,eq_y(bt_eq_response(p,-1,(float)v->rate,hz))};one[i]=(SDL_Point){x,eq_y(bt_eq_response(p,v->band,(float)v->rate,hz))};
        }
        known_band=v->band;known_rate=v->rate;known_level=p[EQ_LEVEL];memcpy(known,p+EQ_ON,sizeof(known));
    }
    rect(24,135,752,130,panel);
    SDL_Rect bar[SPECTRUM];int bars=0;
    for(int i=0;i<SPECTRUM;i++)if(v->spectrum[i])bar[bars++]=(SDL_Rect){24+i*4,265-3*v->spectrum[i],3,3*v->spectrum[i]};
    if(bars){color((SDL_Color){62,84,70,255});SDL_RenderFillRects(renderer,bar,bars);}
    for(unsigned i=0;i<sizeof(mark)/sizeof(mark[0]);i++){int x=24+(int)(752*log10f(mark[i].hz/20.f)/3);rect(x,135,1,130,bg);text(x+4,139,mark[i].name,1,muted);}
    rect(24,eq_y(12),752,1,bg);rect(24,eq_y(-12),752,1,bg);rect(24,200,752,1,muted);
    text(746,eq_y(12)+4,"+12",1,muted);text(746,eq_y(-12)-10,"-12",1,muted);
    if(bt_choice(EQ_BAND+BT_EQ_VALUES*v->band,p[EQ_BAND+BT_EQ_VALUES*v->band]))eq_line(one,(SDL_Color){140,110,62,255});
    eq_line(all,on?lime:muted);
    for(int b=0;b<BT_EQ_BANDS;b++){
        const float *q=p+EQ_BAND+BT_EQ_VALUES*b;int shape=bt_choice(EQ_BAND+BT_EQ_VALUES*b,q[0]),here=b==v->band;
        if(!shape&&!here)continue;
        int flat=shape==EQ_OFF||shape==EQ_LOW_CUT||shape==EQ_HIGH_CUT||shape==EQ_NOTCH,x=24+(int)(752*q[1]),y=eq_y(flat?0:bt_eq_db(q[2]));
        if(x<32)x=32;
        if(x>768)x=768;
        if(y<144)y=144;
        if(y>256)y=256;
        char name[2]={(char)('1'+b),0};
        rect(x-8,y-8,16,17,shape&&on?here?amber:lime:muted);text(x-5,y-6,name,2,bg);
    }
}
static float phrase_value(const View *v,int param,char *value,int size,const char **label){
    const BTPhrase *f=&v->phrase;
    if(param==UI_PHRASE){*label="PHRASE";snprintf(value,(size_t)size,"%.11s%s",*f->name?f->name:v->modified||!bt_phrase_empty(f)?"UNSAVED":"NEW",v->modified?"*":"");return v->phrases?v->phrase_at/(float)v->phrases:0;}
    if(param==UI_GRID){*label="STEP";snprintf(value,(size_t)size,"%s",bt_grid_names[f->grid]);return f->grid/(BT_GRIDS-1.f);}
    if(param==UI_STEPS){*label="LENGTH";snprintf(value,(size_t)size,"%d STEPS",f->steps);return f->steps/(float)BT_STEPS;}
    *label="BASE KEY";note_name(f->root,value,size);return f->root/127.f;
}
/* Inversion of a pad: "INVERSION 1", or "INVERSION 1 BELOW" an octave below. */
static void turn_name(int turn,int tones,char *out,int size){
    if(!turn)snprintf(out,(size_t)size,"ROOT POSITION");
    else snprintf(out,(size_t)size,"INVERSION %d%s",turn<0?turn+tones:turn,turn<0?" BELOW":"");
}
/* Name of what a pad plays: "G", "D MIN7", with its bass when it is another note: "C/E". The chord it has in root position names it. */
static void pad_name(const float *p,int note,char *out,int size){
    uint8_t chord[5],root[5];char bass[8],kind[24];note_name(bt_pad_note(p,note),out,size);
    int count=bt_pad_chord(p,note,chord),tones,turn=bt_pad_turn(p,note,&tones);if(!count)return;
    bt_pad_root_chord(p,note,root);bt_chord_name(root,count,kind,sizeof(kind));out[strcspn(out,"-0123456789")]=0;
    if(*kind)snprintf(out+strlen(out),(size_t)size-strlen(out)," %s",kind);
    if(turn){note_name(chord[0],bass,sizeof(bass));bass[strcspn(bass,"-0123456789")]=0;snprintf(out+strlen(out),(size_t)size-strlen(out),"/%s",bass);}
}
static void draw_pads(const View *v){
    int input=v->play||bt_choice(PAD_INPUT,v->p[PAD_INPUT]),base=bt_choice(PAD_BASE,v->p[PAD_BASE]);
    for(int i=0;i<16;i++){
        int x=24+(i%8)*95,y=i<8?202:135;char name[8],from[24];
        int note=base+i;if(note>127)continue;
        note_name(input?bt_pad_note(v->p,note):note,name,sizeof(name));
        if(i==v->cursor_pad)rect(x-3,y-3,93,67,v->learn>=0?amber:lime);
        rect(x,y,87,61,v->pads[i]?lime:panel);snprintf(from,sizeof(from),"%c%d",i<8?'A':'B',i%8+1);
        SDL_Color high=v->pads[i]?bg:input?ink:muted;uint8_t chord[5];int size=input?bt_pad_root_chord(v->p,note,chord):0;
        text(x+8,y+(size?5:8),from,1,v->pads[i]?bg:muted);
        if(v->play&&i/8==v->play_bank){char button[2]={"{^~}YXBA"[i%8],0};text(x+70,y+(size?3:7),button,2,v->pads[i]?bg:lime);}
        int own=bt_choice(PAD_KIND+i,v->p[PAD_KIND+i]); /* chosen for this pad: green, from the scale: amber */
        if(size){ /* root above, with its bass if it is another note, kind of chord below */
            uint8_t played[5];int tones,turn=bt_pad_turn(v->p,note,&tones);
            char kind[24];bt_chord_name(chord,size,kind,sizeof(kind));if(!*kind)strcpy(kind,"MAJ");name[strcspn(name,"-0123456789")]=0;
            text(x+12,y+16,name,3,high);
            if(turn){
                char bass[10]="/";bt_pad_chord(v->p,note,played);note_name(played[0],bass+1,sizeof(bass)-1);bass[strcspn(bass,"-0123456789")]=0;
                text(x+12+18*(int)strlen(name),y+23,bass,2,v->pads[i]?bg:bt_choice(PAD_TURN+i,v->p[PAD_TURN+i])?lime:amber);
            }
            text(x+(strlen(kind)>6?4:12),y+42,kind,strlen(kind)>7?1:2,v->pads[i]?bg:own?lime:amber);
        }else text(x+12,y+25,name,3,high);
    }
}
/* The 25 keys of the controller with the note each one plays after transposition. The window
   follows the octave buttons of the controller. */
static void draw_keys(const View *v){
    static const int black[12]={0,1,0,1,0,0,1,0,1,0,1,0};
    int start=48,last=v->last_key,moved=bt_choice(TRANSPOSE,v->p[TRANSPOSE])-24;
    if(last>=0){while(last<start)start-=12;while(last>start+24)start+=12;}
    for(int pass=0;pass<2;pass++)for(int i=0,white=0;i<25;i++){
        int dark=black[i%12],note=bt_key_note(v->p,start+i),x=26+white*50;if(!dark)white++;
        if(dark!=pass||start+i<0||start+i>127)continue;
        char name[8];note_name(note,name,sizeof(name));if(dark)name[strcspn(name,"-0123456789")]=0;
        SDL_Color lit=moved?amber:lime,face=v->keys[start+i]?lit:dark?panel:ink;
        if(dark){x-=20;rect(x-2,135,42,80,bg);rect(x,135,38,78,face);text(x+19-6*(int)strlen(name)+1,188,name,2,v->keys[start+i]?bg:ink);}
        else {rect(x,135,48,130,face);text(x+24-6*(int)strlen(name)+1,240,name,2,bg);}
    }
}
static const char keys_shown[]="ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -+.";
static void draw_list(int x,int width,int top,int count,int active){ /* scroll bar */
    if(count>12){rect(x+width-6,120,4,324,bg);rect(x+width-6,120+324*top/count,4,324*12/count,active?lime:muted);}
}
static void draw_manager(const View *v){
    const Manager *m=&v->manager;char line[64];
    rect(24,84,250,366,panel);rect(290,84,486,366,panel);
    if(m->mode==TYPING){
        text(40,96,m->naming==NAME_PHRASE?"PHRASE NAME":m->naming==NAME_PRESET?"PRESET NAME":"FOLDER NAME",2,muted);
        text(306,96,m->text,4,ink);if(strlen(m->text)<(m->naming==NAME_PHRASE?18:BT_PRESET_NAME-1))rect(306+24*(int)strlen(m->text),128,20,4,lime);
        for(int i=0;i<40;i++){
            int kx=306+(i%10)*46,ky=170+(i/10)*62,here=i==m->key;char one[2]={keys_shown[i],0};
            rect(kx,ky,40,52,here?lime:bg);
            if(*one==' ')rect(kx+8,ky+34,24,4,here?bg:ink);else text(kx+12,ky+15,one,3,here?bg:ink);
        }
        return;
    }
    text(40,94,"FOLDERS",2,muted);text(306,94,bt_folder_name(m->folder),2,bt_folder_mine(m->folder)?lime:amber);
    snprintf(line,sizeof(line),"%s  %d",bt_folder_mine(m->folder)?"PERSONAL":"FACTORY",bt_folder_size(m->folder));
    text(760-12*(int)strlen(line),94,line,2,muted);
    /* left: every folder, with a title above each kind */
    int count=bt_folder_count(),rows=count+2,own=count;for(int i=count-1;i>=0&&bt_folder_mine(i);i--)own=i;
    int at=m->folder+(m->folder>=own?2:1),top=at-6;if(top>rows-12)top=rows-12;if(top<0)top=0;
    for(int k=0;k<12&&top+k<rows;k++){
        int row=top+k,y=120+k*27,i=row-(row>own?2:1);
        if(!row||row==own+1){text(40,y+9,row?"PERSONAL":"FACTORY",1,muted);continue;}
        int here=i==m->folder,active=here&&!m->column;
        if(here)rect(28,y,active?236:4,26,lime);
        text(40,y+6,bt_folder_name(i),2,active?bg:row>own?lime:ink);
        snprintf(line,sizeof(line),"%d",bt_folder_size(i));text(256-6*(int)strlen(line)-4,y+10,line,1,active?bg:muted);
    }
    draw_list(24,250,top,rows,!m->column);
    /* right: its presets, the one in use in amber, with the table of oscillator A */
    count=bt_folder_size(m->folder);top=m->item-6;if(top>count-12)top=count-12;if(top<0)top=0;
    if(!count)text(306,126,"EMPTY FOLDER",2,muted);
    for(int k=0;k<12&&top+k<count;k++){
        int i=bt_folder_first(m->folder)+top+k,y=120+k*27,here=top+k==m->item,active=here&&m->column,table[2];
        if(here)rect(294,y,active?472:4,26,lime);
        snprintf(line,sizeof(line),"%d",top+k+1);text(306,y+10,line,1,active?bg:muted);
        text(336,y+6,bt_preset_name(i),2,active?bg:i==m->moving?muted:i==(m->pads?v->pads_preset:v->preset)?amber:ink);
        if(i>=BT_PRESETS){bt_preset_tables(i,table);snprintf(line,sizeof(line),"%.30s",bt_library_name(table[0]));text(754-6*(int)strlen(line),y+10,line,1,active?bg:muted);}
    }
    draw_list(290,486,top,count,m->column);
}
static const char *slide_name[6]={"OFF","1/32","1/16","1/8","1/4","1/2"};
static void draw_help(const View *v){
    char sticks[80];
    const Manager *m=&v->manager;int own=bt_folder_mine(m->folder);
    const char *first="L STICK CURSOR  D-PAD VALUE/PAGE  A/B PRESET  START MENU",
               *second="SELECT SAVE  R1 R2 TRANSPOSE  L2 FOLDER  HOLD L3: LEARN";
    if(m->mode==TYPING){first="A TYPE  B DELETE  START CONFIRM  SELECT CANCEL";second="L3 CLOSE WITHOUT SAVING  L1 TEST";}
    else if(m->mode&&m->moving>=0){first="A MOVE TO THIS FOLDER  B CANCEL";second="";}
    else if(m->mode&&!m->column){first=own?"A OPEN  B CLOSE  X RENAME  L2 NEW  L3 DELETE":"A OPEN  B CLOSE  L2 NEW PERSONAL FOLDER";
        second=own?"SELECT SAVE THE SOUND HERE  L1 TEST  START CLOSE":"SELECT SAVE A COPY IN USER  L1 TEST  START CLOSE";}
    else if(m->mode){first=own?"A LOAD  B FOLDERS  X RENAME  L2 MOVE  L3 DELETE":"A LOAD  B FOLDERS  SELECT SAVE A COPY";
        second=own?"SELECT SAVE HERE  L1 TEST  R1 R2 JUMP BY 10  START CLOSE":"L1 TEST  R1 R2 JUMP BY 10  STICK FOLDER  START CLOSE";}
    else if(v->writing){first="PLAY THE KEYS TO WRITE AND MOVE ON  L STICK STEP  L3 END";
        second="A REST  B BACK  X TIE  R3 REPEAT  L2 CLEAR  SELECT SAVE";}
    else if(v->page==PAGE_EQ)second="SELECT SAVE  R1 R2 TRANSPOSE  L2 FOLDER  L3 SPECTRUM  L1 TEST";
    else if(v->page==PAGE_SEQ)second="L3 WRITE  L1 LISTEN  SELECT SAVE PHRASE  R3 HOLD  X TAP";
    else if(v->play){first="L3 PARAMETERS  L1 OCTAVE  R1 R2 TRANSPOSE  L2 INVERSION";
        snprintf(sticks,sizeof(sticks),"R BEND +-%d, SIDEWAYS +-%d PADS  L EXPRESSION  R3 HOLD",v->bend,v->shift);second=sticks;}
    else if(v->page==PAGE_PAD&&v->cursor_pad>=0)second="L3 PLAY  R1 R2 TRANSPOSE  L2 INVERSION  L1 TEST  SELECT SAVE";
    else if(v->page==PAGE_PAD)second="L3 PLAY  R1 R2 TRANSPOSE  L2 PAD SOUND  L1 TEST  SELECT SAVE";
    text(24,558,first,2,muted);text(24,578,second,2,muted);
}
static void draw_meter(const View *v){
    rect(610,51,150,5,panel);rect(610,51,v->meter*10,5,lime);
    char load[40];int n=snprintf(load,sizeof(load),"CPU %d%%",v->cpu);
    if(v->heat)snprintf(load+n,sizeof(load)-(size_t)n,"  %dC  MAX %dC",v->heat,v->heat_most);
    rect(610,62,150,8,bg);text(610,62,load,1,v->cpu>75?amber:muted);rect(752,62,8,8,v->overload?red:panel);
}
static int painted; /* whole screens drawn */
static void draw(const View *v){
    painted++;
    const float *p=v->p;int page=v->page;
    color(bg);SDL_RenderClear(renderer);
    text(24,22,"BRICKTABLE",3,ink);text(24,53,"0.23.0 / MINILAB 3",1,muted);
    int own=(v->play||page==PAGE_PAD)&&v->pads_preset>=0; /* the title is always the sound of the keys; on the PAD page, that of the pads is under it */
    text(340,22,bt_preset_name(v->preset),3,lime);
    if(bt_choice(ARP_HOLD,p[ARP_HOLD]))text(220,25,"HOLD",2,amber);
    char info[80],attack_text[32];bt_format_value(ATTACK,p[ATTACK],attack_text,sizeof(attack_text));
    if(own)snprintf(info,sizeof(info),"PAD %s",bt_preset_name(v->pads_preset));
    else if(app.audio)snprintf(info,sizeof(info),"%02d/%d %s  %d BPM  BUF %u  A %s",v->preset+1,bt_preset_count(),bt_preset_group(v->preset),40+bt_choice(ARP_BPM,p[ARP_BPM]),app.audio_spec.samples,attack_text);
    else snprintf(info,sizeof(info),"%02d/%d %s  PREVIEW",v->preset+1,bt_preset_count(),bt_preset_group(v->preset));
    text(340,own?51:56,info,own?2:1,own?amber:muted);
    int moved=bt_choice(TRANSPOSE,p[TRANSPOSE])-24;
    if(moved){char keys[24];snprintf(keys,sizeof(keys),"KEYS %+d",moved);text(200,50,keys,2,amber);}
    char status[64];snprintf(status,sizeof(status),"%02d / 16 VOICES",v->voices);text(610,25,status,2,muted);
    draw_meter(v);
    if(v->manager.mode)draw_manager(v);
    else {
    int arp=bt_choice(ARP_MODE,p[ARP_MODE])!=0;
    for(int i=0,x=24;i<PAGES;i++){ /* as wide as their names: together they fill the line */
        int width=12*(int)strlen(pages[i])+19;rect(x,84,width,35,i==page?lime:panel);
        text(x+10,95,pages[i],2,i==page?bg:(i==PAGE_ARP&&arp)||(i==PAGE_EQ&&eq_active(p))||(i==PAGE_SEQ&&bt_choice(SEQ_ON,p[SEQ_ON]))||(i==PAGE_PAD&&(v->play||v->pads_preset>=0))?amber:muted);x+=width+6;
    }
    if(page==PAGE_ARP)draw_arp(v);
    else if(page==PAGE_SEQ)draw_phrase(v);
    else if(page==PAGE_EQ)draw_eq(v);
    else if(page==PAGE_PAD)draw_pads(v);
    else if(page==PAGE_SETUP)draw_keys(v);
    else if(page==PAGE_MOD||page==PAGE_MOD2)lfo_view(24,135,752,130,p,page==PAGE_MOD2);
    else if(page==PAGE_FILTER){filter_view(24,135,368,130,p);envelope_view(408,135,368,130,p,1);}
    else if(page==PAGE_AMP){draw_vu(v);envelope_view(152,135,624,130,p,0);}
    else if(page==PAGE_WAVE){
        wavetable_view(24,135,368,192,bt_choice(TABLE_A,p[TABLE_A]),v->slot[0],p[WT_A],"A",lime);
        wavetable_view(408,135,368,192,bt_choice(TABLE_B,p[TABLE_B]),v->slot[1],p[WT_B],"B",amber);
    }
    else if(page==PAGE_OSC){
        waveform(24,135,368,130,bt_choice(TABLE_A,p[TABLE_A]),v->slot[0],p[WT_A],"OSC A",lime);
        waveform(408,135,368,130,bt_choice(TABLE_B,p[TABLE_B]),v->slot[1],p[WT_B],"OSC B",amber);
    }
    int full=page==PAGE_FX,tight=page_size[page]>6&&!full,step=tight?47:full?56:62,box=tight?43:full?50:54,up=tight?4:full?1:0; /* four rows are lower, six fill the page */
    int first=full?135:page==PAGE_WAVE?344:282;
    for(int i=0;i<page_size[page];i++){
        int x=24+(i%2)*384,y=first+(i/2)*step,param=param_at(page,i,v->band);char value[32];
        int here=i==v->selected&&v->cursor_pad<0;float level;const char *label;
        if(param==UI_BUFFER){
            snprintf(value,sizeof(value),"%d = %.1f MS",v->buffer,v->buffer*1000./v->rate);
            level=v->buffer<256?0:v->buffer<512?.5f:1;label="AUDIO BUFFER";
        }else if(param==UI_DISPLAY){
            label="MINILAB TEXT";level=v->display;snprintf(value,sizeof(value),"%s",v->display?"ON":"OFF");
        }else if(param==UI_FIRST){
            label="FIRST PAD";level=(bt_choice(PAD_OCTAVE,p[PAD_OCTAVE])*12+bt_choice(PAD_ROOT,p[PAD_ROOT]))/(12*bt_steps(PAD_OCTAVE)+11.f);
            note_name(bt_pad_note(p,bt_choice(PAD_BASE,p[PAD_BASE])),value,sizeof(value));
        }else if(param==UI_TOUCH){
            int fixed=bt_choice(PAD_FIXED,p[PAD_FIXED]),velocity=bt_choice(PAD_VELOCITY,p[PAD_VELOCITY])+1;
            label="PAD VELOCITY";level=fixed?velocity/127.f:0;if(fixed)snprintf(value,sizeof(value),"%d",velocity);else strcpy(value,"TOUCH");
        }else if(param==UI_SLIDE){
            label="GLIDE";level=v->slide/5.f;snprintf(value,sizeof(value),"%s",slide_name[v->slide]);
        }else if(param==UI_PADS){
            label="PAD SOUND";level=(v->pads_preset+1)/(float)bt_preset_count();snprintf(value,sizeof(value),"%.12s",v->pads_preset<0?"AS THE KEYS":bt_preset_name(v->pads_preset));
        }else if(param==UI_PADS_LEVEL){
            label="PAD VOLUME";level=(v->pads_level-BT_PADS_LEAST)/(float)(BT_PADS_MOST-BT_PADS_LEAST);snprintf(value,sizeof(value),"%+d DB",v->pads_level);
        }else if(param==UI_BAND){
            label="BAND";level=v->band/(BT_EQ_BANDS-1.f);snprintf(value,sizeof(value),"%d OF %d",v->band+1,BT_EQ_BANDS);
        }else if(param==UI_SPECTRUM){
            label="SPECTRUM";level=(float)v->analysing;snprintf(value,sizeof(value),"%s",v->analysing?"ON":"OFF");
        }else if(param>UI_BUFFER)level=phrase_value(v,param,value,sizeof(value),&label);
        else{
            bt_format_param(p,param,value,sizeof(value));label=bt_param_names[param];
            level=param==TABLE_A||param==TABLE_B?bt_choice(param,p[param])/(float)(bt_library_count()-1):param==LFO_DEST||param==LFO2_DEST?bt_lfo_reach(p,param==LFO2_DEST):p[param];
        }
        rect(x,y,368,box,panel);
        if(here)rect(x,y,4,box,v->learn>=0?amber:lime);
        if(v->cc_hot&&v->last_destination==param)rect(x+364,y,4,box,amber);
        text(x+14,y+11-up,label,2,here?lime:muted);
        text(x+218,y+12-up,value,2,(param==UI_PADS_LEVEL&&v->pads_preset<0)?muted:ink);
        {int small=v->label[i][0]=='C';text(x+176,(small?y+16:y+12)-up,v->label[i],small?1:2,amber);}
        rect(x+14,y+38-2*up,338,3,bg);rect(x+14,y+38-2*up,(int)(338*level),3,here?lime:muted);
    }
    }
    if(v->message[0])text(24,478,v->message,2,lime);
    else if(v->loading)text(24,478,"LOADING THE TABLE...",2,muted);
    else if(v->learn>=0)text(24,478,"MIDI LEARN: MOVE A KNOB",2,amber);
    else if(v->refused&&v->cc_hot)text(24,478,"THE FADERS ALWAYS STAY ON THE TWO ADSRS",2,amber);
    else if(v->manager.mode){
        char line[80];
        if(v->manager.moving>=0)snprintf(line,sizeof(line),"MOVE %s: CHOOSE THE FOLDER",bt_preset_name(v->manager.moving));
        else if(v->manager.pads&&v->pads_preset<0)snprintf(line,sizeof(line),"SOUND OF THE PADS: AS THE KEYS");
        else {int used=v->manager.pads?v->pads_preset:v->preset;snprintf(line,sizeof(line),"%s: %s / %s",v->manager.pads?"SOUND OF THE PADS":"IN USE",bt_preset_group(used),bt_preset_name(used));}
        text(24,478,line,2,v->manager.moving>=0?amber:muted);
    }
    else if(v->writing){
        char line[80],name[8];int from=bt_phrase_note_at(&v->phrase,v->at);const BTStep *s=&v->phrase.step[from<0?0:from];int n=snprintf(line,sizeof(line),"STEP %d / %d  ",v->at+1,v->phrase.steps);
        if(from<0)snprintf(line+n,sizeof(line)-(size_t)n,"REST");
        else {for(int k=0;k<s->count;k++){note_name(s->note[k],name,sizeof(name));n+=snprintf(line+n,sizeof(line)-(size_t)n,"%s ",name);}
            snprintf(line+n,sizeof(line)-(size_t)n," LENGTH %d%s",s->length,from<v->at?" (TIED)":"");}
        text(24,478,line,2,lime);
    }
    else if(page==PAGE_SEQ&&!v->cc_hot&&!v->pad_hot){
        char line[80],root[24],scale[24],base[8];int follow=bt_choice(SEQ_FOLLOW,p[SEQ_FOLLOW]);
        bt_format_value(PAD_ROOT,p[PAD_ROOT],root,sizeof(root));bt_format_value(PAD_SCALE,p[PAD_SCALE],scale,sizeof(scale));note_name(v->phrase.root,base,sizeof(base));
        if(v->selected==2&&follow)snprintf(line,sizeof(line),bt_choice(PAD_SCALE,p[PAD_SCALE])?"FOLLOWS THE SCALE OF THE PADS: %s %s":"SCALE OF THE PADS %s %s: STAYS EXACT",root,scale);
        else if(v->selected==4)snprintf(line,sizeof(line),"ON KEY %s THE PHRASE PLAYS AS WRITTEN",base);
        else if(v->selected==0&&!v->phrases)snprintf(line,sizeof(line),"PUT .MID FILES IN THE PHRASES FOLDER");
        else if(v->selected==0)snprintf(line,sizeof(line),"PHRASE %d / %d  -  SHIFT + ENCODER BROWSES THEM",v->phrase_at,v->phrases);
        else if(bt_choice(SEQ_ON,p[SEQ_ON])&&bt_phrase_empty(&v->phrase))snprintf(line,sizeof(line),"EMPTY PHRASE: THE KEYS PLAY AS USUAL");
        else snprintf(line,sizeof(line),"SHIFT + ENCODER CLICK: SEQUENCER %s",bt_choice(SEQ_ON,p[SEQ_ON])?"ON":"OFF");
        text(24,478,line,2,muted);
    }
    else if(page==PAGE_EQ&&!v->cc_hot&&!v->pad_hot){
        char line[80];int shape=bt_choice(EQ_BAND+BT_EQ_VALUES*v->band,p[EQ_BAND+BT_EQ_VALUES*v->band]);
        if(v->strained)snprintf(line,sizeof(line),"SPECTRUM PAUSED: THE SOUND NEEDS THE CPU");
        else if(!bt_choice(EQ_ON,p[EQ_ON]))snprintf(line,sizeof(line),"EQ OFF: YOU HEAR THE SOUND WITHOUT IT");
        else if(!shape)snprintf(line,sizeof(line),"BAND %d IS OFF: CHOOSE A TYPE OR MOVE THE GAIN",v->band+1);
        else snprintf(line,sizeof(line),"THE BANDS ARE SAVED WITH THE PRESET (SELECT)");
        text(24,478,line,2,v->strained?amber:muted);
    }
    else if(page==PAGE_FX&&!v->cc_hot&&!v->pad_hot)text(24,478,(const char*[]){"DRIVE STAYS CLEAN BELOW 150 HZ","BRINGS SOFT AND LOUD NOTES CLOSER","WIDENS THE SOUND",
        "ECHO ON THE SOUND","ECHO IN TIME: FOLLOWS THE BPM AND THE TAP","REVERB KEEPS THE LOWS CLEAN","OUTPUT"}[(const int[]){0,0,1,2,3,3,3,4,5,5,6,6}[v->selected]],2,muted);
    else if(page==PAGE_SETUP&&v->selected==3&&!v->cc_hot&&!v->pad_hot){
        char line[80];if(v->dropouts)snprintf(line,sizeof(line),"DROPOUTS WITH THIS BUFFER: %d",v->dropouts);else snprintf(line,sizeof(line),"NO DROPOUTS WITH THIS BUFFER");
        text(24,478,line,2,v->dropouts?amber:muted);
    }
    else if(page==PAGE_SETUP&&!v->cc_hot&&!v->pad_hot)text(24,478,"SELECT WITH: UP/DOWN TRANSPOSE  L/R BPM  Y RESET  A/B GROUP",2,muted);
    else if((page==PAGE_MOD||page==PAGE_MOD2)&&v->selected==5&&!v->cc_hot&&!v->pad_hot){ /* why some destinations are skipped, or do nothing */
        char line[80];int which=page==PAGE_MOD2,held=bt_lfo_wt(p,1-which),param=which?LFO2_DEST:LFO_DEST,to=bt_choice(param,p[param]),idle=bt_lfo_idle(p,to),eq=(to-TO_EQ_HZ)%BT_EQ_BANDS+1;
        if(idle==1)snprintf(line,sizeof(line),"EQ%d IS OFF: TURN IT ON IN THE EQ PAGE",eq);
        else if(idle)snprintf(line,sizeof(line),"EQ%d HAS NO GAIN: IT DOES NOTHING HERE",eq);
        else if(!held)snprintf(line,sizeof(line),"ALL DESTINATIONS ARE FREE");
        else snprintf(line,sizeof(line),"%s ALREADY MOVED BY LFO%d (MOD%d PAGE)",held==3?"WT A AND B":held==1?"WT A":"WT B",2-which,2-which);
        text(24,478,line,2,held||idle?amber:muted);
    }
    else if(page==PAGE_PAD&&!v->play&&v->cursor_pad<0&&v->selected==7&&!v->cc_hot&&!v->pad_hot)
        text(24,478,v->pads_preset<0?"FOR PADS WITH A SOUND OF THEIR OWN":"COMPARED TO THE KEYS: THE PRESET DOES NOT CHANGE",2,muted);
    else if(page==PAGE_PAD&&!v->play&&v->cursor_pad<0&&v->selected==6&&!v->cc_hot&&!v->pad_hot)
        text(24,478,v->pads_preset<0?"A PRESET FOR THE PADS: THE KEYS KEEP THEIRS":"KNOBS AND FADERS STAY ON THE SOUND OF THE KEYS",2,muted);
    else if(page==PAGE_PAD&&!v->play&&v->cursor_pad<0&&v->selected==3&&!v->cc_hot&&!v->pad_hot)
        text(24,478,bt_choice(PAD_NEAR,p[PAD_NEAR])?"CHORDS CLOSE TO THE FIRST PAD. L2 ON A PAD: BY HAND":"INVERSIONS: CURSOR ON A PAD, THEN L2",2,muted);
    else if(page==PAGE_PAD&&!v->play&&v->cursor_pad<0&&(v->selected==4||v->selected==5)&&!v->cc_hot&&!v->pad_hot){
        char line[80];
        if(v->selected==4)snprintf(line,sizeof(line),bt_choice(PAD_FIXED,p[PAD_FIXED])?"FIXED, FOR THE PADS OF THE MINILAB TOO":"THE MINILAB SENDS ITS OWN, THE BUTTONS PLAY AT %d",bt_choice(PAD_VELOCITY,p[PAD_VELOCITY])+1);
        else if(v->slide)snprintf(line,sizeof(line),"FROM PAD TO PAD IN %.0f MS",bt_controls_slide(&app.controls,p)*1000);
        else snprintf(line,sizeof(line),"FROM PAD TO PAD, FROM THE MINILAB TOO");
        text(24,478,line,2,muted);
    }
    else if(v->cursor_pad>=0&&!v->cc_hot){ /* the pad being edited */
        char line[96],name[32];int i=v->cursor_pad,own=bt_choice(PAD_KIND+i,p[PAD_KIND+i]),chosen=bt_choice(PAD_TURN+i,p[PAD_TURN+i]),tones,turn=bt_pad_turn(p,bt_choice(PAD_BASE,p[PAD_BASE])+i,&tones);
        int n=snprintf(line,sizeof(line),"PAD %c%d  %s",i<8?'A':'B',i%8+1,own?bt_kind_names[own]:tones?"SCALE":"SCALE: ONE NOTE");
        if(tones>1){turn_name(turn,tones,name,sizeof(name));n+=snprintf(line+n,sizeof(line)-(size_t)n,"  %s%s  L2 CHANGE",name,!chosen&&turn?" AUTO":"");}
        if(own||chosen)snprintf(line+n,sizeof(line)-(size_t)n,"  HOLD Y: SCALE");
        text(24,478,line,2,lime);
    }
    else if(page==PAGE_WAVE&&v->selected<2&&!v->cc_hot&&!v->pad_hot){ /* where we are in the library */
        char line[64],folder[32];int entry=bt_choice(page_param[page][v->selected],p[page_param[page][v->selected]]);
        const char *path=bt_library_path(entry),*end=strrchr(path,'/');int n=end?(int)(end-path):0;
        if(n>24){path+=n-24;n=24;}
        snprintf(folder,sizeof(folder),"%.*s",n,path);for(char *c=folder;*c;c++)*c=(char)toupper((unsigned char)*c);
        snprintf(line,sizeof(line),"%s  %d / %d",entry<BT_BUILTIN?"BUILT-IN":n?folder:"TABLES",entry+1,bt_library_count());text(24,478,line,2,muted);
    }
    else if(v->pad_hot&&v->pad_in>=0){
        char line[80],in[8],out[40];note_name(v->pad_in,in,sizeof(in));pad_name(p,v->pad_in,out,sizeof(out));
        snprintf(line,sizeof(line),"PAD %s (%d) > %s  VEL %d",in,v->pad_in,out,v->pad_velocity);text(24,478,line,2,lime);
    }
    else if(page==PAGE_PAD&&v->play&&!v->cc_hot)text(24,478,"SELECT WITH: A/B KEYS PRESET  R3 N PADS  L3 BEND  START PANIC",2,muted);
    else if(v->connected&&v->last_cc>=0){
        char cc_text[80],pattern[40],mode_name[16];int on=bt_choice(ARP_MODE,p[ARP_MODE]);
        bt_format_value(ARP_MODE,(on?on:v->arp_next)/(float)bt_steps(ARP_MODE),mode_name,sizeof(mode_name));
        snprintf(pattern,sizeof(pattern),"ARP %s%s",mode_name,on?"":" (OFF)");
        const char *destination=v->last_destination>=0?bt_param_names[v->last_destination]:
            v->last_ignored?"CHANNEL FILTERED OUT":v->last_encoder?(const char*[]){"",pattern,"PHRASES",pattern,bt_choice(SEQ_ON,p[SEQ_ON])?"SEQ ON":"SEQ OFF"}[v->last_encoder]:v->last_cc==64?"SUSTAIN":v->last_cc==1?"MOD WHEEL":
            v->last_cc==7?"VOLUME CH":v->last_cc==11?"EXPRESSION":v->last_cc==120?"ALL SOUND OFF":
            v->last_cc==121?"RESET CC":v->last_cc==123?"ALL NOTES OFF":"NOT ASSIGNED";
        snprintf(cc_text,sizeof(cc_text),"CH %d CC %d = %d / %s%s",v->last_channel,v->last_cc,v->last_value,destination,
                 v->last_destination==LFO_RATE&&p[LFO_DEPTH]<.001f?" - RAISE K4":v->last_destination==LFO2_RATE&&p[LFO2_DEPTH]<.001f?" - RAISE D4":"");
        text(24,478,cc_text,2,v->last_destination>=0||v->last_encoder?lime:amber);
    }
    else if(v->connected)text(24,478,v->device,2,v->midi_hot?lime:muted);
    else if(v->play)text(24,478,"PADS ON THE CONSOLE",2,muted);
    else text(24,478,"CONNECT MINILAB 3 TO THE USB HOST PORT",2,muted);
    int white=0;const int black[12]={0,1,0,1,0,0,1,0,1,0,1,0};
    for(int n=48;n<84;n++)if(!black[n%12]){rect(24+white*36,505,34,38,v->notes[n]?lime:ink);white++;}
    white=0;
    for(int n=48;n<84;n++){
        if(!black[n%12])white++;
        else rect(24+white*36-11,505,20,24,v->notes[n]?amber:bg);
    }
    draw_help(v);
    present();
}
/* The display of the MiniLab 3: two lines of text. Each of its programs has a text of its own, 1 for ARTURIA and 2 for
   DAW: both are written, and whichever program is in use shows its own. The messages are those of Arturia's scripts for
   Ableton Live and Reason. What is on it follows the screen: the control being turned, the step being written, the last
   message, or else the sound and what the keys drive. */
static void sysex(int fd,const unsigned char *data,int size){
    unsigned char m[96]={0xf0,0,0x20,0x6b,0x7f,0x42};int n=6;
    if(size>80)return;
    memcpy(m+n,data,(size_t)size);n+=size;m[n++]=0xf7;if(write(fd,m,(size_t)n)<0&&errno!=EAGAIN)fprintf(stderr,"MiniLab display: %s\n",strerror(errno));
}
static void minilab_lines(int fd,int program,char line[2][20]){
    static const unsigned char page[]={0x1f,7,1,0,0,1,0}; /* DAW wants to know the kind of page, and has room for ten letters above */
    unsigned char m[64]={4,(unsigned char)program,0x60};int n=3;
    if(program==2){memcpy(m+n,page,sizeof(page));n+=(int)sizeof(page);}
    for(int i=0;i<2;i++){m[n++]=(unsigned char)(i+1);for(int k=0;line[i][k]&&(program==1||i||k<10);k++)m[n++]=(unsigned char)line[i][k]&127;m[n++]=0;}
    sysex(fd,m,n);
}
static void minilab_text(const View *v,int closing){
    static int fd=-1,cc,value,program,held;static char port[256],shown[2][20],last[96];static Uint32 sent,since;
    static const unsigned char greet[2][7]={{4,1,0x60,1,0,2,0},{2,2,0x40,0x6a,0x21}},ask[]={1,0,0x40,1},leave[3][8]={{4,1,0x60,10,10,0x5f,0x51,0},{2,2,0x40,0x6a,0x10},{2,2,0x40,0x6a,0x20}};
    char now[256],line[2][20]={"",""};const char *out=getenv("BRICKTABLE_MIDI_OUT");
    pthread_mutex_lock(&app.device_lock);snprintf(now,sizeof(now),"%s",app.port);pthread_mutex_unlock(&app.device_lock);
    if(out&&*now)snprintf(now,sizeof(now),"%s",out);else if(strncmp(now,"/dev/snd/",9))now[0]=0;
    if(closing||!v->display)now[0]=0;
    if(strcmp(now,port)){
        if(fd>=0){if(closing||!v->display){sysex(fd,leave[0],8);sysex(fd,leave[1],5);sysex(fd,leave[2],5);}close(fd);fd=-1;} /* its own texts come back */
        snprintf(port,sizeof(port),"%s",now);shown[0][0]=shown[1][0]=0;
        if(!*port)return;
        fd=open(port,O_WRONLY|O_NONBLOCK);
        if(fd<0){fprintf(stderr,"MiniLab display: %s\n",strerror(errno));return;}
        sysex(fd,greet[0],7);sysex(fd,greet[1],5);sysex(fd,ask,sizeof(ask));
        sent=SDL_GetTicks()+200;return; /* it has its own greeting to show */
    }
    if(fd<0||!SDL_TICKS_PASSED(SDL_GetTicks(),sent+60))return;
    if(v->minilab_shift)held=1;
    else if(held){held=0;shown[0][0]=shown[1][0]=0;sent=SDL_GetTicks()+700;return;} /* time to read what Shift did */
    int now_in=atomic_load(&app.program);
    if(now_in!=program&&!held){ /* a program just entered wants its greeting again, and shows its name for a moment */
        program=now_in;if((program&3)==2)sysex(fd,greet[1],5);else if(program&3)sysex(fd,greet[0],7);
        shown[0][0]=shown[1][0]=0;sent=SDL_GetTicks()+300;return;
    }
    if(strcmp(last,v->message)){snprintf(last,sizeof(last),"%s",v->message);since=SDL_GetTicks();}
    if(v->cc_hot&&v->last_destination>=0){
        snprintf(line[0],sizeof(line[0]),"%.16s",bt_param_names[v->last_destination]);bt_format_param(v->p,v->last_destination,line[1],17);
    }else if(v->cc_hot&&(v->last_encoder==1||v->last_encoder==3)){
        snprintf(line[0],sizeof(line[0]),"ARP %s",bt_choice(ARP_MODE,v->p[ARP_MODE])?"ON":"OFF");bt_format_value(ARP_MODE,v->arp_next/(float)bt_steps(ARP_MODE),line[1],17);
    }else if(v->cc_hot&&v->last_encoder==4){
        snprintf(line[0],sizeof(line[0]),"SEQ %s",bt_choice(SEQ_ON,v->p[SEQ_ON])?"ON":"OFF");snprintf(line[1],sizeof(line[1]),"%.16s",app.phrase?bt_phrase_name(app.phrase-1):"UNSAVED");
    }else if(v->writing){
        char name[8];int from=bt_phrase_note_at(&v->phrase,v->at);snprintf(line[0],sizeof(line[0]),"STEP %d / %d",v->at+1,v->phrase.steps);
        if(from<0)snprintf(line[1],sizeof(line[1]),"REST");else {note_name(v->phrase.step[from].note[0],name,sizeof(name));snprintf(line[1],sizeof(line[1]),"%s",name);}
    }else if(*last&&strcmp(last,"")&&SDL_GetTicks()-since<1500){ /* a long message goes on in the second line */
        int cut=(int)strlen(last);if(cut>16){cut=16;while(cut>1&&last[cut]!=' ')cut--;if(cut==1)cut=16;}
        snprintf(line[0],sizeof(line[0]),"%.*s",cut,last);const char *rest=last+cut;while(*rest==' '||*rest=='-')rest++;
        snprintf(line[1],sizeof(line[1]),"%.16s",rest);
    }else if((v->play||v->page==PAGE_PAD)&&v->pads_preset>=0){
        snprintf(line[0],sizeof(line[0]),"%.16s",bt_preset_name(v->preset));snprintf(line[1],sizeof(line[1]),"PAD %.12s",bt_preset_name(v->pads_preset));
    }else{
        int arp=bt_choice(ARP_MODE,v->p[ARP_MODE]);char text[16];snprintf(line[0],sizeof(line[0]),"%.16s",bt_preset_name(v->preset));
        if(bt_choice(SEQ_ON,v->p[SEQ_ON]))snprintf(line[1],sizeof(line[1]),"SEQ %.12s",app.phrase?bt_phrase_name(app.phrase-1):"UNSAVED");
        else if(arp){bt_format_value(ARP_MODE,v->p[ARP_MODE],text,sizeof(text));snprintf(line[1],sizeof(line[1]),"ARP %.12s",text);}
        else snprintf(line[1],sizeof(line[1]),"%d BPM",40+bt_choice(ARP_BPM,v->p[ARP_BPM]));
    }
    /* Moving a control makes it show its own text: the answer goes out again even when it says the same as before. */
    int moved=v->cc_hot&&(v->last_cc!=cc||v->last_value!=value);
    int same=!strcmp(line[0],shown[0])&&!strcmp(line[1],shown[1]),said=*last&&SDL_GetTicks()-since<1500;
    if(held&&!moved&&(same||!said))return; /* while Shift is down only what it moves is written: the phrases, with the encoder */
    if(!moved&&same&&SDL_GetTicks()-sent<30000)return; /* now and then, in case it lost it */
    memcpy(shown,line,sizeof(shown));cc=v->last_cc;value=v->last_value;sent=SDL_GetTicks();
    if((program&3)!=2)minilab_lines(fd,1,line);
    if((program&3)!=1)minilab_lines(fd,2,line);
}
static int open_audio(int frames){
    BTAudio audio;app.previous_callback=0;app.dropped=0;app.realtime=0;app.long_gap=app.pairs=app.quiet=app.expected=0;app.realign=1; /* see audio_callback: the first start is put right too */atomic_store(&app.snapshot_state,0);
    if(bt_audio_open(&audio,audio_callback,&app,frames)<0){app.audio=0;return -1;}
    app.audio=audio.device;app.audio_spec=audio.spec;app.synth->sample_rate=audio.spec.freq;if(app.pads)app.pads->sample_rate=audio.spec.freq;
    app.underruns=bt_audio_underruns();SDL_PauseAudioDevice(app.audio,0);return 0;
}
/* 128, 256 or 512 frames: less delay or more safety against crackles. Direction 0 cycles. */
static void next_buffer(int direction){
    if(!app.audio)return;
    int old=app.audio_spec.samples,wanted=old<256?256:old<512?512:128;
    if(direction>0&&old>=512)return;
    if(direction<0){if(old<=128)return;wanted=old>256?256:128;}
    SDL_CloseAudioDevice(app.audio);app.audio=0;
    bt_perform_panic(&app.perform);bt_panic(app.synth);
    if(open_audio(wanted)<0&&open_audio(old)<0){snprintf(app.message,sizeof(app.message),"AUDIO NOT AVAILABLE - RESTART THE APP");return;}
    app.controls.buffer=wanted;atomic_store(&app.last_dropout,0);atomic_store(&app.dropouts,0); /* another buffer, another try */
    snprintf(app.message,sizeof(app.message),"BUFFER %d = %.1f MS PER BLOCK",app.audio_spec.samples,app.audio_spec.samples*1000./app.audio_spec.freq);
}
/* INNER: L3, what the page has inside: playing the pads, writing the phrase, the spectrum. LEARN: L3 held, on any page. PLACE: L2 among the presets, a new folder or the one to move to. */
enum{UP,DOWN,LEFT,RIGHT,MORE,LESS,NEXT_PRESET,PREV_PRESET,NEXT_PAGE,PREV_PAGE,INNER,PANIC,TEST,EXIT,PROFILE_RESET,BUFFER,NEXT_GROUP,PREV_GROUP,KEY_UP,KEY_DOWN,KEY_HOME,TAP,SAVE_PRESET,MANAGER,ARP_LATCH,RELOAD,PLACE,LIST_UP,LIST_DOWN,FOLDER_UP,FOLDER_DOWN,ACCENT,TWICE,WIPE,PHRASE_UP,PHRASE_DOWN,PHRASE_LEFT,PHRASE_RIGHT,BPM_UP,BPM_DOWN,NOTE_UP,NOTE_DOWN,LONGER,SHORTER,LEARN,BEND_RANGE,PADS_DOWN,PADS_UP,PAD_SHIFT,PADS_FORWARD,PADS_TURN}; /* from BEND_RANGE on: of the pads */
/* Tempo from the last taps: their average distance, without the first one when there are
   enough, because the loop that reads the buttons is slower until tapping begins. */
static Uint32 taps[8];static int tap_count;
static int tapping(void){return tap_count&&SDL_GetTicks()-taps[tap_count-1]<1700;}
static void tap_tempo(void){
    Uint32 now=SDL_GetTicks();
    if(!tapping())tap_count=0;
    if(tap_count==8){memmove(taps,taps+1,7*sizeof(taps[0]));tap_count=7;}
    taps[tap_count++]=now;
    if(tap_count<2){snprintf(app.message,sizeof(app.message),"TAP TEMPO: KEEP TAPPING");return;}
    int first=tap_count>3;float bpm=60000.f*(tap_count-1-first)/(float)(now-taps[first]+(now==taps[first]));
    bpm=fminf(240,fmaxf(40,roundf(bpm)));
    lock_audio();bt_set(app.synth,ARP_BPM,(bpm-40)/200);unlock_audio();app.dirty=1;
    snprintf(app.message,sizeof(app.message),"TEMPO %.0f BPM",bpm);
}
/* ---- phrases ---- */
static const char *phrase_folder(void){const char *folder=getenv("BRICKTABLE_PHRASES");return folder?folder:"Phrases";}
#define DRAFT "phrase-draft.mid"
static void phrase_path(char *path,size_t size,const char *name){snprintf(path,size,"%s/%s.mid",phrase_folder(),name);}
static int phrase_modified(void){return (int)app.perform.revision!=app.phrase_saved;}
static int phrase_tempo(void){return 40+bt_choice(ARP_BPM,app.synth->p[ARP_BPM]);}
/* A phrase nobody saved never disappears: another one that takes its place sends it to the folder. */
static void phrase_keep(const BTPhrase *f){
    char name[BT_PHRASE_NAME],path[512];int n=1;if(bt_phrase_empty(f))return;
    do snprintf(name,sizeof(name),"DRAFT %d",n++);while(bt_phrase_find(name)>=0&&n<1000);
    mkdir(phrase_folder(),0755);phrase_path(path,sizeof(path),name);
    if(bt_phrase_write(f,path,phrase_tempo()))fprintf(stderr,"Phrase not written: %s\n",path);
}
static void phrase_use(const BTPhrase *f,int at,int modified){
    lock_audio();app.perform.phrase=*f;app.perform.revision++;app.phrase_saved=modified?-1:(int)app.perform.revision;bt_seq_rewind(&app.perform,app.synth);
    int bpm=f->bpm;if(bpm&&bt_seq_playing(&app.perform)<0)bt_set(app.synth,ARP_BPM,(bpm-40)/200.f); /* never while it plays */
    snprintf(app.controls.phrase,sizeof(app.controls.phrase),"%s",f->name);unlock_audio();
    app.phrase=at;app.dirty=1;
}
/* 0: the unsaved phrase, empty at first; then the files. The one left behind waits there if it was changed. */
static void phrase_choose(int at){
    int count=bt_phrase_count();if(at<0)at=0;
    if(at>count)at=count;
    if(at==app.phrase)return;
    BTPhrase next,now=app.perform.phrase;int modified=phrase_modified(),result=0;char path[512];
    if(at){
        phrase_path(path,sizeof(path),bt_phrase_name(at-1));result=bt_phrase_read(&next,path);
        if(result<0){app.phrase=at;snprintf(app.message,sizeof(app.message),"%.24s: NOT A VALID MIDI FILE",bt_phrase_name(at-1));return;}
    }else next=app.draft;
    if(modified){if(app.phrase)phrase_keep(&app.draft);app.draft=now;*app.draft.name=0;} /* entry 0 is changed in place */
    char name[BT_PHRASE_NAME]="";if(at)snprintf(name,sizeof(name),"%s",bt_phrase_name(at-1));
    bt_phrase_scan(phrase_folder());if(at){at=bt_phrase_find(name)+1;}
    phrase_use(&next,at,!at&&!bt_phrase_empty(&next));
    if(result==1)snprintf(app.message,sizeof(app.message),"%s: LOADED THE FIRST %d STEPS",next.name,BT_STEPS);
    else if(at)snprintf(app.message,sizeof(app.message),"PHRASE %s%s",next.name,next.bpm&&next.bpm==phrase_tempo()?"":" - TEMPO UNCHANGED");
}
static void phrase_scroll(void){ /* turns of the encoder: over the files only */
    if(!app.controls.phrase_steps)return; /* nearly always */
    lock_audio();int by=app.controls.phrase_steps;app.controls.phrase_steps=0;int writing=app.perform.writing;unlock_audio();
    if(!by||writing)return;
    if(!bt_phrase_count()){snprintf(app.message,sizeof(app.message),"NO .MID FILES IN THE PHRASES FOLDER");return;}
    int at=app.phrase+by;phrase_choose(at<1?1:at);
}
static void phrase_save(const char *name){
    char path[512],temporary[512];BTPhrase f=app.perform.phrase;
    snprintf(f.name,sizeof(f.name),"%s",name);mkdir(phrase_folder(),0755);phrase_path(path,sizeof(path),name);
    snprintf(temporary,sizeof(temporary),"%s/.phrase.tmp",phrase_folder());
    if(bt_phrase_write(&f,temporary,phrase_tempo())||rename(temporary,path)){snprintf(app.message,sizeof(app.message),"ERROR: CARD NOT WRITTEN");return;}
    if(!app.phrase)bt_phrase_new(&app.draft);
    lock_audio();memcpy(app.perform.phrase.name,f.name,sizeof(f.name));app.phrase_saved=(int)app.perform.revision;memcpy(app.controls.phrase,f.name,sizeof(f.name));unlock_audio();
    bt_phrase_scan(phrase_folder());app.phrase=bt_phrase_find(name)+1;app.dirty=1;
    save_settings(); /* they name the phrase in use */
    snprintf(app.message,sizeof(app.message),"PHRASE SAVED: %s.MID",name);
}
static void phrase_reload(void){ /* as it is on the card: every change goes away */
    BTPhrase f;char path[512];
    if(!app.phrase){snprintf(app.message,sizeof(app.message),"PHRASE NEVER SAVED: SELECT SAVES IT");return;}
    phrase_path(path,sizeof(path),bt_phrase_name(app.phrase-1));
    if(bt_phrase_read(&f,path)<0){snprintf(app.message,sizeof(app.message),"%.24s: NOT A VALID MIDI FILE",bt_phrase_name(app.phrase-1));return;}
    f.bpm=0;phrase_use(&f,app.phrase,0);snprintf(app.message,sizeof(app.message),"%s: CHANGES UNDONE",f.name);
}
static void phrases_open(void){
    bt_phrase_scan(phrase_folder());BTPhrase f;char path[512];
    if(bt_phrase_read(&app.draft,DRAFT)<0)bt_phrase_new(&app.draft);
    *app.draft.name=0;app.draft.bpm=0;
    int at=*app.controls.phrase?bt_phrase_find(app.controls.phrase)+1:0;
    if(at){phrase_path(path,sizeof(path),bt_phrase_name(at-1));if(bt_phrase_read(&f,path)<0)at=0;}
    if(!at)f=app.draft;
    f.bpm=0; /* the tempo is the one of the settings */
    phrase_use(&f,at,!at&&!bt_phrase_empty(&f));app.dirty=0;
}
static void phrases_close(void){
    if(phrase_modified()){if(app.phrase)phrase_keep(&app.draft);app.draft=app.perform.phrase;}
    if(bt_phrase_empty(&app.draft))unlink(DRAFT);
    else if(bt_phrase_write(&app.draft,DRAFT,phrase_tempo()))fprintf(stderr,"Unsaved phrase not written\n");
}
/* 0: as the keys, then the presets. */
static void pads_choose(int at){
    int count=bt_preset_count();if(!app.pads)return;
    at=at<0?0:at>count?count:at;
    lock_audio();pads_take(at-1);unlock_audio();app.dirty=1;
    snprintf(app.message,sizeof(app.message),"SOUND OF THE PADS: %s",at?bt_preset_name(at-1):"AS THE KEYS");
}
static int coarse,repeating; /* set while a direction is held: for a while, or at all */
static void phrase_param(int param,int by){
    if(param==UI_FIRST){ /* tonic and octave of the pads together; near the ends, as far as it goes */
        lock_audio();for(int i=0;i<abs(by);i++)app.dirty|=bt_pad_transpose(app.synth,by<0?-1:1);unlock_audio();return;
    }
    if(param==UI_PADS_LEVEL){lock_audio();pads_level(app.controls.pads_level+by);unlock_audio();app.dirty=1;return;}
    if(param==UI_PADS){pads_choose((app.perform.apart?app.pads->preset+1:0)+by);return;}
    if(param==UI_SLIDE){int slide=app.controls.slide+(by<0?-1:1);if(slide>=0&&slide<=5){lock_audio();app.controls.slide=slide;unlock_audio();app.dirty=1;}return;}
    if(param==UI_TOUCH){ /* by touch, or a number: past either end it is by touch again, and the console plays at 100 */
        int fixed=bt_choice(PAD_FIXED,app.synth->p[PAD_FIXED]),velocity=bt_choice(PAD_VELOCITY,app.synth->p[PAD_VELOCITY])+1;
        if(!fixed&&repeating)return; /* a button held stops here */
        if(fixed){velocity+=by;if(velocity<1||velocity>127){fixed=0;velocity=100;}}else fixed=1;
        lock_audio();bt_set(app.synth,PAD_FIXED,(float)fixed);bt_set(app.synth,PAD_VELOCITY,(velocity-1)/126.f);unlock_audio();app.dirty=1;return;
    }
    if(param==UI_BAND){int band=app.band+(by<0?-1:1);if(band>=0&&band<BT_EQ_BANDS)app.band=band;return;}
    if(param==UI_SPECTRUM){app.controls.spectrum=by>0;app.dirty=1;return;}
    if(param==UI_DISPLAY){app.controls.display=by>0;app.dirty=1;return;}
    if(param==UI_PHRASE){phrase_choose(app.phrase+(by<0?-1:1));return;}
    lock_audio();BTPhrase *f=&app.perform.phrase;int was=param==UI_GRID?f->grid:param==UI_STEPS?f->steps:f->root,now=was+by;
    int least=param==UI_STEPS,most=param==UI_GRID?BT_GRIDS-1:param==UI_STEPS?BT_STEPS:127;
    if(now<least)now=least;
    if(now>most)now=most;
    if(now!=was){
        if(param==UI_GRID)f->grid=now;else if(param==UI_ROOT)f->root=now;
        else { /* the steps cut off are gone, the new ones are empty */
            for(int i=now;i<BT_STEPS;i++)memset(&f->step[i],0,sizeof(f->step[i]));
            f->steps=now;bt_phrase_tidy(f);bt_seq_rewind(&app.perform,app.synth);
        }
        app.perform.revision++;
    }
    unlock_audio();
}
static void phrase_edit(int on){
    lock_audio();app.perform.writing=on;app.perform.chord_open=0;if(on)app.perform.at=0;unlock_audio();
    app.wipe=0;app.controls.learn=-1;
    if(on)app.message[0]=0;else snprintf(app.message,sizeof(app.message),phrase_modified()?"PHRASE READY - SELECT SAVES IT":"PHRASE UNCHANGED");
}
/* The buttons while a phrase is being written. Returns 0 for those that keep their meaning. */
static int phrase_command(int command){
    BTPerform *f=&app.perform;BTPhrase *p=&f->phrase;int wiped=app.wipe,used=1,from;char done[48]="";app.wipe=0;
    if(command==LEARN)return 0;
    if(command==NEXT_PAGE||command==PREV_PAGE||command==MANAGER){phrase_edit(0);return 0;}
    if(command==INNER){phrase_edit(0);return 1;}
    if(command==WIPE){ /* L2, twice */
        if(!wiped){app.wipe=1;snprintf(app.message,sizeof(app.message),"CLEAR THE PHRASE? PRESS L2 AGAIN");return 1;}
        lock_audio();for(int i=0;i<BT_STEPS;i++)memset(&p->step[i],0,sizeof(p->step[i]));f->at=0;f->revision++;bt_seq_rewind(f,app.synth);unlock_audio();
        app.message[0]=0;return 1;
    }
    lock_audio();from=bt_phrase_note_at(p,f->at);if(from<0)from=f->at;
    int next=(f->at+1)%p->steps,before=(f->at+p->steps-1)%p->steps,change=1;
    switch(command){
    case LEFT:f->at=before;change=0;break;
    case RIGHT:f->at=next;change=0;break;
    case UP:bt_phrase_move(p,from,12);break;
    case DOWN:bt_phrase_move(p,from,-12);break;
    case NOTE_UP:bt_phrase_move(p,from,1);break;
    case NOTE_DOWN:bt_phrase_move(p,from,-1);break;
    case LONGER:bt_phrase_stretch(p,from,1);break;
    case SHORTER:bt_phrase_stretch(p,from,-1);break;
    case NEXT_PRESET:bt_phrase_clear(p,f->at);f->at=next;break;
    case PREV_PRESET:f->at=before;bt_phrase_clear(p,f->at);break;
    case TAP:bt_phrase_tie(p,f->at);f->at=next;break;
    case NEXT_GROUP:case PREV_GROUP:change=0;break;
    case ACCENT:from=bt_phrase_accent(p,f->at);change=from>=0;snprintf(done,sizeof(done),from<0?"NO NOTE TO ACCENT":p->step[from].velocity>=BT_ACCENT?"STEP %d: ACCENT":"STEP %d: NO ACCENT",from+1);break;
    case TWICE:change=bt_phrase_double(p);snprintf(done,sizeof(done),change?"PHRASE DOUBLED: %d STEPS":"CANNOT DOUBLE: %d STEPS AT MOST",change?p->steps:BT_STEPS);break;
    case ARP_LATCH:{int length=bt_phrase_repeat(p,f->at);change=length>0;f->at=(f->at+length)%p->steps;break;} /* R3 */
    case PHRASE_UP:case PHRASE_DOWN:change=bt_phrase_transpose(p,command==PHRASE_UP?1:-1);snprintf(done,sizeof(done),change?"WHOLE PHRASE %+d SEMITONE":"THE PHRASE GOES NO FURTHER",command==PHRASE_UP?1:-1);break;
    case PHRASE_LEFT:case PHRASE_RIGHT:bt_phrase_turn(p,command==PHRASE_RIGHT?1:-1);f->at=command==PHRASE_RIGHT?next:before;snprintf(done,sizeof(done),"WHOLE PHRASE %+d STEP",command==PHRASE_RIGHT?1:-1);break;
    default:used=change=0;
    }
    if(change)f->revision++;
    unlock_audio();if(used)snprintf(app.message,sizeof(app.message),"%s",done);
    return used;
}
static const char *preset_folder(void){const char *folder=getenv("BRICKTABLE_PRESETS");return folder?folder:"Presets";}
static void write_presets(const char *done,const char *name){
    mkdir(preset_folder(),0755);int bad=bt_bank_write(preset_folder());
    save_settings(); /* they name the preset in use */
    if(bad)snprintf(app.message,sizeof(app.message),"ERROR: CARD NOT WRITTEN");
    else snprintf(app.message,sizeof(app.message),"%s: %s",done,name);
    app.manager.revision++;
}
static int refused(int result){
    if(result>=0)return 0;
    snprintf(app.message,sizeof(app.message),"%s",result==BT_NAME_USED?"NAME ALREADY USED":result==BT_FULL?"NO ROOM LEFT":
        result==BT_NOT_EMPTY?"THE FOLDER IS NOT EMPTY":"FACTORY: READ ONLY. SELECT MAKES A COPY IN USER");
    return 1;
}
static void manager_show(int preset){app.manager.folder=bt_folder_of(preset);app.manager.item=preset-bt_folder_first(app.manager.folder);}
static void save_preset(int folder){
    int before=bt_preset_count();lock_audio();unsigned pads=pads_before();int at=bt_bank_put(app.synth,folder);pads_after(pads);
    if(at>=0&&pads&&app.pads->preset==at)pads_take(at); /* it has just changed */
    unlock_audio();
    if(refused(at))return;
    write_presets(bt_preset_count()==before?"UPDATED":"NEW PRESET",bt_preset_name(at));
    if(app.manager.mode)manager_show(at);
}
static void manager_open(void){
    Manager *m=&app.manager;int revision=m->revision;memset(m,0,sizeof(*m));
    m->revision=revision;m->mode=BROWSING;m->column=1;m->moving=-1;m->pads=app.play&&app.pads;app.controls.learn=-1;manager_show(m->pads&&app.perform.apart?app.pads->preset:app.synth->preset);
}
static void manager_type(int naming,const char *text){
    app.manager.mode=TYPING;app.manager.naming=naming;app.manager.key=0;snprintf(app.manager.text,sizeof(app.manager.text),"%s",text);
}
static void typing(int command){
    Manager *m=&app.manager;size_t n=strlen(m->text);int column=m->key%10,row=m->key/10;
    if(command==LEFT||command==PREV_PAGE)column=(column+9)%10;
    if(command==RIGHT||command==NEXT_PAGE)column=(column+1)%10;
    if(command==UP||command==MORE)row=(row+3)%4;
    if(command==DOWN||command==LESS)row=(row+1)%4;
    m->key=row*10+column;
    if(command==NEXT_PRESET&&n<(m->naming==NAME_PHRASE?18:BT_PRESET_NAME-1)&&(n||keys_shown[m->key]!=' ')){m->text[n]=keys_shown[m->key];m->text[n+1]=0;}
    if(command==PREV_PRESET&&n)m->text[n-1]=0;
    if(command==SAVE_PRESET)m->mode=m->naming==NAME_PHRASE?CLOSED:BROWSING;
    if(command==INNER)m->mode=CLOSED;
    if(command!=MANAGER)return; /* START confirms */
    while(n&&m->text[n-1]==' ')m->text[--n]=0;
    if(!n){snprintf(app.message,sizeof(app.message),"TYPE A NAME");return;}
    if(m->naming==NAME_PHRASE){m->mode=CLOSED;phrase_save(m->text);return;}
    int preset=bt_folder_first(m->folder)+m->item,result;
    lock_audio();
    result=m->naming==NAME_PRESET?bt_bank_rename(preset,m->text):m->naming==NAME_FOLDER?bt_folder_rename(m->folder,m->text):bt_folder_new(m->text);
    unlock_audio();
    if(refused(result))return;
    if(m->naming==NAME_FOLDER_NEW){m->folder=result;m->item=0;}
    m->mode=BROWSING;write_presets(m->naming==NAME_FOLDER_NEW?"NEW FOLDER":"RENAMED",m->text);
}
static void browse(int command){
    Manager *m=&app.manager;int confirmed=m->confirm,preset=bt_folder_first(m->folder)+m->item,size=bt_folder_size(m->folder),by=coarse?5:1;
    m->confirm=0;
    if(command==MANAGER){m->mode=CLOSED;return;}
    if(command==UP||command==MORE)by=-by;
    else if(command==LIST_UP||command==LIST_DOWN)by=command==LIST_UP?-10:10;
    else if(command!=DOWN&&command!=LESS)by=0;
    if(command==FOLDER_UP||command==FOLDER_DOWN){ /* the left stick: another folder, still among its presets */
        m->folder+=command==FOLDER_UP?-1:1;if(m->folder>=bt_folder_count())m->folder=bt_folder_count()-1;if(m->folder<0)m->folder=0;m->item=0;if(!bt_folder_size(m->folder))m->column=0;}
    if(by&&m->column){m->item+=by;if(m->item>=size)m->item=size-1;if(m->item<0)m->item=0;}
    else if(by){m->folder+=abs(by)==10?by:by<0?-1:1;if(m->folder>=bt_folder_count())m->folder=bt_folder_count()-1;if(m->folder<0)m->folder=0;m->item=0;}
    if((command==LEFT||command==PREV_PAGE))m->column=0;
    if((command==RIGHT||command==NEXT_PAGE)&&size&&m->moving<0)m->column=1;
    if(command==PREV_PRESET){
        if(m->moving>=0){manager_show(m->moving);m->moving=-1;m->column=1;}
        else if(m->column)m->column=0;else m->mode=CLOSED;
    }
    if(command==NEXT_PRESET){
        if(m->moving>=0){
            lock_audio();unsigned pads=pads_before();int at=bt_bank_move(app.synth,m->moving,m->folder);pads_after(pads);unlock_audio();
            if(refused(at)){snprintf(app.message,sizeof(app.message),"CHOOSE A PERSONAL FOLDER");return;}
            m->moving=-1;m->column=1;manager_show(at);write_presets("MOVED",bt_preset_name(at));
        }else if(!m->column){if(size)m->column=1;}
        else if(m->pads)pads_choose(preset+1);
        else {lock_audio();bt_preset(app.synth,preset);unlock_audio();app.dirty=1;}
    }
    if(m->moving>=0)return;
    if(command==TAP){
        if(!bt_folder_mine(m->folder)){refused(BT_NOT_ALLOWED);return;}
        if(m->column)manager_type(NAME_PRESET,bt_preset_name(preset));else manager_type(NAME_FOLDER,bt_folder_name(m->folder));
    }
    if(command==SAVE_PRESET){save_preset(bt_folder_mine(m->folder)?m->folder:-1);return;}
    if(command==PLACE){
        if(!m->column)manager_type(NAME_FOLDER_NEW,"");
        else if(!bt_folder_mine(m->folder))refused(BT_NOT_ALLOWED);
        else {m->moving=preset;m->column=0;}
    }
    if(command==INNER){ /* L3 deletes, when pressed twice */
        if(!bt_folder_mine(m->folder)){refused(BT_NOT_ALLOWED);return;}
        char name[BT_PRESET_NAME];snprintf(name,sizeof(name),"%s",m->column?bt_preset_name(preset):bt_folder_name(m->folder));
        if(!m->column&&size){refused(BT_NOT_EMPTY);return;}
        if(!confirmed){m->confirm=1;snprintf(app.message,sizeof(app.message),"DELETE %s? PRESS L3 AGAIN",name);return;}
        lock_audio();unsigned pads=pads_before();int result=m->column?bt_bank_remove(app.synth,preset):bt_folder_remove(m->folder);pads_after(pads);unlock_audio();
        if(refused(result))return;
        if(m->column){if(m->item>=size-1)m->item=size-2;if(m->item<0){m->item=0;m->column=0;}}
        else {if(m->folder>=bt_folder_count())m->folder=bt_folder_count()-1;m->item=0;}
        write_presets("DELETED",name);
    }
}
static int manager_uses(int command){
    return command<=INNER||command==TAP||command==NEXT_GROUP||command==PREV_GROUP||command==SAVE_PRESET||command==MANAGER||(command>=PLACE&&command<=FOLDER_DOWN); /* never Y: panic */
}
/* Two columns of parameters; on the PAD page the pads above them are part of the same surface. */
static void move_cursor(int command){
    int size=page_size[app.page],pads=app.page==PAGE_PAD;
    if(pads&&app.cursor_pad>=0){
        int row=app.cursor_pad/8,column=app.cursor_pad%8;
        if(command==LEFT&&column)column--;
        if(command==RIGHT&&column<7)column++;
        if(command==UP)row=1; /* bank B is drawn above bank A */
        if(command==DOWN){if(!row){app.cursor_pad=-1;app.selected=column>3;return;}row=0;}
        app.cursor_pad=row*8+column;return;
    }
    int column=app.selected%2;
    if(command==LEFT&&column)app.selected--;
    if(command==RIGHT&&!column&&app.selected+1<size)app.selected++;
    if(command==UP){if(app.selected>1)app.selected-=2;else if(pads)app.cursor_pad=column?4:0;}
    if(command==DOWN){if(app.selected+2<size)app.selected+=2;else if((app.selected+2)/2<=(size-1)/2)app.selected=size-1;}
}
/* Play mode: the d-pad and Y X B A are eight pads, left to right as on the controller.
   Each button remembers its pad, so changing bank, page or mode never leaves a note stuck. */
static int sounding[8]; /* pad + 1, or 0 */
static int playing_pads(void){return app.play&&!app.manager.mode;}
static void pad_button(int button,int down){
    int pad=down?button+8*app.play_bank:sounding[button]-1;
    if(pad<0)return;
    lock_audio();
    if(down&&sounding[button])bt_perform_pad(&app.perform,app.synth,sounding[button]-1,0);
    bt_perform_pad(&app.perform,app.synth,pad,down);if(down)app.last_pad_ms=SDL_GetTicks();
    unlock_audio();
    sounding[button]=down?pad+1:0;if(down)app.message[0]=0;
}
static void pads_release(void){for(int i=0;i<8;i++)pad_button(i,0);}
/* Y is panic, except in play mode, where it is a pad and panic is SELECT + START. Held on a pad with a chord of its own, it also gives the pad back to the scale. */
static Uint32 panic_since;static int panic_pad=-1; /* -1: not held */
static void panic_held(void){
    if(panic_pad<0||SDL_GetTicks()-panic_since<700)return;
    int pad=panic_pad;panic_pad=-1;
    if(app.manager.mode||app.page!=PAGE_PAD||app.cursor_pad!=pad)return;
    lock_audio();bt_set(app.synth,PAD_KIND+pad,0);bt_set(app.synth,PAD_TURN+pad,0);unlock_audio();app.dirty=1;
    snprintf(app.message,sizeof(app.message),"PAD %c%d FOLLOWS THE SCALE",pad<8?'A':'B',pad%8+1);
}
static void next_bend(void){
    static const int range[7]={1,2,3,5,7,12,24};int at=0;
    while(at<7&&range[at]<=app.controls.bend)at++;
    lock_audio();app.controls.bend=range[at%7];unlock_audio();app.dirty=1;
    snprintf(app.message,sizeof(app.message),"PITCH BEND +-%d SEMITONE%s",app.controls.bend,app.controls.bend>1?"S":"");
}
static void transpose_pads(int by){
    lock_audio();int moved=bt_pad_transpose(app.synth,by),first=bt_pad_note(app.synth->p,bt_choice(PAD_BASE,app.synth->p[PAD_BASE]));unlock_audio();
    char name[8];note_name(first,name,sizeof(name));app.dirty|=moved;
    snprintf(app.message,sizeof(app.message),moved?"PADS FROM %s":"PADS FROM %s: NO FURTHER",name);
}
static void next_shift(void){
    static const int range[6]={1,2,3,4,5,7};int at=0; /* 7: the octave, in the scales of seven notes */
    while(at<6&&range[at]<=app.controls.shift)at++;
    lock_audio();app.controls.shift=range[at%6];unlock_audio();app.dirty=1;
    snprintf(app.message,sizeof(app.message),"R STICK SIDEWAYS: +-%d PADS",app.controls.shift);
}
/* L2: the next inversion, of the pad under the cursor or of the last one played. Up from the lowest one, then again. */
static void next_turn(void){
    lock_audio();const float *p=app.synth->p;int base=bt_choice(PAD_BASE,p[PAD_BASE]),pad=playing_pads()?app.perform.last_pad_in<0?-1:app.perform.last_pad_in-base:app.cursor_pad,tones=0,turn=0;
    if(pad>=16&&pad<24)pad-=8; /* L1 held on the second row of the controller */
    if(pad>=0&&pad<16){
        turn=bt_pad_turn(p,base+pad,&tones);
        if(tones>1){turn=turn>=tones-1?1-tones:turn+1;bt_set(app.synth,PAD_TURN+pad,(turn+1+BT_TURNS)/(float)bt_steps(PAD_TURN));bt_perform_again(&app.perform,app.synth,pad);app.dirty=1;}
    }
    char name[40]="",what[32];if(tones>1)pad_name(p,base+pad,name,sizeof(name));
    unlock_audio();
    if(pad<0||pad>15)snprintf(app.message,sizeof(app.message),"PLAY A PAD, THEN L2: INVERSION");
    else if(tones<2)snprintf(app.message,sizeof(app.message),"PAD %c%d: ONE NOTE ONLY, IT TAKES A CHORD",pad<8?'A':'B',pad%8+1);
    else if(!playing_pads())app.message[0]=0; /* the line of the cursor says it */
    else {turn_name(turn,tones,what,sizeof(what));snprintf(app.message,sizeof(app.message),"PAD %c%d  %s  %s",pad<8?'A':'B',pad%8+1,name,what);}
}
/* L3 on the PAD page: the console plays the pads, and back to their parameters. What is held goes on. */
static void pads_play(void){
    pads_release();app.play=!app.play;app.play_bank=0;app.controls.learn=-1;panic_pad=-1;app.message[0]=0;app.cursor_pad=-1;
    if(app.play)snprintf(app.message,sizeof(app.message),"THE BUTTONS PLAY THE PADS: VELOCITY %d",bt_choice(PAD_VELOCITY,app.synth->p[PAD_VELOCITY])+1);
}
static void next_hold(void){ /* letting go of the hold also stops the notes it was keeping */
    lock_audio();int hold=!bt_choice(ARP_HOLD,app.synth->p[ARP_HOLD]);bt_set(app.synth,ARP_HOLD,(float)hold);unlock_audio();
    app.dirty=1;snprintf(app.message,sizeof(app.message),hold?"HOLD ON: KEYS, ARP AND SEQ":"HOLD OFF");
}
static void action(int command,int down){
    if(command>=BEND_RANGE){
        if(!down)return;
        if(command==BEND_RANGE)next_bend();
        else if(command==PAD_SHIFT)next_shift();
        else if(command==PADS_TURN)next_turn();
        else if(command==PADS_FORWARD)pads_choose(bt_preset_jump(app.perform.apart?app.pads->preset:app.synth->preset,1)+1);
        else transpose_pads(command==PADS_UP?1:-1);
        return;
    }
    if(command==PANIC&&!down)panic_pad=-1;
    if(command==BUFFER){if(down)next_buffer(0);return;}
    if(app.manager.mode&&manager_uses(command)){
        if(down){app.message[0]=0;if(app.manager.mode==TYPING)typing(command);else browse(command);}
        return;
    }
    if(app.perform.writing&&down&&phrase_command(command))return;
    if(command==MANAGER){if(down){pads_release();app.message[0]=0;manager_open();}return;}
    if(command==INNER){
        if(!down)return;
        if(app.page==PAGE_PAD)pads_play();
        else if(app.page==PAGE_SEQ)phrase_edit(1);
        else if(app.page==PAGE_EQ){app.controls.spectrum=!app.controls.spectrum;app.dirty=1;snprintf(app.message,sizeof(app.message),"SPECTRUM %s",app.controls.spectrum?"ON":"OFF");}
        return;
    }
    if(command==LEARN){ /* the selected parameter; again gives up */
        if(!down)return;
        if(app.controls.learn<0&&selected_param()>=UI_BUFFER)snprintf(app.message,sizeof(app.message),"THIS ENTRY CANNOT BE ASSIGNED TO A KNOB");
        else {app.message[0]=0;app.controls.learn=app.controls.learn<0?selected_param():-1;}
        return;
    }
    if(command==SAVE_PRESET){ /* on the SEQ page, the phrase */
        if(!down)return;
        if(app.page!=PAGE_SEQ){save_preset(-1);return;}
        manager_open();manager_type(NAME_PHRASE,app.perform.phrase.name);
        for(char *c=app.manager.text;*c;c++)*c=(char)toupper((unsigned char)*c);
        app.manager.text[18]=0;return;
    }
    if((command==MORE||command==LESS)&&selected_param()>UI_BUFFER){if(down){app.message[0]=0;phrase_param(selected_param(),(command==LESS?-1:1)*(coarse?4:1));}return;}
    if((command==MORE||command==LESS)&&selected_param()==UI_BUFFER){if(down)next_buffer(command==MORE?1:-1);return;}
    if(command==EXIT&&down){atomic_store(&app.quit,1);return;}
    if(command==RELOAD){ /* the preset as it is stored: every change to the sound goes away */
        if(!down)return;
        if(app.page==PAGE_SEQ){phrase_reload();return;}
        lock_audio();bt_preset(app.synth,app.synth->preset);unlock_audio();
        app.dirty=1;snprintf(app.message,sizeof(app.message),"%s: CHANGES UNDONE",bt_preset_name(app.synth->preset));return;
    }
    if(command==ARP_LATCH){if(down)next_hold();return;}
    if(command==TAP){if(down)tap_tempo();return;}
    if(command==PROFILE_RESET&&down){
        lock_audio();bt_controls_profile(&app.controls);unlock_audio();save_settings();
        snprintf(app.message,sizeof(app.message),"MINILAB 3 PROFILE RESTORED");return;
    }
    lock_audio();
    if(command==TEST){ /* same path as a key, or as the pad under the cursor */
        static int status,note,pad;
        if(down?app.manager.mode&&app.manager.pads:pad){ /* choosing the sound of the pads: the first of them */
            int at=down?0:pad-1;
            bt_perform_pad(&app.perform,app.synth,at,down);pad=down?at+1:0;unlock_audio();return;
        }
        if(down){
            int channel=bt_choice(MIDI_CHANNEL,app.synth->p[MIDI_CHANNEL]),input=bt_choice(PAD_INPUT,app.synth->p[PAD_INPUT]);
            status=0x90|(channel?channel-1:0);note=69;
            if(app.page==PAGE_PAD&&!app.manager.mode){ /* the one under the cursor, or the first */
                note=bt_choice(PAD_BASE,app.synth->p[PAD_BASE])+(app.cursor_pad>=0?app.cursor_pad:0);if(note>127)note=127;
                status=0x90|(input>0&&input<17?input-1:9);
            }
        }
        static int listening;
        if(down?app.page==PAGE_SEQ&&app.cursor_pad<0:listening){ /* the phrase as it is written */
            static int key;
            if(down){key=app.perform.phrase.root-bt_choice(TRANSPOSE,app.synth->p[TRANSPOSE])+24;if(key<0||key>127)key=app.perform.phrase.root;}
            listening=app.perform.preview=down;note=key;
            if(!down)app.perform.preview=1;
            bt_perform_midi(&app.perform,app.synth,(uint8_t)(down?0x90:0x80)|(status&15),(uint8_t)key,down?100:0);
            app.perform.preview=down;
        }else if(status)bt_perform_midi(&app.perform,app.synth,(uint8_t)status,(uint8_t)note,down?95:0);
    }
    if(down){
        if(command<=RIGHT||command==NEXT_PAGE||command==PREV_PAGE)app.controls.learn=-1;
        if(command<=RIGHT)move_cursor(command);
        if(command==MORE||command==LESS){int param=selected_param(),steps=bt_steps(param);
            if(param==SEQ_ON)bt_controls_seq(&app.controls,app.synth,command==MORE);
            else bt_adjust(app.synth,param,(command==LESS?-1:1)*(coarse&&(!steps||steps>50)?5:1));app.dirty=1;
            if(app.page==PAGE_EQ&&(param-EQ_BAND)%BT_EQ_VALUES==2&&param>=EQ_BAND&&!bt_choice(param-2,app.synth->p[param-2]))bt_set(app.synth,param-2,EQ_BELL/(EQ_SHAPES-1.f));} /* moving the gain wakes the band */
        if(command==NEXT_PRESET||command==PREV_PRESET){bt_preset(app.synth,app.synth->preset+(command==NEXT_PRESET?1:-1));app.dirty=1;}
        if(command==NEXT_GROUP||command==PREV_GROUP){bt_preset(app.synth,bt_preset_jump(app.synth->preset,command==NEXT_GROUP?1:-1));app.dirty=1;}
        if(command==NEXT_PAGE||command==PREV_PAGE){app.page=(app.page+(command==NEXT_PAGE?1:PAGES-1))%PAGES;app.cursor_pad=-1;if(app.selected>=page_size[app.page])app.selected=0;}
        if(command==PANIC&&app.page==PAGE_PAD&&app.cursor_pad>=0){panic_since=SDL_GetTicks();panic_pad=app.cursor_pad;}
        if(command==PANIC){bt_perform_panic(&app.perform);bt_panic(app.synth);atomic_store(&app.midi_queue.panic,1);}
        app.message[0]=0;
        if(command==BPM_UP||command==BPM_DOWN){bt_adjust(app.synth,ARP_BPM,command==BPM_UP?1:-1);app.dirty=1;snprintf(app.message,sizeof(app.message),"TEMPO %d BPM",40+bt_choice(ARP_BPM,app.synth->p[ARP_BPM]));}
        if(command==KEY_UP||command==KEY_DOWN||command==KEY_HOME){ /* transposes the keyboard, from any page */
            if(command==KEY_HOME)bt_set(app.synth,TRANSPOSE,.5f);else bt_adjust(app.synth,TRANSPOSE,command==KEY_UP?1:-1);
            app.dirty=1;snprintf(app.message,sizeof(app.message),"KEYS TRANSPOSED BY %+d SEMITONES",bt_choice(TRANSPOSE,app.synth->p[TRANSPOSE])-24);
        }
    }
    unlock_audio();
}
static int key_command(SDL_Keycode key){
    switch(key){case SDLK_ESCAPE:return EXIT;case SDLK_UP:return UP;case SDLK_DOWN:return DOWN;
    case SDLK_LEFT:return LEFT;case SDLK_RIGHT:return RIGHT;case SDLK_EQUALS:case SDLK_PLUS:return MORE;case SDLK_MINUS:return LESS;case SDLK_RIGHTBRACKET:return NEXT_PRESET;
    case SDLK_LEFTBRACKET:return PREV_PRESET;case SDLK_PERIOD:return NEXT_GROUP;case SDLK_COMMA:return PREV_GROUP;case SDLK_PAGEUP:return KEY_UP;case SDLK_PAGEDOWN:return KEY_DOWN;case SDLK_HOME:return KEY_HOME;case SDLK_TAB:return NEXT_PAGE;case SDLK_BACKSPACE:return PREV_PAGE;
    case SDLK_r:return PROFILE_RESET;case SDLK_l:return LEARN;case SDLK_i:return INNER;case SDLK_s:return SAVE_PRESET;case SDLK_n:return PLACE;case SDLK_m:return MANAGER;case SDLK_a:return ARP_LATCH;case SDLK_t:return TAP;case SDLK_p:return PANIC;case SDLK_SPACE:return TEST;case SDLK_b:return BUFFER;case SDLK_z:return RELOAD;default:return -1;}
}
/* Stick and trigger axes, as SDL knows them for this pad; defaults are the Xbox 360 layout
   of the TrimUI firmware. */
static struct { int left_x,left_y,right_x,right_y,l2,r2; } axis={0,1,3,4,2,5};
static int left_click=9,right_click=10; /* L3 and R3 */
static int mapped(const char *map,const char *name,char kind,int fallback){
    const char *at=map?strstr(map,name):NULL;char is;int n;
    return at&&sscanf(at+strlen(name),"%c%d",&is,&n)==2&&is==kind?n:fallback;
}
static SDL_Joystick *open_joystick(int index){
    SDL_Joystick *j=SDL_JoystickOpen(index);if(!j)return NULL;
    char *map=SDL_GameControllerMappingForDeviceIndex(index);
    axis.left_x=mapped(map,"leftx:",'a',0);axis.left_y=mapped(map,"lefty:",'a',1);axis.right_x=mapped(map,"rightx:",'a',3);axis.right_y=mapped(map,"righty:",'a',4);
    axis.l2=mapped(map,"lefttrigger:",'a',2);axis.r2=mapped(map,"righttrigger:",'a',5);
    left_click=mapped(map,"leftstick:",'b',9);right_click=mapped(map,"rightstick:",'b',10);
    const char *name=SDL_JoystickName(j);
    fprintf(stderr,"Joystick %s: %d axes, %d buttons; left stick %d/%d, right stick %d/%d, L2 %d, R2 %d, L3 %d, R3 %d\nSDL mapping: %s\n",name?name:"?",
            SDL_JoystickNumAxes(j),SDL_JoystickNumButtons(j),axis.left_x,axis.left_y,axis.right_x,axis.right_y,axis.l2,axis.r2,left_click,right_click,map?map:"none");
    SDL_free(map);return j;
}
/* Rest zone, then a gentle curve: precise near the centre, full range at the edge. */
static int stick_curve(int value){
    float x=value/32767.f,size=fabsf(x);if(size<.15f)return 0;
    size=fminf((size-.15f)/.8f,1);size*=.4f+.6f*size;return (int)(x<0?-size*32767:size*32767);
}
/* R1, L2 and R2: what they do depends on where we are. */
static int shoulder(void){
    if(app.manager.mode)return app.manager.mode==BROWSING?LIST_UP:-1;
    if(app.perform.writing)return ACCENT;
    return app.page==PAGE_PAD?PADS_UP:KEY_UP;
}
static int trigger_command(int right){
    if(app.manager.mode)return app.manager.mode!=BROWSING?-1:right?LIST_DOWN:PLACE;
    if(app.perform.writing)return right?TWICE:WIPE;
    if(right)return app.page==PAGE_PAD?PADS_DOWN:KEY_DOWN;
    return app.page!=PAGE_PAD?NEXT_GROUP:app.play||app.cursor_pad>=0?PADS_TURN:PADS_FORWARD;
}
static int transposes(int command){return command==KEY_UP||command==KEY_DOWN||command==PADS_UP||command==PADS_DOWN;}
static int button_command(int button,int select){
    int playing=playing_pads();
    if(button==left_click)return select&&playing?BEND_RANGE:INNER;
    if(button==right_click)return playing&&select?PAD_SHIFT:ARP_LATCH;
    switch(button){
    case 1:return select&&!playing?NEXT_GROUP:NEXT_PRESET; /* always those of the keys */
    case 0:return select&&!playing?PREV_GROUP:PREV_PRESET;
    case 3:return TAP;case 2:return select?KEY_HOME:PANIC;case 4:return TEST;case 5:return shoulder();
    case 7:return !select||app.manager.mode?MANAGER:playing?PANIC:PROFILE_RESET;
    case 8:case 15:return EXIT;default:return -1;}
}
/* D-pad outside play mode: across the value, up and down the page. In the manager it moves as it points. */
static int hat_command(int hat){
    if(app.manager.mode)return hat&SDL_HAT_UP?UP:hat&SDL_HAT_DOWN?DOWN:hat==SDL_HAT_LEFT?LEFT:hat==SDL_HAT_RIGHT?RIGHT:-1;
    if(app.perform.writing)return hat==SDL_HAT_UP?NOTE_UP:hat==SDL_HAT_DOWN?NOTE_DOWN:hat==SDL_HAT_LEFT?SHORTER:hat==SDL_HAT_RIGHT?LONGER:-1;
    return hat&SDL_HAT_RIGHT?MORE:hat&SDL_HAT_LEFT?LESS:hat==SDL_HAT_UP?PREV_PAGE:hat==SDL_HAT_DOWN?NEXT_PAGE:-1; /* no page from a diagonal */
}
static int lean[2][2]; /* left, right: x, y */
/* Outside play mode the right stick throws the sound into the delay, adds chorus, drives it or takes its lows away; the
   left one is the cursor. Playing the pads the right one is the pitch: up and down it bends, sideways it goes to the chord
   of the pad beside, one of the two at a time. The left one is the tone: up and down the expression of the pads, louder and
   brighter or softer and darker, sideways the modulation. */
static void apply_sticks(void){
    static int along=-1; /* the way the right stick is being pushed: 0 sideways, 1 up and down, -1 at rest */
    int x=stick_curve(lean[1][0]),y=-stick_curve(lean[1][1]),playing=playing_pads(); /* up is more */
    if(!playing||(!x&&!y))along=-1;
    else if(along<0)along=abs(y)>=abs(x);
    else if(abs(lean[1][!along])>abs(lean[1][along])+4000)along=!along; /* not back and forth on a diagonal */
    atomic_store(&app.stick_x,app.play?0:x);
    atomic_store(&app.stick_y,app.play?0:y);
    atomic_store(&app.touch[0],along==1?y:0);
    atomic_store(&app.touch[1],playing?stick_curve(lean[0][0]):0);
    atomic_store(&app.touch[2],along==0?x:0);
    atomic_store(&app.touch[3],playing?-stick_curve(lean[0][1]):0);
}
static double draw_ms,draw_cpu,draw_max; /* a button waits at most this long while the screen is painted */
static void log_stats(int drawn){
    fprintf(stderr,"SCREEN draw mean=%.1f ms max=%.1f ms, cpu %.1f, present %.1f. Tables read %d, the slowest %.1f ms\n",drawn?draw_ms/drawn:0,draw_max,drawn?draw_cpu/drawn:0,drawn?present_ms/drawn:0,tables_read,table_ms);
    int callbacks=atomic_load(&app.callbacks);
    fprintf(stderr,"AUDIO stats realtime=%d callbacks=%d idle=%d%% frames_drawn=%d seconds=%u max_dsp_us=%llu max_gap_us=%llu gaps_over_2_periods=%llu dsp_over_period=%llu max_midi_queue_wait_us=%llu MIDI_dropped=%llu (not measured DAC latency or ALSA xruns)\n",
            app.realtime,callbacks,callbacks?(int)(100LL*atomic_load(&app.idle_callbacks)/callbacks):0,drawn,(unsigned)(SDL_GetTicks()/1000),
            atomic_load(&app.max_dsp_us),atomic_load(&app.max_callback_gap_us),atomic_load(&app.callback_gaps),
            atomic_load(&app.dsp_over_budget),atomic_load(&app.max_midi_wait_us),atomic_load(&app.midi_queue.dropped));
    fprintf(stderr,"Dropouts %u, longest block %.2f ms. Durations below 0.5 1 2 4 8 16 32 ms and above:",atomic_load(&app.dropouts),locked_most*1000./SDL_GetPerformanceFrequency());
    for(int i=0;i<TIMES;i++)fprintf(stderr," %u",atomic_load(&app.took[i]));
    fprintf(stderr,"; waits:");for(int i=0;i<TIMES;i++)fprintf(stderr," %u",atomic_load(&app.waited[i]));
    fputc('\n',stderr);
    fprintf(stderr,"Dropouts counted %s. Paired callbacks %u, realignments %u\n",bt_audio_underruns()<0?"by estimate":"by ALSA",atomic_load(&app.paired),atomic_load(&app.realigned));
    unsigned count=atomic_load(&app.stalls);if(count>app.stalls_told+STALLS)app.stalls_told=count-STALLS;
    for(;app.stalls_told<count;app.stalls_told++){const Stall *e=&app.stall[app.stalls_told%STALLS];
        fprintf(stderr,"GLITCH at %.1f s: buffer %u took %u us cpu %u us waited %u us, pages %ld/%ld, suspended %ld/%ld, midi %d, voices %d\n",
            e->at,e->frames,e->wall_us,e->cpu_us,e->gap_us,e->major,e->minor,e->slept,e->pushed,e->midi,e->voices);}
}
int main(int argc,char **argv){
    const char *screenshot=NULL;int smoke=0,demo_page=0,demo_preset=0,demo_chord=0,demo_play=0,demo_pads=0;
    for(int i=1;i<argc;i++){if(!strcmp(argv[i],"--screenshot")&&i+1<argc)screenshot=argv[++i];else if(!strcmp(argv[i],"--smoke-test"))smoke=1;
        else if(!strcmp(argv[i],"--page")&&i+1<argc)demo_page=atoi(argv[++i]);else if(!strcmp(argv[i],"--preset")&&i+1<argc)demo_preset=atoi(argv[++i]);else if(!strcmp(argv[i],"--chord")&&i+1<argc)demo_chord=atoi(argv[++i]);else if(!strcmp(argv[i],"--pads")&&i+1<argc)demo_pads=atoi(argv[++i]);else if(!strcmp(argv[i],"--play"))demo_play=1;}
    memset(&app,0,sizeof(app));app.controls.learn=-1;app.cursor_pad=-1;pthread_mutex_init(&app.device_lock,NULL);
    app.synth=calloc(1,sizeof(BTSynth));if(!app.synth)return 1;
    bt_init(app.synth,48000);
    bt_controls_init(&app.controls);bt_perform_init(&app.perform);app.pads=malloc(sizeof(BTSynth));if(!app.pads)return 1;
    memcpy(app.pads,app.synth,sizeof(BTSynth));app.perform.pads=app.pads;bt_queue_init(&app.midi_queue);
    if(getenv("BRICKTABLE_TABLES")||!screenshot){const char *folder=getenv("BRICKTABLE_TABLES");fprintf(stderr,"Library: %d tables\n",bt_library_scan(folder?folder:"Tables"));
        bt_bank_load(preset_folder());}
    if(!smoke&&!screenshot)load_settings();
    if(!smoke)phrases_open();
    if(screenshot&&demo_page>=PAGES){ /* the manager, and typing a name */
        manager_open();bt_preset(app.synth,demo_preset);manager_show(demo_preset);
        if(demo_page>PAGES){app.manager.folder=bt_folder_count()-1;app.manager.item=0;manager_type(NAME_PRESET,"LIVE BASS");app.manager.key=21;}
    }
    if(screenshot){ /* documentation pictures: a held chord, and a pad on its page */
        app.page=(demo_page%PAGES+PAGES)%PAGES;bt_preset(app.synth,demo_preset);app.last_midi=1;
        if(app.page==PAGE_ARP){bt_set(app.synth,ARP_MODE,3/6.f);bt_set(app.synth,ARP_OCTAVES,1/3.f);
            for(int i=0;i<3;i++)bt_perform_midi(&app.perform,app.synth,0x90,(uint8_t)(60+(int[]){0,3,7}[i]),100);}
        bt_set(app.synth,PAD_CHORD,demo_chord/8.f);
        if(app.page==PAGE_WAVE){bt_set(app.synth,WT_A,.35f);bt_set(app.synth,WT_B,.6f);}
        if(app.page==PAGE_AMP){bt_set(app.synth,ATTACK,.4f);bt_set(app.synth,DECAY,.6f);bt_set(app.synth,SUSTAIN,.6f);bt_set(app.synth,RELEASE,.5f);}
        if(app.page==PAGE_FILTER){bt_set(app.synth,CUTOFF,.55f);bt_set(app.synth,RESONANCE,.7f);
            bt_set(app.synth,FENV_AMOUNT,.7f);bt_set(app.synth,FENV_ATTACK,.6f);bt_set(app.synth,FENV_DECAY,.8f);bt_set(app.synth,FENV_SUSTAIN,.3f);bt_set(app.synth,FENV_RELEASE,.6f);}
        if(app.page==PAGE_MOD){app.selected=1;bt_set(app.synth,LFO_SYNC,1);bt_set(app.synth,LFO_RATE,QUARTER/(BT_DIVISIONS-1.f));bt_set(app.synth,LFO_SHAPE,bt_lfo_shape(SIDECHAIN));bt_set(app.synth,LFO_DEST,bt_lfo_dest(TO_VOLUME));bt_set(app.synth,LFO_DEPTH,.8f);}
        if(app.page==PAGE_MOD2){app.selected=5;bt_set(app.synth,LFO_DEST,bt_lfo_dest(TO_A));bt_set(app.synth,LFO2_DEST,bt_lfo_dest(TO_B));bt_set(app.synth,LFO2_DEPTH,.6f);}
        if(app.page==PAGE_SETUP){bt_set(app.synth,TRANSPOSE,27/48.f);bt_perform_midi(&app.perform,app.synth,0x90,60,100);}
        if(app.page==PAGE_SEQ){ /* the first phrase of the folder, being played or written */
            phrase_choose(1);app.message[0]=0;bt_set(app.synth,SEQ_ON,1);
            if(demo_play){app.perform.writing=1;app.perform.at=4;}
            else {float out[256];bt_perform_midi(&app.perform,app.synth,0x90,60,100);for(int i=0;i<300;i++)bt_perform_render(&app.perform,app.synth,out,128);}
        }
        if(app.page==PAGE_EQ){ /* four bands on a chord */
            static const float set[4][4]={{EQ_LOW_CUT,45,-6,.9f},{EQ_BELL,280,-5,1.4f},{EQ_BELL,1500,7,1},{EQ_HIGH_SHELF,7000,4,.7f}};
            for(int b=0;b<4;b++){float *q=app.synth->p+EQ_BAND+BT_EQ_VALUES*b;q[0]=set[b][0]/(EQ_SHAPES-1);q[1]=roundf(log10f(set[b][1]/20)/3*120)/120;q[2]=.5f+set[b][2]/36;q[3]=roundf(logf(set[b][3]/.3f)/logf(40)*43)/43;}
            app.band=2;app.selected=4;float out[256];for(int i=0;i<3;i++)bt_perform_midi(&app.perform,app.synth,0x90,(uint8_t)(48+(int[]){0,7,16}[i]),100);
            for(int n=0;n<300;n++){bt_perform_render(&app.perform,app.synth,out,128);for(int i=0;i<128;i++)app.scope[app.scope_at++&(2*SCOPE-1)]=out[i*2]+out[i*2+1];if(n>200)analyse(48000);}
        }
        if(app.page==PAGE_AMP){ /* a chord, wider on one side */
            float out[256];bt_set(app.synth,CHORUS,.6f);bt_set(app.synth,REVERB,.3f);for(int i=0;i<3;i++)bt_perform_midi(&app.perform,app.synth,0x90,(uint8_t)(48+(int[]){0,7,16}[i]),110);
            for(int n=0;n<300;n++){bt_perform_render(&app.perform,app.synth,out,128);level_feed(&app,out,128,48000);}
        }
        app.cpu=24;app.heat=41;app.heat_most=43;
        if(app.page==PAGE_FX){bt_set(app.synth,DRIVE,.45f);bt_set(app.synth,COMP,.35f);bt_set(app.synth,REVERB,.25f);bt_adjust(app.synth,ECHO_SYNC,1);bt_set(app.synth,ECHO_MIX,.2f);}
        if(app.page==PAGE_PAD&&demo_chord){app.cursor_pad=4;bt_set(app.synth,PAD_KIND+4,7/21.f);bt_set(app.synth,PAD_NEAR,1);bt_set(app.synth,PAD_TURN+4,2/7.f);}
        if(demo_pads){bt_set(app.synth,ARP_HOLD,1);bt_perform_midi(&app.perform,app.synth,0x90,48,100);pads_take(demo_pads);} /* over a note of the keys */
        if(app.page==PAGE_PAD&&demo_play){app.play=1;app.cursor_pad=-1;pad_button(5,1);}
        else if(app.page==PAGE_PAD)bt_perform_midi(&app.perform,app.synth,0x99,38,100);
    }
    load_tables(1);load_tables(1);
    SDL_SetMainReady();SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS,"1");
    if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_JOYSTICK|SDL_INIT_GAMECONTROLLER|SDL_INIT_EVENTS|(screenshot?0:SDL_INIT_AUDIO))<0){fprintf(stderr,"SDL: %s\n",SDL_GetError());return 2;}
    Uint32 flags=(screenshot||smoke)?SDL_WINDOW_HIDDEN:SDL_WINDOW_FULLSCREEN_DESKTOP;
    SDL_Window *window=SDL_CreateWindow("BrickTable",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,800,600,flags);
    if(!window){fprintf(stderr,"Window: %s\n",SDL_GetError());return 3;}
    renderer=SDL_CreateRenderer(window,-1,SDL_RENDERER_SOFTWARE);
    if(!renderer){fprintf(stderr,"Renderer: %s\n",SDL_GetError());return 4;}
    SDL_RenderSetLogicalSize(renderer,800,600);SDL_ShowCursor(SDL_DISABLE);
    pthread_t midi,spectrum;int midi_started=0,spectrum_started=0;
    if(!screenshot){
        int requested=app.controls.buffer?app.controls.buffer:256;const char *buffer=getenv("BRICKTABLE_BUFFER");
        if(buffer&&atoi(buffer))requested=atoi(buffer);
#ifdef __linux__
        mlock(app.synth,sizeof(*app.synth));mlock(app.pads,sizeof(*app.pads)); /* tables and delay lines stay in RAM */
        lock_code();
#endif
        app.performance_frequency=SDL_GetPerformanceFrequency();app.keep_core0=getenv("BRICKTABLE_AUDIO_CPU0")!=NULL;
        if(open_audio(requested)<0){fprintf(stderr,"Audio: %s\n",SDL_GetError());return 5;}
        if(!smoke||getenv("BRICKTABLE_MIDI_IN")){if(pthread_create(&midi,NULL,midi_thread,&app)!=0){fprintf(stderr,"Cannot start MIDI reader\n");return 6;}midi_started=1;}
    }
    if(!screenshot&&(app.analyse=SDL_CreateSemaphore(0)))spectrum_started=pthread_create(&spectrum,NULL,spectrum_thread,NULL)==0;
    SDL_Joystick *joystick=SDL_NumJoysticks()>0?open_joystick(0):NULL;
    int frame=0,drawn=0,exposed=1,stats=0;Uint8 previous_hat=0,pad_hat=0;Uint32 hat_started=0,hat_repeat=0,last_stats=SDL_GetTicks(),last_draw=0;
    int held_preset=-1,select_used=0,selecting=0,cursor_side=-1,trigger[2]={0,0},sliding=0,inner=0;Uint32 inner_since=0,slide_at=0,select_since=0,preset_since=0,preset_repeat=0,cursor_repeat=0;
    int verbose=getenv("BRICKTABLE_DEBUG")!=NULL;static View shown,view;
    while(!atomic_load(&app.quit)){
        SDL_Event event;
        while(SDL_PollEvent(&event)){
            if(event.type==SDL_QUIT)atomic_store(&app.quit,1);
            else if(event.type==SDL_WINDOWEVENT)exposed=1;
            else if(event.type==SDL_KEYDOWN||event.type==SDL_KEYUP){
                int command=key_command(event.key.keysym.sym);if(command>=0&&(!event.key.repeat||command<=LESS))action(command,event.type==SDL_KEYDOWN);
            }else if(event.type==SDL_JOYBUTTONDOWN||event.type==SDL_JOYBUTTONUP){
                if(joystick&&event.jbutton.which==SDL_JoystickInstanceID(joystick)){
                    int down=event.type==SDL_JOYBUTTONDOWN,button=event.jbutton.button;
                    int combined=SDL_JoystickGetButton(joystick,6),pad=button==2?4:button==3?5:button==0?6:button==1?7:-1; /* Y X B A */
                    if(button==4&&!down)app.play_bank=0;
                    if(combined&&down&&button!=6)select_used=1;
                    if(pad>=0&&!down&&sounding[pad])pad_button(pad,0);
                    else if(pad>=0&&down&&playing_pads()&&!combined)pad_button(pad,1);
                    else if(button==4&&down&&playing_pads()&&!combined)app.play_bank=1;
                    else if(button==6){ /* SELECT saves when released, unless it was part of a combination or held */
                        selecting=down;if(down){select_used=0;select_since=SDL_GetTicks();}else if(!select_used&&SDL_GetTicks()-select_since<800)action(SAVE_PRESET,1);
                    }else{
                        int command=button_command(button,combined&&down),managing=app.manager.mode||app.perform.writing;
                        if(button==left_click&&!app.manager.mode&&(inner||command==INNER)){ /* a click acts when released; held, it is Learn */
                            if(down){inner=1;inner_since=SDL_GetTicks();}
                            else if(inner){inner=0;action(INNER,1);}
                        }else if(command>=0&&(command!=INNER||down))action(command,down);
                        if(button==5){ /* R1 held goes on transposing, like R2 */
                            if(down&&transposes(command)){sliding=command;slide_at=SDL_GetTicks()+450;}
                            else if(!down&&(sliding==PADS_UP||sliding==KEY_UP))sliding=0;
                        }
                        if(button<2){held_preset=down&&!managing&&(command==NEXT_PRESET||command==PREV_PRESET)?command:-1;preset_since=preset_repeat=SDL_GetTicks();}
                    }
                }
            }else if(event.type==SDL_JOYAXISMOTION&&joystick&&event.jaxis.which==SDL_JoystickInstanceID(joystick)){
                int which=event.jaxis.axis,value=event.jaxis.value;
                if(which==axis.left_x||which==axis.left_y){ /* cursor: one step per flick; holding repeats */
                    int k=which==axis.left_y,*at=lean[0];at[k]=value;
                    int side=-1,main_axis=abs(at[1])>abs(at[0]),most=at[main_axis];
                    if(abs(most)>18000)side=main_axis?(most>0?DOWN:UP):(most>0?RIGHT:LEFT);
                    else if(abs(most)>=10000)side=cursor_side;
                    if(app.manager.mode==BROWSING&&(side==UP||side==DOWN))side=side==UP?FOLDER_UP:FOLDER_DOWN;
                    if(playing_pads())cursor_side=-1;
                    else if(side!=cursor_side){if(side>=0)select_used=1;cursor_side=side;cursor_repeat=SDL_GetTicks()+400;if(side>=0)action(side,1);}
                }else if(which==axis.right_x)lean[1][0]=value;
                else if(which==axis.right_y)lean[1][1]=value;
                else if(which==axis.l2||which==axis.r2){
                    int k=which==axis.r2,down=value>16000||(trigger[k]&&value>6000);
                    if(down!=trigger[k]){
                        int command=trigger_command(k);trigger[k]=down;
                        if(!down){if(k&&(sliding==PADS_DOWN||sliding==KEY_DOWN))sliding=0;}
                        else {
                            if(SDL_JoystickGetButton(joystick,6))select_used=1;
                            if(transposes(command)){sliding=command;slide_at=SDL_GetTicks()+450;}
                            if(command>=0)action(command,1);
                        }
                    }
                }
            }else if(event.type==SDL_JOYHATMOTION&&joystick&&event.jhat.which==SDL_JoystickInstanceID(joystick)){
                Uint8 hat=event.jhat.value,edge=hat&~previous_hat,pressed=hat&~pad_hat;previous_hat=pad_hat=hat;
                static const Uint8 way[4]={SDL_HAT_LEFT,SDL_HAT_UP,SDL_HAT_DOWN,SDL_HAT_RIGHT};
                for(int i=0;i<4;i++)if(!(hat&way[i]))pad_button(i,0);
                hat_started=hat_repeat=SDL_GetTicks();
                int combined=hat&&SDL_JoystickGetButton(joystick,6);if(combined)select_used=1;
                if(sliding==BPM_UP||sliding==BPM_DOWN)sliding=0;
                if(combined){ /* SELECT: tempo and transposition, of the whole phrase while writing one */
                    int phrase=app.perform.writing,left=app.manager.mode?PREV_PAGE:phrase?PHRASE_LEFT:BPM_DOWN,right=app.manager.mode?NEXT_PAGE:phrase?PHRASE_RIGHT:BPM_UP;
                    previous_hat=0;
                    if(pressed&SDL_HAT_LEFT)action(left,1);
                    if(pressed&SDL_HAT_RIGHT)action(right,1);
                    if(pressed&SDL_HAT_UP)action(phrase?PHRASE_UP:KEY_UP,1);
                    if(pressed&SDL_HAT_DOWN)action(phrase?PHRASE_DOWN:KEY_DOWN,1);
                    if(left==BPM_DOWN&&pressed&(SDL_HAT_LEFT|SDL_HAT_RIGHT)){sliding=pressed&SDL_HAT_LEFT?BPM_DOWN:BPM_UP;slide_at=SDL_GetTicks()+450;}
                }else if(playing_pads()){
                    previous_hat=0;for(int i=0;i<4;i++)if(pressed&way[i])pad_button(i,1);
                }else{
                    int fast=app.manager.mode||app.perform.writing?SDL_HAT_UP|SDL_HAT_DOWN:SDL_HAT_LEFT|SDL_HAT_RIGHT,command=hat_command(hat);
                    if(command>=0&&(edge&fast||(edge&&!(hat&fast))))action(command,1);
                }
            }else if(event.type==SDL_JOYDEVICEADDED&&!joystick)joystick=open_joystick(event.jdevice.which);
            else if(event.type==SDL_JOYDEVICEREMOVED&&joystick&&event.jdevice.which==SDL_JoystickInstanceID(joystick)){SDL_JoystickClose(joystick);joystick=NULL;held_preset=-1;previous_hat=pad_hat=0;app.play_bank=selecting=0;pads_release();cursor_side=-1;sliding=inner=0;memset(lean,0,sizeof(lean));}
        }
        if(playing_pads())previous_hat=0;
        int repeated=previous_hat?hat_command(previous_hat):-1; /* pages repeat slowly, values and lists fast */
        int turning=repeated==NEXT_PAGE||repeated==PREV_PAGE||repeated==LEFT||repeated==RIGHT;
        if(previous_hat&&SDL_GetTicks()-hat_started>(turning?500u:350u)&&SDL_GetTicks()-hat_repeat>(turning?300u:70u)){
            hat_repeat=SDL_GetTicks();coarse=hat_repeat-hat_started>1300;
            repeating=1;if(repeated>=0)action(repeated,1);
            coarse=repeating=0;
        }
        panic_held();
        if(app.manager.mode)inner=0;
        if(inner&&SDL_GetTicks()-inner_since>=600){inner=0;action(LEARN,1);}
        if(selecting&&!select_used&&SDL_GetTicks()-select_since>=800&&!app.play&&!app.manager.mode&&!app.perform.writing){select_used=1;action(RELOAD,1);} /* never while playing: it would stop the held note */
        if(cursor_side>=0&&SDL_TICKS_PASSED(SDL_GetTicks(),cursor_repeat)){cursor_repeat=SDL_GetTicks()+160;action(cursor_side,1);}
        if(playing_pads())held_preset=-1;
        if(playing_pads())cursor_side=-1;
        if(sliding==BPM_UP||sliding==BPM_DOWN?!selecting:sliding!=shoulder()&&sliding!=trigger_command(1))sliding=0;
        if(sliding&&SDL_TICKS_PASSED(SDL_GetTicks(),slide_at)){slide_at=SDL_GetTicks()+130;action(sliding,1);}
        apply_sticks();
        if(held_preset>=0&&SDL_GetTicks()-preset_since>450&&SDL_GetTicks()-preset_repeat>160){
            preset_repeat=SDL_GetTicks();action(held_preset,1);
        }
        if(smoke&&frame==2)action(TEST,1);
        if(smoke&&frame==12)action(TEST,0);
        /* Redraw only what changed, at most 15 times per second. At rest the CPU sleeps. */
        phrase_scroll();load_tables(0);measure();capture(&view);frame++;if(!screenshot)minilab_text(&view,0);
        {static Uint32 analysed;int showing=0,wanted=app.page==PAGE_EQ&&app.controls.spectrum&&!app.manager.mode;
        for(int i=0;i<SPECTRUM;i++)showing|=view.spectrum[i];
        atomic_store(&app.scope_on,wanted);
        if(wanted&&spectrum_started&&!view.strained&&SDL_GetTicks()-analysed>=95&&(view.voices||view.meter||showing)&&!SDL_SemValue(app.analyse)){analysed=SDL_GetTicks();SDL_SemPost(app.analyse);}}
        if(SDL_GetTicks()-last_draw>2000)exposed=1; /* recover if a firmware overlay painted over the screen */
        if(exposed||memcmp(&view,&shown,sizeof(view))){
            Uint32 now=SDL_GetTicks();
            if(exposed||now-last_draw>=66){Uint64 begun=SDL_GetPerformanceCounter();double cpu=thread_us();
                static View same;same=view;memcpy(same.spectrum,shown.spectrum,sizeof(same.spectrum));same.meter=shown.meter;memcpy(same.vu,shown.vu,sizeof(same.vu));memcpy(same.vu_top,shown.vu_top,sizeof(same.vu_top));same.cpu=shown.cpu;same.heat=shown.heat;same.heat_most=shown.heat_most;same.overload=shown.overload;same.dropouts=shown.dropouts;int still=!exposed&&!memcmp(&same,&shown,sizeof(same));
                if(still){draw_meter(&view);if(view.page==PAGE_EQ&&!view.manager.mode)draw_eq(&view);if(view.page==PAGE_AMP&&!view.manager.mode)draw_vu(&view);present();} /* only the meters or the graph moved */
                else draw(&view);
                double took=(SDL_GetPerformanceCounter()-begun)*1000./SDL_GetPerformanceFrequency();draw_ms+=took;draw_cpu+=(thread_us()-cpu)*1e-3;if(took>draw_max)draw_max=took;shown=view;last_draw=now;exposed=0;drawn++;}
        }
        /* One report after 10 s and one on exit; continuous logging would keep the SD card busy. */
        if(!screenshot&&(verbose||!stats)&&SDL_GetTicks()-last_stats>10000){
            last_stats=SDL_GetTicks();stats=1;log_stats(drawn);bt_audio_log_hw_params();
        }
        if(screenshot){
            SDL_Surface *surface=SDL_CreateRGBSurfaceWithFormat(0,800,600,32,SDL_PIXELFORMAT_ARGB8888);
            SDL_Rect capture={0,0,800,600};
            if(!surface||SDL_RenderReadPixels(renderer,&capture,SDL_PIXELFORMAT_ARGB8888,surface->pixels,surface->pitch)<0||SDL_SaveBMP(surface,screenshot)<0){fprintf(stderr,"Screenshot: %s\n",SDL_GetError());return 7;}
            SDL_FreeSurface(surface);break;
        }
        if(smoke&&frame>=24)break;
        if(app.audio&&!atomic_load(&app.snapshot_state))atomic_store(&app.snapshot_state,1); /* ready by the next turn */
        if(playing_pads()){ /* buttons are notes: look every 4 ms, everything else stays as rare as before */
            Uint32 until=SDL_GetTicks()+32;
            do{SDL_Delay(4);SDL_PumpEvents();}while(!SDL_HasEvents(SDL_FIRSTEVENT,SDL_LASTEVENT)&&!SDL_TICKS_PASSED(SDL_GetTicks(),until));
        }else SDL_Delay(tapping()?4:previous_hat?20:33);
    }
    if(!screenshot)log_stats(drawn);
    if(!screenshot)minilab_text(&view,1);
    atomic_store(&app.quit,1);if(midi_started)pthread_join(midi,NULL);
    if(spectrum_started){SDL_SemPost(app.analyse);pthread_join(spectrum,NULL);}
    if(app.analyse)SDL_DestroySemaphore(app.analyse);
    if(!screenshot&&!smoke){phrases_close();save_settings();}
    int result=smoke&&atomic_load(&app.callbacks)<5?8:0;
    if(smoke&&getenv("BRICKTABLE_MIDI_IN")&&!atomic_load(&app.midi_messages))result=9;
    if(app.audio){SDL_PauseAudioDevice(app.audio,1);SDL_CloseAudioDevice(app.audio);}
    if(joystick)SDL_JoystickClose(joystick);
    SDL_DestroyRenderer(renderer);SDL_DestroyWindow(window);SDL_Quit();free(app.synth);free(app.pads);
    if(smoke)fprintf(stderr,"Smoke test: %d audio callbacks, %d MIDI messages, result %d\n",atomic_load(&app.callbacks),atomic_load(&app.midi_messages),result);
    return result;
}
