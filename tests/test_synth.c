/* SPDX-License-Identifier: GPL-3.0-only */
/* Copyright (C) 2026 giacintop89 */
#include "synth.h"
#include "control.h"
#include "perform.h"
#include "midi_queue.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
static int messages;
static void receive(void *user,uint8_t status,uint8_t a,uint8_t b){messages++;bt_midi(user,status,a,b);}
static void render_checked(BTSynth *s,int frames){
    float samples[1024];
    while(frames>0){int n=frames>512?512:frames;bt_render(s,samples,n);
        for(int i=0;i<n*2;i++)assert(isfinite(samples[i])&&fabsf(samples[i])<1.f);
        frames-=n;
    }
}
static void queue_receive(void *user,uint8_t status,uint8_t a,uint8_t b){
    BTMidiEvent e={0,0,status,a,b};assert(bt_queue_push(user,e));
}
static BTPerform perform;
static void test_controls(BTSynth *s,const char *path){
    bt_perform_init(&perform);
    const int cc[12]={74,71,76,77,93,18,19,16,82,83,85,17};
    const int param[12]={CUTOFF,RESONANCE,LFO_RATE,LFO_DEPTH,VOLUME,WT_A,WT_B,ECHO_MIX,ATTACK,DECAY,SUSTAIN,RELEASE};
    BTControls controls;bt_controls_init(&controls);BTMidiQueue q;bt_queue_init(&q);BTMidiParser parser={0};
    bt_set(s,MIDI_CHANNEL,0);
    for(int i=0;i<12;i++)for(int j=0;j<3;j++){
        int value=(int[]){0,64,127}[j];
        uint8_t bytes[]={0xb0,(uint8_t)cc[i],0xf8,(uint8_t)value};
        for(unsigned n=0;n<sizeof(bytes);n++)bt_midi_feed(&parser,bytes[n],queue_receive,&q);
        BTMidiEvent e;unsigned end=bt_queue_snapshot(&q);assert(bt_queue_pop_until(&q,end,&e));
        bt_controls_midi(&controls,&perform,s,e.status,e.a,e.b);
        assert(fabsf(s->p[param[i]]-value/127.f)<.00001f);
        assert(controls.last_destination==param[i]&&controls.last_cc==cc[i]);
        assert(!bt_queue_pop_until(&q,end,&e));
    }
    controls.learn=ECHO_TIME;bt_controls_midi(&controls,&perform,s,0xb0,22,93);
    assert(controls.learn==-1&&controls.bindings[22]==ECHO_TIME);
    int saved[128];unsigned char present[128]={0};for(int i=0;i<128;i++)saved[i]=-1;
    saved[76]=RELEASE;present[76]=1;saved[22]=ECHO_TIME;present[22]=1;
    bt_controls_restore(&controls,1,saved,present);
    assert(controls.bindings[76]==LFO_RATE&&controls.bindings[82]==ATTACK&&controls.bindings[17]==RELEASE);
    assert(controls.bindings[22]==ECHO_TIME);
    controls.bindings[19]=-1;
    assert(bt_controls_save(&controls,s->p,s->preset,path)==0);
    BTControls loaded;bt_controls_init(&loaded);assert(bt_controls_load(&loaded,s,path)==4);
    assert(loaded.bindings[19]==-1&&loaded.bindings[22]==ECHO_TIME);
    FILE *fixture=fopen(path,"w");assert(fixture);
    fprintf(fixture,"BRICKTABLE 1\npreset 2\np 8 0.7\nbind 76 %d\nbind 22 %d\n",RELEASE,ECHO_TIME);fclose(fixture);
    assert(bt_controls_load(&loaded,s,path)==1);
    assert(loaded.bindings[76]==LFO_RATE&&loaded.bindings[82]==ATTACK&&loaded.bindings[22]==ECHO_TIME);
    assert(s->preset==2&&fabsf(s->p[ATTACK]-.7f)<.00001f);
    remove(path);
    bt_queue_flush(&q);
    for(unsigned i=0;i<BT_MIDI_QUEUE_SIZE;i++){BTMidiEvent e={i,0,0x90,60,100};assert(bt_queue_push(&q,e));}
    BTMidiEvent overflow={0,0,0x80,60,0};assert(!bt_queue_push(&q,overflow));
    assert(atomic_exchange(&q.panic,0)==1&&atomic_load(&q.dropped)==1);
    bt_queue_flush(&q);assert(atomic_load(&q.read)==atomic_load(&q.write));
    bt_panic(s);
    bt_set(s,SUSTAIN,1);
    bt_controls_midi(&controls,&perform,s,0xb0,82,127);bt_note_on(s,0,69,127);render_checked(s,4800);
    assert(s->voice[0].env<.5f);
    bt_panic(s);bt_controls_midi(&controls,&perform,s,0xb0,82,0);bt_note_on(s,0,69,127);render_checked(s,480);
    assert(s->voice[0].env>.95f);
    bt_panic(s);
}
static int key(const BTSynth *s,int owner,int note){
    for(int i=0;i<BT_VOICES;i++)if(s->voice[i].active&&s->voice[i].key&&s->voice[i].owner==owner&&(note<0||s->voice[i].note==note))return 1;
    return 0;
}
static void choose(BTSynth *s,int param,int choice){bt_set(s,param,param==LFO_DEST||param==LFO2_DEST?bt_lfo_dest(choice):param==LFO_SHAPE||param==LFO2_SHAPE?bt_lfo_shape(choice):choice/(float)bt_steps(param));assert(bt_choice(param,s->p[param])==choice);}
static void play(BTPerform *f,BTSynth *s,int frames){
    float out[256];while(frames>0){int n=frames>128?128:frames;bt_perform_render(f,s,out,n);
        for(int i=0;i<n*2;i++)assert(isfinite(out[i])&&fabsf(out[i])<1);frames-=n;}
}
/* Records pitch and start frame of every arpeggiator note, one frame at a time. */
static int record(BTPerform *f,BTSynth *s,int frames,int *note,int *at,int limit){
    int found=0;uint64_t seen=s->clock;float out[2];
    for(int i=0;i<frames;i++){bt_perform_render(f,s,out,1);
        if(s->clock!=seen){seen=s->clock;if(found<limit){note[found]=s->last_note;at[found]=i;}found++;}}
    return found;
}
static void reset(BTPerform *f,BTSynth *s){
    bt_panic(s);bt_perform_init(f);bt_preset(s,0);choose(s,MIDI_CHANNEL,0);choose(s,SHUFFLE,0);choose(s,TUNING,10);
    choose(s,ARP_MODE,0);choose(s,ARP_BPM,80);choose(s,ARP_RATE,4);choose(s,ARP_OCTAVES,0);choose(s,ARP_HOLD,0);bt_set(s,ARP_GATE,.5f);choose(s,SEQ_ON,0);choose(s,SEQ_FOLLOW,0);choose(s,SEQ_AGAIN,0);bt_set(s,SEQ_GATE,.8f);
    choose(s,PAD_INPUT,10);choose(s,PAD_ROOT,0);choose(s,PAD_SCALE,2);choose(s,PAD_OCTAVE,3);choose(s,PAD_BASE,36);choose(s,PAD_FIXED,0);choose(s,PAD_VELOCITY,99);choose(s,PAD_CHORD,0);choose(s,PAD_NEAR,0);for(int i=0;i<16;i++){choose(s,PAD_KIND+i,0);choose(s,PAD_TURN+i,0);}
}
/* Pads played on the console: fixed velocity, whatever the MIDI pads do. */
/* The sticks of play mode: bend in semitones over every voice, modulation both ways, nothing at rest. */
static float turns(BTSynth *s,float bend){ /* cycles of a sine in half a second */
    static float out[24000*2];s->touch[0]=bend;s->touch[1]=0;bt_render(s,out,4800);bt_render(s,out,24000);
    int n=0;float first=0,last=0;for(int i=1;i<24000;i++)if(out[i*2-2]<0&&out[i*2]>=0){last=i-out[i*2]/(out[i*2]-out[i*2-2]);if(!n++)first=last;}
    return (n-1)/(last-first);
}
static void test_sticks(BTSynth *s){
    BTPerform f;reset(&f,s);
    s->p[LFO_DEPTH]=s->p[LFO2_DEPTH]=s->p[DETUNE]=s->p[MIX_B]=s->p[SUB]=s->p[NOISE]=s->p[CHORUS]=s->p[ECHO_MIX]=0;s->p[SUSTAIN]=1;s->p[CUTOFF]=.35f;choose(s,UNISON,0);
    bt_perform_pad(&f,s,0,1);float rest=turns(s,0);
    for(int k=-24;k<=24;k+=12)assert(fabsf(12*log2f(turns(s,(float)k)/rest)-k)<.03f);
    assert(fabsf(12*log2f(turns(s,0)/rest))<.01f);
    /* no slide into the first note after silence */
    bt_perform_pad(&f,s,0,0);bt_panic(s);float out[256];s->touch[0]=7;bt_render(s,out,128);assert(s->touch_now[0]==7);s->touch[0]=0;bt_render(s,out,128);
    /* modulation, as heard on the wavetable: right adds LFO 1, left takes away the one of the preset */
    bt_preset(s,0);s->p[WT_A]=.5f;s->p[LFO2_DEPTH]=0;choose(s,LFO2_DEST,TO_FILTER);choose(s,LFO_DEST,TO_A);choose(s,LFO_SHAPE,SINE);choose(s,LFO_SIDE,SWING);choose(s,LFO_SYNC,0);
    s->p[LFO_DEPTH]=.5f;s->p[LFO_RATE]=.7f;s->p[SUSTAIN]=1;
    for(int k=-1;k<2;k++){
        static const float expected[3]={0,.15f,.3f};static float buffer[48000*2];float widest=0;
        bt_panic(s);s->touch[1]=(float)k;bt_perform_pad(&f,s,0,1);bt_render(s,buffer,4800);
        for(int i=0;i<200;i++){bt_render(s,buffer,480);for(int j=0;j<BT_VOICES;j++)if(s->voice[j].active)widest=fmaxf(widest,fabsf(s->voice[j].position_a-.5f));}
        assert(fabsf(widest-expected[k+1])<.006f);bt_perform_pad(&f,s,0,0);
    }
    s->touch[0]=s->touch[1]=0;reset(&f,s);
    /* expression: the pads swell, fade to silence and come back; the keys do not move */
    bt_preset(s,0);s->p[LFO_DEPTH]=s->p[LFO2_DEPTH]=s->p[CHORUS]=s->p[ECHO_MIX]=s->p[REVERB]=s->p[DETUNE]=s->p[MIX_B]=s->p[SUB]=s->p[NOISE]=0;s->p[SUSTAIN]=1;s->p[CUTOFF]=.5f;choose(s,UNISON,0);
    for(int keys=0;keys<2;keys++) {
        static float buffer[24000*2];float level[4];bt_panic(s);s->touch[3]=0;
        if(keys)bt_perform_midi(&f,s,0x90,60,100);else bt_perform_pad(&f,s,0,1);
        bt_render(s,buffer,24000);
        for(int k=0;k<4;k++){s->touch[3]=(const float[]){0,1,-1,0}[k];bt_render(s,buffer,4800);bt_render(s,buffer,24000);level[k]=0;for(int i=0;i<48000;i++)level[k]+=buffer[i]*buffer[i];}
        if(keys)for(int k=1;k<4;k++)assert(fabsf(level[k]/level[0]-1)<.02f);
        else assert(level[1]>level[0]*1.8f&&level[2]<level[0]*1e-6f&&fabsf(level[3]/level[0]-1)<.02f);
        if(keys)bt_perform_midi(&f,s,0x80,60,0);else bt_perform_pad(&f,s,0,0);
    }
    s->touch[3]=0;reset(&f,s);
}
/* The right stick outside play mode: delay, chorus, low cut and drive, only while it is pushed; what was thrown rings on. */
static float energy(BTSynth *s,int frames){
    float sum=0,out[960];for(int n=0;n<frames;n+=480){bt_render(s,out,480);for(int i=0;i<960;i++){assert(isfinite(out[i])&&fabsf(out[i])<1);sum+=out[i]*out[i];}}
    return sum/frames;
}
static float apart(BTSynth *s){ /* how different the two sides are */
    float sum=0,out[960];for(int n=0;n<100;n++){bt_render(s,out,480);for(int i=0;i<480;i++){float x=out[i*2]-out[i*2+1];sum+=x*x;}}
    return sum/48000;
}
static void test_gestures(BTSynth *s){
    static const float way[5][2]={{0,0},{0,1},{0,-1},{-1,0},{1,0}};float held[5],after[5],rings[5][3],wide[5];
    for(int k=0;k<5;k++){
        bt_preset(s,0);bt_panic(s);s->p[LFO_DEPTH]=s->p[LFO2_DEPTH]=s->p[CHORUS]=s->p[ECHO_MIX]=s->p[REVERB]=s->p[DRIVE]=s->p[DETUNE]=s->p[MIX_B]=s->p[SUB]=s->p[NOISE]=0;
        s->p[SUSTAIN]=1;s->p[CUTOFF]=.6f;s->p[RELEASE]=0;choose(s,UNISON,0);float before[BT_PARAMS];memcpy(before,s->p,sizeof(before));
        memcpy(s->stick,way[k],sizeof(s->stick));energy(s,4800);assert(s->idle&&!s->thrown.echo&&s->thrown.sweep==0); /* a push in the silence wakes nothing */
        bt_note_on(s,0,36,100);energy(s,48000);held[k]=energy(s,24000);assert(s->thrown.echo==(k==1)&&(k==2?s->thrown.sweep>.99f:s->thrown.sweep==0));wide[k]=apart(s);
        bt_note_off(s,0,36);energy(s,9600);for(int i=0;i<3;i++)rings[k][i]=energy(s,24000);
        s->stick[0]=s->stick[1]=0;bt_note_on(s,0,36,100);energy(s,48000*12);after[k]=energy(s,24000);assert(!memcmp(before,s->p,sizeof(before)));
        assert(s->stick_now[0]==0&&s->stick_now[1]==0&&!s->effects.running&&!s->thrown.echo&&s->thrown.sweep==0&&s->chorus_valid==0&&s->thrown.thin[0][0]==0);
        bt_note_off(s,0,36);energy(s,48000);assert(s->idle);
    }
    printf("gestures: held %.5f %.5f %.5f %.5f %.5f, rings %.7f %.7f %.7f\n",held[0],held[1],held[2],held[3],held[4],rings[0][0],rings[1][0],rings[2][0]);
    assert(held[1]>held[0]*1.05f&&held[3]<held[0]*.25f&&fabsf(held[4]/held[0]-1)>.02f);
    for(int k=0;k<5;k++)assert(fabsf(after[k]/after[0]-1)<.02f);
    assert(rings[1][0]>rings[0][0]*100&&rings[1][0]>held[0]*.001f&&rings[1][1]<rings[1][0]&&rings[1][2]<rings[1][1]&&rings[2][1]<1e-9f);
    printf("gestures: sides apart %.6f, with the chorus %.6f\n",wide[0],wide[2]);assert(wide[2]>wide[0]+held[0]*.05f);
    /* no steps: pushed and released at once, in every direction, a low note moves as it always does */
    float usual=0,worst=0,last=0,out[960];bt_note_on(s,0,36,100);energy(s,48000);
    for(int n=0;n<50;n++){bt_render(s,out,480);for(int i=0;i<480;i++){if(n||i)usual=fmaxf(usual,fabsf(out[i*2]-last));last=out[i*2];}}
    for(int n=0;n<80;n++){int k=n%8;s->stick[0]=k&1||k>5?0:way[1+k/2][0];s->stick[1]=k&1||k>5?0:way[1+k/2][1];if(k==6)s->stick[1]=1;if(k==4)s->stick[0]=-1;
        for(int j=0;j<4;j++){bt_render(s,out,480);for(int i=0;i<480;i++){worst=fmaxf(worst,fabsf(out[i*2]-last));last=out[i*2];}}}
    printf("gestures: step %.4f, at rest %.4f\n",worst,usual);assert(worst<usual*3);
    s->stick[0]=s->stick[1]=1;energy(s,4800);bt_panic(s);assert(!s->thrown.echo&&s->thrown.sweep==0&&energy(s,4800)==0);s->stick[0]=s->stick[1]=0;
    bt_preset(s,0);
}
/* The left stick of play mode: all the way it is the pad beside, note by note. */
static void test_neighbours(BTSynth *s){
    BTPerform f;reset(&f,s);
    for(int sc=0;sc<16;sc++)for(int type=0;type<9;type++)for(int i=0;i<16;i++)for(int side=-1;side<2;side+=2){
        choose(s,PAD_SCALE,sc);choose(s,PAD_CHORD,type);float by[5];uint8_t here[5],there[5];int note=36+i;bt_pad_neighbour(s->p,note,side,by);
        int j=i+side;if(j<0||j>15||(sc&&j/8!=i/8)){assert(side*by[0]>0&&side*by[0]<=4);continue;} /* beyond the row: the scale goes on */
        if(!type){assert(bt_pad_note(s->p,note)+by[0]==bt_pad_note(s->p,note+side));continue;}
        int n=bt_pad_chord(s->p,note,here),m=bt_pad_chord(s->p,note+side,there);assert(n==m);for(int k=0;k<n;k++)assert(here[k]+by[k]==there[k]);
    }
    /* seven notes: after the last pad of a row comes the second of the other one, before the first the seventh */
    choose(s,PAD_SCALE,1);choose(s,PAD_CHORD,2);float by[5];uint8_t a[5],b[5];
    bt_pad_neighbour(s->p,43,1,by);bt_pad_chord(s->p,43,a);bt_pad_chord(s->p,45,b);for(int k=0;k<4;k++)assert(a[k]+by[k]==b[k]);
    bt_pad_neighbour(s->p,44,-1,by);bt_pad_chord(s->p,44,a);bt_pad_chord(s->p,42,b);for(int k=0;k<4;k++)assert(a[k]+by[k]==b[k]);
    /* a chord chosen for the pad beside counts; one note beside a chord moves the chord as it is */
    choose(s,PAD_KIND+1,12);bt_pad_neighbour(s->p,36,1,by);bt_pad_chord(s->p,36,a);int m=bt_pad_chord(s->p,37,b);assert(m==5);for(int k=0;k<4;k++)assert(a[k]+by[k]==b[k]);
    choose(s,PAD_KIND+1,1);bt_pad_neighbour(s->p,36,1,by);for(int k=0;k<4;k++)assert(by[k]==2);
    /* further away: as many pads as asked, through both rows and beyond them */
    choose(s,PAD_KIND+1,0);
    for(int type=0;type<9;type+=2)for(int far=1;far<8;far++)for(int i=0;i<16;i++){
        choose(s,PAD_CHORD,type);int degree=i/8*7+i%8+far,j=degree<14?degree/7*8+degree%7:degree==14?15:-1;if(j<0)continue;
        bt_pad_neighbour(s->p,36+i,far,by);int n=bt_pad_chord(s->p,36+i,a);bt_pad_chord(s->p,36+j,b);
        if(!n)assert(bt_pad_note(s->p,36+i)+by[0]==bt_pad_note(s->p,36+j));
        for(int k=0;k<n;k++)assert(a[k]+by[k]==b[k]);
    }
    choose(s,PAD_CHORD,2);choose(s,PAD_KIND+10,12);bt_pad_neighbour(s->p,40,5,by);bt_pad_chord(s->p,40,a);bt_pad_chord(s->p,46,b);for(int k=0;k<4;k++)assert(a[k]+by[k]==b[k]);
    bt_pad_neighbour(s->p,40,5,by);choose(s,PAD_KIND+10,0);choose(s,PAD_KIND+1,0);
    reset(&f,s);choose(s,PAD_SCALE,1);f.pad_shift=3;bt_perform_pad(&f,s,4,1);int heard=0;
    for(int i=0;i<BT_VOICES;i++)if(s->voice[i].active){assert(s->voice[i].next==5&&s->voice[i].previous==-5);heard++;}
    assert(heard);bt_perform_pad(&f,s,4,0);
    /* the distance changed while the notes sound: each pad to its own chord, keys left alone */
    float block[2*BT_BLOCK];
    for(int glide=0;glide<2;glide++)for(int chords=0;chords<2;chords++){
        reset(&f,s);choose(s,PAD_SCALE,1);choose(s,PAD_CHORD,chords*2);bt_set(s,GLIDE,glide?.2f:0);f.pad_shift=1;
        bt_perform_midi(&f,s,0x90,100,90);bt_perform_pad(&f,s,0,1);bt_perform_pad(&f,s,2,1); /* C E G B and E G B D share three notes */
        for(int far=1;far<8;far++){
            f.pad_shift=far;bt_perform_render(&f,s,block,BT_BLOCK);int seen=0;
            for(int i=0;i<BT_VOICES;i++){
                BTVoice *v=&s->voice[i];if(!v->active||!v->key)continue;if(v->note==100){assert(!v->next&&!v->previous);continue;}
                int pad=v->pad==1+BT_CONSOLE*128?0:2,k=0;assert(pad||v->pad==1+BT_CONSOLE*128||v->pad==3+BT_CONSOLE*128);
                float up[5],down[5];int n=bt_pad_chord(s->p,36+pad,a);if(!n){a[0]=(uint8_t)bt_pad_note(s->p,36+pad);n=1;}while(k<n&&a[k]!=v->note)k++;assert(k<n);
                bt_pad_neighbour(s->p,36+pad,far,up);bt_pad_neighbour(s->p,36+pad,-far,down);assert(v->next==up[k]&&v->previous==down[k]);seen++;
            }
            assert(seen==(chords?8:glide?1:2));
        }
        bt_perform_pad(&f,s,0,0);f.pad_shift=2;bt_perform_render(&f,s,block,BT_BLOCK); /* what is left belongs to the pad still down */
        bt_pad_neighbour(s->p,38,2,by);int n=bt_pad_chord(s->p,38,a);if(!n){a[0]=(uint8_t)bt_pad_note(s->p,38);n=1;}
        for(int i=0;i<BT_VOICES;i++){BTVoice *v=&s->voice[i];if(!v->active||!v->key||v->note==100)continue;int k=0;while(k<n&&a[k]!=v->note)k++;assert(k<n&&v->next==by[k]);}
        bt_perform_pad(&f,s,2,0);
        if(glide&&!chords){f.pad_shift=4;bt_perform_render(&f,s,block,BT_BLOCK);bt_perform_pad(&f,s,0,1);bt_perform_pad(&f,s,2,1);f.pad_shift=3;bt_perform_render(&f,s,block,BT_BLOCK);bt_perform_pad(&f,s,2,0); /* mono: back to the first pad */
            bt_pad_neighbour(s->p,36,3,by);assert(s->voice[0].note==48&&s->voice[0].next==by[0]);bt_perform_pad(&f,s,0,0);}
        bt_perform_midi(&f,s,0x80,100,0);
    }
    /* heard: the stick stays up while the distance grows */
    reset(&f,s);s->p[LFO_DEPTH]=s->p[LFO2_DEPTH]=s->p[DETUNE]=s->p[MIX_B]=s->p[SUB]=s->p[NOISE]=s->p[CHORUS]=s->p[ECHO_MIX]=0;s->p[SUSTAIN]=1;s->p[CUTOFF]=.35f;choose(s,UNISON,0);choose(s,PAD_SCALE,1);
    f.pad_shift=1;bt_perform_pad(&f,s,0,1);float still=turns(s,0);s->touch[2]=1;assert(fabsf(12*log2f(turns(s,0)/still)-2)<.03f);
    f.pad_shift=4;bt_perform_render(&f,s,block,BT_BLOCK);assert(fabsf(12*log2f(turns(s,0)/still)-7)<.03f);s->touch[2]=0;bt_perform_pad(&f,s,0,0);
    /* heard: a single pad, all the way up and down, polyphonic and mono; keys do not move */
    for(int glide=0;glide<2;glide++){
        reset(&f,s);s->p[LFO_DEPTH]=s->p[LFO2_DEPTH]=s->p[DETUNE]=s->p[MIX_B]=s->p[SUB]=s->p[NOISE]=s->p[CHORUS]=s->p[ECHO_MIX]=0;s->p[SUSTAIN]=1;s->p[CUTOFF]=.35f;choose(s,UNISON,0);
        bt_set(s,GLIDE,glide?.2f:0);choose(s,PAD_SCALE,1);bt_perform_pad(&f,s,2,1);s->touch[2]=0;float rest=turns(s,0);
        s->touch[2]=1;assert(fabsf(12*log2f(turns(s,0)/rest)-1)<.03f);s->touch[2]=-1;assert(fabsf(12*log2f(turns(s,0)/rest)+2)<.03f);
        s->touch[2]=.5f;assert(fabsf(12*log2f(turns(s,0)/rest)-.5f)<.03f);bt_perform_pad(&f,s,2,0);
        bt_panic(s);s->touch[2]=0;bt_perform_midi(&f,s,0x90,64,100);rest=turns(s,0);s->touch[2]=1;assert(fabsf(12*log2f(turns(s,0)/rest))<.01f);bt_perform_midi(&f,s,0x80,64,0);s->touch[2]=0;
    }
    reset(&f,s);
}
/* The slide between pads is a line that lasts what it says; the first pad and the keys do not slide. */
static void test_pad_slide(BTSynth *s){
    BTPerform f;float out[2*BT_BLOCK];
    for(int glide=0;glide<2;glide++)for(int chords=0;chords<2;chords++){
        reset(&f,s);bt_set(s,GLIDE,glide?.3f:0);bt_set(s,SUSTAIN,1);choose(s,PAD_SCALE,1);choose(s,PAD_CHORD,chords*2);f.pad_slide=.25f;
        bt_perform_pad(&f,s,0,1);for(int i=0;i<BT_VOICES;i++)assert(s->voice[i].semi==s->voice[i].target);
        bt_perform_pad(&f,s,0,0);bt_perform_pad(&f,s,4,1);
        /* one note from 48 to 55; the second of C E G B goes to the second of G B D F */
        BTVoice *v=NULL;for(int i=0;i<BT_VOICES;i++)if(s->voice[i].active&&s->voice[i].key&&s->voice[i].note==(chords?59:55))v=&s->voice[i];
        assert(v);float from=v->semi,to=v->target;assert(from==(chords?52:48)&&to==(chords?59:55));int blocks=(int)(.25f*48000/BT_BLOCK);
        for(int i=0;i<blocks/2;i++)bt_render(s,out,BT_BLOCK);assert(fabsf(v->semi-(from+to)/2)<.1f);
        for(int i=blocks/2;i<blocks-4;i++)bt_render(s,out,BT_BLOCK);assert(v->semi<to);for(int i=0;i<8;i++)bt_render(s,out,BT_BLOCK);assert(v->semi==to&&v->rate==0);
        bt_perform_pad(&f,s,4,0);assert(!f.count);
        bt_panic(s);bt_perform_midi(&f,s,0x90,60,100);for(int i=0;i<BT_VOICES;i++)assert(s->voice[i].semi==s->voice[i].target);bt_perform_midi(&f,s,0x80,60,0);
        /* after a panic nothing to slide from */
        bt_perform_panic(&f);bt_panic(s);bt_perform_pad(&f,s,2,1);for(int i=0;i<BT_VOICES;i++)assert(s->voice[i].semi==s->voice[i].target);bt_perform_pad(&f,s,2,0);
    }
    BTControls c;bt_controls_init(&c);choose(s,ARP_BPM,80);assert(bt_controls_slide(&c,s->p)==0);
    const float wanted[6]={0,.0625f,.125f,.25f,.5f,1};for(c.slide=0;c.slide<6;c.slide++)assert(fabsf(bt_controls_slide(&c,s->p)-wanted[c.slide])<1e-5f); /* at 120 */
    reset(&f,s);
}
static void test_console_pads(BTSynth *s){
    BTPerform f;reset(&f,s);choose(s,PAD_FIXED,0);choose(s,PAD_VELOCITY,76);choose(s,MIDI_CHANNEL,3);
    for(int input=0;input<18;input+=17) { /* also with the pads of the controller switched off */
        choose(s,PAD_INPUT,input);bt_perform_pad(&f,s,2,1);
        assert(f.count==1&&f.held[0].pad&&f.held[0].velocity==77&&f.last_pad_velocity==77&&f.held[0].note==bt_pad_note(s->p,bt_choice(PAD_BASE,s->p[PAD_BASE])+2));
        choose(s,PAD_BASE,40);bt_perform_pad(&f,s,2,0);assert(!f.count);choose(s,PAD_BASE,36);
    }
    /* the same pad on the controller is another finger: each releases its own */
    choose(s,PAD_INPUT,10);bt_perform_pad(&f,s,0,1);bt_perform_midi(&f,s,0x99,36,20);assert(f.count==2&&f.held[1].velocity==20);
    bt_perform_midi(&f,s,0x89,36,0);assert(f.count==1&&f.held[0].source_channel==BT_CONSOLE);bt_perform_pad(&f,s,0,0);assert(!f.count);
    /* chords, and never into the arpeggiator */
    choose(s,ARP_MODE,1);choose(s,PAD_CHORD,1);uint8_t n[BT_HELD];bt_perform_pad(&f,s,15,1);assert(f.held[0].chord_size==3&&!bt_arp_notes(&f,s->p,n));
    bt_perform_pad(&f,s,15,0);assert(!f.count);bt_perform_pad(&f,s,15,0);assert(!f.count);
    reset(&f,s);
}
static void test_pads(BTSynth *s){
    BTPerform f;reset(&f,s);
    const int minor[16]={48,50,51,53,55,56,58,60,60,62,63,65,67,68,70,72};
    for(int i=0;i<16;i++){
        assert(bt_pad_note(s->p,36+i)==minor[i]);
        bt_perform_midi(&f,s,0x99,(uint8_t)(36+i),100);assert(key(s,0,minor[i]));
        bt_perform_midi(&f,s,0x89,(uint8_t)(36+i),0);assert(!key(s,0,-1));
    }
    choose(s,PAD_ROOT,9);choose(s,PAD_SCALE,11);choose(s,PAD_OCTAVE,2); /* A minor pentatonic from A1 */
    const int penta[6]={45,48,50,52,55,57};for(int i=0;i<6;i++)assert(bt_pad_note(s->p,36+i)==penta[i]);
    choose(s,PAD_SCALE,0);choose(s,PAD_ROOT,0);choose(s,PAD_OCTAVE,2);for(int i=0;i<16;i++)assert(bt_pad_note(s->p,36+i)==36+i);
    for(int sc=0;sc<16;sc++)for(int o=0;o<8;o++)for(int root=0;root<12;root++){choose(s,PAD_SCALE,sc);choose(s,PAD_OCTAVE,o);choose(s,PAD_ROOT,root);
        for(int n=36;n<128;n++){int v=bt_pad_note(s->p,n);assert(v>=0&&v<128);if(n>36&&n<52&&o<6&&(n!=44||!sc))assert(v>bt_pad_note(s->p,n-1));}
        /* the second row is the first one an octave above: with seven notes it starts where the first one ends */
        if(sc&&o<5)for(int n=36;n<44;n++)assert(bt_pad_note(s->p,n+8)==bt_pad_note(s->p,n)+12);
        if(sc&&sc<10)assert(bt_pad_note(s->p,44)==bt_pad_note(s->p,43));}
    /* transposition by semitones, across octaves, up to the ends */
    choose(s,PAD_SCALE,2);choose(s,PAD_OCTAVE,3);choose(s,PAD_ROOT,11);
    for(int by=-1;by<2;by+=2)for(;;){int was[16],moved;for(int i=0;i<16;i++)was[i]=bt_pad_note(s->p,36+i);
        moved=bt_pad_transpose(s,by);for(int i=0;i<16;i++){int now=bt_pad_note(s->p,36+i);assert(moved?now==was[i]+by||now==was[i]+by-12||now==was[i]+by+12:now==was[i]);}
        if(!moved)break;}
    assert(bt_choice(PAD_ROOT,s->p[PAD_ROOT])==11&&bt_choice(PAD_OCTAVE,s->p[PAD_OCTAVE])==bt_steps(PAD_OCTAVE));
    /* touch and fixed velocity; the keyboard always keeps its own */
    reset(&f,s);bt_perform_midi(&f,s,0x99,36,20);assert(f.last_pad_velocity==20&&f.held[0].velocity==20);bt_perform_midi(&f,s,0x89,36,0);
    choose(s,PAD_FIXED,1);
    for(int value=1;value<128;value+=21){float got=-1;choose(s,PAD_VELOCITY,value-1);bt_panic(s);bt_perform_midi(&f,s,0x99,36,(uint8_t)(1+value%50));
        for(int i=0;i<BT_VOICES;i++)if(s->voice[i].active)got=s->voice[i].velocity;
        assert(fabsf(got-value/127.f)<1e-6f);bt_perform_midi(&f,s,0x99,36,0);assert(f.count==0);}
    bt_panic(s);bt_perform_midi(&f,s,0x90,60,33);assert(fabsf(s->voice[0].velocity-33/127.f)<1e-6f);
    /* scale changed while a pad is held: the original note must still be released */
    reset(&f,s);bt_perform_midi(&f,s,0x99,38,100);choose(s,PAD_SCALE,1);choose(s,PAD_OCTAVE,5);
    bt_perform_midi(&f,s,0x99,38,0);assert(!key(s,0,-1)&&f.count==0);
    /* the keyboard is not remapped, on or below the same numbers; pads can be switched off */
    bt_perform_midi(&f,s,0x90,37,100);assert(key(s,0,37));bt_perform_midi(&f,s,0x80,37,0);
    choose(s,PAD_INPUT,0);bt_perform_midi(&f,s,0x99,37,100);assert(key(s,0,37));bt_perform_midi(&f,s,0x89,37,0);
    /* a keyboard channel filter must not mute the pads, nor strand notes when changed */
    reset(&f,s);choose(s,MIDI_CHANNEL,1);bt_perform_midi(&f,s,0x99,36,100);assert(key(s,0,48));
    bt_perform_midi(&f,s,0x92,60,100);assert(!key(s,0,60));bt_perform_midi(&f,s,0x89,36,0);assert(!key(s,0,-1));
    /* two pads or keys on the same pitch: silent only after both are released */
    reset(&f,s);bt_perform_midi(&f,s,0x90,48,100);bt_perform_midi(&f,s,0x99,36,100);
    bt_perform_midi(&f,s,0x80,48,0);assert(key(s,0,48));bt_perform_midi(&f,s,0x89,36,0);assert(!key(s,0,-1));
}
static void expect_chord(BTSynth *s,int pad,const char *name,const char *semitones){
    uint8_t n[5];char kind[24],got[64]="";int size=bt_pad_chord(s->p,36+pad,n),used=0;bt_chord_name(n,size,kind,sizeof(kind));
    for(int i=0;i<size;i++)used+=snprintf(got+used,sizeof(got)-(size_t)used,"%s%d",i?" ":"",n[i]-48);
    if(strcmp(kind,name)||strcmp(got,semitones)){fprintf(stderr,"pad %d: %s [%s] instead of %s [%s]\n",pad,kind,got,name,semitones);assert(0);}
}
static void expect_turn(BTSynth *s,int pad,int turn,const char *semitones){
    if(turn!=99)choose(s,PAD_TURN+pad,turn+1+BT_TURNS);
    uint8_t n[5];char got[64]="";int size=bt_pad_chord(s->p,36+pad,n),used=0;
    for(int i=0;i<size;i++)used+=snprintf(got+used,sizeof(got)-(size_t)used,"%s%d",i?" ":"",n[i]-48);
    if(strcmp(got,semitones)){fprintf(stderr,"pad %d inversion %d: [%s] instead of [%s]\n",pad,turn,got,semitones);assert(0);}
}
static void test_turns(BTSynth *s){
    BTPerform f;reset(&f,s);uint8_t n[5],r[5];int tones;choose(s,PAD_SCALE,1);
    bt_pad_turn(s->p,36,&tones);assert(tones==0);
    choose(s,PAD_CHORD,1);expect_turn(s,0,1,"4 7 12");expect_turn(s,0,2,"7 12 16");expect_turn(s,0,-2,"-8 -5 0");expect_turn(s,0,-1,"-5 0 4");expect_turn(s,0,0,"0 4 7");
    expect_turn(s,0,3,"7 12 16");assert(bt_pad_turn(s->p,36,&tones)==2&&tones==3); /* more than it has: its last one */
    choose(s,PAD_CHORD,2);expect_turn(s,0,3,"11 12 16 19");expect_turn(s,0,-3,"-8 -5 -1 0");
    choose(s,PAD_CHORD,3);expect_turn(s,0,1,"4 7 11 12 14");expect_turn(s,0,2,"7 11 12 14 16"); /* the ninth is never the bass */
    choose(s,PAD_CHORD,7);expect_turn(s,0,1,"7 12 19");expect_turn(s,0,2,"7 12 19");choose(s,PAD_CHORD,8);expect_turn(s,0,1,"4 12 19");expect_turn(s,0,2,"7 16 24");
    choose(s,PAD_KIND,17);expect_turn(s,0,1,"4 7 12 14");choose(s,PAD_KIND,1);assert(!bt_pad_chord(s->p,36,n));choose(s,PAD_KIND,0);choose(s,PAD_TURN,0);
    /* near the first pad: C Dm Em F G Am Bdim C, and the second row an octave above */
    choose(s,PAD_CHORD,1);choose(s,PAD_NEAR,1);const char *near[8]={"0 4 7","2 5 9","-1 4 7","0 5 9","-1 2 7","0 4 9","2 5 11","4 7 12"};
    for(int i=0;i<8;i++)expect_turn(s,i,99,near[i]);
    for(int i=0;i<8;i++){int a=bt_pad_chord(s->p,36+i,n);assert(a==bt_pad_chord(s->p,44+i,r));for(int k=0;k<a;k++)assert(r[k]==n[k]+12);}
    expect_turn(s,4,0,"7 11 14");choose(s,PAD_TURN+4,0); /* chosen by hand, it wins */
    expect_turn(s,0,1,"4 7 12");expect_turn(s,3,99,"5 9 12");choose(s,PAD_TURN,0); /* the others follow the first one */
    /* every scale, chord, inversion and octave: the same notes, from the bass up, in range */
    for(int sc=0;sc<16;sc++)for(int k=1;k<9;k++)for(int o=0;o<8;o++)for(int t=0;t<8;t++){
        choose(s,PAD_SCALE,sc);choose(s,PAD_CHORD,k);choose(s,PAD_OCTAVE,o);for(int i=0;i<16;i++)choose(s,PAD_TURN+i,t);
        for(int note=36;note<60;note++){int a=bt_pad_chord(s->p,note,n),turn=bt_pad_turn(s->p,note,&tones),bass=0,has=0,had=0;assert(a==bt_pad_root_chord(s->p,note,r)&&a>2&&tones>1&&abs(turn)<tones);
            for(int i=0;i<a;i++){assert(n[i]<128);has|=1<<n[i]%12;had|=1<<r[i]%12;bass+=n[i]%12==r[0]%12&&!i;if(i&&o>1&&o<5)assert(n[i]>n[i-1]);}
            assert(has==had);if(o>1&&o<5)assert((turn==0)==(bass&&n[0]==r[0]));}}
    /* played, released, and played again when it changes while it is down */
    reset(&f,s);choose(s,PAD_SCALE,1);choose(s,PAD_CHORD,1);bt_perform_midi(&f,s,0x99,36,100);choose(s,PAD_TURN,5);bt_perform_again(&f,s,0);
    assert(f.count==1&&key(s,2,52)&&key(s,2,55)&&key(s,2,60)&&!key(s,2,48));bt_perform_pad(&f,s,0,1);choose(s,PAD_TURN,6);bt_perform_again(&f,s,0);
    assert(f.count==2&&key(s,2,64)&&!key(s,2,52));bt_perform_again(&f,s,3);assert(f.count==2);
    bt_perform_pad(&f,s,0,0);assert(key(s,2,64));bt_perform_midi(&f,s,0x89,36,0);assert(!key(s,2,-1)&&f.count==0);
    /* the stick reaches the chord of the pad beside it, with its inversion */
    choose(s,PAD_TURN,0);choose(s,PAD_NEAR,1);float by[5];
    for(int i=0;i<15;i++)if(i!=7){bt_pad_neighbour(s->p,36+i,1,by);bt_pad_chord(s->p,36+i,n);bt_pad_chord(s->p,37+i,r);for(int k=0;k<3;k++)assert(n[k]+by[k]==r[k]);}
}
static void test_chords(BTSynth *s){
    BTPerform f;reset(&f,s);uint8_t n[5];assert(bt_pad_chord(s->p,36,n)==0);
    choose(s,PAD_SCALE,1);choose(s,PAD_CHORD,1); /* C major: C Dm Em F G Am Bdim C */
    const char *kind[8]={"","MIN","MIN","","","MIN","DIM",""},*tones[8]={"0 4 7","2 5 9","4 7 11","5 9 12","7 11 14","9 12 16","11 14 17","12 16 19"};
    for(int i=0;i<8;i++)expect_chord(s,i,kind[i],tones[i]);
    choose(s,PAD_CHORD,2);expect_chord(s,0,"MAJ7","0 4 7 11");expect_chord(s,1,"MIN7","2 5 9 12");expect_chord(s,4,"7","7 11 14 17");expect_chord(s,6,"MIN7B5","11 14 17 21");
    choose(s,PAD_CHORD,3);expect_chord(s,0,"MAJ9","0 4 7 11 14");expect_chord(s,1,"MIN9","2 5 9 12 16");expect_chord(s,2,"MIN7B9","4 7 11 14 17");expect_chord(s,4,"9","7 11 14 17 21");
    choose(s,PAD_CHORD,4);expect_chord(s,0,"6","0 4 7 9");expect_chord(s,1,"MIN6","2 5 9 11");expect_chord(s,2,"MINB6","4 7 11 12");
    choose(s,PAD_CHORD,5);expect_chord(s,0,"SUS2","0 2 7");expect_chord(s,2,"SUSB2","4 5 11");choose(s,PAD_CHORD,6);expect_chord(s,0,"SUS4","0 5 7");expect_chord(s,3,"SUS#4","5 11 12");
    choose(s,PAD_CHORD,7);expect_chord(s,0,"5","0 7 12");expect_chord(s,6,"DIM5","11 17 23");choose(s,PAD_CHORD,8);expect_chord(s,0,"","0 7 16");expect_chord(s,1,"MIN","2 9 17");
    choose(s,PAD_SCALE,3);choose(s,PAD_CHORD,2);expect_chord(s,0,"MINMAJ7","0 3 7 11");expect_chord(s,2,"AUGMAJ7","3 7 11 14");expect_chord(s,6,"DIM7","11 14 17 20");
    choose(s,PAD_SCALE,11);choose(s,PAD_CHORD,1);expect_chord(s,0,"MIN","0 3 7");expect_chord(s,1,"","3 7 10");expect_chord(s,4,"","10 14 17"); /* pentatonic */
    choose(s,PAD_SCALE,12);expect_chord(s,3,"DIM","6 9 12");choose(s,PAD_SCALE,0);expect_chord(s,1,"","1 5 8");choose(s,PAD_SCALE,13);expect_chord(s,1,"AUG","2 6 10");
    /* every scale, key and kind: in range, and inside seven-note scales */
    for(int sc=0;sc<16;sc++)for(int root=0;root<12;root++)for(int o=0;o<8;o++)for(int k=1;k<9;k++){choose(s,PAD_SCALE,sc);choose(s,PAD_ROOT,root);choose(s,PAD_OCTAVE,o);choose(s,PAD_CHORD,k);
        int inside[12]={0};for(int i=0;i<12;i++)inside[bt_pad_note(s->p,36+i)%12]=1;
        for(int i=0;i<16;i++){int size=bt_pad_chord(s->p,36+i,n);char text[24];assert(size==(k==3?5:k==2||k==4?4:3)&&n[0]==bt_pad_note(s->p,36+i));bt_chord_name(n,size,text,sizeof(text));
            for(int j=0;j<size;j++){assert(n[j]<128);if((sc>=1&&sc<=9)||sc>=13)if(sc!=15)assert(inside[n[j]%12]);}}}
    /* a kind chosen for one pad: exact, whatever the scale, and with chords off too */
    reset(&f,s);choose(s,PAD_SCALE,1);
    for(int k=2;k<BT_KINDS;k++){choose(s,PAD_KIND+1,k);uint8_t c[5];char text[24];int size=bt_pad_chord(s->p,37,c);bt_chord_name(c,size,text,sizeof(text));
        if(strcmp(*text?text:"MAJ",bt_kind_names[k])){fprintf(stderr,"kind %d: %s instead of %s\n",k,text,bt_kind_names[k]);assert(0);}
        assert(c[0]==50&&bt_pad_chord(s->p,36,c)==0&&bt_pad_chord(s->p,38,c)==0);}
    choose(s,PAD_KIND+1,7);expect_chord(s,1,"7","2 6 9 12");choose(s,PAD_CHORD,1);expect_chord(s,1,"7","2 6 9 12");expect_chord(s,2,"MIN","4 7 11");
    choose(s,PAD_KIND+2,1);assert(bt_pad_chord(s->p,38,n)==0);bt_perform_midi(&f,s,0x99,38,100);assert(key(s,0,52)&&!key(s,2,-1));bt_perform_midi(&f,s,0x89,38,0);
    bt_perform_midi(&f,s,0x99,37,100);choose(s,PAD_KIND+1,3);assert(key(s,2,54));bt_perform_midi(&f,s,0x89,37,0);assert(!key(s,2,-1)&&f.count==0);
    choose(s,PAD_BASE,35);assert(bt_pad_chord(s->p,36,n)==3&&n[1]-n[0]==3);choose(s,PAD_BASE,36);choose(s,PAD_KIND+15,12);choose(s,PAD_OCTAVE,7);assert(bt_pad_chord(s->p,51,n)==5);for(int i=0;i<5;i++)assert(n[i]<128);
    assert(bt_pad_chord(s->p,60,n)==3); /* beyond the 16 pads: the general rule */
    /* playing: shared notes survive until both pads are up; settings may change meanwhile */
    reset(&f,s);choose(s,PAD_SCALE,1);choose(s,PAD_CHORD,1);
    bt_perform_midi(&f,s,0x99,36,100);assert(bt_active(s)==3&&key(s,2,48)&&key(s,2,52)&&key(s,2,55));
    bt_perform_midi(&f,s,0x99,41,100);bt_perform_midi(&f,s,0x99,36,0);assert(!key(s,2,48)&&!key(s,2,52)&&!key(s,2,55)&&key(s,2,57)&&key(s,2,60)&&key(s,2,64));
    bt_perform_midi(&f,s,0x99,38,100);bt_perform_midi(&f,s,0x99,36,100);bt_perform_midi(&f,s,0x89,36,0);assert(key(s,2,52)&&key(s,2,55)&&key(s,2,59)&&!key(s,2,48));
    choose(s,PAD_CHORD,0);choose(s,PAD_SCALE,5);bt_perform_midi(&f,s,0x89,38,0);bt_perform_midi(&f,s,0x89,41,0);assert(f.count==0&&!key(s,2,-1));
    /* keyboard on the same pitch is independent, and stays a single note */
    choose(s,PAD_SCALE,1);choose(s,PAD_CHORD,1);bt_perform_midi(&f,s,0x90,52,100);bt_perform_midi(&f,s,0x99,36,100);bt_perform_midi(&f,s,0x89,36,0);
    assert(key(s,0,52)&&!key(s,2,-1));bt_perform_midi(&f,s,0x80,52,0);assert(!key(s,0,-1));
    /* mono presets: the chord is whole, the keyboard line keeps sliding on its own voice */
    reset(&f,s);choose(s,PAD_SCALE,1);choose(s,PAD_CHORD,2);bt_set(s,GLIDE,.4f);
    bt_perform_midi(&f,s,0x90,72,100);bt_perform_midi(&f,s,0x99,36,100);assert(key(s,2,48)&&key(s,2,52)&&key(s,2,55)&&key(s,2,59)&&key(s,0,72));
    bt_perform_midi(&f,s,0x90,55,100);assert(s->voice[0].target==55&&key(s,2,48)&&key(s,2,55));bt_perform_midi(&f,s,0x89,36,0);assert(!key(s,2,-1)&&s->voice[0].key&&s->voice[0].note==55);
    bt_perform_midi(&f,s,0x80,55,0);assert(s->voice[0].note==72&&s->voice[0].key);bt_perform_midi(&f,s,0x80,72,0);assert(!key(s,0,-1));
    /* transposition moves the keys, not the pads; keys held while it changes are released */
    reset(&f,s);choose(s,PAD_SCALE,1);choose(s,TRANSPOSE,27);
    bt_perform_midi(&f,s,0x90,60,100);assert(key(s,0,63)&&!key(s,0,60));bt_perform_midi(&f,s,0x99,36,100);assert(key(s,0,48));
    choose(s,TRANSPOSE,12);bt_perform_midi(&f,s,0x90,64,100);assert(key(s,0,52));
    bt_perform_midi(&f,s,0x80,60,0);assert(!key(s,0,63)&&key(s,0,52));bt_perform_midi(&f,s,0x80,64,0);bt_perform_midi(&f,s,0x89,36,0);assert(f.count==0&&!key(s,0,-1));
    choose(s,TRANSPOSE,48);bt_perform_midi(&f,s,0x90,120,100);assert(key(s,0,120));bt_perform_midi(&f,s,0x80,120,0);choose(s,TRANSPOSE,0);bt_perform_midi(&f,s,0x90,5,100);assert(key(s,0,5));bt_perform_midi(&f,s,0x80,5,0);assert(!key(s,0,-1));
    choose(s,TRANSPOSE,26);choose(s,ARP_MODE,1);{int note[8],at[8];bt_perform_midi(&f,s,0x90,60,100);assert(record(&f,s,6100,note,at,8)==2&&note[0]==62);bt_perform_midi(&f,s,0x80,60,0);}
    choose(s,TRANSPOSE,24);reset(&f,s);
}
/* LFO tied to the tempo: measured on the phase, over ten seconds of audio. */
static float lfo_cycles(BTSynth *s,int seconds){
    float out[2*BT_BLOCK],turns=0,last;bt_panic(s);bt_note_on(s,0,60,100);last=s->lfo_phase[0];
    for(int i=0;i<seconds*48000/BT_BLOCK;i++){bt_render(s,out,BT_BLOCK);float step=s->lfo_phase[0]-last;turns+=step<-.5f?step+1:step;last=s->lfo_phase[0];}
    bt_panic(s);return turns/seconds;
}
static void test_lfo_sync(BTSynth *s){
    BTPerform f;reset(&f,s);char text[32];bt_set(s,SUSTAIN,1);
    assert(!bt_choice(LFO_SYNC,s->p[LFO_SYNC]));bt_set(s,LFO_RATE,.6f);float free=bt_lfo_hz(s->p,0);assert(fabsf(lfo_cycles(s,10)-free)<.005f*free);
    choose(s,ARP_BPM,80);bt_adjust(s,LFO_SYNC,1);bt_value(s,LFO_RATE,text,sizeof(text));assert(!strcmp(text,"1/4.")&&fabsf(bt_lfo_hz(s->p,0)-4/3.f)<.001f); /* 1.34 Hz: nearest at 120 BPM */
    bt_adjust(s,LFO_RATE,1);bt_adjust(s,LFO_RATE,1);bt_value(s,LFO_RATE,text,sizeof(text));assert(!strcmp(text,"1/4")&&fabsf(lfo_cycles(s,10)-2)<.005f); /* 120 BPM */
    choose(s,ARP_BPM,50);assert(fabsf(lfo_cycles(s,10)-1.5f)<.005f); /* follows the tempo */
    bt_adjust(s,LFO_SYNC,-1);assert(!bt_choice(LFO_SYNC,s->p[LFO_SYNC])&&fabsf(bt_lfo_hz(s->p,0)-1.5f)<.01f);
    bt_adjust(s,LFO_SYNC,1);for(int i=0;i<20;i++){float before=bt_lfo_hz(s->p,0);bt_adjust(s,LFO_RATE,5);assert(bt_lfo_hz(s->p,0)>=before);}
    bt_value(s,LFO_RATE,text,sizeof(text));assert(!strcmp(text,"1/32"));for(int i=0;i<20;i++)bt_adjust(s,LFO_RATE,-1);bt_value(s,LFO_RATE,text,sizeof(text));assert(!strcmp(text,"4 BARS"));
    render_checked(s,5000);bt_note_on(s,0,60,100);assert(s->lfo_phase[0]==0);bt_panic(s); /* a phrase starts on the beat */
    bt_preset(s,3);assert(!bt_choice(LFO_SYNC,s->p[LFO_SYNC]));reset(&f,s);
}
/* Where each LFO moves the positions of a voice: largest excursion of A, B, and their relation. */
static void excursion(BTSynth *s,float *a,float *b,float *same){
    float out[2*BT_BLOCK];*a=*b=*same=0;bt_panic(s);bt_note_on(s,0,60,100);
    for(int i=0;i<6000;i++){bt_render(s,out,BT_BLOCK);float x=s->voice[0].position_a-.5f,y=s->voice[0].position_b-.5f;*a=fmaxf(*a,fabsf(x));*b=fmaxf(*b,fabsf(y));*same+=x*y;}
    bt_panic(s);
}
static void test_two_lfos(BTSynth *s){
    BTPerform f;reset(&f,s);float a,b,same;const int name[2]={LFO_DEST,LFO2_DEST},depth[2]={LFO_DEPTH,LFO2_DEPTH};
    bt_set(s,SUSTAIN,1);bt_set(s,WT_A,.5f);bt_set(s,WT_B,.5f);bt_set(s,LFO_RATE,.8f);bt_set(s,LFO2_RATE,.7f);
    for(int k=0;k<2;k++){
        choose(s,name[1-k],TO_FILTER);bt_set(s,depth[1-k],0);bt_set(s,depth[k],1);
        choose(s,name[k],TO_OPPOSITE);excursion(s,&a,&b,&same);assert(a>.29f&&a<.301f&&b>.29f&&b<.301f&&same<0);
        choose(s,name[k],TO_A);excursion(s,&a,&b,&same);assert(a>.29f&&b==0);choose(s,name[k],TO_B);excursion(s,&a,&b,&same);assert(a==0&&b>.29f);
        choose(s,name[k],TO_BOTH);excursion(s,&a,&b,&same);assert(a>.29f&&b>.29f&&same>0);
        choose(s,name[k],TO_FILTER);excursion(s,&a,&b,&same);assert(a==0&&b==0);
    }
    /* one each, at their own speeds */
    choose(s,LFO_DEST,TO_A);choose(s,LFO2_DEST,TO_B);bt_set(s,LFO_DEPTH,1);bt_set(s,LFO2_DEPTH,.5f);excursion(s,&a,&b,&same);assert(a>.29f&&b>.145f&&b<.151f);
    /* what one LFO holds is skipped by the other, in both directions */
    for(int k=0;k<2;k++)for(int held=0;held<BT_DESTINATIONS;held++){
        choose(s,name[1-k],held);choose(s,name[k],TO_PITCH);int wt=bt_lfo_wt(s->p,1-k),seen=0;
        for(int i=0;i<8;i++){seen|=1<<bt_choice(name[k],s->p[name[k]]);assert(!(bt_lfo_wt(s->p,k)&wt));bt_adjust(s,name[k],-1);}
        assert(bt_lfo_reach(s->p,k)==0&&seen==(wt==3?0x30:wt==1?0x34:wt==2?0x32:0x3f));
        for(int i=0;i<20;i++){float reach=bt_lfo_reach(s->p,k);bt_adjust(s,name[k],1);assert(bt_lfo_reach(s->p,k)>reach||reach==1);assert(!(bt_lfo_wt(s->p,k)&wt));}assert(bt_choice(name[k],s->p[name[k]])==BT_DESTINATIONS-1&&bt_lfo_reach(s->p,k)==1); /* the bands that are off too */
        /* the same for a learned knob */
        BTControls c;bt_controls_init(&c);c.bindings[20]=name[k];for(int v=0;v<128;v++){bt_controls_midi(&c,&f,s,0xb0,20,(uint8_t)v);assert(!(bt_lfo_wt(s->p,k)&wt));}
    }
    /* no built-in preset asks for a position twice */
    for(int i=0;i<BT_PRESETS;i++){bt_preset(s,i);assert(!(bt_lfo_wt(s->p,0)&bt_lfo_wt(s->p,1)));}
    bt_preset(s,0);choose(s,LFO2_SYNC,0);choose(s,LFO_SYNC,0);
    bt_adjust(s,LFO2_SYNC,1);assert(bt_choice(LFO2_SYNC,s->p[LFO2_SYNC])&&!bt_choice(LFO_SYNC,s->p[LFO_SYNC]));reset(&f,s);
}
/* Shapes and directions: the curve itself, then what reaches the voice. */
static void test_shapes(BTSynth *s){
    BTPerform f;reset(&f,s);float out[2*BT_BLOCK];const int shape[2]={LFO_SHAPE,LFO2_SHAPE},side[2]={LFO_SIDE,LFO2_SIDE};
    #define CURVE(phase) bt_lfo_curve(s->p,k,phase,-.5f,.8f)
    #define NEAR(x,y) (fabsf((x)-(y))<.001f)
    for(int k=0;k<2;k++){
        choose(s,side[k],SWING);
        choose(s,shape[k],SINE);assert(NEAR(CURVE(0),0)&&NEAR(CURVE(.25f),1)&&NEAR(CURVE(.75f),-1));
        choose(s,shape[k],TRIANGLE);assert(NEAR(CURVE(0),0)&&NEAR(CURVE(.25f),1)&&NEAR(CURVE(.5f),0)&&NEAR(CURVE(.75f),-1)&&NEAR(CURVE(.9999f),0));
        choose(s,shape[k],SAW);assert(NEAR(CURVE(0),-1)&&NEAR(CURVE(.5f),0)&&NEAR(CURVE(.9999f),1));
        choose(s,shape[k],SQUARE);assert(CURVE(.1f)==1&&CURVE(.6f)==-1);
        choose(s,shape[k],RANDOM);assert(CURVE(0)==.8f&&CURVE(.9f)==.8f);
        choose(s,shape[k],DRIFT);assert(NEAR(CURVE(0),-.5f)&&NEAR(CURVE(.5f),.15f)&&NEAR(CURVE(.9999f),.8f));
        choose(s,shape[k],SIDECHAIN);assert(CURVE(0)==-1&&CURVE(.05f)<-.98f&&NEAR(CURVE(.4f),-.5f)&&CURVE(.8f)==0&&CURVE(.99f)==0);
        choose(s,shape[k],SIDECHAIN_FAST);assert(CURVE(0)==-1&&NEAR(CURVE(.175f),-.5f)&&CURVE(.35f)==0&&CURVE(.99f)==0);
        choose(s,side[k],DOWNWARD);assert(CURVE(0)==-1);choose(s,side[k],UPWARD);assert(CURVE(0)==1&&CURVE(.9f)==0);choose(s,side[k],FLIPPED);assert(CURVE(0)==1);
        for(int i=0;i<BT_SHAPES;i++){choose(s,shape[k],i);if(i!=SIDECHAIN&&i!=SIDECHAIN_FAST)for(float x=0;x<1;x+=.01f){
            choose(s,side[k],SWING);float y=CURVE(x);assert(y>=-1.0001f&&y<=1.0001f);choose(s,side[k],FLIPPED);assert(CURVE(x)==-y);
            choose(s,side[k],UPWARD);assert(CURVE(x)>-.0001f&&NEAR(CURVE(x),.5f+.5f*y));choose(s,side[k],DOWNWARD);assert(CURVE(x)<.0001f&&NEAR(CURVE(x),-.5f-.5f*y));}}
        choose(s,shape[k],0);choose(s,side[k],0);
    }
    /* in the engine: random steps fill the range and hold, one way only stays on its side */
    s->lfo_seed=1980; /* ten seconds are few steps: always the same ones, whatever ran before */
    bt_set(s,SUSTAIN,1);bt_set(s,WT_A,.5f);bt_set(s,LFO_DEPTH,1);bt_set(s,LFO_RATE,.9f);choose(s,LFO_DEST,TO_A);choose(s,LFO_SHAPE,RANDOM);bt_note_on(s,0,60,100);
    float low=1,high=0,before=0;int still=0;for(int i=0;i<30000;i++){bt_render(s,out,BT_BLOCK);float x=s->voice[0].position_a;low=fminf(low,x);high=fmaxf(high,x);still+=fabsf(x-before)<1e-5f;before=x;}
    assert(low<.25f&&high>.75f&&low>.199f&&high<.801f&&still>24000);
    for(int shape_at=0;shape_at<BT_SHAPES;shape_at++)for(int way=UPWARD;way<=DOWNWARD;way++){
        choose(s,LFO_SHAPE,shape_at);choose(s,LFO_SIDE,way);bt_panic(s);bt_note_on(s,0,60,100);for(int i=0;i<200;i++)bt_render(s,out,BT_BLOCK);
        float far=0;for(int i=0;i<9000;i++){bt_render(s,out,BT_BLOCK);float x=(s->voice[0].position_a-.5f)*(way==UPWARD?1:-1);assert(x>-.001f&&x<.301f);far=fmaxf(far,x);}assert(far>.2f);
    }
    bt_panic(s);reset(&f,s);
}
/* The files written when there were six shapes and no volume among the destinations still mean the same. */
static void test_sidechain(BTSynth *s){
    static const int was[6]={SINE,TRIANGLE,SAW,SQUARE,RANDOM,DRIFT};char text[32];BTPerform f;reset(&f,s);
    for(int i=0;i<6;i++){assert(bt_choice(LFO_SHAPE,i/5.f)==was[i]);char number[32];snprintf(number,sizeof(number),"%.6g",i/5.f);assert(bt_choice(LFO2_SHAPE,strtof(number,NULL))==was[i]);}
    for(int k=0;k<2;k++){ /* one at a time, back and forth */
        int param=k?LFO2_SHAPE:LFO_SHAPE;choose(s,param,0);
        for(int i=1;i<BT_SHAPES;i++){bt_adjust(s,param,1);assert(bt_choice(param,s->p[param])==i);}bt_adjust(s,param,1);assert(s->p[param]==1);
        for(int i=BT_SHAPES-2;i>=0;i--){bt_adjust(s,param,-1);assert(bt_choice(param,s->p[param])==i);}bt_adjust(s,param,-1);assert(s->p[param]==0);
    }
    for(int k=0;k<2;k++){ /* 120 BPM, quarters: silent on the beat, half way back after 200 ms, whole from 400 on; no clicks */
        const int dest=k?LFO2_DEST:LFO_DEST,depth=k?LFO2_DEPTH:LFO_DEPTH,shape=k?LFO2_SHAPE:LFO_SHAPE,sync=k?LFO2_SYNC:LFO_SYNC,rate=k?LFO2_RATE:LFO_RATE;
        static float open[48000][2],shut[48000][2];
        for(int on=0;on<2;on++){
            bt_preset(s,0);bt_set(s,CHORUS,0);bt_set(s,ECHO_MIX,0);bt_set(s,REVERB,0);bt_set(s,SUSTAIN,1);bt_set(s,ATTACK,0);bt_set(s,NOISE,0);bt_set(s,VOLUME,.05f);bt_set(s,LFO_DEPTH,0);bt_set(s,LFO2_DEPTH,0);bt_set(s,ARP_BPM,80/200.f);
            choose(s,k?LFO_DEST:LFO2_DEST,TO_FILTER);choose(s,dest,TO_VOLUME);choose(s,shape,SIDECHAIN);choose(s,k?LFO2_SIDE:LFO_SIDE,SWING);bt_set(s,sync,1);bt_set(s,rate,QUARTER/(float)(BT_DIVISIONS-1));bt_set(s,depth,on);
            bt_panic(s);bt_midi(s,0xb0,121,0);s->clock=0;bt_note_on(s,0,60,100);
            for(int i=0;i<48000;i+=480)bt_render(s,(on?shut:open)[i],480);
        }
        double part[5]={0};static const int at[5]={26400,33600,43200,45600,24480};
        for(int w=0;w<5;w++){double x=0,y=0;for(int i=at[w]-(w==4?0:240);i<at[w]+240;i++){x+=shut[i][0]*shut[i][0];y+=open[i][0]*open[i][0];}part[w]=sqrt(x/y);}
        assert(part[4]<.05&&part[0]<.1&&fabs(part[1]-.5)<.05&&part[2]>.97&&part[3]>.97);
        float a=0,b=0;for(int i=2400;i<48000;i++){a=fmaxf(a,fabsf(open[i][0]-open[i-1][0]));b=fmaxf(b,fabsf(shut[i][0]-shut[i-1][0]));}assert(b<a*1.3f+.002f);
    }
    bt_value(s,LFO2_DEST,text,sizeof(text));assert(!strcmp(text,"VOLUME"));bt_value(s,LFO2_SHAPE,text,sizeof(text));assert(!strcmp(text,"SIDECHAIN 1"));
    bt_set(s,LFO2_DEPTH,0);float out[960];for(int i=0;i<20;i++)bt_render(s,out,480);assert(s->duck==0);
    bt_panic(s);bt_preset(s,0);reset(&f,s);
}
static void test_arp(BTSynth *s){
    BTPerform f;int note[64],at[64];
    const int expect[7][8]={{0},{60,63,67,72,75,79,60,63},{79,75,72,67,63,60,79,75},{60,63,67,72,75,79,75,72},{0},{67,60,63,79,72,75,67,60},{0}};
    for(int mode=1;mode<=5;mode++){
        reset(&f,s);choose(s,ARP_MODE,mode);choose(s,ARP_OCTAVES,1);
        bt_perform_midi(&f,s,0x90,67,100);bt_perform_midi(&f,s,0x90,60,100);bt_perform_midi(&f,s,0x90,63,100);
        int n=record(&f,s,48000,note,at,64);assert(n==8); /* 120 BPM, 1/16: 8 notes per second, 6000 frames apart */
        for(int i=0;i<8;i++){assert(abs(at[i]-i*6000)<=1);if(mode!=4)assert(note[i]==expect[mode][i]);else if(i)assert(note[i]!=note[i-1]);}
        bt_perform_midi(&f,s,0x80,67,0);bt_perform_midi(&f,s,0x80,60,0);bt_perform_midi(&f,s,0x80,63,0);
        play(&f,s,128);assert(!key(s,1,-1)&&f.playing==0);play(&f,s,96000);assert(bt_active(s)==0);
    }
    /* gate: 50 % of 6000 frames is 52.5 % by the scale of the control */
    reset(&f,s);choose(s,ARP_MODE,1);bt_perform_midi(&f,s,0x90,60,100);play(&f,s,3100);assert(key(s,1,60));play(&f,s,128);assert(!key(s,1,-1));
    /* chord mode, long run: 7/5 BPM ratio stays on the grid without drift */
    reset(&f,s);choose(s,ARP_MODE,6);for(int i=0;i<3;i++)bt_perform_midi(&f,s,0x90,(uint8_t)(60+i*4),100);play(&f,s,16);
    assert(key(s,1,60)&&key(s,1,64)&&key(s,1,68));
    reset(&f,s);choose(s,ARP_MODE,1);choose(s,ARP_BPM,97);choose(s,ARP_RATE,5);bt_perform_midi(&f,s,0x90,60,100);
    uint64_t before=s->clock;play(&f,s,480000);double notes=480000/(48000*60./137/6);assert(fabs((double)(s->clock-before)-notes)<=1.01);
    /* hold: arpeggio survives release, a new chord replaces it, switching hold off stops it */
    reset(&f,s);choose(s,ARP_MODE,1);choose(s,ARP_HOLD,1);bt_perform_midi(&f,s,0x90,60,100);bt_perform_midi(&f,s,0x90,64,100);
    bt_perform_midi(&f,s,0x80,60,0);bt_perform_midi(&f,s,0x80,64,0);uint8_t list[BT_HELD];
    assert(bt_arp_notes(&f,s->p,list)==2);bt_perform_midi(&f,s,0x90,67,100);assert(bt_arp_notes(&f,s->p,list)==1&&list[0]==67);
    bt_perform_midi(&f,s,0x80,67,0);play(&f,s,24000);assert(f.count==1);choose(s,ARP_HOLD,0);play(&f,s,128);assert(f.count==0&&!key(s,1,-1));
    /* sustain pedal latches too */
    bt_perform_midi(&f,s,0xb0,64,127);bt_perform_midi(&f,s,0x90,60,100);bt_perform_midi(&f,s,0x80,60,0);assert(f.count==1);
    bt_perform_midi(&f,s,0xb0,64,0);play(&f,s,128);assert(f.count==0);
    /* independence: pads never enter the arpeggio, not even on the same pitch */
    reset(&f,s);choose(s,ARP_MODE,1);bt_perform_midi(&f,s,0x90,48,100);bt_perform_midi(&f,s,0x99,36,100);bt_perform_midi(&f,s,0x99,40,100);
    assert(bt_arp_notes(&f,s->p,list)==1&&list[0]==48);
    for(int i=0;i<400;i++){play(&f,s,128);assert(key(s,0,48)&&key(s,0,55));} /* pads stay sustained */
    bt_perform_midi(&f,s,0x80,48,0);play(&f,s,128);assert(!key(s,1,-1)&&key(s,0,48));
    choose(s,ARP_MODE,0);play(&f,s,128);assert(key(s,0,48));
    bt_perform_midi(&f,s,0x89,36,0);bt_perform_midi(&f,s,0x89,40,0);assert(!key(s,0,-1)&&f.count==0);
    /* toggling while keys are down leaves nothing stuck, in both directions */
    reset(&f,s);bt_perform_midi(&f,s,0x90,60,100);play(&f,s,128);choose(s,ARP_MODE,1);play(&f,s,128);assert(!key(s,0,-1)&&key(s,1,60));
    choose(s,ARP_MODE,0);play(&f,s,128);assert(!key(s,1,-1));bt_perform_midi(&f,s,0x80,60,0);play(&f,s,96000);assert(bt_active(s)==0&&f.count==0);
    /* preset change does not interrupt the arpeggio or alter its settings */
    reset(&f,s);choose(s,ARP_MODE,2);bt_perform_midi(&f,s,0x90,60,100);play(&f,s,128);bt_perform_midi(&f,s,0xc0,40,0);
    assert(s->preset==40&&bt_choice(ARP_MODE,s->p[ARP_MODE])==2);before=s->clock;play(&f,s,48000);assert(s->clock-before>=7);
    bt_perform_midi(&f,s,0xb0,123,0);play(&f,s,48000);assert(f.count==0&&!key(s,0,-1)&&!key(s,1,-1));
    /* random stress: after everything is released, no key may remain down */
    srand(7);
    for(int round=0;round<60;round++){
        reset(&f,s);bt_preset(s,rand()%BT_PRESETS);
        for(int i=0;i<300;i++){
            int what=rand()%12,n=rand()%16;
            if(what<5)bt_perform_midi(&f,s,0x90,(uint8_t)(48+n),(uint8_t)(rand()%128));
            else if(what<8)bt_perform_midi(&f,s,0x99,(uint8_t)(36+n),(uint8_t)(rand()%128));
            else if(what==8)bt_perform_midi(&f,s,0xb0,64,(uint8_t)(rand()%128));
            else if(what==9)bt_set(s,ARP_MODE+rand()%6,rand()/(float)RAND_MAX);
            else if(what==10)bt_set(s,rand()%3==0?PAD_NEAR+rand()%17:rand()%2?PAD_CHORD+rand()%17:PAD_ROOT+rand()%3,rand()/(float)RAND_MAX);
            else bt_preset(s,rand()%BT_PRESETS);
            play(&f,s,rand()%700);
        }
        choose(s,ARP_HOLD,0);bt_perform_midi(&f,s,0xb0,64,0);
        for(int n=0;n<16;n++){bt_perform_midi(&f,s,0x80,(uint8_t)(48+n),0);bt_perform_midi(&f,s,0x89,(uint8_t)(36+n),0);}
        play(&f,s,256);assert(f.count==0&&f.playing==0&&!key(s,0,-1)&&!key(s,1,-1));
    }
}
static void test_ergonomics(BTSynth *s){
    BTPerform f;reset(&f,s);BTControls c;bt_controls_init(&c);char text[8];
    #define CC(cc,v) bt_controls_midi(&c,&f,s,0xb0,(uint8_t)(cc),(uint8_t)(v))
    /* no jump: first touch is a reference, then the value moves in small steps to either end */
    bt_set(s,CUTOFF,.8f);CC(74,20);assert(s->p[CUTOFF]==.8f);CC(74,21);assert(s->p[CUTOFF]>.8f&&s->p[CUTOFF]<.81f);
    for(int i=22;i<128;i++){float before=s->p[CUTOFF];CC(74,i);assert(s->p[CUTOFF]>=before&&s->p[CUTOFF]-before<.02f);}assert(s->p[CUTOFF]==1);
    bt_set(s,CUTOFF,.3f);for(int i=126;i>=0;i--){float before=s->p[CUTOFF];CC(74,i);assert(s->p[CUTOFF]<=before&&before-s->p[CUTOFF]<.02f);}assert(s->p[CUTOFF]==0);
    /* faders are the two envelopes whatever Learn or an old settings file says */
    for(int i=0;i<4;i++){const int fader[4]={82,83,85,17};
        c.learn=CUTOFF;CC(fader[i],60);assert(c.refused&&c.learn==-1&&c.bindings[fader[i]]==ATTACK+i);
        CC(fader[i],0);CC(fader[i],127);assert(!c.refused&&s->p[ATTACK+i]==1);bt_controls_label(&c,ATTACK+i,text,sizeof(text));assert(text[0]=='F'&&text[1]=='1'+i);}
    c.learn=CUTOFF;CC(14,60);assert(c.refused&&c.bindings[14]==FENV_ATTACK);
    int saved[128];unsigned char present[128]={0};memset(saved,0,sizeof(saved));
    saved[14]=-1;present[14]=1;saved[82]=CUTOFF;saved[16]=DETUNE;saved[19]=ARP_GATE;present[82]=present[16]=present[19]=1;
    bt_controls_restore(&c,2,saved,present);assert(c.bindings[82]==ATTACK&&c.bindings[16]==ECHO_MIX&&c.bindings[19]==ARP_GATE);
    bt_controls_restore(&c,3,saved,present);assert(c.bindings[82]==ATTACK&&c.bindings[14]==FENV_ATTACK&&c.bindings[16]==DETUNE);
    /* knob 5 was the chorus: an old file moves to the volume, unless something else was chosen; chosen today, the chorus stays */
    for(int k=0;k<3;k++){const char *path="build/knob5.cfg";FILE *o=fopen(path,"w");assert(o);fprintf(o,"BRICKTABLE 4\nbanks %d\nbind 93 %d\n",k==2?3:2,k==1?ARP_GATE:CHORUS);fclose(o);
        assert(bt_controls_load(&c,s,path)==4&&c.bindings[93]==(k==0?VOLUME:k==1?ARP_GATE:CHORUS));
        assert(!bt_controls_save(&c,s->p,s->preset,path)&&bt_controls_load(&c,s,path)==4&&c.bindings[93]==(k==0?VOLUME:k==1?ARP_GATE:CHORUS));remove(path);}
    /* knobs can be reassigned with Learn, and the screen names the control */
    bt_controls_init(&c);c.learn=ARP_BPM;CC(16,50);bt_controls_label(&c,ARP_BPM,text,sizeof(text));assert(!strcmp(text,"K8"));
    /* main encoder, both relative encodings: turning picks the pattern, a click starts and stops it */
    bt_controls_init(&c);bt_preset(s,5);
    #define MODE bt_choice(ARP_MODE,s->p[ARP_MODE])
    choose(s,ARP_MODE,0);CC(114,65);assert(MODE==0&&c.arp_mode==2&&s->preset==5);CC(115,127);CC(115,0);assert(MODE==2);
    CC(114,1);assert(MODE==3);CC(114,63);CC(28,127);assert(MODE==1);CC(114,63);assert(MODE==6);CC(114,65);assert(MODE==1);CC(114,64);assert(MODE==1);
    choose(s,ARP_MODE,5);CC(114,65);assert(MODE==6);CC(115,127);assert(MODE==0);CC(118,127);assert(MODE==6&&s->preset==5);
    choose(s,ARP_BPM,80);CC(112,63);assert(c.phrase_steps==-1);CC(112,66);CC(29,65);assert(c.phrase_steps==1&&bt_choice(ARP_BPM,s->p[ARP_BPM])==80);
    { /* the DAW program of the MiniLab: the faders are the envelope of the filter, the knobs a second bank */
        static const int knob[8]={74,71,76,77,93,18,19,16},fader[4]={82,83,85,17},daw[12]={86,87,89,90,110,111,116,117,14,15,30,31};
        static const int first[8]={CUTOFF,RESONANCE,LFO_RATE,LFO_DEPTH,VOLUME,WT_A,WT_B,ECHO_MIX},fader_to[4]={ATTACK,DECAY,SUSTAIN,RELEASE},filter_to[4]={FENV_ATTACK,FENV_DECAY,FENV_SUSTAIN,FENV_RELEASE},second[8]={DRIVE,FENV_AMOUNT,LFO2_RATE,LFO2_DEPTH,REVERB,MIX_B,DETUNE,ECHO_FEEDBACK};
        #define MOVES(cc,to) do{CC(cc,127);assert(c.last_destination==(to)&&c.last_cc==(cc)&&s->p[to]==1);CC(cc,0);assert(s->p[to]==0);}while(0)
        bt_controls_init(&c);int seq=bt_choice(SEQ_ON,s->p[SEQ_ON]);char name[8],want[8];
        for(int k=0;k<8;k++){
            assert(bt_controls_place(knob[k])==k+1&&bt_controls_place(daw[k])==k+1&&bt_controls_program(knob[k])==1&&bt_controls_program(daw[k])==2);
            MOVES(knob[k],first[k]);MOVES(daw[k],second[k]);
            CC(daw[k],100);CC(knob[k],100);bt_preset(s,7);float before=s->p[second[k]];CC(daw[k],101);assert(fabsf(s->p[second[k]]-before)<.05f); /* no jump */
            snprintf(want,sizeof(want),"D%d",k+1);bt_controls_label(&c,second[k],name,sizeof(name));assert(!strcmp(name,want));
        }
        for(int k=0;k<4;k++){MOVES(fader[k],fader_to[k]);MOVES(daw[8+k],filter_to[k]);snprintf(want,sizeof(want),"DF%d",k+1);bt_controls_label(&c,filter_to[k],name,sizeof(name));assert(!strcmp(name,want));}
        CC(74,60);c.learn=NOISE;CC(9,127);assert(c.minilab_shift&&c.learn==NOISE&&c.last_cc==74);CC(27,0);assert(!c.minilab_shift);c.learn=-1; /* Shift is no control */
        /* Learn assigns the second bank too, and settings keep it; older ones have none and get the usual one */
        c.learn=NOISE;CC(86,60);assert(c.bindings[86]==NOISE&&c.bindings[74]==CUTOFF);
        assert(bt_choice(SEQ_ON,s->p[SEQ_ON])==seq&&!bt_controls_place(28));
        {BTControls d;const char *file="/tmp/bricktable-banks.cfg";assert(!bt_controls_save(&c,s->p,s->preset,file)&&bt_controls_load(&d,s,file)==4&&d.bindings[86]==NOISE&&d.bindings[87]==FENV_AMOUNT);
        FILE *g=fopen(file,"w");fprintf(g,"BRICKTABLE 4\npreset 0\nbind 86 -1\nbind 19 %d\n",MIX_B);fclose(g);assert(bt_controls_load(&d,s,file)==4&&d.bindings[86]==DRIVE&&d.bindings[19]==MIX_B);unlink(file);}
        bt_controls_init(&c);bt_preset(s,5);
        #undef MOVES
    }
    choose(s,ARP_MODE,5);CC(119,127);CC(119,0);assert(MODE==0&&bt_choice(SEQ_ON,s->p[SEQ_ON])==1&&c.arp_mode==5);CC(113,127);assert(MODE==0&&bt_choice(SEQ_ON,s->p[SEQ_ON])==0);
    CC(113,127);CC(115,127);assert(MODE==5&&bt_choice(SEQ_ON,s->p[SEQ_ON])==0);
    #undef MODE
    #undef CC
    choose(s,ARP_MODE,0);
}
/* Energy left and right of a mono note over a second. */
static void sides(BTSynth *s,double *l,double *r){
    float out[960];*l=*r=0;for(int n=0;n<100;n++){bt_render(s,out,480);for(int i=0;i<480;i++){*l+=out[i*2]*out[i*2];*r+=out[i*2+1]*out[i*2+1];}}
}
static void test_pan(BTSynth *s){
    double l,r,centre;char text[32];
    bt_preset(s,0);bt_set(s,WIDTH,0);bt_set(s,CHORUS,0);bt_set(s,ECHO_MIX,0);bt_set(s,LFO_DEPTH,0);bt_set(s,LFO2_DEPTH,0);bt_set(s,SUSTAIN,1);bt_set(s,VOLUME,.05f);bt_set(s,MIX_B,0);
    assert(s->p[PAN]==.5f);bt_value(s,PAN,text,sizeof(text));assert(!strcmp(text,"CENTER"));
    bt_note_on(s,0,60,100);sides(s,&l,&r);sides(s,&l,&r);centre=l+r;assert(fabs(l/r-1)<.001);
    for(int k=0;k<4;k++){ /* everything goes to one side, as loud as before */
        bt_set(s,PAN,(const float[]){0,1,.25f,.75f}[k]);sides(s,&l,&r);sides(s,&l,&r);assert(fabs((l+r)/centre-1)<.03);
        if(k<2)assert((k?l:r)<centre*1e-6);else assert(k==2?l>r*2:r>l*2);
    }
    bt_value(s,PAN,text,sizeof(text));assert(!strcmp(text,"R 50 %"));
    bt_set(s,PAN,64/127.f);bt_value(s,PAN,text,sizeof(text));assert(!strcmp(text,"CENTER"));
    for(int k=0;k<2;k++){ /* either LFO takes it from side to side without a click */
        const int dest=k?LFO2_DEST:LFO_DEST,depth=k?LFO2_DEPTH:LFO_DEPTH,shape=k?LFO2_SHAPE:LFO_SHAPE;
        bt_set(s,PAN,.5f);choose(s,k?LFO_DEST:LFO2_DEST,TO_FILTER);choose(s,dest,TO_PAN);bt_value(s,dest,text,sizeof(text));assert(!strcmp(text,"PAN"));
        bt_set(s,depth,1);bt_set(s,k?LFO2_RATE:LFO_RATE,.6f);float lo=9,hi=-9,out[960];
        for(int n=0;n<200;n++){bt_render(s,out,480);float x=s->pan[2]-s->pan[1];lo=fminf(lo,x);hi=fmaxf(hi,x);}
        assert(lo<-.68f&&hi>.68f);
        choose(s,shape,SQUARE);float last=0,step=0;for(int n=0;n<200;n++){bt_render(s,out,480);for(int i=0;i<480;i++){if(n||i)step=fmaxf(step,fabsf(out[i*2]-last));last=out[i*2];}}
        bt_set(s,depth,0);choose(s,shape,SINE);bt_set(s,PAN,0);sides(s,&l,&r);float still=0;for(int n=0;n<50;n++){bt_render(s,out,480);for(int i=1;i<480;i++)still=fmaxf(still,fabsf(out[i*2]-out[i*2-2]));}
        assert(step<still*1.5f+.002f);
    }
    bt_panic(s);bt_preset(s,0);assert(s->p[PAN]==.5f);
}
/* Level of a frequency in a second of sound, in dB. */
static double tone(BTSynth *s,double hz){
    double re=0,im=0;float out[960];for(int n=0;n<100;n++){bt_render(s,out,480);for(int i=0;i<480;i++){double w=2*M_PI*hz*(n*480+i)/48000;re+=out[i*2]*cos(w);im+=out[i*2]*sin(w);}}
    return 10*log10(re*re+im*im+1e-20);
}
static void test_filter_kinds(BTSynth *s){
    char text[32];double open[4],level;static const int harmonic[4]={1,3,5,9}; /* each kind does to the harmonics what its curve says */
    BTPerform f;reset(&f,s);bt_midi(s,0xb0,121,0);bt_set(s,MIX_B,0);bt_set(s,CHORUS,0);bt_set(s,DETUNE,0);bt_set(s,NOISE,0);bt_set(s,ECHO_MIX,0);bt_set(s,LFO_DEPTH,0);bt_set(s,LFO2_DEPTH,0);bt_set(s,SUSTAIN,1);bt_set(s,FENV_AMOUNT,.5f);bt_set(s,VOLUME,.02f);bt_set(s,RESONANCE,.4f);
    bt_set(s,CUTOFF,1);bt_note_on(s,0,57,100);tone(s,220);
    for(int i=0;i<4;i++)open[i]=tone(s,220*harmonic[i])-bt_filter_response(s->p,220*harmonic[i]/bt_cutoff(s->p));
    bt_set(s,CUTOFF,logf(1100/70.f)/logf(200));
    for(int kind=0;kind<BT_FILTERS;kind++){
        choose(s,FILTER_KIND,kind);tone(s,220);
        for(int i=0;i<4;i++){float want=bt_filter_response(s->p,220*harmonic[i]/bt_cutoff(s->p));if(want<-40)continue;double got=tone(s,220*harmonic[i])-open[i];assert(fabs(got-want)<.3);}
    }
    bt_value(s,FILTER_KIND,text,sizeof(text));assert(!strcmp(text,"NOTCH"));
    /* from one kind to the next without a click */
    float out[960],still=0,moved=0,last=0;for(int n=0;n<50;n++){bt_render(s,out,480);for(int i=1;i<480;i++)still=fmaxf(still,fabsf(out[i*2]-out[i*2-2]));}
    last=out[958];for(int n=0;n<60;n++){choose(s,FILTER_KIND,n&3);bt_render(s,out,480);for(int i=0;i<480;i++){moved=fmaxf(moved,fabsf(out[i*2]-last));last=out[i*2];}}
    assert(moved<still*2.5f);
    /* level after the equalizer; off with it */
    choose(s,FILTER_KIND,0);tone(s,220);level=tone(s,220);bt_set(s,EQ_LEVEL,1);tone(s,220);assert(fabs(tone(s,220)-level-12)<.4);bt_set(s,EQ_LEVEL,.25f);tone(s,220);assert(fabs(tone(s,220)-level+6)<.2);
    assert(bt_eq_response(s->p,-1,48000,1000)==-6&&bt_eq_response(s->p,0,48000,1000)==0);bt_set(s,EQ_ON,0);tone(s,220);assert(fabs(tone(s,220)-level)<.05);
    /* tuning: held notes follow, and it stays when the preset changes */
    bt_set(s,EQ_ON,1);bt_set(s,EQ_LEVEL,.5f);assert(bt_tuning(s->p)==440);choose(s,TUNING,12);tone(s,221);assert(fabs(tone(s,221)-level)<.3&&tone(s,220)<level-30);bt_value(s,TUNING,text,sizeof(text));assert(!strcmp(text,"A = 442 HZ"));
    bt_panic(s);bt_preset(s,3);assert(bt_tuning(s->p)==442&&s->p[EQ_LEVEL]==.5f&&s->p[FILTER_KIND]==0);choose(s,TUNING,10);bt_preset(s,0);
}
static void test_swing(BTSynth *s){
    BTPerform f;int note[64],at[64],n;
    reset(&f,s);choose(s,ARP_MODE,1);choose(s,SHUFFLE,17);bt_perform_midi(&f,s,0x90,60,100);n=record(&f,s,48000,note,at,64);assert(n==8);
    for(int i=0;i<8;i++)assert(abs(at[i]-(i/2*12000+(i&1?8040:0)))<=2); /* 67 % */
    choose(s,ARP_RATE,5);bt_perform_midi(&f,s,0x80,60,0);play(&f,s,48000);bt_perform_midi(&f,s,0x90,60,100);n=record(&f,s,24000,note,at,64);assert(n==6);for(int i=0;i<6;i++)assert(abs(at[i]-i*4000)<=2); /* triplets stay */
    reset(&f,s);for(int i=0;i<5;i++){f.phrase.step[i].count=1;f.phrase.step[i].length=1;f.phrase.step[i].velocity=100;f.phrase.step[i].note[0]=(uint8_t)(60+i);}
    f.phrase.steps=4;f.phrase.root=60;choose(s,SEQ_ON,1);choose(s,SHUFFLE,25);bt_perform_midi(&f,s,0x90,60,100);n=record(&f,s,48000,note,at,64);assert(n==8);
    for(int i=0;i<8;i++)assert(abs(at[i]-(i/2*12000+(i&1?9000:0)))<=2);
    bt_perform_midi(&f,s,0x80,60,0);play(&f,s,48000);f.phrase.steps=5;bt_perform_midi(&f,s,0x90,60,100);n=record(&f,s,60000,note,at,64);assert(n==10); /* an odd phrase keeps its length */
    for(int i=0;i<10;i++)assert(abs(at[i]-(i/5*30000+(i%5)/2*12000+(i%5&1?9000:0)))<=2);
    bt_perform_midi(&f,s,0x80,60,0);play(&f,s,48000);assert(bt_active(s)==0);choose(s,SHUFFLE,0);reset(&f,s);
}
static void test_engine(BTSynth *s){
    BTPerform f;reset(&f,s);
    { /* the filter envelope has stages of its own, whatever the volume does */
        bt_preset(s,0);bt_set(s,ATTACK,0);bt_set(s,SUSTAIN,1);bt_set(s,RELEASE,1);bt_set(s,FENV_ATTACK,.75f);bt_set(s,FENV_DECAY,.3f);bt_set(s,FENV_SUSTAIN,.4f);bt_set(s,FENV_RELEASE,.2f);
        bt_note_on(s,0,60,100);const BTVoice *v=s->voice;while(!v->active)v++;render_checked(s,2400);assert(v->env>.95f&&v->fenv<.7f&&v->rising);
        render_checked(s,24000);assert(!v->rising);render_checked(s,24000);assert(fabsf(v->fenv-.4f)<.01f&&v->env==1);
        bt_set(s,FENV_SUSTAIN,.8f);render_checked(s,24000);assert(fabsf(v->fenv-.8f)<.01f); /* a held note follows the fader */
        bt_note_off(s,0,60);render_checked(s,4800);assert(v->fenv<.01f&&v->env>.5f);
        bt_preset(s,5);assert(s->p[FENV_ATTACK]==s->p[ATTACK]&&s->p[FENV_SUSTAIN]==0);
        /* older settings have none: it follows the sound they hold; newer ones keep it */
        BTControls d;const char *file="/tmp/bricktable-fenv.cfg";FILE *g=fopen(file,"w");fprintf(g,"BRICKTABLE 4\npreset 0\np %d 0.6\nbanks 2\nbind 14 -1\n",ATTACK);fclose(g);
        assert(bt_controls_load(&d,s,file)==4&&s->p[FENV_ATTACK]==.6f&&s->p[FENV_SUSTAIN]==0&&d.bindings[14]==FENV_ATTACK);
        bt_set(s,FENV_ATTACK,.1f);bt_set(s,FENV_SUSTAIN,.7f);assert(!bt_controls_save(&d,s->p,0,file)&&bt_controls_load(&d,s,file)==4&&s->p[FENV_ATTACK]==.1f&&s->p[FENV_SUSTAIN]==.7f&&s->p[ATTACK]==.6f);
        unlink(file);bt_panic(s);bt_preset(s,0);
    }
    /* mono glide: legato slides without a new voice, releasing returns to the held note */
    bt_set(s,GLIDE,.4f);bt_note_on(s,0,48,100);render_checked(s,2000);bt_note_on(s,0,60,100);render_checked(s,480);
    assert(bt_active(s)==1&&s->voice[0].semi>48&&s->voice[0].semi<60);render_checked(s,24000);assert(s->voice[0].semi==60);
    bt_note_off(s,0,60);render_checked(s,24000);assert(s->voice[0].semi==48&&s->voice[0].key);bt_note_off(s,0,48);assert(!key(s,0,-1));
    /* rests after the tails of every preset, then wakes on the next note */
    for(int k=0;k<BT_PRESETS;k++){bt_preset(s,k);bt_note_on(s,0,60,110);render_checked(s,4800);bt_note_off(s,0,60);
        int seconds=0;while(!s->idle&&seconds<30){render_checked(s,48000);seconds++;}assert(s->idle);
        bt_note_on(s,0,60,110);render_checked(s,480);assert(!s->idle&&s->peak>.0001f);bt_note_off(s,0,60);}
    bt_panic(s);
    for(int b=0;b<BT_BUILTIN;b++)for(int q=0;q<BT_FRAMES;q++)for(int m=0;m<BT_MIPS;m++){float peak=0;
        for(int i=0;i<500;i++){float x=bt_wave(s,b,m,q/7.f,i/500.f);assert(isfinite(x));peak=fmaxf(peak,fabsf(x));}assert(peak>(m<6?.1f:.002f)&&peak<2.5f);}
    /* discrete parameters land exactly on each step in both directions */
    for(int b=0;b<BT_EQ_BANDS;b++)choose(s,EQ_BAND+4*b,EQ_BELL); /* so that the LFOs may take them */
    for(int p=0;p<BT_PARAMS;p++)if(bt_steps(p)){char text[32];if(p>=EQ_BAND)for(int k=0;k<2;k++)choose(s,k?LFO2_DEST:LFO_DEST,TO_PITCH);choose(s,p==LFO_DEST?LFO2_DEST:LFO_DEST,TO_PITCH);bt_set(s,p,0);int top=p==TABLE_A||p==TABLE_B?bt_library_count()-1:bt_steps(p);
        for(int i=0;i<=top;i++){assert(bt_choice(p,s->p[p])==i);bt_value(s,p,text,sizeof(text));assert(text[0]);bt_adjust(s,p,1);}
        for(int i=top;i>=0;i--){assert(bt_choice(p,s->p[p])==i);bt_adjust(s,p,-1);}}
}
static void put(unsigned char **p,const void *d,int n){memcpy(*p,d,(size_t)n);*p+=n;}
/* Writes a WAV: bits 16/24 PCM or 32 float, optional clm marker, frames of a sine with (frame+1) cycles. */
static void write_wav(const char *path,int bits,int channels,int size,int count,int marker,int cut){
    unsigned char *b=calloc(1,(size_t)size*count*channels*4+256),*p=b;assert(b);
    uint32_t zero=0,n16=16,rate=44100,bytes=(uint32_t)(size*count*channels*bits/8);uint16_t v;
    put(&p,"RIFF",4);put(&p,&zero,4);put(&p,"WAVEfmt ",8);put(&p,&n16,4);
    v=bits==32?3:1;put(&p,&v,2);v=(uint16_t)channels;put(&p,&v,2);put(&p,&rate,4);put(&p,&zero,4);v=0;put(&p,&v,2);v=(uint16_t)bits;put(&p,&v,2);
    if(marker){char m[49]="<!>2048 01000000 wavetable (test)";uint32_t n=48;put(&p,"clm ",4);put(&p,&n,4);put(&p,m,48);}
    put(&p,"data",4);put(&p,&bytes,4);
    for(int i=0;i<size*count;i++)for(int c=0;c<channels;c++){float x=c?0:.5f*sinf(6.2831853f*(i/size+1)*(i%size)/size);
        if(bits==32)put(&p,&x,4);
        else{int32_t q=(int32_t)(x*2147483000.);put(&p,(unsigned char*)&q+4-bits/8,bits/8);}}
    FILE *f=fopen(path,"wb");assert(f);fwrite(b,1,(size_t)(p-b)-(size_t)cut,f);fclose(f);free(b);
}
static int cycles(const BTSynth *s,int bank,int frame){
    int n=0;
    for(int i=0;i<4000;i++)if(bt_wave(s,bank,0,frame/7.f,(i+.5f)/4000)<=0&&bt_wave(s,bank,0,frame/7.f,(i+1.5f)/4000)>0)n++;
    return n;
}
static int load(BTSynth *s,int entry){int slot=bt_slot_reserve(s);assert(slot>=BT_BUILTIN&&slot!=s->slot[0]&&slot!=s->slot[1]);
    int ok=bt_library_read(s,entry,slot);bt_slot_publish(s,entry,slot,ok);return ok;}
