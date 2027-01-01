/* SPDX-License-Identifier: GPL-3.0-only */
/* Copyright (C) 2026 giacintop89 */
#include "control.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
/* The MiniLab is for playing: its controls never change meaning with the page.
   Everything else is edited on the TrimUI or assigned with Learn. */
static const int knob_cc[8]={74,71,76,77,93,18,19,16},fader_cc[4]={82,83,85,17};
static const int fader_param[4]={ATTACK,DECAY,SUSTAIN,RELEASE},daw_fader_param[4]={FENV_ATTACK,FENV_DECAY,FENV_SUSTAIN,FENV_RELEASE};
/* The same controls while the MiniLab is in its DAW program. The knobs are a second bank, and the faders are the
   envelope of the filter instead of that of the volume. */
static const int daw_knob[8]={86,87,89,90,110,111,116,117},daw_fader[4]={14,15,30,31};
int bt_controls_is_shift(int cc) {return cc==9||cc==27;} /* in ARTURIA and in DAW; changing program, the release may come from the other */
int bt_controls_place(int cc) {
    for(int k=0;k<8;k++)if(cc==knob_cc[k]||cc==daw_knob[k])return k+1;
    for(int k=0;k<4;k++)if(cc==fader_cc[k]||cc==daw_fader[k])return k+9;
    return 0;
}
int bt_controls_program(int cc) {
    for(int k=0;k<8;k++)if(cc==knob_cc[k]||cc==daw_knob[k])return cc==daw_knob[k]?2:1;
    for(int k=0;k<4;k++)if(cc==fader_cc[k]||cc==daw_fader[k])return cc==daw_fader[k]?2:1;
    return 0;
}
static int is_fader(int cc) {for(int k=0;k<4;k++)if(fader_cc[k]==cc||daw_fader[k]==cc)return 1;return 0;}
static void old_defaults(int *b) {
    for(int i=0;i<128;i++)b[i]=-1;
    b[74]=CUTOFF;b[71]=RESONANCE;b[76]=RELEASE;b[77]=LFO_DEPTH;
    b[18]=WT_A;b[19]=WT_B;b[16]=DETUNE;b[93]=CHORUS;
    b[73]=ATTACK;b[75]=DECAY;b[79]=SUSTAIN;b[72]=RELEASE;b[91]=ECHO_MIX;
}
/* The second bank is close to the first: filter, LFO 2 for LFO 1, reverb for volume, oscillators, delay. */
static const int second[8]={DRIVE,FENV_AMOUNT,LFO2_RATE,LFO2_DEPTH,REVERB,MIX_B,DETUNE,ECHO_FEEDBACK};
void bt_controls_init(BTControls *c) {
    memset(c,0,sizeof(*c));old_defaults(c->bindings);for(int k=0;k<8;k++)c->bindings[daw_knob[k]]=second[k];
    c->bindings[76]=LFO_RATE;
    c->bindings[16]=ECHO_MIX;
    c->bindings[93]=VOLUME;
    for(int k=0;k<4;k++){c->bindings[fader_cc[k]]=fader_param[k];c->bindings[daw_fader[k]]=daw_fader_param[k];}
    for(int i=0;i<128;i++)c->position[i]=-1;
    c->learn=c->last_cc=c->last_destination=-1;c->arp_mode=1;c->bend=2;c->shift=1;c->display=c->spectrum=1;
}
void bt_controls_profile(BTControls *c) {
    BTControls fresh;bt_controls_init(&fresh);memcpy(c->bindings,fresh.bindings,sizeof(c->bindings));c->learn=-1;c->refused=0;
}
void bt_controls_label(const BTControls *c,int param,char *out,int size) {
    out[0]=0;
    for(int k=0;k<8;k++)if(c->bindings[knob_cc[k]]==param){snprintf(out,size,"K%d",k+1);return;}
    for(int k=0;k<4;k++)if(c->bindings[fader_cc[k]]==param){snprintf(out,size,"F%d",k+1);return;}
    for(int k=0;k<8;k++)if(c->bindings[daw_knob[k]]==param){snprintf(out,size,"D%d",k+1);return;}
    for(int k=0;k<4;k++)if(c->bindings[daw_fader[k]]==param){snprintf(out,size,"DF%d",k+1);return;}
    int factory[128];old_defaults(factory);
    for(int cc=0;cc<120;cc++)if(c->bindings[cc]==param&&factory[cc]!=param){snprintf(out,size,"CC%d",cc);return;}
}
float bt_controls_slide(const BTControls *c,const float *p) {
    return c->slide?ldexpf(1,c->slide-4)*60/(40+bt_choice(ARP_BPM,p[ARP_BPM])):0;
}
/* A control never makes a parameter jump: it moves it in proportion to the travel left on
   that side, so both ends are always reachable and value and position converge. */
