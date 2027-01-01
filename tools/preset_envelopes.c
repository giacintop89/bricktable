/* SPDX-License-Identifier: GPL-3.0-only */
/* Copyright (C) 2026 giacintop89 */
/* Gives the presets an envelope of the filter of their own (0.13), keeping the volume each one had.
   Usage: preset_envelopes Tables-folder Presets-folder builtin > values for source/presets.c
          preset_envelopes Tables-folder Presets-folder new     > the FILTER presets
   While a note is held the colour stays the one the preset had: what changes is how it gets there, and how it leaves. */
#include "synth.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static BTSynth *s;
typedef struct { const char *name;float octaves,a,d,s,r; } Opening;
static const Opening builtin[]={
    /* pads and strings: the filter opens after the volume, and closes when the keys are released */
    {"WIDE PAD",.8f,.86f,.75f,.6f,.74f},{"AIR",.7f,.88f,.8f,.7f,.76f},{"PAD SILK",.8f,.85f,.75f,.6f,.7f},{"PAD HALO",.7f,.9f,.8f,.6f,.76f},
    {"PAD LOW",1,.82f,.75f,.5f,.62f},{"PAD HOLLOW",.8f,.88f,.75f,.55f,.74f},{"JUNO PAD",1,.82f,.8f,.55f,.66f},{"TRANCE STRINGS",.8f,.78f,.75f,.6f,.66f},
    {"DIGITAL CHOIR",.5f,.84f,.8f,.6f,.62f},{"AURORA",.8f,.9f,.8f,.6f,.7f},{"DEEP SEA",.9f,.88f,.8f,.55f,.62f},{"NEBULA",.8f,.9f,.85f,.6f,.8f},{"EMBER",.7f,.72f,.75f,.5f,.55f},
    /* brass: brightness comes with the breath */
    {"JUMP BRASS",3.2f,.36f,.62f,.45f,.28f},{"BLADE BRASS",3.6f,.84f,.85f,.45f,.68f},
    /* leads that bloom */
    {"HOOVER",.8f,.55f,.6f,.6f,.35f},{"LEAD SPACE",.7f,.6f,.6f,.5f,.4f},{"LEAD HOLLOW",.6f,.5f,.55f,.5f,.34f},{"BREATH LEAD",.9f,.66f,.65f,.5f,.35f},{"TAPE DREAM",.7f,.55f,.7f,.4f,.55f},
    /* a brighter start, where there was none */
    {"BASS REED",1,0,.42f,.3f,.2f},{"LIVING BASS",1,0,.42f,.3f,.2f},{"LEAD EDGE",.7f,0,.45f,.4f,.3f},{"PWM LEAD",.6f,0,.45f,.4f,.3f},{"SOFT KEYS",.8f,0,.55f,.2f,.36f},{"KEY VELVET",.7f,0,.55f,.2f,.4f}};