static void test_import(BTSynth *s,const char *path){
    enum{T=BT_SLOTS-1};char wav[600],folder[512],sub[540];snprintf(folder,sizeof(folder),"%s.lib",path);snprintf(sub,sizeof(sub),"%s/Sub Folder",folder);
    snprintf(wav,sizeof(wav),"%s.wav",path);
    for(int k=0;k<3;k++){write_wav(wav,(int[]){16,24,32}[k],k+1,2048,15,1,0); /* 15 frames: 1,3,5..15 cycles kept */
        assert(!bt_import_wav(s,wav,T));for(int q=0;q<8;q++)assert(cycles(s,T,q)==2*q+1);}
    write_wav(wav,16,1,600,1,0,0);assert(!bt_import_wav(s,wav,T));for(int q=0;q<8;q++)assert(cycles(s,T,q)==1);
    float rms=0;for(int i=0;i<1000;i++){float x=bt_wave(s,T,0,0,i/1000.f);rms+=x*x;}assert(fabsf(sqrtf(rms/1000)-.55f)<.01f);
    /* damaged and unsuitable files are refused, never read past their end */
    write_wav(wav,16,1,2048,4,1,5000);assert(!bt_import_wav(s,wav,T));
    write_wav(wav,16,1,44101,1,0,0);assert(bt_import_wav(s,wav,T));
    FILE *f=fopen(wav,"wb");fwrite("RIFF",1,4,f);fclose(f);assert(bt_import_wav(s,wav,T));
    unsigned char good[700];srand(3);write_wav(wav,16,1,300,1,1,0);f=fopen(wav,"rb");size_t n=fread(good,1,700,f);fclose(f);
    freopen("/dev/null","w",stderr);
    for(int i=0;i<3000;i++){unsigned char bad[700];memcpy(bad,good,700);for(int k=0;k<4;k++)bad[4+rand()%120]=(unsigned char)rand();
        f=fopen(wav,"wb");fwrite(bad,1,n,f);fclose(f);bt_import_wav(s,wav,T);}
    remove(wav);assert(bt_import_wav(s,wav,T));
    /* library: 30 tables in a subfolder through a cache of 12 slots */
    mkdir(folder,0755);mkdir(sub,0755);
    for(int i=0;i<30;i++){snprintf(wav,sizeof(wav),"%s/My_Table %02d.WAV",sub,i);write_wav(wav,16,1,2048,1+i%8,1,0);}
    snprintf(wav,sizeof(wav),"%s/._x.wav",folder);write_wav(wav,16,1,2048,1,1,0);snprintf(wav,sizeof(wav),"%s/zz.wav",folder);f=fopen(wav,"wb");fclose(f);
    assert(bt_library_scan(folder)==BT_BUILTIN+31&&!strcmp(bt_library_name(12),"MY TABLE 00")&&!strcmp(bt_library_path(13),"Sub Folder/My_Table 01.WAV"));
    bt_preset(s,0);bt_set(s,SUSTAIN,1);bt_note_on(s,0,60,100);
    for(int i=0;i<200;i++){int param=i&1?TABLE_A:TABLE_B,entry=rand()%(BT_BUILTIN+30);choose(s,param,entry);
        int before=s->slot[param-TABLE_A];render_checked(s,256);if(s->slot_of[entry]==-1){assert(s->slot[param-TABLE_A]==before);assert(load(s,entry));}
        render_checked(s,256);assert(s->slot_entry[s->slot[param-TABLE_A]]==entry);
        for(int k=0;k<BT_SLOTS;k++)if(s->slot_entry[k]>=0)assert(s->slot_of[s->slot_entry[k]]==k);}
    /* a held note does not step when its table changes */
    {float o[512],worst=0,usual=0,last=0;bt_preset(s,0);bt_set(s,SUSTAIN,1);bt_note_on(s,0,40,100);for(int i=0;i<60;i++)render_checked(s,256);
        bt_render(s,o,256);last=o[510];for(int i=1;i<256;i++)usual=fmaxf(usual,fabsf(o[2*i]-o[2*i-2]));
        for(int k=0;k<BT_BUILTIN;k++){choose(s,TABLE_A,(k*5+3)%BT_BUILTIN);bt_render(s,o,256);worst=fmaxf(worst,fabsf(o[0]-last));last=o[510];}
        assert(worst<.03f+usual);}
    /* a learned knob covers the whole library, and only it */
    {BTControls k;BTPerform f;bt_controls_init(&k);bt_perform_init(&f);k.bindings[74]=TABLE_A;bt_controls_midi(&k,&f,s,0xb0,74,0);assert(bt_choice(TABLE_A,s->p[TABLE_A])==0);
        bt_controls_midi(&k,&f,s,0xb0,74,64);int middle=bt_choice(TABLE_A,s->p[TABLE_A]);assert(middle>18&&middle<24);
        bt_controls_midi(&k,&f,s,0xb0,74,127);assert(bt_choice(TABLE_A,s->p[TABLE_A])==BT_BUILTIN+30);}
    choose(s,TABLE_A,BT_BUILTIN+30);assert(!load(s,BT_BUILTIN+30)&&s->slot_of[BT_BUILTIN+30]==-2);render_checked(s,256); /* the empty file */
    /* saved by path, and settings of 0.3 keep their table */
    BTControls c,d;bt_controls_init(&c);bt_controls_init(&d);choose(s,TABLE_A,20);choose(s,TABLE_B,7);c.buffer=512;assert(!bt_controls_save(&c,s->p,0,path));
    snprintf(wav,sizeof(wav),"%s/My_Table 00.WAV",sub);remove(wav);assert(bt_library_scan(folder)==BT_BUILTIN+30);bt_preset(s,0);
    assert(bt_controls_load(&d,s,path)==4&&d.buffer==512&&bt_choice(TABLE_A,s->p[TABLE_A])==19&&bt_choice(TABLE_B,s->p[TABLE_B])==7);
    /* settings of 0.4.0 keep the note of pad 1 and get touch velocity; the new ones are saved */
    choose(s,PAD_BASE,36);choose(s,PAD_FIXED,0);choose(s,PAD_VELOCITY,99);
    f=fopen(path,"w");fprintf(f,"BRICKTABLE 4\npreset 0\np 40 0.27559054\n");fclose(f);assert(bt_controls_load(&d,s,path)==4);
    assert(bt_choice(PAD_BASE,s->p[PAD_BASE])==35&&!bt_choice(PAD_FIXED,s->p[PAD_FIXED])&&bt_choice(PAD_VELOCITY,s->p[PAD_VELOCITY])==99);
    choose(s,PAD_FIXED,1);choose(s,PAD_VELOCITY,63);d.bend=12;d.slide=3;d.shift=5;assert(!bt_controls_save(&d,s->p,0,path));d.bend=1;d.shift=1;d.slide=0;choose(s,PAD_FIXED,0);choose(s,PAD_VELOCITY,5);choose(s,PAD_BASE,36);
    assert(bt_controls_load(&d,s,path)==4&&d.bend==12&&d.slide==3&&d.shift==5&&bt_choice(PAD_BASE,s->p[PAD_BASE])==35&&bt_choice(PAD_FIXED,s->p[PAD_FIXED])==1&&bt_choice(PAD_VELOCITY,s->p[PAD_VELOCITY])==63);
    choose(s,PAD_BASE,36);choose(s,PAD_FIXED,0);choose(s,PAD_VELOCITY,99);
    f=fopen(path,"w");fprintf(f,"BRICKTABLE 3\npreset 0\np %d %f\n",TABLE_B,11/11.);fclose(f);assert(bt_controls_load(&d,s,path)==3&&bt_choice(TABLE_B,s->p[TABLE_B])==11);
    remove(path);
    for(int i=1;i<30;i++){snprintf(wav,sizeof(wav),"%s/My_Table %02d.WAV",sub,i);remove(wav);}
    snprintf(wav,sizeof(wav),"%s/._x.wav",folder);remove(wav);snprintf(wav,sizeof(wav),"%s/zz.wav",folder);remove(wav);
    rmdir(sub);rmdir(folder);
    bt_library_scan("/nonexistent");bt_tables(s);bt_preset(s,0);
    /* resonance follows the knob on a held note with a still filter */
    bt_set(s,LFO_DEPTH,0);bt_note_on(s,0,60,100);render_checked(s,48000);bt_set(s,RESONANCE,.9f);render_checked(s,9600);assert(fabsf(s->voice[0].resonance-.9f)<.001f);bt_panic(s);
}
/* Preset files: order, groups, jumps, missing tables and damaged lines. */
/* Personal folders: created, renamed, filled, emptied; what is playing never changes by itself. */
static void folders(BTSynth *s,const char *folder,const char *mine){
    enum {N=BT_PRESETS};int live,home=bt_folder_of(N+2),count=bt_folder_count();
    assert(bt_folder_mine(home)&&bt_folder_size(home)==3&&!bt_folder_mine(0)&&bt_folder_size(0)==32&&bt_folder_first(home)==N+2&&home==count-1);
    assert(bt_folder_new("BASE")==BT_NAME_USED&&bt_folder_new("base")==BT_NAME_USED&&bt_folder_new("")==BT_NOT_ALLOWED&&bt_folder_new("A|B")==BT_NOT_ALLOWED&&bt_folder_new("FIFTEEN LETTERS")==BT_NOT_ALLOWED);
    live=bt_folder_new("CONCERT");assert(live==count&&!bt_folder_size(live)&&bt_folder_mine(live));
    assert(bt_folder_rename(0,"X")==BT_NOT_ALLOWED&&bt_folder_rename(live,"USER")==BT_NAME_USED&&!bt_folder_rename(live,"LIVE 2027")&&!strcmp(bt_folder_name(live),"LIVE 2027"));
    assert(!bt_folder_rename(home,"STUDIO")&&!strcmp(bt_preset_group(N+3),"STUDIO"));
    /* moving the first of three: the synth follows its own preset */
    bt_preset(s,N+4);assert(bt_bank_move(s,N+2,live)==N+4&&s->preset==N+3&&!strcmp(bt_preset_name(N+3),"ACID 303 3")&&!strcmp(bt_preset_name(N+4),"ACID 303 2"));
    assert(bt_bank_move(s,3,live)==BT_NOT_ALLOWED&&bt_bank_move(s,N+4,0)==BT_NOT_ALLOWED&&bt_preset_jump(N+3,1)==N+4&&bt_preset_jump(N+4,1)==0);
    assert(bt_bank_rename(N+4,"INIT")==BT_NAME_USED&&bt_bank_rename(3,"X")==BT_NOT_ALLOWED&&!bt_bank_rename(N+4,"THEME")&&!bt_bank_rename(N+4,"THEME"));
    /* saving into a chosen folder: a copy when it comes from elsewhere, an update when it is there */
    assert(bt_bank_put(s,live)==N+5&&!strcmp(bt_preset_name(N+5),"ACID 303 2")&&bt_bank_put(s,live)==N+5&&bt_bank_put(s,0)==BT_NOT_ALLOWED);
    assert(bt_folder_remove(live)==BT_NOT_EMPTY&&bt_folder_remove(0)==BT_NOT_ALLOWED);
    int empty=bt_folder_new("EMPTY");assert(empty==live+1&&!bt_bank_write(folder));
    unsigned total=(unsigned)bt_preset_count();assert((unsigned)bt_bank_load(folder)==total&&bt_folder_count()==count+2&&!strcmp(bt_folder_name(live),"LIVE 2027")&&!strcmp(bt_folder_name(empty),"EMPTY")&&!bt_folder_size(empty)&&!strcmp(bt_preset_name(N+4),"THEME"));
    FILE *f=fopen(mine,"r");char row[2048];int orphan=0;while(fgets(row,sizeof(row),f))orphan+=!strncmp(row,"STUDIO|ORPHAN|missing.wav|",24);fclose(f);assert(orphan==1);
    /* deleting: another one, the current one, the last; a folder with a preset waiting for its table stays */
    bt_preset(s,N+5);assert(!bt_bank_remove(s,N+2)&&s->preset==N+4&&!strcmp(bt_preset_name(s->preset),"ACID 303 2")&&bt_bank_remove(s,5)==BT_NOT_ALLOWED);
    assert(!bt_bank_remove(s,N+4)&&s->preset==N+3&&!bt_bank_remove(s,N+3)&&s->preset==N+2&&!bt_bank_remove(s,N+2)&&s->preset==N+1&&bt_preset_count()==N+2);
    assert(bt_folder_remove(home)==BT_NOT_EMPTY&&!bt_folder_remove(live)&&!bt_folder_remove(live)&&bt_folder_count()==count);
    assert(bt_preset_jump(N+1,1)==0); /* empty folders are skipped */
    /* a file changed by someone else is set aside, not lost */
    char old[600];snprintf(old,sizeof(old),"%s.bak",mine);assert(access(old,0));f=fopen(mine,"a");fputs("# added\n",f);fclose(f);
    assert(!bt_bank_write(folder)&&!access(old,0)&&!bt_bank_write(folder));remove(old);
    while(bt_folder_count()<count+31){char name[15];snprintf(name,sizeof(name),"C%d",bt_folder_count());assert(bt_folder_new(name)>=0);}
    assert(bt_folder_new("TOO MANY")==BT_FULL);
}
static void test_bank(BTSynth *s,const char *path){
    enum {N=BT_PRESETS};char folder[512],file[540];snprintf(folder,sizeof(folder),"%s.bank",path);snprintf(file,sizeof(file),"%s/x.txt",folder);mkdir(folder,0755);
    assert(bt_preset_count()==BT_PRESETS&&bt_preset_jump(0,1)==32&&bt_preset_jump(40,1)==64&&bt_preset_jump(64,1)==80&&bt_preset_jump(80,1)==0&&bt_preset_jump(0,-1)==80&&bt_preset_jump(40,-1)==32&&bt_preset_jump(32,-1)==0);
    const char *v=".1 .2 .3 .4 .5 0 .6 .7 0 .8 .9 .11 .12 .13 .5 .15 .16 .17 .18 .19 .21 .22 1 0 .5 .24";
    FILE *f=fopen(file,"w");fprintf(f,"# test\r\nBASS|ONE|FM|BASE|%s\r\nBASS|TWO|missing.wav|BASE|%s\nBASS|THREE|FM|FM|.1 .2\nBASS|FOUR|FM\nBASS|A NAME FAR TOO LONG|FM|FM|%s\n"
        "PAD|FIVE|CHOIR|FOLD|%s\nPAD|SIX|CHOIR|FOLD|nan%s\nPAD|SEVEN|CHOIR|FOLD|2 %s\n|||||\n",v,v,v,v,v+2,v+3);fclose(f);
    assert(bt_bank_load(folder)==BT_PRESETS+2&&!strcmp(bt_preset_name(N),"ONE")&&!strcmp(bt_preset_name(N+1),"FIVE")&&!strcmp(bt_preset_group(N+1),"PAD"));
    assert(bt_preset_jump(81,1)==N&&bt_preset_jump(N,1)==N+1&&bt_preset_jump(N+1,1)==0&&bt_preset_jump(0,-1)==N+1&&bt_preset_jump(N+1,-1)==N&&bt_preset_jump(N,-1)==80);
    choose(s,TRANSPOSE,30);choose(s,MIDI_CHANNEL,3);bt_set(s,ARP_GATE,.77f);bt_preset(s,N+1);
    assert(s->preset==N+1&&bt_choice(TABLE_A,s->p[TABLE_A])==10&&bt_choice(TABLE_B,s->p[TABLE_B])==11&&s->p[WT_A]==.1f&&s->p[VELOCITY]==.15f&&s->p[FENV_DECAY]==.24f&&bt_choice(UNISON,s->p[UNISON])==2);
    assert(bt_choice(LFO_DEST,s->p[LFO_DEST])==TO_FILTER&&s->p[LFO2_DEPTH]==0); /* .5 in an old file */
    assert(bt_choice(TRANSPOSE,s->p[TRANSPOSE])==30&&bt_choice(MIDI_CHANNEL,s->p[MIDI_CHANNEL])==3&&s->p[ARP_GATE]==.77f);
    choose(s,TRANSPOSE,24);choose(s,MIDI_CHANNEL,0);bt_note_on(s,0,60,100);render_checked(s,24000);assert(s->peak>.001f);bt_panic(s);
    bt_preset(s,N+2);assert(s->preset==0);bt_preset(s,-1);assert(s->preset==N+1);
    /* personal presets: a copy of the current sound and tempo, updated in place afterwards */
    char mine[560];snprintf(mine,sizeof(mine),"%s/USER.txt",folder);
    bt_preset(s,32);bt_set(s,CUTOFF,.123f);choose(s,TABLE_B,7);choose(s,ARP_BPM,57);bt_adjust(s,LFO_SYNC,1);choose(s,LFO_DEST,TO_A);choose(s,LFO2_DEST,TO_B);bt_set(s,LFO2_DEPTH,.4f);bt_set(s,LFO2_RATE,.9f);bt_set(s,LFO2_SYNC,1);float hz=bt_lfo_hz(s->p,0),hz2=bt_lfo_hz(s->p,1);int at=bt_bank_put(s,-1);
    assert(at==N+2&&s->preset==N+2&&!strcmp(bt_preset_name(N+2),"ACID 303 2")&&!strcmp(bt_preset_group(N+2),"USER")&&!bt_bank_write(folder));
    bt_preset(s,32);choose(s,ARP_BPM,10);bt_preset(s,33);assert(!bt_choice(LFO_SYNC,s->p[LFO_SYNC])&&bt_choice(ARP_BPM,s->p[ARP_BPM])==10); /* factory presets leave the tempo alone */
    bt_preset(s,N+2);assert(s->p[CUTOFF]==.123f&&bt_choice(TABLE_B,s->p[TABLE_B])==7&&bt_choice(ARP_BPM,s->p[ARP_BPM])==57&&bt_lfo_hz(s->p,0)==hz);
    f=fopen(mine,"a");fprintf(f,"USER|ORPHAN|missing.wav|BASE|%s",v);fclose(f);bt_bank_load(folder);bt_preset(s,N+2); /* its table may come back; no final newline */
    bt_set(s,RESONANCE,.77f);assert(bt_bank_put(s,-1)==N+2&&!bt_bank_write(folder));
    bt_preset(s,56);assert(bt_bank_put(s,-1)==N+3&&!bt_bank_write(folder));bt_preset(s,32);assert(bt_bank_put(s,-1)==N+4&&!strcmp(bt_preset_name(N+4),"ACID 303 3")&&!bt_bank_write(folder));
    f=fopen(mine,"r");char row[2048];int rows=0,orphan=0;while(fgets(row,sizeof(row),f)){rows++;orphan+=strstr(row,"ORPHAN")!=NULL;}fclose(f);assert(rows==6&&orphan==1);
    assert(bt_bank_load(folder)==BT_PRESETS+5&&!strcmp(bt_preset_name(N+1),"FIVE")&&!strcmp(bt_preset_name(N+2),"ACID 303 2")&&!strcmp(bt_preset_name(N+4),"ACID 303 3"));
    bt_preset(s,N+2);assert(fabsf(s->p[CUTOFF]-.123f)<1e-6f&&fabsf(s->p[RESONANCE]-.77f)<1e-6f&&fabsf(bt_lfo_hz(s->p,1)-hz2)<1e-5f&&bt_choice(LFO2_DEST,s->p[LFO2_DEST])==TO_B&&bt_choice(LFO_DEST,s->p[LFO_DEST])==TO_A&&fabsf(s->p[LFO2_DEPTH]-.4f)<1e-6f&&bt_choice(LFO_SYNC,s->p[LFO_SYNC])&&fabsf(bt_lfo_hz(s->p,0)-hz)<1e-5f&&bt_choice(ARP_BPM,s->p[ARP_BPM])==57);
    folders(s,folder,mine);
    assert(bt_bank_write("/nonexistent")!=0);remove(mine);assert(bt_bank_load(folder)==BT_PRESETS+2);bt_preset(s,N+1);
    /* settings of 0.7: LFO 1 as saved, nothing taken from the second LFO of the new preset */
    {BTControls c;FILE *g=fopen(path,"w");fprintf(g,"BRICKTABLE 4\nsound SPIRAL\np %d 0.4\np %d 0.6\np %d 0\np %d 0\n",LFO_RATE,LFO_DEPTH,LFO_DEST,LFO_SYNC);fclose(g);
     assert(bt_controls_load(&c,s,path)==4&&s->p[LFO2_DEPTH]==0&&bt_choice(LFO2_DEST,s->p[LFO2_DEST])==TO_FILTER&&s->p[LFO_SHAPE]==0&&s->p[LFO_SIDE]==0&&s->p[LFO_DEPTH]==.6f&&bt_choice(LFO_DEST,s->p[LFO_DEST])==TO_OPPOSITE);
     bt_preset(s,95);assert(!bt_controls_save(&c,s->p,95,path)&&bt_controls_load(&c,s,path)==4&&bt_choice(LFO_SHAPE,s->p[LFO_SHAPE])==SAW&&bt_choice(LFO2_SIDE,s->p[LFO2_SIDE])==FLIPPED);bt_preset(s,N+1);}
    /* saved by name: found again after the files changed, INIT when it is gone */
    BTControls c;bt_controls_init(&c);assert(!bt_controls_save(&c,s->p,N+1,path));
    f=fopen(file,"w");fprintf(f,"PAD|FIVE|CHOIR|FOLD|%s\n",v);fclose(f);bt_bank_load(folder);assert(bt_controls_load(&c,s,path)==4&&s->preset==N);
    remove(file);rmdir(folder);assert(bt_bank_load(folder)==BT_PRESETS);assert(bt_controls_load(&c,s,path)==4&&s->preset==0);remove(path);bt_preset(s,0);
}
/* A riff with a flat fifth in one bar of sixteenths: base key C3, the last note of each half twice as long. */
static void riff(BTPhrase *f){
    static const int note[7]={58,60,58,68,66,58,60};bt_phrase_new(f);
    for(int half=0;half<2;half++)for(int i=0;i<7;i++)bt_phrase_put(f,half*8+i,note[i],100,1);
    bt_phrase_stretch(f,6,1);bt_phrase_stretch(f,14,1);
}
static void degrees(BTSynth *s,const BTPhrase *q,int root,int scale,int key,const int want[7]){
    choose(s,PAD_ROOT,root);choose(s,PAD_SCALE,scale);
    for(int i=0;i<7;i++){int got=bt_seq_note(s->p,q,q->step[i].note[0],key);if(got!=want[i])printf("scale %d key %d note %d: %d instead of %d\n",scale,key,i,got,want[i]);assert(got==want[i]);}
}
static void test_seq(BTSynth *s,const char *path){
    BTPerform f;int note[64],at[64];static const int want[8]={58,60,58,68,66,58,60,58};char file[600];
    /* an empty phrase never mutes the keys, with HOLD too; one that arrives while a key is down takes it over */
    for(int hold=0;hold<2;hold++){
        reset(&f,s);assert(bt_phrase_empty(&f.phrase));choose(s,SEQ_ON,1);choose(s,ARP_HOLD,hold);
        bt_perform_midi(&f,s,0x90,69,100);play(&f,s,2000);assert(bt_active(s)==1&&!s->idle&&s->peak>.001f&&key(s,0,69));
        if(hold){riff(&f.phrase);play(&f,s,2000);assert(bt_seq_playing(&f)>=0);bt_phrase_new(&f.phrase);bt_seq_rewind(&f,s);play(&f,s,2000);}
        bt_perform_midi(&f,s,0x80,69,0);play(&f,s,2000);assert(!key(s,0,-1)&&!key(s,1,-1));
    }
    choose(s,ARP_HOLD,0);
    reset(&f,s);riff(&f.phrase);choose(s,ARP_MODE,1);choose(s,SEQ_ON,1);assert(!bt_choice(ARP_MODE,s->p[ARP_MODE])&&f.phrase.step[6].length==2&&!f.phrase.step[7].count);
    bt_perform_midi(&f,s,0x90,60,100);int n=record(&f,s,96000,note,at,64);assert(n==14); /* 16 steps of 6000 frames */
    for(int i=0;i<14;i++){assert(note[i]==want[i%7]);assert(abs(at[i]-(i/7*8+i%7)*6000)<=1);}
    /* exact: every note moves by the distance between the keys; the phrase goes on from where it is */
    play(&f,s,6000*2+4000);bt_perform_midi(&f,s,0x90,65,100);bt_perform_midi(&f,s,0x80,60,0);n=record(&f,s,2000+6000*3,note,at,64);
    assert(n==3&&note[0]==73&&note[1]==71&&note[2]==63&&abs(at[0]-2000)<=1);
    bt_perform_midi(&f,s,0x80,65,0);play(&f,s,128);assert(!key(s,1,-1)&&!f.playing);play(&f,s,48000);assert(f.seq_step==0);
    /* a key a little late takes the step that has just begun; a short gap between two keys does not start again */
    bt_perform_midi(&f,s,0x90,60,100);play(&f,s,6000+1000);assert(key(s,1,60));bt_perform_midi(&f,s,0x90,62,100);play(&f,s,64);assert(key(s,1,62)&&!key(s,1,60));
    bt_perform_midi(&f,s,0x80,60,0);bt_perform_midi(&f,s,0x80,62,0);play(&f,s,3000);assert(!key(s,1,-1));bt_perform_midi(&f,s,0x90,60,100);n=record(&f,s,12000,note,at,64);
    assert(n>=2&&note[n-2]==58&&note[n-1]==68);bt_perform_midi(&f,s,0x80,60,0);play(&f,s,48000);
    /* NEW KEY: RESTARTS */
    choose(s,SEQ_AGAIN,1);bt_perform_midi(&f,s,0x90,60,100);play(&f,s,6000*3+3000);bt_perform_midi(&f,s,0x90,72,100);n=record(&f,s,6100,note,at,8);assert(n==2&&note[0]==70&&at[0]==0&&note[1]==72);
    bt_perform_midi(&f,s,0x80,72,0);bt_perform_midi(&f,s,0x80,60,0);play(&f,s,48000);assert(bt_active(s)==0);choose(s,SEQ_AGAIN,0);
    /* hold, pads left alone, transposed keys, switching off */
    choose(s,ARP_HOLD,1);choose(s,TRANSPOSE,26);bt_perform_midi(&f,s,0x90,60,100);bt_perform_midi(&f,s,0x80,60,0);bt_perform_midi(&f,s,0x99,36,100);play(&f,s,100);assert(key(s,1,60)&&key(s,0,48));
    bt_perform_midi(&f,s,0x89,36,0);play(&f,s,20000);assert(f.count==1&&f.seq_step>2);choose(s,SEQ_ON,0);play(&f,s,128);assert(!f.count&&!key(s,1,-1)&&!key(s,0,-1));choose(s,ARP_HOLD,0);choose(s,TRANSPOSE,24);
    /* a full gate slides in a mono preset, and a pause ends the note */
    choose(s,SEQ_ON,1);bt_set(s,GLIDE,.5f);bt_set(s,SEQ_GATE,1);bt_perform_midi(&f,s,0x90,60,100);play(&f,s,6000*3+200);assert(s->voice[0].semi<66&&s->voice[0].target==68&&key(s,1,68)&&bt_active(s)==1);
    bt_phrase_clear(&f.phrase,4);play(&f,s,6000);assert(!key(s,1,-1));bt_perform_midi(&f,s,0x80,60,0);play(&f,s,128);assert(!key(s,1,-1));
    /* degrees: the same seven notes in other keys and scales */
    BTPhrase q;riff(&q);choose(s,SEQ_FOLLOW,1);
    degrees(s,&q,0,9,60,(int[7]){58,60,58,68,66,58,60});degrees(s,&q,0,2,60,(int[7]){58,60,58,68,67,58,60});degrees(s,&q,0,1,60,(int[7]){59,60,59,69,67,59,60});
    degrees(s,&q,0,2,62,(int[7]){60,62,60,70,68,60,62});degrees(s,&q,0,2,63,(int[7]){62,63,62,72,70,62,63});degrees(s,&q,9,2,64,(int[7]){62,64,62,72,71,62,64});
    degrees(s,&q,0,0,61,(int[7]){59,61,59,69,67,59,61});degrees(s,&q,0,12,60,(int[7]){58,60,58,67,66,58,60});
    for(int scale=1;scale<16;scale++)for(int k=0;k<128;k++)for(int i=0;i<7;i++){choose(s,PAD_SCALE,scale);choose(s,PAD_ROOT,k%12);int out=bt_seq_note(s->p,&q,q.step[i].note[0],k);assert(out>=0&&out<128);
        int from=s->p[PAD_BASE]>0?bt_choice(PAD_BASE,s->p[PAD_BASE]):0,in=0;for(int d=0;d<8;d++)in|=(bt_pad_note(s->p,from+d)-out)%12==0;assert(in);}
    /* writing with the keys: notes, a chord, a pause, a tie, corrections */
    reset(&f,s);f.phrase.steps=8;f.writing=1;choose(s,SEQ_ON,1);
    bt_perform_midi(&f,s,0x90,60,90);play(&f,s,64);assert(key(s,0,60)&&!f.at);bt_perform_midi(&f,s,0x80,60,0);assert(f.at==1);
    bt_perform_midi(&f,s,0x90,64,90);bt_perform_midi(&f,s,0x90,67,90);bt_perform_midi(&f,s,0x80,64,0);assert(f.at==1);bt_perform_midi(&f,s,0x80,67,0);assert(f.at==2&&f.phrase.step[1].count==2&&f.phrase.step[1].velocity==90);
    bt_phrase_tie(&f.phrase,2);bt_phrase_tie(&f.phrase,3);assert(f.phrase.step[1].length==3&&bt_phrase_note_at(&f.phrase,3)==1&&bt_phrase_note_at(&f.phrase,4)==-1);
    bt_phrase_clear(&f.phrase,3);assert(f.phrase.step[1].length==2);bt_phrase_stretch(&f.phrase,1,50);assert(f.phrase.step[1].length==7);bt_phrase_put(&f.phrase,4,50,80,1);assert(f.phrase.step[1].length==3);
    bt_phrase_move(&f.phrase,1,-2);assert(f.phrase.step[1].note[0]==62&&f.phrase.step[1].note[1]==65);f.at=7;bt_perform_midi(&f,s,0x90,72,90);bt_perform_midi(&f,s,0x80,72,0);assert(!f.at&&f.phrase.step[7].count==1);
    f.writing=0;play(&f,s,64);
    /* accent, repeat, double, turn, transpose */
    BTPhrase a;bt_phrase_new(&a);a.steps=4;assert(bt_phrase_accent(&a,0)==-1&&!bt_phrase_repeat(&a,0)&&!bt_phrase_repeat(&a,2));
    bt_phrase_put(&a,0,60,90,1);bt_phrase_put(&a,0,64,90,0);assert(bt_phrase_accent(&a,1)==0&&a.step[0].velocity==127);assert(bt_phrase_accent(&a,0)==0&&a.step[0].velocity==100);assert(bt_phrase_accent(&a,4)==-1);bt_phrase_accent(&a,0);
    bt_phrase_stretch(&a,0,1);assert(bt_phrase_repeat(&a,2)==2&&a.step[2].count==2&&a.step[2].note[1]==64&&a.step[2].velocity==127&&a.step[2].length==2);
    bt_phrase_clear(&a,3);assert(bt_phrase_repeat(&a,3)==1&&a.step[3].length==1); /* cut by the end */
    q=a;assert(bt_phrase_double(&a)&&a.steps==8&&!memcmp(a.step+4,q.step,4*sizeof(BTStep))&&!memcmp(a.step,q.step,4*sizeof(BTStep)));
    a.steps=65;assert(!bt_phrase_double(&a)&&a.steps==65);a.steps=64;assert(bt_phrase_double(&a)&&a.steps==128&&!bt_phrase_double(&a));
    a=q;bt_phrase_turn(&a,1);assert(a.step[0].count==2&&a.step[1].count==2&&!a.step[2].count&&a.step[1].length==2&&a.step[3].count==2);bt_phrase_turn(&a,-1);assert(!memcmp(a.step,q.step,sizeof(a.step)));
    assert(bt_phrase_transpose(&a,1)&&a.step[3].note[1]==65&&a.step[0].note[0]==61);assert(bt_phrase_transpose(&a,62)&&a.step[0].note[1]==127);q=a;assert(!bt_phrase_transpose(&a,1)&&!memcmp(&a,&q,sizeof(a)));
    /* files: what is written comes back; files of other programs; damaged ones */
    snprintf(file,sizeof(file),"%s-phrase.mid",path);BTPhrase back;
    for(int grid=0;grid<BT_GRIDS;grid++){riff(&q);q.grid=grid;q.root=55;bt_phrase_put(&q,3,40,100,0);assert(!bt_phrase_write(&q,file,86)&&!bt_phrase_read(&back,file));
        assert(back.bpm==86&&back.root==55&&back.grid==grid&&back.steps==16&&!memcmp(back.step,q.step,sizeof(q.step))&&strstr(back.name,"-phrase"));}
    static const unsigned char other[]={'M','T','h','d',0,0,0,6,0,1,0,2,1,0xe0, 'M','T','r','k',0,0,0,25,0,0xff,0x51,3,0x0a,0xa5,0x3e,0,0xff,0x59,2,0xfd,1,0,0xff,0x58,4,4,2,24,8,0,0xff,0x2f,0,
        'M','T','r','k',0,0,0,28, 0,0xc0,5, 0,0x90,46,100, 0x74,46,0, 4,48,100, 0x74,48,0, 0x83,0x7c,46,70, 0x81,0x70,46,0, 0,0xff,0x2f,0};
    FILE *w=fopen(file,"wb");assert(w);fwrite(other,1,sizeof(other),w);fclose(w);int result=bt_phrase_read(&back,file);
    assert(result==0&&back.bpm==86&&back.grid==3&&back.steps==16&&back.root==48&&back.step[0].note[0]==46&&back.step[1].note[0]==48&&back.step[6].note[0]==46&&back.step[6].velocity==70&&back.step[6].length==2);
    srand(5);unsigned char bad[sizeof(other)];int accepted=0;
    for(int i=0;i<20000;i++){memcpy(bad,other,sizeof(bad));for(int k=0;k<1+i%4;k++)bad[rand()%(int)sizeof(bad)]=(unsigned char)rand();
        w=fopen(file,"wb");fwrite(bad,1,sizeof(bad)-(size_t)(rand()%3*(rand()%20)),w);fclose(w);
        if(bt_phrase_read(&back,file)>=0){accepted++;assert(back.steps>=1&&back.steps<=BT_STEPS&&back.grid>=0&&back.grid<BT_GRIDS&&back.root>=0&&back.root<128);for(int k=0;k<back.steps;k++)assert(back.step[k].count<=BT_STEP_NOTES&&(!back.step[k].count||(back.step[k].length>=1&&k+back.step[k].length<=back.steps)));}}
    assert(accepted>100&&accepted<20000);remove(file);assert(bt_phrase_read(&back,file)<0);
    /* anything at random: no note is left behind */
    reset(&f,s);riff(&f.phrase);srand(9);
    for(int i=0;i<30000;i++){int what=rand()%20,k=40+rand()%30;
        if(what<7)bt_perform_midi(&f,s,0x90,(uint8_t)k,(uint8_t)(1+rand()%127));else if(what<13)bt_perform_midi(&f,s,0x80,(uint8_t)k,0);
        else if(what==13)choose(s,SEQ_ON,rand()%2);else if(what==14)choose(s,ARP_MODE,rand()%7);else if(what==15)choose(s,ARP_HOLD,rand()%2);else if(what==16){f.phrase.steps=1+rand()%40;bt_phrase_tidy(&f.phrase);bt_seq_rewind(&f,s);}
        else if(what==17)f.phrase.grid=rand()%BT_GRIDS;else if(what==18){f.writing=!f.writing;choose(s,SEQ_FOLLOW,rand()%2);choose(s,SEQ_AGAIN,rand()%2);}else bt_set(s,SEQ_GATE,rand()%3/2.f);
        play(&f,s,rand()%900);}
    f.writing=0;choose(s,ARP_HOLD,0);for(int k=0;k<128;k++)bt_perform_midi(&f,s,0x80,(uint8_t)k,0);
    play(&f,s,128);assert(!f.count&&!f.playing);for(int o=0;o<3;o++)assert(!key(s,o,-1));
    reset(&f,s);bt_panic(s);
}
/* Drive and equalizer: exact response, nothing changes while they are off, no clicks when they come and go. */
static float eq_measured(BTEffects *e,const float *p,float hz){
    float l[BT_BLOCK],r[BT_BLOCK];double s=0,c=0;memset(e,0,sizeof(*e));bt_eq_reset(e);
    for(int i=0;i<96000;i+=BT_BLOCK){
        for(int k=0;k<BT_BLOCK;k++)l[k]=r[k]=.1f*(float)sin(6.283185307*hz*(i+k)/48000);
        bt_eq(e,p,48000,l,r,BT_BLOCK);
        if(i>=48000)for(int k=0;k<BT_BLOCK;k++){double w=6.283185307*hz*(i+k)/48000;s+=l[k]*sin(w);c+=l[k]*cos(w);assert(l[k]==r[k]);}
    }
    return (float)(20*log10(sqrt(s*s+c*c)/24000/.1+1e-9));
}
static void test_effects(BTSynth *s,const char *path){
    static BTEffects e;float p[BT_PARAMS]={0};bt_effects_defaults(p);
    for(int shape=0;shape<EQ_SHAPES;shape++)for(int side=0;side<2;side++){
        p[EQ_BAND+4]=shape/(float)(EQ_SHAPES-1);p[EQ_BAND+5]=.5f;p[EQ_BAND+6]=side?.8f:.3f;p[EQ_BAND+7]=.3f;
        for(int k=0;k<6;k++){float hz=(float[]){60,250,600,900,3000,11000}[k],want=bt_eq_response(p,-1,48000,hz);assert(fabsf(eq_measured(&e,p,hz)-want)<.05f);if(!shape)assert(want==0);}
    }
    float *out=calloc(96000,sizeof(float));assert(out);
    /* every kind, strong, with every band: bounded, finite, ends in silence */
    for(int kind=0;kind<DRIVE_KINDS;kind++){
        bt_preset(s,2);bt_panic(s);bt_set(s,DRIVE,1);bt_set(s,DRIVE_KIND,kind/2.f);
        for(int b=0;b<BT_EQ_BANDS;b++){bt_set(s,EQ_BAND+4*b,(1+(b+kind)%(EQ_SHAPES-1))/(float)(EQ_SHAPES-1));bt_set(s,EQ_BAND+4*b+2,1);bt_set(s,EQ_BAND+4*b+3,1);}
        for(int i=0;i<16;i++)bt_note_on(s,0,36+3*i,127);
        render_checked(s,48000);for(int i=0;i<16;i++)bt_note_off(s,0,36+3*i);int wait=0;while(!s->idle&&wait++<16)render_checked(s,24000);assert(s->idle);/* +18 dB on a slow release */
    }
    /* turning them on and off on a held note never steps more than the note itself does */
    bt_preset(s,0);bt_panic(s);bt_set(s,WT_A,0);bt_set(s,TABLE_A,0);bt_set(s,MIX_B,0);bt_set(s,CUTOFF,.35f);bt_set(s,ECHO_MIX,0);bt_set(s,SUSTAIN,1);bt_set(s,CHORUS,0);
    bt_note_on(s,0,45,100);bt_render(s,out,48000);float calm=0,moved=0,last=out[95998];
    for(int i=48000;i<96000;i+=2)calm=fmaxf(calm,fabsf(out[i]-out[i-2]));
    for(int turn=0;turn<12;turn++){
        if(turn%3==0)bt_set(s,DRIVE,turn%2?0:.5f);
        if(turn%3==1)bt_set(s,DRIVE_KIND,(turn%2)/2.f);
        if(turn%3==2)bt_set(s,EQ_BAND,turn%2?0:EQ_BELL/(float)(EQ_SHAPES-1)),bt_set(s,EQ_BAND+2,.6f);
        bt_render(s,out,960);moved=fmaxf(moved,fabsf(out[0]-last));for(int i=2;i<1920;i+=2)moved=fmaxf(moved,fabsf(out[i]-out[i-2]));last=out[1918];
    }
    assert(moved<calm*4);
    /* an LFO moves what is on, and nothing else */
    for(int k=0;k<2;k++){
        const int name=k?LFO2_DEST:LFO_DEST,depth=k?LFO2_DEPTH:LFO_DEPTH;bt_preset(s,0);bt_set(s,ECHO_MIX,0);bt_set(s,LFO_DEPTH,0);bt_set(s,k?LFO2_RATE:LFO_RATE,.7f);
        choose(s,EQ_BAND+8,EQ_BELL);bt_set(s,EQ_BAND+9,.3f);choose(s,EQ_BAND+12,EQ_NOTCH);bt_set(s,DRIVE,.3f);bt_set(s,depth,1);
        assert(bt_lfo_idle(s->p,TO_EQ_HZ)==1&&!bt_lfo_idle(s->p,TO_EQ_HZ+2)&&!bt_lfo_idle(s->p,TO_EQ_DB+2)&&!bt_lfo_idle(s->p,TO_EQ_HZ+3)&&bt_lfo_idle(s->p,TO_EQ_DB+3)==2&&!bt_lfo_idle(s->p,TO_DRIVE));
        const int to[4]={TO_DRIVE,TO_EQ_HZ+2,TO_EQ_DB+2,TO_EQ_HZ};
        for(int i=0;i<4;i++){
            choose(s,name,to[i]);bt_panic(s);bt_note_on(s,0,48,100);float lo[3]={9,9,9},hi[3]={-9,-9,-9};
            for(int n=0;n<200;n++){bt_render(s,out,480);if(n<20)continue;float at[3]={s->effects.amount,s->effects.band[2].octave,s->effects.band[2].gain};for(int j=0;j<3;j++){lo[j]=fminf(lo[j],at[j]);hi[j]=fmaxf(hi[j],at[j]);}}
            for(int j=0;j<3;j++)assert(j==i?hi[j]-lo[j]>.5f:hi[j]-lo[j]<.001f);
        }
    }
    bt_preset(s,0);
    /* compressor: a note of average level stays, loud ones come down, quiet ones go up; reverb: its length, silence in the end */
    for(int k=0;k<3;k++){
        float from=(float[]){-44,-23,-10}[k],l[BT_BLOCK],r[BT_BLOCK];double sum=0;bt_effects_defaults(p);p[COMP]=.6f;bt_drive_reset(&e);
        for(int i=0;i<48000;i+=BT_BLOCK){for(int j=0;j<BT_BLOCK;j++)l[j]=r[j]=powf(10,from/20)*1.41421f*(float)sin(6.283185307*220*(i+j)/48000);
            bt_comp(&e,p,48000,l,r,BT_BLOCK);if(i>=24000)for(int j=0;j<BT_BLOCK;j++)sum+=l[j]*l[j];}
        float to=10*(float)log10(sum/24000);assert(k==0?to>from+3:k==1?fabsf(to-from)<2.5f:to<from-8);
    }
    for(int rate=48000;rate<=96000;rate*=2)for(int k=0;k<3;k++){
        static BTReverb v;memset(&v,0,sizeof(v));bt_effects_defaults(p);p[REVERB]=1;p[REVERB_TIME]=k/2.f;float wanted=bt_reverb_seconds(p[REVERB_TIME]),l[BT_BLOCK],r[BT_BLOCK];int heard=0;
        for(int i=0;i<rate*12;i+=BT_BLOCK){for(int j=0;j<BT_BLOCK;j++)l[j]=r[j]=i<rate/10?.1f*(float)sin(6.283185307*400*(i+j)/rate):0;
            float loud=bt_reverb(&v,p,(float)rate,l,r,BT_BLOCK);for(int j=0;j<BT_BLOCK;j++)assert(isfinite(l[j])&&fabsf(l[j])<1);if(loud>.0001f)heard=i-rate/10;}
        assert(heard>wanted*rate*.7f&&heard<wanted*rate*1.3f);
        p[REVERB]=0;for(int i=0;i<100;i++){memset(l,0,sizeof(l));memset(r,0,sizeof(r));bt_reverb(&v,p,(float)rate,l,r,BT_BLOCK);}assert(v.wet==0&&v.valid==0);
    }
    /* echo in time: the nearest division, and never longer than its memory */
    bt_preset(s,0);bt_set(s,ECHO_TIME,.5f);choose(s,ARP_BPM,80);bt_adjust(s,ECHO_SYNC,1);char shown[32];bt_value(s,ECHO_TIME,shown,sizeof(shown));assert(!strcmp(shown,"1/8."));
    bt_adjust(s,ECHO_TIME,1);bt_value(s,ECHO_TIME,shown,sizeof(shown));assert(!strcmp(shown,"1/4"));bt_adjust(s,ECHO_SYNC,-1);assert(!bt_choice(ECHO_SYNC,s->p[ECHO_SYNC])&&fabsf(s->p[ECHO_TIME]-(.5f-.07f)/.7f)<.01f);
    bt_adjust(s,ECHO_SYNC,1);bt_set(s,ECHO_TIME,1);choose(s,ARP_BPM,0);bt_set(s,ECHO_MIX,.8f);bt_set(s,ECHO_FEEDBACK,1);bt_set(s,REVERB,1);bt_set(s,REVERB_TIME,1);bt_set(s,COMP,1);
    bt_note_on(s,0,40,127);render_checked(s,96000);bt_note_off(s,0,40);render_checked(s,96000);bt_panic(s);render_checked(s,24000);assert(s->idle);choose(s,ARP_BPM,80);
    /* a preset brings its own, and one without them clears them */
    bt_set(s,DRIVE,.7f);bt_set(s,EQ_BAND+8,.5f);bt_set(s,EQ_ON,0);bt_preset(s,1);assert(s->p[DRIVE]==0&&s->p[EQ_BAND+8]==0&&s->p[EQ_ON]==1);
    char folder[512];snprintf(folder,sizeof(folder),"%s.fx",path);mkdir(folder,0755);
    char file[600];snprintf(file,sizeof(file),"%s/USER.txt",folder);remove(file);assert(bt_bank_load(folder)==BT_PRESETS);
    bt_set(s,DRIVE,.62f);bt_set(s,DRIVE_KIND,1);bt_set(s,EQ_BAND+16,4/6.f);bt_set(s,EQ_BAND+17,.25f);
    int at=bt_bank_put(s,-1);assert(at>=BT_PRESETS&&bt_bank_write(folder)==0);
    bt_preset(s,3);s->preset=at;at=bt_bank_put(s,-1);assert(bt_bank_write(folder)==0); /* now without effects: a short line */
    assert(bt_bank_load(folder)==BT_PRESETS+1);bt_preset(s,at);assert(s->p[DRIVE]==0);
    bt_set(s,DRIVE,.62f);bt_set(s,DRIVE_KIND,1);bt_set(s,EQ_BAND+16,4/6.f);bt_set(s,EQ_BAND+17,.25f);bt_bank_put(s,-1);assert(bt_bank_write(folder)==0);
    bt_preset(s,3);assert(bt_bank_load(folder)==BT_PRESETS+1);bt_preset(s,at);
    assert(fabsf(s->p[DRIVE]-.62f)<1e-5f&&s->p[DRIVE_KIND]==1&&bt_choice(EQ_BAND+16,s->p[EQ_BAND+16])==EQ_LOW_CUT&&s->p[EQ_BAND+17]==.25f&&s->p[EQ_ON]==1);
    remove(file);rmdir(folder);bt_bank_load("/none");bt_preset(s,0);free(out);
}
/* HOLD keeps plain notes too, until other keys take their place, and never the pads. */
static void test_hold(BTSynth *s){
    BTPerform f;reset(&f,s);bt_set(s,SUSTAIN,1);choose(s,ARP_HOLD,1);
    bt_perform_midi(&f,s,0x90,48,100);bt_perform_midi(&f,s,0x90,55,100);bt_perform_midi(&f,s,0x80,48,0);bt_perform_midi(&f,s,0x80,55,0);
    play(&f,s,96000);assert(f.count==2&&key(s,0,48)&&key(s,0,55));
    bt_perform_midi(&f,s,0x99,36,100);bt_perform_midi(&f,s,0x89,36,0);play(&f,s,128);assert(f.count==2&&key(s,0,48)&&key(s,0,55)); /* a pad leaves them alone, and is not kept */
    bt_perform_midi(&f,s,0x90,50,100);assert(f.count==1&&key(s,0,50)&&!key(s,0,48)&&!key(s,0,55));
    bt_perform_midi(&f,s,0x90,57,100);bt_perform_midi(&f,s,0x80,50,0);assert(f.count==2&&key(s,0,50)&&key(s,0,57)); /* a key still down: the chord grows */
    choose(s,ARP_HOLD,0);play(&f,s,128);assert(f.count==1&&!key(s,0,50)&&key(s,0,57));bt_perform_midi(&f,s,0x80,57,0);assert(!f.count&&!key(s,0,-1));
    /* the same key again, the notes that end by themselves, a change of preset */
    choose(s,ARP_HOLD,1);for(int i=0;i<3;i++){bt_perform_midi(&f,s,0x90,48,100);bt_perform_midi(&f,s,0x80,48,0);assert(f.count==1&&f.direct[0][0][48]==1);}
    bt_preset(s,3);play(&f,s,128);assert(!f.count&&!f.direct[0][0][48]);
    /* into the arpeggiator and back */
    reset(&f,s);bt_set(s,SUSTAIN,1);choose(s,ARP_HOLD,1);bt_perform_midi(&f,s,0x90,48,100);bt_perform_midi(&f,s,0x80,48,0);choose(s,ARP_MODE,1);play(&f,s,1000);assert(f.count==1&&key(s,1,48)&&!key(s,0,-1));
    choose(s,ARP_MODE,0);play(&f,s,128);assert(!f.count&&!key(s,1,-1));
    /* a pedal pressed under the arpeggiator keeps nothing after it */
    choose(s,ARP_HOLD,0);choose(s,ARP_MODE,1);bt_perform_midi(&f,s,0xb0,64,127);choose(s,ARP_MODE,0);bt_perform_midi(&f,s,0x90,48,100);bt_perform_midi(&f,s,0x80,48,0);assert(!f.count&&!key(s,0,-1));
    /* writing a phrase: every chord still moves on */
    choose(s,ARP_HOLD,1);f.writing=1;f.at=0;for(int i=0;i<3;i++){bt_perform_midi(&f,s,0x90,48,100);bt_perform_midi(&f,s,0x80,48,0);}assert(f.at==3&&!f.count);f.writing=0;choose(s,ARP_HOLD,0);
}