static float takeover(float p,int last,int now) {
    if(now==0||now==127)return now?1:0;
    if(last<0||last==now)return p;
    return now>last?p+(1-p)*(now-last)/(127-last):p-p*(last-now)/last;
}
/* Relative steps: 65/63 around 64, or two's complement 1/127. */
static int relative(int value) {
    if(value==0||value==64)return 0;
    return value<32||(value>64&&value<96)?1:-1;
}
/* On and off, coming back to the last mode used. */
static void arp_switch(BTControls *c,BTSynth *s) {
    int mode=bt_choice(ARP_MODE,s->p[ARP_MODE]);if(mode)c->arp_mode=mode;
    bt_set(s,ARP_MODE,mode?0:c->arp_mode/(float)bt_steps(ARP_MODE));
}
void bt_controls_seq(BTControls *c,BTSynth *s,int on) {
    int mode=bt_choice(ARP_MODE,s->p[ARP_MODE]);if(mode)c->arp_mode=mode;
    bt_set(s,SEQ_ON,on?1:0);
}
/* MiniLab 3 main encoder, turned, turned with Shift, clicked, clicked with Shift: CC 114/112/115/113 in ARTURIA and
   USER programs, 28/29/118/119 in DAW. */
static int encoder(BTControls *c,BTSynth *s,int cc,int value) {
    if(cc==114||cc==28) {
        int step=relative(value),last=bt_steps(ARP_MODE),mode=bt_choice(ARP_MODE,s->p[ARP_MODE]);c->last_encoder=1;
        if(mode)c->arp_mode=mode;
        if(step) { /* the next pattern; while the arpeggiator is off, the one it will start with */
            c->arp_mode=(c->arp_mode-1+step+last)%last+1;
            if(mode)bt_set(s,ARP_MODE,c->arp_mode/(float)last);
        }
        return 1;
    }
    if(cc==112||cc==29) {
        c->last_encoder=2;c->phrase_steps+=relative(value);return 1;
    }
    if(cc==115||cc==118) {
        c->last_encoder=3;if(!value)return 1;
        arp_switch(c,s);return 1;
    }
    if(cc==113||cc==119) {
        c->last_encoder=4;if(value)bt_controls_seq(c,s,!bt_choice(SEQ_ON,s->p[SEQ_ON]));return 1;
    }
    return 0;
}
void bt_controls_restore(BTControls *c,int version,const int *saved,const unsigned char *present) {
    int old[128];old_defaults(old);bt_controls_init(c);
    for(int cc=0;cc<120;cc++)if(cc!=64&&present[cc]&&saved[cc]>=-1&&saved[cc]<BT_PARAMS) {
        if(is_fader(cc))continue; /* always the envelopes */
        if(version==1&&saved[cc]==old[cc])continue; /* a former default is not a personal choice */
        if(version==2&&cc==16&&saved[cc]==DETUNE)continue;
        c->bindings[cc]=saved[cc];
    }
}
void bt_controls_midi(BTControls *c,BTPerform *f,BTSynth *s,uint8_t status,uint8_t a,uint8_t b) {
    int channel=status&15,selected=(int)(s->p[MIDI_CHANNEL]*16+.5f);
    int ignored=status<0xf0&&selected&&channel!=selected-1;
    if((status&0xf0)==0xb0&&bt_controls_is_shift(a)){c->minilab_shift=b>0;return;} /* it moves nothing, and Learn does not take it */
    if((status&0xf0)==0xb0) {
        c->last_cc=a;c->last_value=b;c->last_channel=channel+1;
        c->last_destination=-1;c->last_ignored=ignored;c->last_encoder=0;
    }
    if((status&0xe0)==0x80){bt_perform_midi(f,s,status,a,b);return;} /* notes have their own filter */
    if(ignored)return;
    if((status&0xf0)==0xb0&&a!=64&&a<120) {
        c->refused=0;
        if(c->learn>=0) {
            if(is_fader(a)&&c->learn!=c->bindings[a])c->refused=1;else c->bindings[a]=c->learn;
            c->learn=-1;
        }
        int last=c->position[a],target=c->bindings[a];c->position[a]=b;
        if(target>=0) { /* a table knob spans the tables that exist */
            float top=target==TABLE_A||target==TABLE_B?(bt_library_count()-1)/(float)(BT_ENTRIES-1):1;
            c->last_destination=target;
            if(target==LFO_DEST||target==LFO2_DEST) { /* across the list, not across the values */
                float most=BT_DESTINATIONS-1,now=bt_choice(target,s->p[target])/most;
                bt_set(s,target,bt_lfo_dest((int)roundf(takeover(now,last,b)*most)));bt_lfo_settle(s,target==LFO2_DEST);
            }else bt_set(s,target,top*takeover(fminf(s->p[target]/top,1),last,b));
            return;
        }
        if(encoder(c,s,a,b))return;
    }
    bt_perform_midi(f,s,status,a,b);
}
int bt_controls_load(BTControls *c,BTSynth *s,const char *path) {
    FILE *f=fopen(path,"r");if(!f)return 0;
    char line[600],phrase[BT_PHRASE_NAME]="",pads[32]="";int version=0,pads_level=0;
    if(!fgets(line,sizeof(line),f)||sscanf(line,"BRICK%*s %d",&version)!=1||version<1||version>4){fclose(f);return -1;}
    int saved[128],buffer=0,bend=2,slide=0,shift=1,display=1,spectrum=1,two_lfos=0,filter_envelope=0,banks=1;unsigned char present[128]={0};char text[512];for(int i=0;i<128;i++)saved[i]=-1;
    while(fgets(line,sizeof(line),f)) {
        int i,j;float value;
        if(sscanf(line,"preset %d",&i)==1)bt_preset(s,i);
        else if(sscanf(line,"sound %511[^\n]",text)==1){i=bt_preset_find(text);bt_preset(s,i<0?0:i);} /* the files may have changed */
        else if(sscanf(line,"p %d %f",&i,&value)==2) {
            if(version<4&&(i==TABLE_A||i==TABLE_B))value=roundf(value*(BT_BUILTIN-1))/(BT_ENTRIES-1); /* 0.3 had 12 tables */
            if(i==LFO_DEST&&fabsf(value-.5f)<.001f)value=bt_lfo_dest(TO_FILTER); /* up to 0.7: three destinations */
            bt_set(s,i,value);two_lfos|=i==LFO_SHAPE;filter_envelope|=i==FENV_ATTACK;
        } else if(sscanf(line,"table %d %511[^\n]",&i,text)==2) { /* by name: the folder may have changed */
            if(i==TABLE_A||i==TABLE_B){int entry=bt_library_find(text);bt_set(s,i,entry<0?0:entry/(float)(BT_ENTRIES-1));}
        } else if(sscanf(line,"buffer %d",&i)==1&&(i==128||i==256||i==512))buffer=i;
        else if(!strncmp(line,"phrase ",7)){line[strcspn(line,"\r\n")]=0;snprintf(phrase,sizeof(phrase),"%.24s",line+7);}
        else if(sscanf(line,"pads_level %d",&i)==1){if(i>=BT_PADS_LEAST&&i<=BT_PADS_MOST)pads_level=i;}
        else if(!strncmp(line,"pads ",5)){line[strcspn(line,"\r\n")]=0;snprintf(pads,sizeof(pads),"%.31s",line+5);}
        else if(sscanf(line,"banks %d",&i)==1)banks=i;
        else if(sscanf(line,"bend %d",&i)==1&&i>=1&&i<=24)bend=i;
        else if(sscanf(line,"display %d",&i)==1)display=i!=0;
        else if(sscanf(line,"spectrum %d",&i)==1&&i>=0&&i<=1)spectrum=i;
        else if(sscanf(line,"slide %d",&i)==1&&i>=0&&i<=5)slide=i;
        else if(sscanf(line,"shift %d",&i)==1&&i>=1&&i<=7)shift=i;
        else if(sscanf(line,"bind %d %d",&i,&j)==2&&i>=0&&i<128&&j>=-1&&j<BT_PARAMS){saved[i]=j;present[i]=1;}
    }
    if(!filter_envelope)bt_fenv_usual(s->p); /* saved before 0.13 */
    if(!two_lfos) { /* saved before 0.8: one sine, not mixed with what the preset does today */
        static const BTLfo rest={FREE(.35f),SINE,SWING,0,TO_FILTER};
        bt_lfo_write(s->p,1,&rest);bt_set(s,LFO_SHAPE,0);bt_set(s,LFO_SIDE,0);
    }
    bt_lfo_settle(s,1);
    if(banks<2)for(int k=0;k<8;k++)present[daw_knob[k]]=0; /* saved before the second bank existed */
    if(banks<3&&saved[93]==CHORUS)present[93]=0; /* knob 5 up to 0.20: a default, not a choice */
    fclose(f);bt_controls_restore(c,version,saved,present);c->buffer=buffer;c->bend=bend;c->slide=slide;c->shift=shift;c->display=display;c->spectrum=spectrum;memcpy(c->phrase,phrase,sizeof(phrase));memcpy(c->pads,pads,sizeof(pads));c->pads_level=pads_level;return version;
}
int bt_controls_save(const BTControls *c,const float *p,int preset,const char *path) {
    FILE *f=fopen(path,"w");if(!f)return -1;
    fprintf(f,"BRICKTABLE 4\npreset %d\nsound %s\n",preset,bt_preset_name(preset));
    for(int i=0;i<BT_PARAMS;i++)fprintf(f,"p %d %.8g\n",i,p[i]);
    for(int i=TABLE_A;i<=TABLE_B;i++) {
        int entry=bt_choice(i,p[i]);fprintf(f,"table %d %s\n",i,entry<BT_BUILTIN?bt_library_name(entry):bt_library_path(entry));
    }
    fprintf(f,"banks 3\nbend %d\nslide %d\nshift %d\ndisplay %d\nspectrum %d\n",c->bend,c->slide,c->shift,c->display,c->spectrum);
    if(*c->phrase)fprintf(f,"phrase %s\n",c->phrase);
    if(c->pads_level)fprintf(f,"pads_level %d\n",c->pads_level);
    if(*c->pads)fprintf(f,"pads %s\n",c->pads);
    if(c->buffer)fprintf(f,"buffer %d\n",c->buffer);
    for(int i=0;i<120;i++)if(i!=64)fprintf(f,"bind %d %d\n",i,c->bindings[i]);
    return fclose(f);
}