/* sound: as in presets.c. The cutoff is the one at rest. */
static const struct { const char *name,*group;float sound[17];int table[2],unison;float glide;Opening env;BTLfo lfo[2];int style; } fresh[]={
 {"RUBBER BASS","BASS",{.286,.43,.35,.1,.4,0,.22,.3, 0,.5,.65,.16, 0,.38,.25,0,.12},{0,0},0,.18f,{0,2.6f,.38f,.42f,.15f,.2f},{{BEAT(EIGHTH),SINE,UPWARD,0,TO_FILTER},{FREE(.30),SINE,SWING,.10,TO_BOTH}},STYLE_BASS},
 {"WAH BASS","BASS",{.286,.3,.4,.12,.35,0,.2,.6, 0,.5,1,.18, 0,.38,.25,0,.15},{0,1},0,.15f,{0,2.4f,.62f,.5f,.3f,.25f},{{BEAT(QUARTER),TRIANGLE,SWING,0,TO_FILTER},{FREE(.30),SINE,SWING,.15,TO_B}},STYLE_BASS},
 {"TIGHT BASS","BASS",{.286,.43,.4,.08,.35,0,.3,.2, 0,.45,.5,.1, 0,.38,.25,0,.12},{0,0},0,0,{0,3,0,.25f,.1f,0},{{BEAT(EIGHTH),SINE,UPWARD,0,TO_FILTER},{FREE(.70),RANDOM,SWING,.10,TO_BOTH}},STYLE_HARD},
 {"BLOOM LEAD","LEAD",{.286,.43,.4,.2,.05,0,.4,.25, .03,.5,.9,.3, .16,.45,.3,.12,.5},{0,0},0,.2f,{0,2,.7f,.6f,.7f,.4f},{{FREE(.84),SINE,SWING,.08,TO_PITCH},{FREE(.35),SINE,SWING,.20,TO_B}},STYLE_LEAD},
 {"BITE LEAD","LEAD",{.3,.5,.45,.18,.05,0,.5,.35, 0,.5,.85,.22, .12,.42,.3,.05,.4},{0,1},0,0,{0,2,0,.45f,.25f,.25f},{{FREE(.85),SINE,SWING,.07,TO_PITCH},{FREE(.40),TRIANGLE,SWING,.25,TO_B}},STYLE_LEAD_HARD},
 {"SYNC BLOOM","LEAD",{.35,.5,.45,.12,0,0,.45,.15, .02,.5,.95,.3, .2,.45,.35,.12,.5},{2,2},0,.15f,{0,2.2f,.78f,.7f,.6f,.45f},{{FREE(.55),TRIANGLE,SWING,.30,TO_BOTH},{FREE(.85),SINE,SWING,.08,TO_PITCH}},STYLE_LEAD_HARD},
 {"SLOW BRASS","KEYS",{.286,.3,.5,.4,0,0,.28,.15, .4,.6,.9,.55, .18,.45,.3,.2,.85},{0,1},1,0,{0,2.6f,.76f,.75f,.5f,.52f},{{FREE(.82),SINE,SWING,.05,TO_PITCH},{FREE(.22),SINE,SWING,.08,TO_FILTER}},STYLE_KEYS},
 {"SHORT BRASS","KEYS",{.286,.286,.5,.35,.05,0,.35,.12, .1,.5,.8,.2, .08,.38,.25,.15,.75},{0,0},1,0,{0,2.4f,.42f,.4f,.3f,.18f},{{FREE(.84),SINE,SWING,.03,TO_PITCH},{FREE(.25),SINE,SWING,.10,TO_B}},STYLE_KEYS},
 {"DAWN PAD","PAD",{.286,.4,.5,.45,.1,.01,.25,.18, .6,.6,.95,.85, .2,.5,.35,.45,1},{0,10},0,0,{0,3,.98f,.9f,.7f,.82f},{{FREE(.24),SINE,SWING,.35,TO_A},{FREE(.31),SINE,FLIPPED,.45,TO_B}},STYLE_PAD},
 {"DUSK PAD","PAD",{.45,.4,.5,.4,.12,0,.72,.15, .4,.6,.95,.85, .22,.5,.35,.4,1},{6,10},0,0,{0,-2.5f,.96f,.9f,.8f,1},{{FREE(.22),SINE,SWING,.50,TO_A},{FREE(.28),DRIFT,SWING,.50,TO_B}},STYLE_PAD},
 {"BOW STRINGS","PAD",{.5,.286,.5,.4,.05,0,.42,.08, .42,.5,.95,.6, .12,.45,.3,.55,.95},{10,0},1,0,{0,1.4f,.75f,.7f,.7f,.56f},{{FREE(.82),SINE,SWING,.05,TO_PITCH},{FREE(.26),SINE,SWING,.20,TO_A}},STYLE_PAD},
 {"REVERSE PLUCK","PLUCK",{.286,.6,.5,.2,.05,0,.3,.3, 0,.75,.3,.5, .3,.43,.45,.2,.95},{0,6},0,0,{0,2.8f,.72f,.35f,0,.4f},{{BEAT(BARS2),TRIANGLE,SWING,.20,TO_FILTER},{FREE(.75),RANDOM,SWING,.35,TO_B}},STYLE_PLUCK}};