static int keyed(const BTSynth *s,int note){int n=0;for(int i=0;i<BT_VOICES;i++)n+=s->voice[i].active&&s->voice[i].key&&(note<0||s->voice[i].note==note);return n;}
static void test_shared_voices(BTSynth *s){
    BTPerform f;reset(&f,s);BTSynth *t=malloc(sizeof(*t));assert(t);memcpy(t,s,sizeof(*t));
    /* a pad on the note that HOLD keeps for the keys: letting it go ends its voice and no other */
    for(int alone=0;alone<2;alone++){
        reset(&f,s);f.pads=alone?NULL:t;bt_preset(s,2);bt_set(s,SUSTAIN,1);choose(s,GLIDE,0);choose(s,ARP_HOLD,1);choose(s,PAD_SCALE,0);
        int note=bt_pad_note(s->p,bt_choice(PAD_BASE,s->p[PAD_BASE]));
        bt_perform_midi(&f,s,0x90,(uint8_t)note,100);bt_perform_midi(&f,s,0x80,(uint8_t)note,0);play(&f,s,4800);uint64_t kept=0;for(int i=0;i<BT_VOICES;i++)if(s->voice[i].active)kept=s->voice[i].age;
        for(int i=0;i<4;i++){bt_perform_pad(&f,s,0,1);play(&f,s,2400);assert(keyed(s,note)==2);bt_perform_pad(&f,s,0,0);assert(keyed(s,note)==1&&f.count==1);}
        for(int i=0;i<BT_VOICES;i++)assert(!s->voice[i].key||!s->voice[i].active||s->voice[i].age==kept);
        choose(s,ARP_HOLD,0);play(&f,s,128);assert(!keyed(s,-1)&&!f.count);
    }
    /* sixteen notes kept by the keys: the pads have no room, and stay silent */
    reset(&f,s);f.pads=t;bt_set(s,SUSTAIN,1);choose(s,ARP_HOLD,1);
    for(int i=0;i<16;i++)bt_perform_midi(&f,s,0x90,(uint8_t)(40+i),100);
    for(int i=0;i<16;i++)bt_perform_midi(&f,s,0x80,(uint8_t)(40+i),0);
    bt_preset(t,5);bt_perform_apart(&f,s,1);for(int i=0;i<8;i++){bt_perform_pad(&f,s,i,1);play(&f,s,480);assert(keyed(s,-1)==16&&!bt_active(t));}
    for(int i=0;i<8;i++)bt_perform_pad(&f,s,i,0);
    assert(f.count==16);
    /* fifteen, and a mono sound on the pads: tied notes go on in the only voice, from where it was */
    bt_perform_midi(&f,s,0xff,0,0);for(int i=0;i<15;i++)bt_perform_midi(&f,s,0x90,(uint8_t)(40+i),100);
    bt_set(t,GLIDE,.5f);bt_set(t,ATTACK,.5f);bt_set(t,SUSTAIN,1);bt_perform_pad(&f,s,1,1);play(&f,s,96000);float env=t->voice[0].env,from=t->voice[0].semi;assert(env>.9f);
    bt_perform_pad(&f,s,4,1);play(&f,s,128);assert(keyed(s,-1)==15&&bt_active(t)==1&&t->voice[0].env>.9f&&fabsf(t->voice[0].semi-from)<fabsf(t->voice[0].target-from)*.9f);
    /* the same for the keys, with the pads taking all the rest */
    bt_perform_midi(&f,s,0xff,0,0);bt_preset(t,5);bt_set(t,GLIDE,0);bt_set(t,SUSTAIN,1);bt_set(s,GLIDE,.5f);bt_set(s,ATTACK,.5f);choose(s,PAD_CHORD,0);
    bt_perform_midi(&f,s,0x90,40,100);play(&f,s,96000);for(int i=0;i<16;i++)bt_perform_pad(&f,s,i,1);
    assert(bt_active(s)==1&&bt_active(t)==15);bt_perform_midi(&f,s,0x90,47,100);play(&f,s,128);assert(bt_active(t)==15&&s->voice[0].env>.9f&&s->voice[0].target==47);
    bt_perform_midi(&f,s,0xff,0,0);free(t);
}
/* The pads on a synth of their own. */
static void test_apart(BTSynth *s){
    BTPerform f,g;float out[2][2*64];reset(&f,s);bt_perform_init(&g);bt_midi(s,0xb0,121,0);
    BTSynth *t=malloc(sizeof(*t)),*u=malloc(sizeof(*u));assert(t&&u);memcpy(t,s,sizeof(*t));memcpy(u,s,sizeof(*u));f.pads=t;
    /* there but not in use: not one sample changes */
    srand(5);for(int n=0;n<1500;n++){
        if(!(n%7)){int kind=rand()%3,on=rand()%2,note=kind==1?36+rand()%8:40+rand()%30,status=(on?0x90:0x80)|(kind==1?9:0);
            bt_perform_midi(&f,s,(uint8_t)status,(uint8_t)note,100);bt_perform_midi(&g,u,(uint8_t)status,(uint8_t)note,100);}
        if(!(n%400)){choose(s,ARP_HOLD,n/400%2);choose(u,ARP_HOLD,n/400%2);}
        bt_perform_render(&f,s,out[0],BT_BLOCK);bt_perform_render(&g,u,out[1],BT_BLOCK);assert(!memcmp(out[0],out[1],2*BT_BLOCK*sizeof(float)));
    }
    /* a bass kept by HOLD: whatever the pads do, it goes on as if they were not there */
    reset(&f,s);f.pads=t;bt_preset(s,2);bt_set(s,SUSTAIN,1);choose(s,ARP_HOLD,1);choose(s,ARP_MODE,0);choose(s,SEQ_ON,0);choose(s,PAD_INPUT,0);
    memcpy(u,s,sizeof(*u));reset(&g,u);memcpy(u,s,sizeof(*u));
    BTSynth *both[2]={s,u};BTPerform *mind[2]={&f,&g};for(int i=0;i<2;i++){bt_perform_midi(mind[i],both[i],0x90,36,100);bt_perform_midi(mind[i],both[i],0x80,36,0);}
    int bpm=bt_choice(ARP_BPM,s->p[ARP_BPM]);double heard=0;
    for(int n=0;n<3000;n++){
        if(!(n%100)){bt_preset(t,rand()%BT_PRESETS);bt_perform_apart(&f,s,1);}
        if(!(n%11))bt_perform_pad(&f,s,rand()%16,rand()%2);
        bt_perform_render(&f,s,out[0],BT_BLOCK);bt_perform_render(&g,u,out[1],BT_BLOCK);
        assert(!memcmp(s->voice,u->voice,sizeof(s->voice))&&!memcmp(s->p,u->p,sizeof(s->p)));
        assert(bt_active(s)+bt_active(t)<=BT_VOICES);assert(!f.apart||bt_choice(ARP_BPM,t->p[ARP_BPM])==bpm);
        for(int i=0;i<2*BT_BLOCK;i++){assert(fabsf(out[0][i])<=.951f);heard+=fabsf(out[0][i]-out[1][i]);}
    }
    assert(heard>100&&f.peak>0);assert(key(s,0,36)&&f.count>=1);
    for(int i=0;i<16;i++)bt_perform_pad(&f,s,i,0);
    assert(f.count==1);
    /* the loudest: bounded; then too many keys, too many pads: the pads give way to the pads, the held note stays */
    bt_preset(t,0);bt_set(t,SUSTAIN,1);bt_set(t,VOLUME,1);bt_set(s,VOLUME,1);bt_set(s,DRIVE,1);bt_set(t,DRIVE,1);choose(s,PAD_CHORD,2);
    for(int i=0;i<16;i++)bt_perform_pad(&f,s,i,1);
    for(int n=0;n<200;n++){bt_perform_render(&f,s,out[0],BT_BLOCK);for(int i=0;i<2*BT_BLOCK;i++)assert(isfinite(out[0][i])&&fabsf(out[0][i])<=.951f);}
    assert(bt_active(s)==1&&key(s,0,36)&&bt_active(t)==BT_VOICES-1);choose(s,PAD_CHORD,0);
    bt_perform_midi(&f,s,0x90,40,100);bt_perform_midi(&f,s,0x90,43,100);assert(bt_active(s)+bt_active(t)<=BT_VOICES&&key(s,0,40)&&key(s,0,43)&&!key(s,0,36));
    /* their level: only they move, and without a step */
    {BTSynth *w=malloc(sizeof(*w)),*x=malloc(sizeof(*x));BTPerform h=f;float low[2*BT_BLOCK],full[2*BT_BLOCK];assert(w&&x);memcpy(w,s,sizeof(*w));memcpy(x,t,sizeof(*x));h.pads=x;h.pads_gain=0;
    bt_perform_render(&f,s,full,BT_BLOCK);bt_perform_render(&h,w,low,BT_BLOCK);assert(fabsf(low[0]-full[0])<.1f&&h.pads_now==0);
    memcpy(u,w,sizeof(*u));for(int n=0;n<50;n++){bt_perform_render(&h,w,low,BT_BLOCK);bt_render(u,full,BT_BLOCK);for(int i=0;i<2*BT_BLOCK;i++)assert(fabsf(low[i]-full[i])<1e-6f);}
    assert(bt_active(x)>0);free(w);free(x);}
    /* the controller: knobs, strips and pedal to the keys, volume and silence to both */
    BTControls c;bt_controls_init(&c);float before[BT_PARAMS];memcpy(before,t->p,sizeof(before));float cut=s->p[CUTOFF];
    int cc=-1;for(int i=0;i<128;i++)if(c.bindings[i]==CUTOFF)cc=i;
    assert(cc>=0);for(int i=0;i<128;i++)bt_controls_midi(&c,&f,s,0xb0,(uint8_t)cc,(uint8_t)i);
    assert(s->p[CUTOFF]!=cut&&!memcmp(before,t->p,sizeof(before)));bt_controls_midi(&c,&f,s,0xe0,0,127);assert(s->bend[0]!=0&&t->bend[0]==0);bt_controls_midi(&c,&f,s,0xe0,0,64);
    bt_perform_midi(&f,s,0xb0,7,64);assert(s->channel_volume[0]<1&&t->channel_volume[0]==s->channel_volume[0]);bt_perform_midi(&f,s,0xb0,7,127);
    /* back to the sound of the keys: pads let go, silence soon, no more work */
    bt_perform_apart(&f,s,0);assert(!bt_active(t)&&f.count==2);play(&f,s,48000*12);assert(t->idle);
    bt_perform_midi(&f,s,0x99,36,100);assert(!bt_active(t)&&f.count==3);bt_perform_midi(&f,s,0x89,36,0);
    /* panic reaches both; anything in any order leaves nothing behind */
    bt_perform_apart(&f,s,1);bt_perform_pad(&f,s,3,1);assert(bt_active(t));bt_perform_midi(&f,s,0xff,0,0);assert(!bt_active(s)&&!bt_active(t)&&!f.count);
    for(int n=0;n<20000;n++){
        int what=rand()%12,on=rand()%2;
        if(what<3)bt_perform_midi(&f,s,on?0x90:0x80,(uint8_t)(40+rand()%20),100);else if(what<6)bt_perform_pad(&f,s,rand()%16,on);
        else if(what==6)choose(s,ARP_HOLD,on);else if(what==7&&!(n%5))choose(s,ARP_MODE,rand()%7);else if(what==8&&!(n%5))bt_perform_apart(&f,s,on);
        else if(what==9&&!(n%9))bt_preset(on?t:s,rand()%BT_PRESETS);else if(what==10)choose(s,PAD_CHORD,rand()%3);else bt_perform_midi(&f,s,0x99,(uint8_t)(36+rand()%16),on?90:0);
        bt_perform_render(&f,s,out[0],64);assert(bt_active(s)+bt_active(t)<=BT_VOICES);for(int i=0;i<128;i++)assert(fabsf(out[0][i])<=.951f);
    }
    choose(s,ARP_HOLD,0);choose(s,ARP_MODE,0);for(int i=0;i<128;i++){bt_perform_midi(&f,s,0x80,(uint8_t)i,0);bt_perform_midi(&f,s,0x89,(uint8_t)i,0);if(i<16)bt_perform_pad(&f,s,i,0);}
    play(&f,s,128);assert(!f.count);for(unsigned i=0;i<sizeof(f.direct);i++)assert(!((uint8_t*)f.direct)[i]&&!((uint8_t*)f.chord)[i]);
    for(int i=0;i<BT_VOICES;i++)assert(!(s->voice[i].active&&s->voice[i].key)&&!(t->voice[i].active&&t->voice[i].key));
    free(t);free(u);
}
int main(int argc,char **argv){
    BTSynth *s=calloc(1,sizeof(*s));assert(s);bt_init(s,48000);
    BTMidiParser parser={0};
    unsigned char midi[]={0x90,69,100,0xf8,71,100,69,0,0x80,71,64};
    for(size_t i=0;i<sizeof(midi);i++)bt_midi_feed(&parser,midi[i],receive,s);
    assert(messages==4);render_checked(s,48000);assert(bt_active(s)==0);
    bt_preset(s,0);bt_midi(s,0xb0,64,127);bt_midi(s,0x90,60,110);render_checked(s,10000);
    bt_midi(s,0x80,60,0);render_checked(s,20000);assert(bt_active(s)==1);
    bt_midi(s,0xb0,64,0);render_checked(s,48000);assert(bt_active(s)==0);
    bt_panic(s);bt_midi(s,0x90,60,110);bt_midi(s,0x91,65,110);
    bt_midi(s,0xb0,120,0);assert(bt_active(s)==1);bt_panic(s);
    bt_set(s,MIDI_CHANNEL,2.f/16);bt_midi(s,0x90,60,100);assert(bt_active(s)==0);
    bt_midi(s,0x91,60,100);assert(bt_active(s)==1);bt_midi(s,0xc1,3,0);
    assert((int)roundf(s->p[MIDI_CHANNEL]*16)==2);bt_set(s,MIDI_CHANNEL,0);
    messages=0;memset(&parser,0,sizeof(parser));
    unsigned char sysex[]={0xf0,0x7d,1,2,0xf8,3,0xf7,65,100,0x90,65,100};
    for(size_t i=0;i<sizeof(sysex);i++)bt_midi_feed(&parser,sysex[i],receive,s);
    assert(messages==1);bt_panic(s);
    float previous[BT_PRESETS][BT_PARAMS];
    for(int preset=0;preset<BT_PRESETS;preset++){
        bt_midi(s,0xc0,(uint8_t)preset,0);assert(s->preset==preset);
        for(int p=0;p<BT_PARAMS;p++)assert(isfinite(s->p[p])&&s->p[p]>=0&&s->p[p]<=1);
        for(int old=0;old<preset;old++)assert(memcmp(previous[old],s->p,sizeof(s->p))!=0);
        memcpy(previous[preset],s->p,sizeof(s->p));
        bt_preset(s,preset);for(int i=0;i<24;i++)bt_note_on(s,i%16,24+i*4,127);
        assert(bt_active(s)==(s->p[GLIDE]>0?1:16));bt_set(s,RESONANCE,1);bt_set(s,VOLUME,1);
        render_checked(s,24000);bt_panic(s);render_checked(s,1024);assert(s->peak==0);
    }
    test_controls(s,argc>1?argv[1]:"test-settings.cfg");
    bt_preset(s,2);bt_note_on(s,0,60,127);render_checked(s,48000);bt_panic(s);
    render_checked(s,96000);assert(s->peak==0);
    // An isolated concert A tests oscillator tuning without storing audio.
    bt_preset(s,0);bt_set(s,WT_A,0);bt_set(s,MIX_B,0);bt_set(s,DETUNE,0);
    bt_set(s,SUB,0);bt_set(s,NOISE,0);bt_set(s,CUTOFF,1);bt_set(s,RESONANCE,0);
    bt_set(s,ECHO_MIX,0);bt_set(s,CHORUS,0);bt_set(s,ATTACK,0);bt_set(s,SUSTAIN,1);
    bt_note_on(s,0,69,127);render_checked(s,4096);
    float *tone=calloc(96000,sizeof(float));assert(tone);bt_render(s,tone,48000);
    int crossings=0;for(int i=1;i<48000;i++)if(tone[(i-1)*2]<=0&&tone[i*2]>0)crossings++;
    assert(crossings>=438&&crossings<=442);
    bt_midi(s,0xe0,127,127);assert(s->bend[0]>.99f);
    bt_set(s,CUTOFF,NAN);assert(isfinite(s->p[CUTOFF]));
    test_pads(s);test_console_pads(s);test_sticks(s);test_gestures(s);test_neighbours(s);test_pad_slide(s);test_chords(s);test_turns(s);test_lfo_sync(s);test_two_lfos(s);test_shapes(s);test_sidechain(s);test_arp(s);test_hold(s);test_shared_voices(s);test_apart(s);test_seq(s,argc>1?argv[1]:"test-settings.cfg");test_ergonomics(s);test_engine(s);test_pan(s);test_filter_kinds(s);test_swing(s);test_import(s,argc>1?argv[1]:"test-settings.cfg");test_bank(s,argc>1?argv[1]:"test-settings.cfg");
    test_effects(s,argc>1?argv[1]:"test-settings.cfg");
    free(tone);free(s);
    printf("PASS: MIDI protocol, sustain/channels/pitch, 16 voices, 96 unique presets, bounded output, 440 Hz, 12 MiniLab controls, Learn, v1 migration/v2 persistence, ADSR rendering, queue overflow/panic, silent FX after panic, pad scales, arpeggiator timing/modes/hold, pad-arp independence, no stuck notes in random play, mono glide, idle after tails, knob takeover, faders locked to ADSR, main encoder, wavetable import (16/24/float, single cycle, damaged files), drive, compressor, reverb and equalizer, pan\n");
    return 0;
}
