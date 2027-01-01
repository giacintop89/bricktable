/* SPDX-License-Identifier: GPL-3.0-only */
/* Copyright (C) 2026 giacintop89 */
#include "synth.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define PI 3.14159265358979323846f
#define CYCLE 4294967296.f
#define SILENT .0003f /* -70 dB: a finished voice stops costing CPU */
extern const int bt_mip_bits[BT_MIPS],bt_mip_offset[BT_MIPS];
const char *bt_param_names[BT_PARAMS] = {
    "WT POS A", "WT POS B", "MIX OSC B", "DETUNE", "SUB", "NOISE",
    "CUTOFF", "RESONANCE", "ATTACK", "DECAY", "SUSTAIN", "RELEASE",
    "LFO1 RATE", "LFO1 DEPTH", "LFO1 DEST", "MIDI CHANNEL", "TRANSPOSE", "VELOCITY",
    "DELAY MIX", "DELAY TIME", "FEEDBACK", "CHORUS", "VOLUME", "STEREO",
    "TABLE A", "TABLE B", "UNISON", "MONO GLIDE", "FILTER ENV", "FILTER DECAY",
    "ARP MODE", "TEMPO", "ARP STEP", "ARP OCTAVES", "ARP GATE", "HOLD",
    "PAD ROOT", "PAD SCALE", "PAD OCTAVE", "PAD CHANNEL", "PAD 1 MIDI", "PAD VELOCITY", "FIXED VALUE", "PAD CHORD",
    "CHORD A1", "CHORD A2", "CHORD A3", "CHORD A4", "CHORD A5", "CHORD A6", "CHORD A7", "CHORD A8",
    "CHORD B1", "CHORD B2", "CHORD B3", "CHORD B4", "CHORD B5", "CHORD B6", "CHORD B7", "CHORD B8", "LFO1 SYNC",
    "LFO2 RATE", "LFO2 DEPTH", "LFO2 DEST", "LFO2 SYNC",
    "LFO1 SHAPE", "LFO1 DIR", "LFO2 SHAPE", "LFO2 DIR",
    "SEQUENCER", "SEQ TRANSP.", "SEQ GATE", "NEW KEY",
    "DRIVE", "DRIVE TYPE", "EQ",
    "EQ1 TYPE", "EQ1 FREQ", "EQ1 GAIN", "EQ1 Q", "EQ2 TYPE", "EQ2 FREQ", "EQ2 GAIN", "EQ2 Q", "EQ3 TYPE", "EQ3 FREQ", "EQ3 GAIN", "EQ3 Q",
    "EQ4 TYPE", "EQ4 FREQ", "EQ4 GAIN", "EQ4 Q", "EQ5 TYPE", "EQ5 FREQ", "EQ5 GAIN", "EQ5 Q",
    "COMP", "REVERB", "REVERB TIME", "DELAY SYNC", "FILTER ATT.", "FILTER SUST.", "FILTER REL.", "PAN", "FILTER TYPE", "EQ LEVEL", "SWING", "TUNING", "INVERSIONS",
    "INVERSION A1", "INVERSION A2", "INVERSION A3", "INVERSION A4", "INVERSION A5", "INVERSION A6", "INVERSION A7", "INVERSION A8",
    "INVERSION B1", "INVERSION B2", "INVERSION B3", "INVERSION B4", "INVERSION B5", "INVERSION B6", "INVERSION B7", "INVERSION B8"};
const char *bt_kind_names[BT_KINDS]={"SCALE","NOTE","MAJ","MIN","DIM","AUG","MAJ7","7","MIN7","MIN7B5","DIM7","MINMAJ7",
    "MAJ9","9","MIN9","6","MIN6","ADD9","SUS2","SUS4","7SUS4","5"};
static const char *notes[12]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
static const char *scales[16]={"CHROMATIC","MAJOR","MINOR","HARM. MINOR","MELOD. MINOR","DORIAN","PHRYGIAN","LYDIAN",
    "MIXOLYDIAN","LOCRIAN","MAJOR PENTA","MINOR PENTA","BLUES","WHOLE TONE","SPANISH","HIRAJOSHI"};