#define COUNT(list) (int)(sizeof(list)/sizeof(*(list)))
/* Loudest 300 ms, with the lows below 150 Hz turned down as small speakers and ears do. */
static float loudness(const char *group,float *peak) {
    static float out[1024];float low[2]={0},sum=0,best=0;int count=0;*peak=0;
    int notes[3]={!strcmp(group,"BASS")?36:60,0,0};if(!strcmp(group,"PAD")||!strcmp(group,"KEYS")||!strcmp(group,"PLUCK")){notes[1]=64;notes[2]=67;}
    bt_panic(s);s->lfo_phase[0]=s->lfo_phase[1]=0;s->lfo_seed=1980;
    for(int i=0;i<3&&notes[i];i++)bt_note_on(s,0,notes[i],100);
    for(int done=0;done<144000;done+=512) {
        bt_render(s,out,512);
        for(int i=0;i<1024;i++){float *l=&low[i&1];*l+=(out[i]-*l)*.0196f;float y=out[i]-.8f**l;sum+=y*y;*peak=fmaxf(*peak,fabsf(out[i]));}
        if((count+=512)>=14336){best=fmaxf(best,sum/(2*count));sum=0;count=0;}
    }
    bt_panic(s);return 10*log10f(best+1e-12f);
}
static void envelope(float *p,const Opening *o,int held) {
    p[FENV_AMOUNT]=.5f+o->octaves/10;p[FENV_ATTACK]=o->a;p[FENV_DECAY]=o->d;p[FENV_SUSTAIN]=o->s;p[FENV_RELEASE]=o->r;
    if(held)p[CUTOFF]=fmaxf(0,p[CUTOFF]-o->octaves*o->s/log2f(200)); /* the cutoff was that of the held note */
}
static float match(float *p,const char *group,float goal) { /* what is left to the goal */
    float now=0,peak=0;
    for(int turn=0;turn<20;turn++) {
        memcpy(s->p,p,sizeof(s->p));now=loudness(group,&peak);if(fabsf(goal-now)<.15f||(p[VOLUME]>=1&&goal>now))break;
        p[VOLUME]=fminf(1,p[VOLUME]*powf(10,(goal-now)/20));
    }
    if(peak>.98f)fprintf(stderr,"  PEAK %.2f",peak);
    return goal-now;
}
static void line(const char *group,const char *name,const float *p) {
    printf("%s|%s",group,name);for(int k=0;k<2;k++){int e=bt_choice(TABLE_A+k,p[TABLE_A+k]);printf("|%s",e<BT_BUILTIN?bt_library_name(e):bt_library_path(e));}
    putchar('|');for(int k=0;k<ARP_MODE;k++)if(k!=MIDI_CHANNEL&&k!=TRANSPOSE&&k!=TABLE_A&&k!=TABLE_B)printf(" %.4g",p[k]);
    printf(" -");for(int k=0;k<9;k++)printf(" %.4g",p[(int[]){LFO_SYNC,LFO2_RATE,LFO2_DEPTH,LFO2_DEST,LFO2_SYNC,LFO_SHAPE,LFO_SIDE,LFO2_SHAPE,LFO2_SIDE}[k]]);
    for(int k=DRIVE;k<=BT_LAST_SOUND;k++)printf(" %.4g",p[k]);
    putchar('\n');
}
static const char *kind(int preset) { /* what a built-in preset is played like */
    const char *name=bt_preset_name(preset);
    if(strstr(name,"BASS"))return "BASS";
    if(strstr(name,"LEAD")||!strcmp(name,"HOOVER"))return "LEAD";
    return "PAD";
}
static void load(int i) {
    int table[2];bt_preset_tables(i,table);
    for(int k=0;k<2;k++)if(s->slot_of[table[k]]<0){int slot=bt_slot_reserve(s);if(!bt_library_read(s,table[k],slot))exit(5);bt_slot_publish(s,table[k],slot,1);}
    s->p[ARP_BPM]=.4f;bt_preset(s,i);
}
int main(int argc,char **argv) {
    if(argc<4)return 2;
    s=calloc(1,sizeof(*s));bt_init(s,48000);bt_library_scan(argv[1]);bt_bank_load(argv[2]);float p[BT_PARAMS],peak;
    if(!strcmp(argv[3],"builtin"))for(int i=0;i<COUNT(builtin);i++) {
        const Opening *o=&builtin[i];int at=bt_preset_find(o->name);if(at<0||at>=BT_PRESETS)return 4;
        load(at);memcpy(p,s->p,sizeof(p));if(p[FENV_SUSTAIN]>0)return 6; /* already done */
        float goal=loudness(kind(at),&peak),was=p[VOLUME];envelope(p,o,1);float miss=match(p,kind(at),goal);
        printf("%s|%.3g|%.4g|%.3g|%.3g|%.3g|%.3g|%.3g\n",o->name,p[CUTOFF],p[FENV_AMOUNT],o->d,p[VOLUME]/.4f,o->a,o->s,o->r);
        fprintf(stderr,"%-14s volume %.2f>%.2f  off by %.1f dB\n",o->name,was,p[VOLUME],miss);
    }
    else for(int i=0;i<COUNT(fresh);i++) {
        static const int like[5][4]={{8,10,34,35},{13,42,46,92},{54,55,54,55},{2,24,25,56},{5,45,21,45}};
        static const int sound[17]={WT_A,WT_B,MIX_B,DETUNE,SUB,NOISE,CUTOFF,RESONANCE,ATTACK,DECAY,SUSTAIN,RELEASE,ECHO_MIX,ECHO_TIME,ECHO_FEEDBACK,CHORUS,WIDTH};
        const char *group=fresh[i].group;int g=!strcmp(group,"BASS")?0:!strcmp(group,"LEAD")?1:!strcmp(group,"KEYS")?2:!strcmp(group,"PAD")?3:4;
        float goal=0;for(int k=0;k<4;k++){load(like[g][k]);goal+=loudness(group,&peak)/4;}
        load(0);memcpy(p,s->p,sizeof(p));for(int k=0;k<17;k++)p[sound[k]]=fresh[i].sound[k];
        for(int k=0;k<2;k++){p[TABLE_A+k]=fresh[i].table[k]/(float)(BT_ENTRIES-1);bt_lfo_write(p,k,&fresh[i].lfo[k]);}
        p[UNISON]=fresh[i].unison/2.f;p[GLIDE]=fresh[i].glide;p[VELOCITY]=.9f;bt_effects_style(p,fresh[i].style);envelope(p,&fresh[i].env,0);
        float miss=match(p,group,goal);line("FILTER",fresh[i].name,p);
        fprintf(stderr,"%-14s volume %.2f off by %.1f dB\n",fresh[i].name,p[VOLUME],miss);
    }
    return 0;
}