static float clamp(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
static float wrap(float x) { return x - floorf(x); }
static float attack_seconds(float p) { return .002f * powf(1000.f, p); }
static float decay_seconds(float p) { return .015f * powf(200.f, p); }
static float release_seconds(float p) { return .015f * powf(400.f, p); }
static float cutoff_hz(float p) { return 70.f * powf(200.f, p); }
float bt_cutoff(const float *p) { return cutoff_hz(p[CUTOFF]); }
/* It rose with the volume, fell to nothing, and went on falling as fast after the key was released. */
void bt_fenv_usual(float *p) {
    p[FENV_ATTACK]=p[ATTACK];p[FENV_SUSTAIN]=0;p[FENV_RELEASE]=p[FENV_DECAY]*(logf(200)/logf(400));
}
float bt_tuning(const float *p) { return 430+bt_choice(TUNING,p[TUNING]); }
/* What the voices add up of the input, band and low outputs of their filter; k is its damping. The band is as loud as the
   others: at its peak it follows the resonance less than they do. */
static float damping(float resonance) { return 2-1.8f*resonance; }
static void filter_mix(int kind,float k,float *m) {
    m[0]=kind==HIGH_PASS||kind==NOTCH_PASS;m[1]=kind==BAND_PASS?sqrtf(2*k):m[0]?-k:0;m[2]=kind==LOW_PASS?1:kind==HIGH_PASS?-1:0;
}
float bt_filter_response(const float *p,float ratio) {
    float k=damping(p[RESONANCE]),m[3],a=1-ratio*ratio,b=k*ratio,den=a*a+b*b;filter_mix(bt_choice(FILTER_KIND,p[FILTER_KIND]),k,m);
    float re=m[0]*den+m[1]*ratio*b+m[2]*a,im=m[1]*ratio*a-m[2]*b; /* over den */
    return 10*log10f((re*re+im*im)/(den*den)+1e-9f);
}
/* -1 left, 1 right. What is on the other side moves over instead of getting lost; the loudness stays the same.
   The two middle positions of a MIDI knob are both the centre, where nothing is touched. */
static float pan_side(float p) { float x=2*p-1;return fabsf(x)<.01f?0:x; }
static void pan_gains(float x,float *g) {
    float over=sinf(fabsf(x)*PI/2),same=1/sqrtf(1+over),less=cosf(fabsf(x)*PI/2)*same;
    g[0]=x>0?less:same;g[1]=x<0?over*same:0;g[2]=x>0?over*same:0;g[3]=x<0?less:same;
}
static float glide_seconds(float p) { return .005f * powf(200.f, p); }

/* LFO in time with the tempo: length of a cycle in quarter notes, slow to fast. */
static const float division_beats[BT_DIVISIONS]={16,8,4,3,2,1.5f,4/3.f,1,.75f,2/3.f,.5f,.375f,1/3.f,.25f,1/6.f,.125f};
static const char *division_names[BT_DIVISIONS]={"4 BARS","2 BARS","1 BAR","1/2.","1/2","1/4.","1/2T","1/4","1/8.","1/4T","1/8","1/16.","1/8T","1/16","1/16T","1/32"};
/* The same for the echo, short to long. */
#define ECHOES 12
static const int echo_division[ECHOES]={THIRTYSECOND,SIXTEENTH_T,SIXTEENTH,EIGHTH_T,SIXTEENTH_D,EIGHTH,QUARTER_T,EIGHTH_D,QUARTER,HALF_T,QUARTER_D,HALF};
static int echo_step(float p) {return (int)roundf(clamp(p,0,1)*(ECHOES-1));}
static float beat_seconds(const float *p) {return 60.f/(40+bt_choice(ARP_BPM,p[ARP_BPM]));}
static float echo_seconds(const float *p,float most) { /* one that is too long for the memory is halved: still in time */
    if(!bt_choice(ECHO_SYNC,p[ECHO_SYNC]))return .07f+p[ECHO_TIME]*.7f;
    float t=division_beats[echo_division[echo_step(p[ECHO_TIME])]]*beat_seconds(p);while(t>most)t/=2;
    return t;
}
static int division(float rate) {return (int)roundf(clamp(rate,0,1)*(BT_DIVISIONS-1));}
static const int rate_param[2]={LFO_RATE,LFO2_RATE},sync_param[2]={LFO_SYNC,LFO2_SYNC},dest_param[2]={LFO_DEST,LFO2_DEST},
    depth_param[2]={LFO_DEPTH,LFO2_DEPTH},shape_param[2]={LFO_SHAPE,LFO2_SHAPE},side_param[2]={LFO_SIDE,LFO2_SIDE};
void bt_lfo_write(float *p,int k,const BTLfo *o) {
    p[rate_param[k]]=o->rate;p[sync_param[k]]=(float)o->sync;p[depth_param[k]]=o->depth;p[dest_param[k]]=bt_lfo_dest(o->to);
    p[shape_param[k]]=bt_lfo_shape(o->shape);p[side_param[k]]=o->side/(float)(BT_SIDES-1);
}
/* Fifths, as when there were six shapes; the two in between have values nobody could choose. */
float bt_lfo_shape(int choice) {return choice<SIDECHAIN?choice/5.f:choice==SIDECHAIN?.68f:choice==SIDECHAIN_FAST?.72f:(choice-2)/5.f;}
float bt_lfo_curve(const float *p,int k,float phase,float from,float to) {
    float x=0;
    switch(bt_choice(shape_param[k],p[shape_param[k]])) {
    case SINE:x=sinf(2*PI*phase);break;
    case TRIANGLE:x=phase<.25f?4*phase:phase<.75f?2-4*phase:4*phase-4;break;
    case SAW:x=2*phase-1;break;
    case SQUARE:x=phase<.5f?1:-1;break;
    case SIDECHAIN:case SIDECHAIN_FAST: { /* down at once on the beat, back up along a curve, then still; one side only */
        int side=bt_choice(side_param[k],p[side_param[k]]);
        float t=fminf(phase/(bt_choice(shape_param[k],p[shape_param[k]])==SIDECHAIN?.8f:.35f),1),down=1-t*t*(3-2*t);
        return side==FLIPPED||side==UPWARD?down:-down;
    }
    case RANDOM:x=to;break;
    case DRIFT:x=from+(to-from)*phase*phase*(3-2*phase);break;
    }
    switch(bt_choice(side_param[k],p[side_param[k]])) {
    case FLIPPED:return -x;
    case UPWARD:return .5f+.5f*x;
    case DOWNWARD:return -.5f-.5f*x;
    }
    return x;
}
/* A new cycle draws the next random value; restarting one does the same. */
static void lfo_cycle(BTSynth *s,int k) {
    s->lfo_seed=s->lfo_seed*1664525u+1013904223u;
    s->lfo_from[k]=s->lfo_to[k];s->lfo_to[k]=(s->lfo_seed>>8)/8388607.5f-1;
}
float bt_lfo_hz(const float *p,int k) {
    if(bt_choice(sync_param[k],p[sync_param[k]]))return (40+bt_choice(ARP_BPM,p[ARP_BPM]))/60.f/division_beats[division(p[rate_param[k]])];
    return .05f*powf(240.f,p[rate_param[k]]);
}
static const int takes[BT_DESTINATIONS]={3,1,2,3};
/* Places on a grid of twentieths. The multiples of four were the only ones up to 0.10; ten had another meaning up to 0.7. */
static const int place[BT_DESTINATIONS]={0,4,8,12,16,20, 17, 18, 1, 2,3,5,6,7, 9,11,13,14,15};
float bt_lfo_dest(int choice) {return place[choice]/20.f;}
int bt_lfo_wt(const float *p,int k) {return takes[bt_choice(dest_param[k],p[dest_param[k]])];}
int bt_lfo_free(const float *p,int k,int choice) {return choice>=TO_EQ_HZ||!(takes[choice]&bt_lfo_wt(p,1-k));}
int bt_lfo_idle(const float *p,int choice) {
    if(choice<TO_EQ_HZ)return 0;
    int param=EQ_BAND+BT_EQ_VALUES*((choice-TO_EQ_HZ)%BT_EQ_BANDS),shape=bt_choice(param,p[param]);
    return shape==EQ_OFF?1:choice>=TO_EQ_DB&&shape>EQ_HIGH_SHELF?2:0;
}
float bt_lfo_reach(const float *p,int k) {
    int now=bt_choice(dest_param[k],p[dest_param[k]]),before=0,all=0;
    for(int i=0;i<BT_DESTINATIONS;i++)if(bt_lfo_free(p,k,i)){all++;before+=i<now;}
    return fminf(1,before/(float)(all-1));
}
void bt_lfo_settle(BTSynth *s,int k) {
    int now=bt_choice(dest_param[k],s->p[dest_param[k]]);
    for(int far=0;far<BT_DESTINATIONS;far++)for(int side=1;side>=-1;side-=2) {
        int at=now+far*side;
        if(at>=0&&at<BT_DESTINATIONS&&bt_lfo_free(s->p,k,at)){s->p[dest_param[k]]=bt_lfo_dest(at);return;}
    }
}
int bt_steps(int param) {
    if(param==LFO_SHAPE||param==LFO2_SHAPE)return BT_SHAPES-1;
    if(param==LFO_SIDE||param==LFO2_SIDE)return BT_SIDES-1;
    if(param>=PAD_KIND&&param<=PAD_KIND_LAST)return BT_KINDS-1;
    if(param>=PAD_TURN&&param<=PAD_TURN_LAST)return 2*BT_TURNS+1;
    if(param>=EQ_BAND&&param<=EQ_BAND_LAST)return (const int[]){EQ_SHAPES-1,120,72,43}[(param-EQ_BAND)%BT_EQ_VALUES];
    switch(param) {
    case UNISON:return 2;
    case FILTER_KIND:return BT_FILTERS-1;
    case EQ_LEVEL:return 48;
    case SHUFFLE:return 25;
    case TUNING:return 20;
    case PAD_NEAR:return 1;
    case LFO_DEST:case LFO2_DEST:return BT_DESTINATIONS-1;
    case MIDI_CHANNEL:return 16;
    case TRANSPOSE:return 48;
    case TABLE_A:case TABLE_B:return BT_ENTRIES-1;
    case PAD_ROOT:return 11;
    case ARP_MODE:case ARP_RATE:return 6;
    case ARP_BPM:return 200;
    case ARP_OCTAVES:return 3;
    case ARP_HOLD:return 1;
    case PAD_INPUT:return 17;
    case PAD_SCALE:return 15;
    case PAD_OCTAVE:return 7;
    case PAD_BASE:return 127;
    case PAD_FIXED:return 1;
    case PAD_VELOCITY:return 126;
    case PAD_CHORD:return 8;
    case LFO_SYNC:case LFO2_SYNC:return 1;
    case SEQ_ON:case SEQ_FOLLOW:case SEQ_AGAIN:case EQ_ON:case ECHO_SYNC:return 1;
    case DRIVE_KIND:return DRIVE_KINDS-1;
    }
    return 0;
}
int bt_choice(int param,float p) {
    if(param==LFO_DEST||param==LFO2_DEST) {
        int at=(int)roundf(clamp(p,0,1)*20);
        for(int i=0;i<BT_DESTINATIONS;i++)if(place[i]==at)return i;
        return (int)roundf(clamp(p,0,1)*5);
    }
    if(param==LFO_SHAPE||param==LFO2_SHAPE) {
        if(p>.66f&&p<.74f)return p<.7f?SIDECHAIN:SIDECHAIN_FAST;
        int old=(int)roundf(clamp(p,0,1)*5);return old<SIDECHAIN?old:old+2;
    }
    int choice=(int)roundf(clamp(p,0,1)*bt_steps(param));
    return (param==TABLE_A||param==TABLE_B)&&choice>=bt_library_count()?bt_library_count()-1:choice;
}
static float voice_base(float semi) {
    return 440.f*exp2f((semi-69)/12.f);
}
static void throw_reset(BTThrow *t) {t->echo=0;t->valid=0;t->sweep=0;memset(t->thin,0,sizeof(t->thin));}
void bt_panic(BTSynth *s) {
    memset(s->voice, 0, sizeof(s->voice));
    s->delay_valid=s->chorus_valid=s->quiet=0;s->stack_count=0;throw_reset(&s->thrown);
    memset(s->pedal, 0, sizeof(s->pedal));
    s->peak = 0;s->snap=1;
    memset(s->last,0,sizeof(s->last));memset(s->tail,0,sizeof(s->tail));
    bt_drive_reset(&s->effects);bt_eq_reset(&s->effects);s->reverb.valid=0;
}
void bt_init(BTSynth *s, int rate) {
    memset(s, 0, sizeof(*s));
    s->sample_rate = rate;
    bt_tables(s);
    for(int c=0;c<16;c++) s->channel_volume[c]=s->expression[c]=1;
    s->p[TRANSPOSE]=.5f;
    s->p[ARP_BPM]=80/200.f;s->p[ARP_RATE]=4/6.f;s->p[ARP_GATE]=.5f;s->p[SEQ_GATE]=.8f;s->p[TUNING]=.5f;
    s->p[PAD_INPUT]=10/17.f;s->p[PAD_SCALE]=2/15.f;s->p[PAD_OCTAVE]=3/7.f;s->p[PAD_BASE]=36/127.f;s->p[PAD_VELOCITY]=99/126.f;
    s->octave=log2f(1000);s->lfo_seed=1980;for(int k=0;k<2;k++)lfo_cycle(s,k);
    bt_preset(s,0);
}
static void frame_pair(const BTSynth *s,int bank,int mip,float position,const float **a,const float **b,float *blend) {
    position=clamp(position,0,1)*(BT_FRAMES-1);
    int frame=(int)position,next=frame<BT_FRAMES-1?frame+1:frame;
    *a=s->table[bank][frame]+bt_mip_offset[mip];*b=s->table[bank][next]+bt_mip_offset[mip];*blend=position-frame;
}
float bt_wave(const BTSynth *s,int bank,int mip,float position,float phase) {
    const float *a,*b;float blend;frame_pair(s,bank,mip,position,&a,&b,&blend);
    float x=wrap(phase)*(1<<bt_mip_bits[mip]);int i=(int)x;float t=x-i;
    float u=a[i]+(a[i+1]-a[i])*t,v=b[i]+(b[i+1]-b[i])*t;
    return u+(v-u)*blend;
}
void bt_set(BTSynth *s,int param,float normalized) {
    if(param<0||param>=BT_PARAMS||!isfinite(normalized)) return;
    s->p[param]=clamp(normalized,0,1);
    if(param==MIDI_CHANNEL)bt_panic(s);
    if(param==ARP_MODE&&bt_choice(param,normalized))s->p[SEQ_ON]=0;
    if(param==SEQ_ON&&bt_choice(param,normalized))s->p[ARP_MODE]=0;
}
void bt_adjust(BTSynth *s,int param,int direction) {
    if(param<0||param>=BT_PARAMS)return;
    int steps=bt_steps(param),echo=bt_choice(ECHO_SYNC,s->p[ECHO_SYNC]);
    if(param==ECHO_SYNC) { /* the time stays as close as possible to what it was */
        float now=echo_seconds(s->p,1e9f);if((direction>0)==echo)return;
        s->p[ECHO_SYNC]=!echo;
        if(echo)s->p[ECHO_TIME]=clamp((now-.07f)/.7f,0,1);
        else {
            int near=0;float best=1e9f;
            for(int i=0;i<ECHOES;i++){float far=fabsf(logf(division_beats[echo_division[i]]*beat_seconds(s->p)/now));if(far<best){best=far;near=i;}}
            s->p[ECHO_TIME]=near/(float)(ECHOES-1);
        }
        return;
    }
    if(param==ECHO_TIME&&echo){bt_set(s,param,(echo_step(s->p[param])+(direction>0?1:-1))/(float)(ECHOES-1));return;}
    for(int k=0;k<2;k++) {
        int rate=rate_param[k],sync=sync_param[k],synced=bt_choice(sync,s->p[sync]);
        if(param==sync) { /* the speed stays as close as possible to what it was */
            int on=direction>0;float hz=bt_lfo_hz(s->p,k);
            if(on==synced)return;
            float value=clamp(logf(hz/.05f)/logf(240.f),0,1);
            if(on) {
                float beat=(40+bt_choice(ARP_BPM,s->p[ARP_BPM]))/60.f,best=1e9f;int near=0;
                for(int i=0;i<BT_DIVISIONS;i++){float far=fabsf(logf(beat/division_beats[i]/hz));if(far<best){best=far;near=i;}}
                value=near/(float)(BT_DIVISIONS-1);
            }
            s->p[rate]=value;s->p[sync]=on;return;
        }
        if(param==rate&&synced){bt_set(s,param,(division(s->p[rate])+(direction>0?1:-1))/(float)(BT_DIVISIONS-1));return;}
        if(param==dest_param[k]) { /* skips what the other LFO holds */
            int side=direction>0?1:-1;
            for(int at=bt_choice(param,s->p[param])+side;at>=0&&at<BT_DESTINATIONS;at+=side)
                if(bt_lfo_free(s->p,k,at)){s->p[param]=bt_lfo_dest(at);return;}
            return;
        }
    }
    if(param==LFO_SHAPE||param==LFO2_SHAPE) {
        int at=bt_choice(param,s->p[param])+(direction>0?1:-1);
        if(at>=0&&at<BT_SHAPES)bt_set(s,param,bt_lfo_shape(at));
        return;
    }
    bt_set(s,param,steps?(bt_choice(param,s->p[param])+direction)/(float)steps:s->p[param]+direction*.02f);
}
static void voice_start(BTSynth *s,BTVoice *v,int channel,int note,int velocity) {
    memset(v,0,sizeof(*v));
    v->active=v->key=v->fresh=v->rising=1;v->note=note;v->channel=channel;v->age=++s->clock;
    v->velocity=velocity/127.f;v->semi=v->target=note;v->base=voice_base(note);
    v->pan=((note%7)/6.f-.5f)*.65f;
    v->next=s->neighbour[note][0];v->previous=s->neighbour[note][1];v->pad=s->source[note];
    v->noise=0x9e3779b9u^(uint32_t)(note+v->age*17);
    for(int i=0;i<BT_EXTRAS;i++)v->phase_x[i]=v->noise*(uint32_t)(2*i+3);
}
/* The slide of a pad: a straight line that lasts exactly what it says. */
static void slide(BTSynth *s,BTVoice *v,float from,float seconds) {
    v->slide=seconds;v->rate=0;
    if(seconds<=0||from==v->target)return;
    v->semi=from;v->base=voice_base(from);v->rate=(v->target-from)/(seconds*s->sample_rate);
}
static void fade_voice(BTSynth *s,BTVoice *v) { /* do not cut */
    s->tail[0]+=v->out*v->left;s->tail[1]+=v->out*v->right;v->active=0;
}
int bt_steal(BTSynth *s,int released) {
    BTVoice *old=NULL;
    for(int i=0;i<BT_VOICES;i++){BTVoice *v=&s->voice[i];if(v->active&&(!released||v->stage==3)&&(!old||v->age<old->age))old=v;}
    if(old)fade_voice(s,old);
    return old!=NULL;
}
void bt_owner_on(BTSynth *s,int channel,int note,int velocity,int owner) {
    BTPadNote pad=s->pad;memset(&s->pad,0,sizeof(s->pad));
    if(channel<0||channel>15||note<0||note>127) return;
    if(!velocity) { bt_owner_off(s,channel,note,owner);return; }
    s->last_note=note;
    if(!bt_active(s))for(int k=0;k<2;k++)if(bt_choice(sync_param[k],s->p[sync_param[k]])){s->lfo_phase[k]=0;lfo_cycle(s,k);} /* a phrase starts on the beat */
    int mono=s->p[GLIDE]>0;s->neighbour[note][0]=pad.next;s->neighbour[note][1]=pad.previous;s->source[note]=pad.pad;
    if(mono&&owner!=2) { /* one voice, last note wins, legato notes slide */
        int n=0;for(int i=0;i<s->stack_count;i++)if(s->stack[i]!=note)s->stack[n++]=s->stack[i];
        if(n==16){memmove(s->stack,s->stack+1,15*sizeof(int));n=15;}
        s->stack[n++]=note;s->stack_count=n;
        BTVoice *v=&s->voice[0];
        for(int i=1;i<BT_VOICES;i++)if(s->voice[i].active&&s->voice[i].owner!=2){s->voice[i].key=0;s->voice[i].stage=3;}
        if(!v->active){voice_start(s,v,channel,note,velocity);v->owner=owner;slide(s,v,pad.from,pad.slide);return;}
        int legato=v->key&&n>1;v->target=note;v->next=pad.next;v->previous=pad.previous;v->pad=pad.pad;v->channel=channel;v->note=note;v->owner=owner;
        if(!v->key||n==1){v->semi=note;v->base=voice_base(note);v->stage=0;v->rising=1;v->velocity=velocity/127.f;}
        slide(s,v,legato?v->semi:pad.from,pad.slide);
        v->key=1;return;
    }
    int chosen=-1,score=-1;uint64_t oldest=UINT64_MAX;
    for(int i=mono;i<BT_VOICES;i++) { /* voice 0 belongs to the mono line; free voice, else the oldest released, else the oldest */
        int now=!s->voice[i].active?2:s->voice[i].stage==3;
        if(now>score||(now==score&&s->voice[i].age<oldest)){score=now;oldest=s->voice[i].age;chosen=i;}
    }
    BTVoice *v=&s->voice[chosen];
    if(v->active)fade_voice(s,v); /* stolen */
    voice_start(s,v,channel,note,velocity);v->owner=owner;slide(s,v,pad.from,pad.slide);
}
void bt_note_on(BTSynth *s,int channel,int note,int velocity) {bt_owner_on(s,channel,note,velocity,0);}
void bt_owner_off(BTSynth *s,int channel,int note,int owner) {
    int n=0;for(int i=0;i<s->stack_count;i++)if(owner==2||s->stack[i]!=note)s->stack[n++]=s->stack[i];
    int was_held=n!=s->stack_count;s->stack_count=n;
    if(was_held&&n&&s->p[GLIDE]>0&&s->voice[0].note==note&&s->voice[0].key) {
        BTVoice *v=&s->voice[0];v->note=s->stack[n-1];v->target=s->stack[n-1];
        v->next=s->neighbour[v->note][0];v->previous=s->neighbour[v->note][1];v->pad=s->source[v->note];slide(s,v,v->semi,v->slide);return;
    }
    for(int i=0;i<BT_VOICES;i++) {
        BTVoice *v=&s->voice[i];
        if(v->active&&v->channel==channel&&v->note==note&&v->key&&(v->owner==owner||was_held)) {
            v->key=0;if(!s->pedal[channel]) v->stage=3;
        }
    }
}
void bt_note_off(BTSynth *s,int channel,int note) {bt_owner_off(s,channel,note,0);}
/* A pad lets go of a note that a key still holds: only the voice the pad started ends. A mono sound has one voice for both. */
void bt_pad_off(BTSynth *s,int channel,int note,int pad) {
    if(s->p[GLIDE]>0)return;
    for(int i=0;i<BT_VOICES;i++) {
        BTVoice *v=&s->voice[i];
        if(v->active&&v->key&&!v->owner&&v->pad==pad&&v->channel==channel&&v->note==note){v->key=0;if(!s->pedal[channel])v->stage=3;}
    }
}
static void pedal(BTSynth *s,int c,int down) {
    s->pedal[c]=down;
    if(!down) for(int i=0;i<BT_VOICES;i++)
        if(s->voice[i].channel==c&&!s->voice[i].key) s->voice[i].stage=3;
}
void bt_midi(BTSynth *s,uint8_t status,uint8_t a,uint8_t b) {
    if(status==0xff){bt_panic(s);return;}
    int c=status&15, selected=bt_choice(MIDI_CHANNEL,s->p[MIDI_CHANNEL]);
    if(selected&&c!=selected-1)return;
    switch(status&0xf0) {
    case 0x80:bt_note_off(s,c,a);break;
    case 0x90:bt_note_on(s,c,a,b);break;
    case 0xe0:s->bend[c]=((a|(b<<7))-8192)/8192.f;break;
    case 0xc0:bt_preset(s,a%bt_preset_count());break;
    case 0xb0:
        if(a==1)s->mod[c]=b/127.f;
        else if(a==7)s->channel_volume[c]=b/127.f;
        else if(a==11)s->expression[c]=b/127.f;
        else if(a==64)pedal(s,c,b>=64);
        else if(a==120) {for(int i=0;i<BT_VOICES;i++)if(s->voice[i].channel==c)s->voice[i].active=0;s->stack_count=0;}
        else if(a==121) {pedal(s,c,0);s->bend[c]=s->mod[c]=0;s->channel_volume[c]=s->expression[c]=1;}
        else if(a==123) {s->stack_count=0;for(int n=0;n<128;n++)bt_note_off(s,c,n);}
        break;
    }
}
int bt_active(const BTSynth *s) {int n=0;for(int i=0;i<BT_VOICES;i++)n+=s->voice[i].active;return n;}

/* ---- rendering: everything slower than audio is computed once per 16 samples ---- */
static float sine_at(const BTSynth *s,float phase) {
    float x=phase*BT_SINE;int i=(int)x;return s->sine[i]+(s->sine[i+1]-s->sine[i])*(x-i);
}
/* Position and gain move sample by sample, across frame boundaries when needed. */
static uint32_t oscillator(float *restrict out,const BTSynth *s,int bank,int mip,float from,float to,
                           uint32_t phase,uint32_t step,float gain,float gain_to,int n) {
    int bits=bt_mip_bits[mip],shift=32-bits;
    float q=clamp(from,0,1)*(BT_FRAMES-1),slope=(clamp(to,0,1)*(BT_FRAMES-1)-q)/n,dg=(gain_to-gain)/n;
    for(int i=0;i<n;) {
        int frame=(int)q,count=n-i;
        if(frame>BT_FRAMES-2)frame=BT_FRAMES-2;
        if(slope<0&&q==frame&&frame>0)frame--;
        if(slope!=0) {
            float left=slope>0?(frame+1-q)/slope:(frame-q)/slope;
            if(left<count){count=(int)ceilf(left);if(count<1)count=1;}
        }
        const float *a=s->table[bank][frame]+bt_mip_offset[mip],*b=s->table[bank][frame+1]+bt_mip_offset[mip];
        float blend=q-frame;
        for(int end=i+count;i<end;i++,phase+=step) {
            uint32_t at=phase>>shift;float t=(float)(phase<<bits)*(1/CYCLE);
            float u=a[at]+(a[at+1]-a[at])*t,v=b[at]+(b[at+1]-b[at])*t;
            out[i]+=gain*(u+(v-u)*blend);blend+=slope;gain+=dg;
        }
        q=clamp(q+slope*count,0,BT_FRAMES-1);
    }
    return phase;
}
/* The same for the oscillators of a unison, which share table, position and gain: one pass adds them in the order they had. */
static inline __attribute__((always_inline)) void oscillators(float *restrict out,const BTSynth *s,int bank,int mip,float from,float to,
                           uint32_t *restrict phases,const uint32_t *restrict steps,const int k,float gain,float gain_to,int n) {
    int bits=bt_mip_bits[mip],shift=32-bits;uint32_t phase[1+BT_EXTRAS],step[1+BT_EXTRAS];
    for(int j=0;j<k;j++){phase[j]=phases[j];step[j]=steps[j];}
    float q=clamp(from,0,1)*(BT_FRAMES-1),slope=(clamp(to,0,1)*(BT_FRAMES-1)-q)/n,dg=(gain_to-gain)/n;
    for(int i=0;i<n;) {
        int frame=(int)q,count=n-i;
        if(frame>BT_FRAMES-2)frame=BT_FRAMES-2;
        if(slope<0&&q==frame&&frame>0)frame--;
        if(slope!=0) {
            float left=slope>0?(frame+1-q)/slope:(frame-q)/slope;
            if(left<count){count=(int)ceilf(left);if(count<1)count=1;}
        }
        const float *a=s->table[bank][frame]+bt_mip_offset[mip],*b=s->table[bank][frame+1]+bt_mip_offset[mip];
        float blend=q-frame;
        for(int end=i+count;i<end;i++) {
            float sum=out[i];
            for(int j=0;j<k;j++) {
                uint32_t at=phase[j]>>shift;float t=(float)(phase[j]<<bits)*(1/CYCLE);phase[j]+=step[j];
                float u=a[at]+(a[at+1]-a[at])*t,v=b[at]+(b[at+1]-b[at])*t;
                sum+=gain*(u+(v-u)*blend);
            }
            out[i]=sum;blend+=slope;gain+=dg;
        }
        q=clamp(q+slope*count,0,BT_FRAMES-1);
    }
    for(int j=0;j<k;j++)phases[j]=phase[j];
}
static void oscillators3(float *restrict out,const BTSynth *s,int bank,int mip,float from,float to,uint32_t *phases,const uint32_t *steps,float gain,float gain_to,int n) {
    oscillators(out,s,bank,mip,from,to,phases,steps,3,gain,gain_to,n);
}
static void oscillators5(float *restrict out,const BTSynth *s,int bank,int mip,float from,float to,uint32_t *phases,const uint32_t *steps,float gain,float gain_to,int n) {
    oscillators(out,s,bank,mip,from,to,phases,steps,5,gain,gain_to,n);
}
static uint32_t sub_oscillator(float *restrict out,const float *sine,uint32_t phase,uint32_t step,float gain,float gain_to,int n) {
    float dg=(gain_to-gain)/n;
    for(int i=0;i<n;i++,phase+=step,gain+=dg) {
        uint32_t at=phase>>21;float t=(float)(phase<<11)*(1/CYCLE);
        out[i]+=gain*(sine[at]+(sine[at+1]-sine[at])*t);
    }
    return phase;
}
static float tap(const float *buffer,unsigned write,float delay,unsigned mask) {
    unsigned whole=(unsigned)delay;float t=delay-whole;
    float near=buffer[(write-whole)&mask],far=buffer[(write-whole-1)&mask];
    return near+(far-near)*t;
}
typedef struct {
    float attack,decay,release,fattack,fdecay,frelease,glide,lfo[2],tune,inv_sr,pitch,main_gain,mix[3],mix_step[3];int plain; /* plain: the filter is a low pass, and stays one */
    int destination[2],moves[2],extras,bank_a,bank_b;const float *was; /* smoothed values one block ago */
} Control;
static void render_voice(BTSynth *s,BTVoice *v,const Control *c,float *left,float *right,int n) {
    const float *p=s->now,*was=c->was;float sustain=p[SUSTAIN];
    switch(v->stage) {
    case 0:v->env+=(1-v->env)*c->attack;if(v->env>.999f)v->stage=1;break;
    case 1:v->env+=(sustain-v->env)*c->decay;if(fabsf(v->env-sustain)<.001f)v->stage=2;break;
    case 2:v->env=sustain;break;
    default:v->env*=c->release;
    }
    if(v->stage==3){v->fenv*=c->frelease;v->rising=0;}
    else if(v->rising){v->fenv+=(1-v->fenv)*c->fattack;if(v->fenv>.999f){v->fenv=1;v->rising=0;}}
    else v->fenv+=(p[FENV_SUSTAIN]-v->fenv)*c->fdecay;
    int finished=v->stage>=1&&v->env<SILENT;if(finished)v->env=0;
    if(v->semi!=v->target) {
        if(v->rate!=0){v->semi+=v->rate*n;if((v->target-v->semi)*v->rate<=0){v->semi=v->target;v->rate=0;}}
        else v->semi+=(v->target-v->semi)*c->glide;
        if(fabsf(v->semi-v->target)<.005f)v->semi=v->target;
        v->base=voice_base(v->semi);
    }
    float touch=s->touch_now[1]; /* to the left it takes the LFO of the preset away, to the right it adds */
    float lfo[2]={c->lfo[0]*(p[LFO_DEPTH]*(1+fminf(touch,0))+(s->mod[v->channel]+fmaxf(touch,0))*.5f),c->lfo[1]*p[LFO2_DEPTH]};
    float shift_a=0,shift_b=0,open=0,vibrato=0;
    for(int k=0;k<2;k++) {
        if(c->moves[k]&1)shift_a+=lfo[k]*.3f;
        if(c->moves[k]&2)shift_b+=lfo[k]*(c->destination[k]==TO_OPPOSITE?-.3f:.3f);
        if(c->destination[k]==TO_FILTER)open+=lfo[k]*2;
        if(c->destination[k]==TO_PITCH)vibrato+=lfo[k]*.015f;
    }
    float bend=s->bend[v->channel]*2+s->touch_now[0]+(s->touch_now[2]>0?s->touch_now[2]*v->next:-s->touch_now[2]*v->previous),inc=v->base*c->pitch;
    if(bend!=0)inc*=exp2f(bend*(1/12.f));
    if(vibrato!=0)inc*=1+vibrato;
    inc=clamp(inc,0,.45f);
    int mip=0;while(mip<BT_MIPS-1&&(256>>mip)*inc*c->tune>.45f)mip++;
    float at_a=clamp(p[WT_A]+shift_a,0,1),at_b=clamp(p[WT_B]+shift_b,0,1);
    if(v->fresh){v->position_a=at_a;v->position_b=at_b;}
    float up=clamp(inc*c->tune,0,.49f)*CYCLE,down=inc/c->tune*CYCLE,centre=inc*CYCLE;

    float x[BT_BLOCK]={0},gain_a=(1-p[MIX_B])*c->main_gain,old_a=(1-was[MIX_B])*c->main_gain;
    if(gain_a>.0001f||old_a>.0001f) {
        if(!c->extras)v->phase_a=oscillator(x,s,c->bank_a,mip,v->position_a,at_a,v->phase_a,(uint32_t)down,old_a,gain_a,n);
        else {
            static const float spread[BT_EXTRAS]={.55f,-.38f,1.65f,-1.5f};
            uint32_t phase[1+BT_EXTRAS]={v->phase_a},step[1+BT_EXTRAS]={(uint32_t)down};
            for(int i=0;i<c->extras;i++){phase[1+i]=v->phase_x[i];step[1+i]=(uint32_t)(centre*(1+spread[i]*(c->tune-1)));}
            if(c->extras==2)oscillators3(x,s,c->bank_a,mip,v->position_a,at_a,phase,step,old_a,gain_a,n);
            else oscillators5(x,s,c->bank_a,mip,v->position_a,at_a,phase,step,old_a,gain_a,n);
            v->phase_a=phase[0];for(int i=0;i<c->extras;i++)v->phase_x[i]=phase[1+i];
        }
    }
    if(p[MIX_B]>.0001f||was[MIX_B]>.0001f)
        v->phase_b=oscillator(x,s,c->bank_b,mip,v->position_b,at_b,v->phase_b,(uint32_t)up,was[MIX_B],p[MIX_B],n);
    v->position_a=at_a;v->position_b=at_b;
    if(p[SUB]>0||was[SUB]>0)v->phase_sub=sub_oscillator(x,s->sine,v->phase_sub,(uint32_t)(centre*.5f),was[SUB],p[SUB],n);
    if(p[NOISE]>0) {
        uint32_t r=v->noise;float level=p[NOISE]*.4f;
        for(int i=0;i<n;i++){r^=r<<13;r^=r>>17;r^=r<<5;x[i]+=((r>>8)*(1/8388608.f)-1)*level;}
        v->noise=r;
    }
    float swell=v->pad?s->touch_now[3]:0; /* the pads only: up to 5 dB louder and two octaves more open, down to silence */
    float octave=s->octave+(p[FENV_AMOUNT]-.5f)*10*v->fenv+open+swell*2;
    float a1=v->a1,a2=v->a2,a3=v->a3,d1=0,d2=0,d3=0;
    if(v->fresh||fabsf(octave-v->octave)>.0005f||fabsf(p[RESONANCE]-v->resonance)>.0005f) {
        float g=tanf(PI*clamp(exp2f(octave)*c->inv_sr,.0004f,.375f)),k=damping(p[RESONANCE]);
        float n1=1/(1+g*(g+k)),n2=g*n1,n3=g*n2;
        v->octave=octave;v->resonance=p[RESONANCE];v->a1=n1;v->a2=n2;v->a3=n3;
        if(v->fresh){a1=n1;a2=n2;a3=n3;}
        else {d1=(n1-a1)/n;d2=(n2-a2)/n;d3=(n3-a3)/n;}
    }
    float level=v->env*(1-p[VELOCITY]+p[VELOCITY]*v->velocity*v->velocity)*.38f*
                s->channel_volume[v->channel]*s->expression[v->channel]*(swell<0?(1+swell)*(1+swell):1+swell*.8f);
    float pan=v->pan*p[WIDTH],to_left=level*(.5f-pan),to_right=level*(.5f+pan);
    float l=v->left,r=v->right,dl=(to_left-l)/n,dr=(to_right-r)/n,ic1=v->ic1,ic2=v->ic2,y=0;
    for(int i=0;i<n;i++) {
        a1+=d1;a2+=d2;a3+=d3;l+=dl;r+=dr;
        float v3=x[i]-ic2,v1=a1*ic1+a2*v3,v2=ic2+a2*ic1+a3*v3;
        ic1=2*v1-ic1;ic2=2*v2-ic2;
        y=c->plain?v2:v2*(c->mix[2]+c->mix_step[2]*i)+v1*(c->mix[1]+c->mix_step[1]*i)+x[i]*(c->mix[0]+c->mix_step[0]*i);
        left[i]+=y*l;right[i]+=y*r;
    }
    v->out=y;v->ic1=ic1;v->ic2=ic2;v->left=to_left;v->right=to_right;v->fresh=0;
    if(finished)v->active=0;
}
/* Stick to the left: the lows go, up to 500 Hz. The first bit of the way fades it in, so nothing steps. */
static void thin_out(BTThrow *t,float amount,float sr,float *const bus[2],int n) {
    if(amount<=0){memset(t->thin,0,sizeof(t->thin));return;}
    float g=tanf(PI*fminf(30*exp2f(4.1f*amount)/sr,.45f)),k=1.4f,a1=1/(1+g*(g+k)),a2=g*a1,a3=g*a2,wet=fminf(1,amount*8);
    for(int ch=0;ch<2;ch++) {
        float s1=t->thin[ch][0],s2=t->thin[ch][1],*x=bus[ch];
        for(int i=0;i<n;i++){float v3=x[i]-s2,v1=a1*s1+a2*v3,v2=s2+a2*s1+a3*v3;s1=2*v1-s1;s2=2*v2-s2;x[i]-=wet*(k*v1+v2);}
        t->thin[ch][0]=fabsf(s1)<1e-15f?0:s1;t->thin[ch][1]=fabsf(s2)<1e-15f?0:s2;
    }
}
/* Stick up: the sound goes into the delay, with the time of the preset; the repeats fade by themselves. Returns how loud they are. */
static float throw_echo(BTThrow *t,float from,float to,const float time[2],float side,const float *const in[2],float *const bus[2],int n) {
    if(to>0){if(!t->echo){t->echo=1;t->valid=0;}t->quiet=0;}
    if(!t->echo)return 0;
    float loud=0,slope=(to-from)/n,glide=(time[1]-time[0])/n;
    for(int ch=0;ch<2;ch++) {
        float *line=t->delay[ch],scale=ch?side:1;unsigned at=t->at,valid=t->valid;
        for(int i=0;i<n;i++,at++,valid++) {
            float d=(time[0]+glide*i)*scale,echo=valid>d+1?tap(line,at,d,BT_DELAY-1):0,y=in[ch][i]*(from+slope*i)+echo*.55f;
            line[at&(BT_DELAY-1)]=y;bus[ch][i]+=echo*.85f;loud=fmaxf(loud,fabsf(y));
        }
    }
    t->at+=n;if(t->valid<BT_DELAY)t->valid+=n;
    if(loud>=.00003f)t->quiet=0;
    else if((t->quiet+=n)>time[1]*1.13f+BT_BLOCK)t->echo=0;
    return loud;
}
static void render(BTSynth *s,float *out,int frames,int raw) {
    const float *p=s->p;float sr=(float)s->sample_rate;
    int synced=bt_choice(ECHO_SYNC,p[ECHO_SYNC]);float echo_seconds_now=echo_seconds(p,(BT_DELAY-64)/(1.13f*sr)),echo_delay=echo_seconds_now*sr;
    float echo_to=synced?(echo_seconds_now-.07f)/.7f:p[ECHO_TIME]; /* on the scale of the knob, even beyond its end */
    int active=bt_active(s),chorus_on=p[CHORUS]>0||s->now[CHORUS]>0,echo_on=p[ECHO_MIX]>0||s->now[ECHO_MIX]>0;
    int snapped=s->snap;
    if(s->snap){memcpy(s->now,p,sizeof(s->now));s->now[ECHO_TIME]=echo_to;s->echo_side=synced?1:1.13f;s->snap=0;chorus_on=p[CHORUS]>0;echo_on=p[ECHO_MIX]>0;}
    if(!active)memcpy(s->touch_now,s->touch,sizeof(s->touch)); /* a first note starts in tune, not sliding there */
    /* A library table that is still loading leaves the previous one playing. */
    int swapped=0;
    for(int i=0;i<2;i++){int at=s->slot_of[bt_choice(TABLE_A+i,p[TABLE_A+i])];if(at>=0&&at!=s->slot[i]){s->slot[i]=at;swapped=active;}}
    /* Nothing sounding and every tail faded: output silence without running any DSP. */
    unsigned tail=(unsigned)(echo_on||s->thrown.echo?echo_delay*1.13f:0)+BT_CHORUS;
    if(!active&&s->tail[0]==0&&s->tail[1]==0&&(s->quiet>tail||(!s->delay_valid&&!s->chorus_valid&&!s->thrown.echo&&!s->peak))) {
        memset(out,0,sizeof(float)*2*(size_t)frames);
        s->idle=1;s->peak=0;s->delay_valid=s->chorus_valid=0;s->snap=1;s->last[0]=s->last[1]=0;bt_drive_reset(&s->effects);bt_eq_reset(&s->effects);s->reverb.valid=0;s->reverb.wet=p[REVERB];throw_reset(&s->thrown);return;
    }
    int panned=!s->idle&&!snapped;s->idle=0; /* the first block starts where the sound is */
    chorus_on|=s->stick[1]<0||s->stick_now[1]<0||s->thrown.sweep>0;
    if(!chorus_on)s->chorus_valid=0;
    if(!echo_on)s->delay_valid=0;
    float attack=-6.9f/(attack_seconds(p[ATTACK])*sr),decay=-6.9f/(decay_seconds(p[DECAY])*sr);
    float release=-6.9f/(release_seconds(p[RELEASE])*sr),fdecay=-6.9f/(decay_seconds(p[FENV_DECAY])*sr);
    float fattack=-6.9f/(attack_seconds(p[FENV_ATTACK])*sr),frelease=-6.9f/(release_seconds(p[FENV_RELEASE])*sr);
    float glide=-4/(glide_seconds(p[GLIDE])*sr),lfo_rate[2]={bt_lfo_hz(p,0),bt_lfo_hz(p,1)};
    float cutoff=log2f(cutoff_hz(p[CUTOFF]));
    Control c={.tune=exp2f(p[DETUNE]*(24/1200.f)),.inv_sr=1/sr,.pitch=bt_tuning(p)/440/sr,.destination={bt_choice(LFO_DEST,p[LFO_DEST]),bt_choice(LFO2_DEST,p[LFO2_DEST])},
        .moves={bt_lfo_wt(p,0),bt_lfo_wt(p,1)&~bt_lfo_wt(p,0)},
        .extras=bt_choice(UNISON,p[UNISON])*2,.bank_a=s->slot[0],.bank_b=s->slot[1]};
    c.main_gain=1/sqrtf(1+c.extras);
    float was[BT_PARAMS],peak=0;int prepared=0;c.was=was;
    for(int done=0;done<frames;) {
        int n=frames-done<BT_BLOCK?frames-done:BT_BLOCK;
        if(n!=prepared) {
            prepared=n;c.attack=1-expf(attack*n);c.decay=1-expf(decay*n);
            c.release=expf(release*n);c.fattack=1-expf(fattack*n);c.fdecay=1-expf(fdecay*n);c.frelease=expf(frelease*n);c.glide=1-expf(glide*n);
        }
        for(int k=0;k<2;k++) { /* squares and steps settle in 3 ms: no clicks */
            s->lfo_phase[k]+=lfo_rate[k]*n/sr;if(s->lfo_phase[k]>=1){s->lfo_phase[k]=wrap(s->lfo_phase[k]);lfo_cycle(s,k);}
            s->lfo_now[k]+=(bt_lfo_curve(p,k,s->lfo_phase[k],s->lfo_from[k],s->lfo_to[k])-s->lfo_now[k])*.2f;c.lfo[k]=s->lfo_now[k];
        }
        s->octave+=(cutoff-s->octave)*.12f;
        memcpy(was,s->now,BT_FIRST_PERFORMANCE*sizeof(float));
        for(int i=0;i<BT_FIRST_PERFORMANCE;i++) { /* the echo time glides like a tape; the rest settles in 3 ms */
            float to=i==ECHO_TIME?echo_to:p[i],gap=to-s->now[i];s->now[i]=fabsf(gap)<.00002f?to:s->now[i]+gap*(i==ECHO_TIME?.004f:.12f);
        }
        {float gap=(synced?1:1.13f)-s->echo_side;s->echo_side=fabsf(gap)<.00002f?(synced?1:1.13f):s->echo_side+gap*.004f;}
        for(int k=0;k<3;k++) { /* the same for those that came later */
            const int i=(const int[]){LFO2_DEPTH,FENV_SUSTAIN,PAN}[k];float gap=p[i]-s->now[i];s->now[i]=fabsf(gap)<.00002f?p[i]:s->now[i]+gap*.12f;
        }
        const float held=s->stick_now[1];
        for(int i=0;i<2;i++){float gap=s->stick[i]-s->stick_now[i];s->stick_now[i]=fabsf(gap)<.0001f?s->stick[i]:s->stick_now[i]+gap*.06f;}
        for(int i=0;i<4;i++){float gap=s->touch[i]-s->touch_now[i];s->touch_now[i]=fabsf(gap)<.0001f?s->touch[i]:s->touch_now[i]+gap*.06f;}
        float want[3];filter_mix(bt_choice(FILTER_KIND,p[FILTER_KIND]),damping(s->now[RESONANCE]),want);c.plain=1;
        for(int i=0;i<3;i++) { /* another kind of filter comes in over 3 ms */
            float gap=want[i]-s->mix[i],to=!panned||fabsf(gap)<.0001f?want[i]:s->mix[i]+gap*.12f;if(!panned)s->mix[i]=to;
            c.mix[i]=s->mix[i];c.mix_step[i]=(to-s->mix[i])/n;s->mix[i]=to;c.plain&=c.mix[i]==(i==2)&&to==c.mix[i];
        }
        float bus[2][BT_BLOCK]={{0}};
        if(active)for(int i=0;i<BT_VOICES;i++)if(s->voice[i].active)render_voice(s,&s->voice[i],&c,bus[0],bus[1],n);
        const float *fx=p;float moved[BT_PARAMS],side=pan_side(s->now[PAN]),duck=0;
        if(c.destination[0]>=TO_PAN||c.destination[1]>=TO_PAN) { /* full depth: from side to side, silence or twice as loud, half of the drive, four octaves, 18 dB each way */
            float wheel=0;for(int i=0;i<16;i++)wheel=fmaxf(wheel,s->mod[i]);
            float depth[2]={s->now[LFO_DEPTH]*(1+fminf(s->touch_now[1],0))+(wheel+fmaxf(s->touch_now[1],0))*.5f,s->now[LFO2_DEPTH]};
            memcpy(moved,p,sizeof(moved));fx=moved;
            for(int k=0;k<2;k++) {
                if(c.destination[k]==TO_PAN)side=clamp(side+c.lfo[k]*depth[k],-1,1);
                if(c.destination[k]==TO_VOLUME)duck=clamp(duck+c.lfo[k]*depth[k],-1,1);
                int to=c.destination[k],param=to==TO_DRIVE?DRIVE:to<TO_EQ_DB?EQ_BAND+BT_EQ_VALUES*(to-TO_EQ_HZ)+1:EQ_BAND+BT_EQ_VALUES*(to-TO_EQ_DB)+2;
                if(to>=TO_DRIVE&&!bt_lfo_idle(p,to))moved[param]=clamp(moved[param]+c.lfo[k]*depth[k]*(to>=TO_EQ_HZ&&to<TO_EQ_DB?.4f:.5f),0,1);
            }
        }
        if(s->stick_now[0]>0){if(fx==p){memcpy(moved,p,sizeof(moved));fx=moved;}moved[DRIVE]=clamp(moved[DRIVE]+s->stick_now[0]*.7f,0,1);}
        bt_drive(&s->effects,fx,sr,bus[0],bus[1],n);
        bt_comp(&s->effects,p,sr,bus[0],bus[1],n);
        float *const sides[2]={bus[0],bus[1]};thin_out(&s->thrown,-s->stick_now[0],sr,sides,n);
        float loud=0;
        if(chorus_on) {
            float before=sine_at(s,s->chorus_phase),chorus_mix=was[CHORUS]*.6f,chorus_slope=(s->now[CHORUS]-was[CHORUS])*.6f/n;
            /* stick down: up to more than the knob gives; it waits for the line to have something in it, or it would come in with a step */
            float push=s->chorus_valid>.021f*sr?fmaxf(-s->stick_now[1],0):0,from=s->thrown.sweep*(.9f-was[CHORUS]*.6f);
            s->thrown.sweep=fabsf(push-s->thrown.sweep)<.0001f?push:s->thrown.sweep+(push-s->thrown.sweep)*.06f;
            chorus_mix+=from;chorus_slope+=(s->thrown.sweep*(.9f-s->now[CHORUS]*.6f)-from)/n;
            s->chorus_phase=wrap(s->chorus_phase+.27f*n/sr);
            float slope=(sine_at(s,s->chorus_phase)-before)/n;
            for(int ch=0;ch<2;ch++) {
                float *line=s->chorus[ch],side=ch?-1.f:1.f;unsigned at=s->chorus_pos,valid=s->chorus_valid;
                for(int i=0;i<n;i++,at++,valid++) {
                    float d=(.016f+side*(before+slope*i)*.004f)*sr,dry=bus[ch][i];
                    if(valid>d+1)bus[ch][i]+=(chorus_mix+chorus_slope*i)*tap(line,at,d,BT_CHORUS-1);
                    line[at&(BT_CHORUS-1)]=dry;
                }
            }
            s->chorus_pos+=n;if(s->chorus_valid<BT_CHORUS)s->chorus_valid+=n;
        }
        float sent[2][BT_BLOCK];const float *const thrown[2]={sent[0],sent[1]};
        if(held>0||s->stick_now[1]>0||s->thrown.echo)memcpy(sent,bus,sizeof(sent)); /* without the echoes of the sound */
        if(echo_on) {
            float echo_mix=was[ECHO_MIX],mix_slope=(s->now[ECHO_MIX]-was[ECHO_MIX])/n,feedback=s->now[ECHO_FEEDBACK]*.68f;
            float start=(.07f+was[ECHO_TIME]*.7f)*sr,time_slope=(s->now[ECHO_TIME]-was[ECHO_TIME])*.7f*sr/n;
            for(int ch=0;ch<2;ch++) {
                float *line=s->delay[ch],scale=ch?s->echo_side:1;unsigned at=s->delay_pos,valid=s->delay_valid;
                for(int i=0;i<n;i++,at++,valid++) {
                    float d=(start+time_slope*i)*scale,dry=bus[ch][i],echo=valid>d+1?tap(line,at,d,BT_DELAY-1):0;
                    float wet=dry+echo*feedback;line[at&(BT_DELAY-1)]=wet;
                    bus[ch][i]=dry+echo*(echo_mix+mix_slope*i);loud=fmaxf(loud,fabsf(wet));
                }
            }
            s->delay_pos+=n;if(s->delay_valid<BT_DELAY)s->delay_valid+=n;
        }
        float time[2]={(.07f+was[ECHO_TIME]*.7f)*sr,(.07f+s->now[ECHO_TIME]*.7f)*sr};
        loud=fmaxf(loud,throw_echo(&s->thrown,fmaxf(held,0),fmaxf(s->stick_now[1],0),time,s->echo_side,thrown,sides,n));
        loud=fmaxf(loud,bt_reverb(&s->reverb,p,sr,bus[0],bus[1],n));
        for(int ch=0;ch<2;ch++) {
            if(swapped)s->tail[ch]=s->last[ch]-bus[ch][0]; /* new table on a held note: join, do not step */
            float fade=s->tail[ch];
            if(fade!=0){for(int i=0;i<n;i++){bus[ch][i]+=fade;fade*=.995f;}s->tail[ch]=fabsf(fade)<.00001f?0:fade;}
            s->last[ch]=bus[ch][n-1];
        }
        swapped=0;
        bt_eq(&s->effects,fx,sr,bus[0],bus[1],n);
        float gain[4];pan_gains(side,gain);if(!panned){memcpy(s->pan,gain,sizeof(gain));panned=1;}
        if(side!=0||s->pan[0]!=1||s->pan[3]!=1) {
            float g[4],step[4];for(int k=0;k<4;k++){g[k]=s->pan[k];step[k]=(gain[k]-g[k])/n;}
            for(int i=0;i<n;i++) {
                for(int k=0;k<4;k++)g[k]+=step[k];
                float l=bus[0][i],r=bus[1][i];bus[0][i]=l*g[0]+r*g[1];bus[1][i]=l*g[2]+r*g[3];
            }
            memcpy(s->pan,gain,sizeof(gain));
        }
        float level=1+s->duck;s->duck=fabsf(duck-s->duck)<.00002f?duck:s->duck+(duck-s->duck)*.5f; /* also when the destination changes: no clicks */
        float *o=out+done*2,volume=was[VOLUME]*1.8f*level,volume_slope=(s->now[VOLUME]*(1+s->duck)-was[VOLUME]*level)*1.8f/n;
        float top=0;
        if(raw) { /* the caller adds another sound and limits the sum; the peak is what the limit would give */
            for(int i=0;i<n;i++){o[i*2]=bus[0][i]*volume;o[i*2+1]=bus[1][i]*volume;volume+=volume_slope;}
            for(int i=0;i<n*2;i++)top=fmaxf(top,fabsf(o[i]));
            top=.95f*top/(1+top);
        } else {
            for(int i=0;i<n;i++) {
                float l=bus[0][i]*volume,r=bus[1][i]*volume;volume+=volume_slope;
                o[i*2]=.95f*l/(1+fabsf(l));o[i*2+1]=.95f*r/(1+fabsf(r));
            }
            for(int i=0;i<n*2;i++)top=fmaxf(top,fabsf(o[i]));
        }
        if(top>peak)peak=top;
        s->quiet=!active&&loud<.00003f&&top<.00003f?s->quiet+(unsigned)n:0;
        done+=n;
    }
    s->peak=peak;
}
void bt_render(BTSynth *s,float *out,int frames) {render(s,out,frames,0);}
void bt_render_raw(BTSynth *s,float *out,int frames) {render(s,out,frames,1);}
void bt_midi_feed(BTMidiParser *p,uint8_t b,BTMidiHandler callback,void *user) {
    if(b>=0xf8){if(b==0xff)callback(user,b,0,0);return;}
    if(b&0x80) {
        p->count=0;p->common=0;
        if(b>=0xf0) {
            p->running=0;
            if(b==0xf0)p->sysex=1;
            else if(b==0xf7)p->sysex=0;
            else {p->sysex=0;p->common=b==0xf2?2:(b==0xf1||b==0xf3?1:0);}
        } else {p->sysex=0;p->running=b;p->needed=((b&0xf0)==0xc0||(b&0xf0)==0xd0)?1:2;}
        return;
    }
    if(p->sysex)return;
    if(p->common){p->common--;return;}
    if(!p->running)return;
    p->data[p->count++]=b;
    if(p->count==p->needed){callback(user,p->running,p->data[0],p->needed==2?p->data[1]:0);p->count=0;}
}
void bt_format_value(int param,float p,char *text,int size) {
    int choice=bt_choice(param,p);
    if(param>=PAD_KIND&&param<=PAD_KIND_LAST){snprintf(text,size,"%s",bt_kind_names[choice]);return;}
    if(param>=PAD_TURN&&param<=PAD_TURN_LAST){if(choice)snprintf(text,size,"%+d",choice-1-BT_TURNS);else snprintf(text,size,"AUTO");return;}
    if(param>=EQ_BAND&&param<=EQ_BAND_LAST) {
        float hz=bt_eq_hz(p);
        switch((param-EQ_BAND)%BT_EQ_VALUES) {
        case 0:snprintf(text,size,"%s",(const char*[]){"OFF","BELL","LOW SHELF","HIGH SHELF","LOW CUT","HIGH CUT","NOTCH"}[choice]);return;
        case 1:snprintf(text,size,hz<1000?"%.0f HZ":"%.2f KHZ",hz<1000?hz:hz/1000);return;
        case 2:snprintf(text,size,"%+.1f DB",bt_eq_db(p));return;
        default:snprintf(text,size,"%.2f",bt_eq_q(p));return;
        }
    }
    switch(param) {
    case EQ_ON:snprintf(text,size,"%s",choice?"ON":"OFF");break;
    case REVERB_TIME:snprintf(text,size,"%.1f S",bt_reverb_seconds(p));break;
    case DRIVE_KIND:snprintf(text,size,"%s",(const char*[]){"WARM","HARD","FOLD"}[choice]);break;
    case CUTOFF:snprintf(text,size,"%.0f HZ",cutoff_hz(p));break;
    case DETUNE:snprintf(text,size,"%.1f CT",p*24);break;
    case ATTACK:case FENV_ATTACK:snprintf(text,size,"%.0f MS",attack_seconds(p)*1000);break;
    case DECAY:case FENV_DECAY:snprintf(text,size,"%.0f MS",decay_seconds(p)*1000);break;
    case RELEASE:case FENV_RELEASE:snprintf(text,size,"%.0f MS",release_seconds(p)*1000);break;
    case LFO_RATE:case LFO2_RATE:snprintf(text,size,"%.2f HZ",.05f*powf(240.f,p));break;
    case LFO_DEST:case LFO2_DEST:
        if(choice>=TO_EQ_HZ)snprintf(text,size,"EQ%d %s",(choice-TO_EQ_HZ)%BT_EQ_BANDS+1,choice<TO_EQ_DB?"FREQ":"GAIN");
        else snprintf(text,size,"%s",(const char*[]){"A/B OPPOSITE","WT A ONLY","WT B ONLY","WT A+B","FILTER","PITCH","PAN","VOLUME","DRIVE"}[choice]);
        break;
    case MIDI_CHANNEL:if(choice)snprintf(text,size,"%d",choice);else snprintf(text,size,"OMNI");break;
    case TRANSPOSE:snprintf(text,size,"%+d ST",choice-24);break;
    case ECHO_TIME:snprintf(text,size,"%.0f MS",(.07f+p*.7f)*1000);break;
    case TABLE_A:case TABLE_B:snprintf(text,size,"%.12s",bt_library_name(choice));break;
    case UNISON:snprintf(text,size,"%d OSC",1+2*choice);break;
    case GLIDE:if(p>0)snprintf(text,size,"%.0f MS",glide_seconds(p)*1000);else snprintf(text,size,"POLY");break;
    case FILTER_KIND:snprintf(text,size,"%s",(const char*[]){"LOW PASS","BAND PASS","HIGH PASS","NOTCH"}[choice]);break;
    case EQ_LEVEL:snprintf(text,size,"%+.1f DB",bt_eq_level(p));break;
    case SHUFFLE:snprintf(text,size,"%d %%",50+choice);break;
    case TUNING:snprintf(text,size,"A = %d HZ",430+choice);break;
    case PAD_NEAR:snprintf(text,size,"%s",choice?"CLOSE":"MANUAL");break;
    case PAN:{float side=pan_side(p);if(side==0)snprintf(text,size,"CENTER");else snprintf(text,size,"%s %.0f %%",side<0?"L":"R",fabsf(side)*100);}break;
    case FENV_AMOUNT:snprintf(text,size,"%+.0f %%",(p-.5f)*200);break;
    case ARP_MODE:snprintf(text,size,"%s",(const char*[]){"OFF","UP","DOWN","UP/DOWN","RANDOM","AS PLAYED","CHORD"}[choice]);break;
    case ARP_BPM:snprintf(text,size,"%d BPM",40+choice);break;
    case ARP_RATE:snprintf(text,size,"%s",(const char*[]){"1/4","1/8.","1/8","1/8T","1/16","1/16T","1/32"}[choice]);break;
    case ARP_OCTAVES:snprintf(text,size,"%d",choice+1);break;
    case SEQ_ON:snprintf(text,size,"%s",choice?"ON":"OFF");break;
    case SEQ_FOLLOW:snprintf(text,size,"%s",choice?"IN SCALE":"EXACT");break;
    case SEQ_AGAIN:snprintf(text,size,"%s",choice?"RESTARTS":"CONTINUES");break;
    case ARP_GATE:case SEQ_GATE:snprintf(text,size,"%.0f %%",5+95*p);break;
    case ARP_HOLD:snprintf(text,size,"%s",choice?"ON":"OFF");break;
    case PAD_INPUT:if(!choice)snprintf(text,size,"OFF");else if(choice==17)snprintf(text,size,"ALL");
        else snprintf(text,size,"CH %d",choice);break;
    case PAD_ROOT:snprintf(text,size,"%s",notes[choice]);break;
    case PAD_SCALE:snprintf(text,size,"%s",scales[choice]);break;
    case PAD_OCTAVE:snprintf(text,size,"%d",choice-1);break;
    case PAD_BASE:snprintf(text,size,"%d = %s%d",choice,notes[choice%12],choice/12-2);break;
    case PAD_FIXED:snprintf(text,size,"%s",choice?"FIXED":"TOUCH");break;
    case PAD_VELOCITY:snprintf(text,size,"%d",choice+1);break;
    case LFO_SYNC:case LFO2_SYNC:case ECHO_SYNC:snprintf(text,size,"%s",choice?"IN TIME":"FREE");break;
    case LFO_SHAPE:case LFO2_SHAPE:snprintf(text,size,"%s",(const char*[]){"SINE","TRIANGLE","SAW","SQUARE","SIDECHAIN 1","SIDECHAIN 2","RANDOM","DRIFT"}[choice]);break;
    case LFO_SIDE:case LFO2_SIDE:snprintf(text,size,"%s",(const char*[]){"UP AND DOWN","DOWN AND UP","UP ONLY","DOWN ONLY"}[choice]);break;
    case PAD_CHORD:snprintf(text,size,"%s",(const char*[]){"OFF","TRIAD","SEVENTH","NINTH","SIXTH","SUS2","SUS4","FIFTH","OPEN TRIAD"}[choice]);break;
    default:snprintf(text,size,"%.0f %%",p*100);
    }
}
void bt_format_param(const float *p,int param,char *text,int size) {
    int k=param==LFO2_RATE;
    if(param==ECHO_TIME&&bt_choice(ECHO_SYNC,p[ECHO_SYNC])){snprintf(text,size,"%s",division_names[echo_division[echo_step(p[param])]]);return;}
    if(param>=EQ_BAND&&param<=EQ_BAND_LAST&&(param-EQ_BAND)%BT_EQ_VALUES==2) { /* cuts have a slope instead of a gain */
        int shape=bt_choice(param-2,p[param-2]);
        if(shape==EQ_LOW_CUT||shape==EQ_HIGH_CUT){snprintf(text,size,"%d DB/OTT",p[param]>.501f?24:12);return;}
        if(shape==EQ_NOTCH){snprintf(text,size,"-");return;}
    }
    if(param==rate_param[k]&&bt_choice(sync_param[k],p[sync_param[k]]))snprintf(text,size,"%s",division_names[division(p[param])]);
    else bt_format_value(param,p[param],text,size);
}
void bt_value(const BTSynth *s,int param,char *text,int size) {bt_format_param(s->p,param,text,size);}
