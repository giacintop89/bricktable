/* SPDX-License-Identifier: GPL-3.0-only */
/* Copyright (C) 2026 giacintop89 */
#include "perform.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const struct { unsigned char size,degree[12]; } scale[16]={
    {12,{0,1,2,3,4,5,6,7,8,9,10,11}},{7,{0,2,4,5,7,9,11}},{7,{0,2,3,5,7,8,10}},{7,{0,2,3,5,7,8,11}},
    {7,{0,2,3,5,7,9,11}},{7,{0,2,3,5,7,9,10}},{7,{0,1,3,5,7,8,10}},{7,{0,2,4,6,7,9,11}},
    {7,{0,2,4,5,7,9,10}},{7,{0,1,3,5,6,8,10}},{5,{0,2,4,7,9}},{5,{0,3,5,7,10}},
    {6,{0,3,5,6,7,10}},{6,{0,2,4,6,8,10}},{7,{0,1,4,5,7,8,10}},{5,{0,2,3,7,8}}};

void bt_perform_init(BTPerform *f) {
    memset(f,0,sizeof(*f));f->random=0x5eed1234u;f->pads_gain=f->pads_now=1;f->last_index=-1;f->last_pad_in=f->last_pad_out=f->last_key=f->seq_key=-1;
    bt_phrase_new(&f->phrase);
}
void bt_perform_panic(BTPerform *f) {
    f->count=f->playing=f->pedal=f->step=f->slid_size=0;f->until_step=f->until_gate=0;f->last_index=f->seq_key=-1;f->seq_step=f->chord_open=0;f->seq_until=0;
    memset(f->direct,0,sizeof(f->direct));memset(f->chord,0,sizeof(f->chord));
    if(f->pads)bt_panic(f->pads);
}
int bt_key_note(const float *p,int note) {
    note+=bt_choice(TRANSPOSE,p[TRANSPOSE])-24;
    while(note>127)note-=12;
    while(note<0)note+=12;
    return note;
}
/* ---- pads ---- */
int bt_pad_is_pad(const float *p,int channel,int note) {
    int input=bt_choice(PAD_INPUT,p[PAD_INPUT]),base=bt_choice(PAD_BASE,p[PAD_BASE]);
    if(!input||note<base)return 0;
    if(input==17)return note<base+16; /* any channel: only the 16 pad notes */
    return channel==input-1;
}
/* Note of a degree of the scale, counted from the first pad; also below it. */
static int degree_note(const float *p,int degree) {
    int which=bt_choice(PAD_SCALE,p[PAD_SCALE]),size=scale[which].size,octave=degree/size;
    if(degree%size<0)octave--;
    int out=12*(bt_choice(PAD_OCTAVE,p[PAD_OCTAVE])+1+octave)+bt_choice(PAD_ROOT,p[PAD_ROOT])+scale[which].degree[degree-octave*size];
    while(out>127)out-=12;
    while(out<0)out+=12;
    return out;
}
static int pad_degree(const float *p,int note) {
    int which=bt_choice(PAD_SCALE,p[PAD_SCALE]),at=note-bt_choice(PAD_BASE,p[PAD_BASE]);if(at<0)at=0;
    return which?at/8*scale[which].size+at%8:at; /* the second row is the first one, an octave above; the chromatic scale goes on */
}
static int pad_kind(const float *p,int at) {if(at>=16&&at<24)at-=8;return at>=0&&at<16?bt_choice(PAD_KIND+at,p[PAD_KIND+at]):0;} /* the row above the second repeats it */
int bt_pad_note(const float *p,int note) {return degree_note(p,pad_degree(p,note));}
/* Chord on a degree, with notes of the scale only: every other degree from the root.
   Scales with gaps borrow the seven-note scale that contains them. */
static int chord_on(const float *p,int root,int kind,int out[5]) {
    static const signed char steps[9][5]={{-1},{0,2,4,-1},{0,2,4,6,-1},{0,2,4,6,8},{0,2,4,5,-1},{0,1,4,-1},{0,3,4,-1},{0,4,7,-1},{0,4,9,-1}};
    static const unsigned char parent[16]={1,1,2,3,4,5,6,7,8,9,1,2,2,13,14,2},whole[10]={0,2,4,6,8,10,10,12,14,16};
    /* kinds chosen for a single pad: exact intervals, whatever the scale */
    static const signed char fixed[BT_KINDS][5]={{-1},{-1},{0,4,7,-1},{0,3,7,-1},{0,3,6,-1},{0,4,8,-1},{0,4,7,11,-1},{0,4,7,10,-1},{0,3,7,10,-1},
        {0,3,6,10,-1},{0,3,6,9,-1},{0,3,7,11,-1},{0,4,7,11,14},{0,4,7,10,14},{0,3,7,10,14},{0,4,7,9,-1},{0,3,7,9,-1},{0,4,7,14,-1},{0,2,7,-1},{0,5,7,-1},{0,5,7,10,-1},{0,7,12,-1}};
    if(kind) {
        int n=0;
        for(;n<5&&fixed[kind][n]>=0;n++)out[n]=root+fixed[kind][n];
        return n;
    }
    int type=bt_choice(PAD_CHORD,p[PAD_CHORD]),which=bt_choice(PAD_SCALE,p[PAD_SCALE]),count=0;
    if(!type)return 0;
    int tone=(root-bt_choice(PAD_ROOT,p[PAD_ROOT])+120)%12,at=-1;
    const unsigned char *degree=scale[parent[which]].degree;
    if(!which)at=0; /* chromatic: a major-scale chord on every note */
    else for(int i=0;i<7;i++)if(degree[i]==tone)at=i;
    if(at<0){degree=scale[9].degree;at=0;} /* the blue note: a diminished chord leads out of it */
    for(;count<5&&steps[type][count]>=0;count++) {
        int k=at+steps[type][count],up=which==13?whole[steps[type][count]]:degree[k%7]+12*(k/7)-degree[at];
        out[count]=root+up;
    }
    return count;
}
/* ---- inversions ---- */
/* The ninth of a full chord stays where it is: it is never the bass. The others move to the next note of the chord, so that
   an open chord stays open. Below: the same inversions, an octave lower. */
static int is_ninth(const int *chord,int count,int i) {return count>3&&chord[i]-chord[0]>12;}
static int chord_tones(const int *chord,int count,int has[12]) {
    int n=0;memset(has,0,12*sizeof(int));
    for(int i=0;i<count;i++)if(!is_ninth(chord,count,i)){int tone=(chord[i]-chord[0])%12;n+=!has[tone];has[tone]=1;}
    return n;
}
static void chord_turn(int *chord,int count,int by) {
    int has[12],tones=chord_tones(chord,count,has),root=chord[0],most=tones-1;
    if(by>most)by=most;
    if(by<-most)by=-most;
    if(!by)return;
    int up=by<0?by+tones:by,out[5];
    for(int i=0;i<count;i++) {
        int at=chord[i]-root;
        if(!is_ninth(chord,count,i))for(int k=0;k<up;k++)do at++;while(!has[at%12]);
        int to=i;while(to&&out[to-1]>at){out[to]=out[to-1];to--;} /* from the bass up */
        out[to]=at;
    }
    for(int i=0;i<count;i++)chord[i]=root+out[i]-(by<0?12:0);
}
static int pad_root(const float *p,int at) {return bt_pad_note(p,bt_choice(PAD_BASE,p[PAD_BASE])+at);}
static int turn_chosen(const float *p,int at,int *turn) {
    if(at>=16&&at<24)at-=8; /* as for its chord */
    int choice=at>=0&&at<16?bt_choice(PAD_TURN+at,p[PAD_TURN+at]):0;
    if(choice)*turn=choice-1-BT_TURNS;
    return choice;
}
/* How far two chords are: every note goes to the nearest one of the other chord. */
static int chord_distance(const int *a,int n,const int *b,int m) {
    int sum=0;
    for(int side=0;side<2;side++) {
        for(int i=0;i<n;i++){int least=1000;for(int k=0;k<m;k++){int far=abs(a[i]-b[k]);if(far<least)least=far;}sum+=least;}
        const int *c=a;int s=n;a=b;n=m;b=c;m=s;
    }
    return sum;
}
static int turn_of(const float *p,int at) {
    int turn=0;if(turn_chosen(p,at,&turn)||!bt_choice(PAD_NEAR,p[PAD_NEAR]))return turn;
    while(at<0)at+=8; /* only with the chromatic scale, where every row is alike */
    if(at%8==0)return 0;
    int first=at/8*8,near[5],chord[5],root=pad_root(p,at),size=chord_on(p,pad_root(p,first),pad_kind(p,first),near),count=chord_on(p,root,pad_kind(p,at),chord),has[12];
    if(!count)return 0;
    if(!size){near[0]=pad_root(p,first);size=1;}else if(turn_chosen(p,first,&turn))chord_turn(near,size,turn);
    int most=chord_tones(chord,count,has)-1,best=0,least=chord_distance(chord,count,near,size);
    for(int by=1;by<=most;by++)for(int side=-1;side<2;side+=2) {
        int other[5];memcpy(other,chord,sizeof(other));chord_turn(other,count,by*side);
        int far=chord_distance(other,count,near,size);if(far<least){least=far;best=by*side;}
    }
    return best;
}
static int fold(const int *chord,int count,uint8_t out[5]) {
    for(int i=0;i<count;i++){int note=chord[i];while(note>127)note-=12;while(note<0)note+=12;out[i]=(uint8_t)note;}
    return count;
}
int bt_pad_root_chord(const float *p,int note,uint8_t out[5]) {
    int chord[5];return fold(chord,chord_on(p,bt_pad_note(p,note),pad_kind(p,note-bt_choice(PAD_BASE,p[PAD_BASE])),chord),out);
}
int bt_pad_turn(const float *p,int note,int *tones) {
    int at=note-bt_choice(PAD_BASE,p[PAD_BASE]),chord[5],has[12],count=chord_on(p,bt_pad_note(p,note),pad_kind(p,at),chord);
    *tones=count?chord_tones(chord,count,has):0;if(!count)return 0;
    int turn=turn_of(p,at),most=*tones-1;return turn>most?most:turn<-most?-most:turn;
}
int bt_pad_chord(const float *p,int note,uint8_t out[5]) {
    int at=note-bt_choice(PAD_BASE,p[PAD_BASE]),chord[5],count=chord_on(p,bt_pad_note(p,note),pad_kind(p,at),chord);
    if(count)chord_turn(chord,count,turn_of(p,at));
    return fold(chord,count,out);
}
void bt_pad_neighbour(const float *p,int note,int side,float out[5]) {
    int at=note-bt_choice(PAD_BASE,p[PAD_BASE]),which=bt_choice(PAD_SCALE,p[PAD_SCALE]),size=scale[which].size;
    int other=at+side,column=at%8+side; /* the pad that plays that chord, for the kind chosen on it */
    if(which&&(column<0||column>7)) { /* beyond the row: the same degree in the other row, or in the nearest one */
        int degree=at/8*size+column,row=degree<0?0:degree/size;
        other=(row>1?1:row)*8+(degree%size+size)%size;
    }
    uint8_t from[5],to[5];int root=bt_pad_note(p,note),next=degree_note(p,pad_degree(p,note)+side);
    int chord[5],n=bt_pad_chord(p,note,from),m=chord_on(p,next,pad_kind(p,other),chord);
    if(m)chord_turn(chord,m,turn_of(p,other));
    fold(chord,m,to);
    for(int i=0;i<5;i++) {
        out[i]=(float)(n&&m&&i<n?to[i<m?i:m-1]-from[i]:next-root);
        if(fabsf(out[i])>24)out[i]=0; /* folded back at the end of the MIDI range */
    }
}
void bt_chord_name(const uint8_t *notes,int count,char *out,int size) {
    int has[24]={0};for(int i=1;i<count;i++)has[(notes[i]-notes[0]+120)%24]=1;
    int minor=has[3]||has[15],major=has[4]||has[16],flat=has[6]&&!has[7],sharp=has[8]&&!has[7];
    const char *seventh=has[11]?"MAJ7":has[10]?"7":"";char text[24];
    if(count==3&&has[12])snprintf(text,sizeof(text),"%s",flat?"DIM5":sharp?"AUG5":"5");
    else if(!minor&&!major) {
        const char *sus=has[2]?"SUS2":has[1]?"SUSB2":has[5]?"SUS4":"SUS#4";
        snprintf(text,sizeof(text),"%s%s%s",*seventh&&has[5]?seventh:"",sus,has[7]||(has[6]&&!has[5]&&!has[2]&&!has[1])?"":has[6]?"B5":has[8]?"#5":"");
    } else if(minor&&flat&&!has[10]&&!has[11]&&!has[8])snprintf(text,sizeof(text),"%s",has[9]?"DIM7":"DIM");
    else if(major&&sharp&&!has[9])snprintf(text,sizeof(text),"AUG%s",seventh);
    else {
        const char *sixth=*seventh?"":has[9]?"6":has[8]?"B6":"";
        int nine=has[14]&&*seventh;
        snprintf(text,sizeof(text),"%s%s%s%s%s",minor?"MIN":"",has[14]&&!nine&&!*sixth?"ADD9":nine?(has[11]?"MAJ9":"9"):seventh,sixth,flat?"B5":"",has[13]?"B9":has[15]&&major?"#9":"");
    }
    snprintf(out,(size_t)size,"%s",text);
}
int bt_pad_transpose(BTSynth *s,int by) {
    int at=bt_choice(PAD_OCTAVE,s->p[PAD_OCTAVE])*12+bt_choice(PAD_ROOT,s->p[PAD_ROOT])+by,top=bt_steps(PAD_OCTAVE)*12+11;
    if(at<0||at>top)return 0;
    bt_set(s,PAD_OCTAVE,at/12/(float)bt_steps(PAD_OCTAVE));bt_set(s,PAD_ROOT,at%12/(float)bt_steps(PAD_ROOT));return 1;
}
/* ---- arpeggiator ---- */
/* What the keys drive: nothing, the arpeggiator, the sequencer. An empty phrase would leave them mute: they play as usual. */
enum { DIRECT, ARPEGGIO, SEQUENCE };
#define BT_MIX 128 /* frames of the two sounds added at a time */
static int mode_of(const BTPerform *f,const BTSynth *s) {
    return f->preview?SEQUENCE:f->writing?DIRECT:bt_choice(SEQ_ON,s->p[SEQ_ON])?(bt_phrase_empty(&f->phrase)?DIRECT:SEQUENCE):bt_choice(ARP_MODE,s->p[ARP_MODE])?ARPEGGIO:DIRECT;
}
static int holding(const BTPerform *f,const BTSynth *s) { /* never while writing: letting go of the keys moves to the next step */
    return (!f->writing||f->preview)&&(f->pedal||bt_choice(ARP_HOLD,s->p[ARP_HOLD]));
}
/* Every note starts here. The sounds of keys and pads have BT_VOICES between them: what is already fading goes first, then
   the oldest of the pads, so that they never silence a note that is being held. */
static void strike(BTPerform *f,BTSynth *s,BTSynth *to,int channel,int note,int velocity,int owner) {
    BTSynth *other=to==s?f->pads:s;
    int legato=to->p[GLIDE]>0&&owner!=2&&to->voice[0].active; /* the mono line goes on in the voice it has */
    if(other&&!legato&&velocity&&bt_active(other))while(bt_active(to)+bt_active(other)>=BT_VOICES) {
        if(bt_steal(to,1)||bt_steal(other,1)||bt_steal(f->pads,0))continue;
        if(to==f->pads){memset(&to->pad,0,sizeof(to->pad));return;} /* only notes of the keys are left: the pad stays silent */
        bt_steal(s,0);
    }
    bt_owner_on(to,channel,note,velocity,owner);
}
static void release_held(BTPerform *f,BTSynth *s,int at) {
    BTHeld h=f->held[at];int apart=h.apart;if(apart)s=f->pads;
    memmove(f->held+at,f->held+at+1,(size_t)(f->count-at-1)*sizeof(BTHeld));f->count--;
    for(int i=0;i<h.chord_size;i++) {uint8_t *n=&f->chord[apart][h.channel][h.chord[i]];if(*n&&!--*n)bt_owner_off(s,h.channel,h.chord[i],2);}
    if(h.chord_size)return;
    if(!h.direct||!f->direct[apart][h.channel][h.note])return;
    if(!--f->direct[apart][h.channel][h.note])bt_note_off(s,h.channel,h.note);
    else if(h.pad)bt_pad_off(s,h.channel,h.note,1+h.source_channel*128+h.source_note); /* a key holds the same note: it keeps its own voice */
}
static void arp_silence(BTPerform *f,BTSynth *s) {
    for(int i=0;i<f->playing;i++)bt_owner_off(s,f->playing_channel[i],f->playing_note[i],1);
    f->playing=0;
}
static int arp_count(const BTPerform *f) {int n=0;for(int i=0;i<f->count;i++)n+=!f->held[i].direct;return n;}
static int keys_down(const BTPerform *f) {int n=0;for(int i=0;i<f->count;i++)n+=!f->held[i].pad&&f->held[i].down;return n;}
static void drop_latched(BTPerform *f,BTSynth *s) {
    for(int i=f->count-1;i>=0;i--)if(!f->held[i].down)release_held(f,s,i);
}
/* A plain note kept by HOLD that no longer sounds, because it decayed or the preset changed, is not held any more. */
static void drop_silent(BTPerform *f,BTSynth *s) {
    for(int i=f->count-1;i>=0;i--) {
        const BTHeld *h=&f->held[i];int sounds=0;if(h->down||!h->direct)continue;
        for(int k=0;k<BT_VOICES;k++)sounds|=s->voice[k].active&&s->voice[k].key&&s->voice[k].note==h->note&&s->voice[k].channel==h->channel;
        if(!sounds)release_held(f,s,i);
    }
}
int bt_arp_notes(const BTPerform *f,const float *p,uint8_t notes[BT_HELD]) {
    int n=0,sorted=bt_choice(ARP_MODE,p[ARP_MODE])!=5;
    for(int i=0;i<f->count;i++)if(!f->held[i].direct) {
        uint8_t note=f->held[i].note;int at=0,known=0;
        for(int j=0;j<n;j++)known|=notes[j]==note;
        if(known)continue;
        at=n;if(sorted)while(at&&notes[at-1]>note)at--;
        memmove(notes+at+1,notes+at,(size_t)(n-at));notes[at]=note;n++;
    }
    return n;
}
int bt_arp_index(int mode,int step,int total) {
    if(mode==2)return total-1-step%total;
    if(mode==3&&total>1){int at=step%(2*total-2);return at<total?at:2*total-2-at;}
    return step%total;
}
/* ---- sequencer ---- */
/* Degree of a seven-note scale an interval stands for. The tritone is a fifth when the phrase has no other. */
static int degree_of(const BTPhrase *f,int up,int *octave) {
    static const signed char degree[12]={0,1,1,2,2,3,4,4,5,5,6,6};
    int tone=((up%12)+12)%12,fourth=0,fifth=0;*octave=(up-tone)/12;
    if(tone!=6)return degree[tone];
    for(int i=0;i<f->steps;i++)for(int j=0;j<f->step[i].count;j++){int t=(f->step[i].note[j]-f->root+240)%12;fourth|=t==5;fifth|=t==7;}
    return fifth&&!fourth?3:4;
}
int bt_seq_note(const float *p,const BTPhrase *f,int note,int key) {
    static const unsigned char parent[16]={0,1,2,3,4,5,6,7,8,9,1,2,2,13,14,2};
    int which=bt_choice(PAD_SCALE,p[PAD_SCALE]),up=note-f->root,exact=key+up,out=exact;
    if(which&&bt_choice(SEQ_FOLLOW,p[SEQ_FOLLOW])) {
        int root=bt_choice(PAD_ROOT,p[PAD_ROOT]),inside=0;
        for(int i=0;i<scale[which].size;i++)inside|=scale[which].degree[i]==(exact-root+240)%12;
        if(scale[parent[which]].size!=7||(scale[which].size!=7&&inside)) { /* no degrees to count: the nearest note */
            for(int far=0;far<4&&!inside;far++)for(int side=-1;side<=1&&!inside;side+=2)for(int i=0;i<scale[which].size;i++)
                if(scale[which].degree[i]==(exact+side*far-root+240)%12){out=exact+side*far;inside=1;break;}
        } else {
            const unsigned char *degree=scale[parent[which]].degree;
            int tone=(key-root+240)%12,base=key-tone,from=0,octave;
            for(int i=0;i<7;i++)if(degree[i]<=tone)from=i; /* a key outside the scale counts as the note below it */
            int at=from+degree_of(f,up,&octave);
            out=base+degree[at%7]+12*(at/7+octave);
            if(scale[which].size!=7) { /* a scale with gaps: the nearest note it has */
                int found=0;for(int far=0;far<4&&!found;far++)for(int side=-1;side<=1&&!found;side+=2)for(int i=0;i<scale[which].size;i++)
                    if(scale[which].degree[i]==(out+side*far-root+240)%12){out+=side*far;found=1;break;}
            }
        }
    }
    while(out>127)out-=12;
    while(out<0)out+=12;
    return out;
}
int bt_seq_playing(const BTPerform *f) {return f->seq_key<0?-1:(f->seq_step+f->phrase.steps-1)%f->phrase.steps;}
static void seq_drop(BTPerform *f,BTSynth *s,int i) {
    bt_owner_off(s,f->playing_channel[i],f->playing_note[i],1);f->playing--;
    memmove(f->playing_note+i,f->playing_note+i+1,(size_t)(f->playing-i));
    memmove(f->playing_channel+i,f->playing_channel+i+1,(size_t)(f->playing-i));
    memmove(f->seq_off+i,f->seq_off+i+1,(size_t)(f->playing-i)*sizeof(double));
}
static const BTHeld *seq_key(const BTPerform *f) { /* the last key still down, or the last one that is kept */
    const BTHeld *kept=NULL,*down=NULL;
    for(int i=0;i<f->count;i++)if(!f->held[i].direct){kept=&f->held[i];if(kept->down)down=kept;}
    return down?down:kept;
}
/* Swing: of two steps the first gets longer and the second shorter, up to three to one. Triplets have their own, and stay. */
static double swung(const BTSynth *s,int step,int triplet,double length) {return triplet?length:length*(1+(step&1?-.5:.5)*s->p[SHUFFLE]);}
static double seq_time(const BTPerform *f,const BTSynth *s,int at) { /* the last step of an odd phrase has no pair */
    int steps=f->phrase.steps;at%=steps;
    return at==steps-1&&!(at&1)?f->seq_length:swung(s,at,strchr(bt_grid_names[f->phrase.grid],'T')!=NULL,f->seq_length);
}
/* Starts the notes of a step, before the ones they replace end: a mono preset slides when the gate is full. */
static void seq_play(BTPerform *f,BTSynth *s,const BTHeld *key,int at,double late) {
    const BTStep *step=&f->phrase.step[at];float gate=.05f+.95f*s->p[SEQ_GATE];
    int velocity=step->velocity*key->velocity/100,first=f->playing;
    if(velocity<1)velocity=1;
    if(velocity>127)velocity=127;
    for(int j=0;j<step->count;j++) {
        int note=bt_seq_note(s->p,&f->phrase,step->note[j],key->note),known=0;
        for(int i=first;i<f->playing;i++)known|=f->playing_note[i]==note;
        if(known||f->playing==BT_HELD)continue;
        for(int i=0;i<first;i++)if(f->playing_note[i]==note){seq_drop(f,s,i);first--;break;}
        strike(f,s,s,key->channel,note,velocity,1);
        f->playing_note[f->playing]=(uint8_t)note;f->playing_channel[f->playing]=key->channel;
        double left=0;for(int k=0;k<step->length;k++)left+=seq_time(f,s,at+k);
        left=left*gate-late;f->seq_off[f->playing++]=left<1?1:left;
    }
    if(step->count)while(first-->0)seq_drop(f,s,0);
}
static void seq_stop(BTPerform *f,BTSynth *s) {arp_silence(f,s);f->seq_key=-1;}
void bt_seq_rewind(BTPerform *f,BTSynth *s) {
    if(mode_of(f,s)==SEQUENCE)arp_silence(f,s);
    if(f->seq_step>=f->phrase.steps)f->seq_step=0;
    if(f->at>=f->phrase.steps)f->at=f->phrase.steps-1;
    f->chord_open=0;
}
/* Called before every piece of audio; returns how long nothing changes. */
static double seq_advance(BTPerform *f,BTSynth *s) {
    const BTHeld *key=seq_key(f);
    double length=bt_grid_beats(f->phrase.grid)*60./(40+bt_choice(ARP_BPM,s->p[ARP_BPM]))*s->sample_rate;
    f->seq_length=length;
    if(!key) { /* the time goes on for a moment: a key played right after the other does not start again */
        if(f->playing)arp_silence(f,s);
        f->seq_key=-1;
        if(f->seq_idle>s->sample_rate*.25){f->seq_step=0;f->seq_until=0;return 1e12;}
    } else {
        if(f->seq_idle>s->sample_rate*.25)f->seq_until=0; /* the first step is whole */
        f->seq_idle=0;
        if(f->seq_key!=key->note) {
            int first=f->seq_key<0,since=f->seq_step>0||f->seq_until>0;
            if(bt_choice(SEQ_AGAIN,s->p[SEQ_AGAIN])&&f->seq_fresh){f->seq_step=0;f->seq_until=0;}
            else if(since&&f->seq_until>seq_time(f,s,f->seq_step+f->phrase.steps-1)-length*.4) { /* a key that came a little late still changes this step */
                int now=(f->seq_step+f->phrase.steps-1)%f->phrase.steps;
                seq_play(f,s,key,now,seq_time(f,s,now)-f->seq_until);
            }
            (void)first;f->seq_key=key->note;
        }
        f->seq_fresh=0;
    }
    {double most=seq_time(f,s,f->seq_step+f->phrase.steps-1);if(f->seq_until>most)f->seq_until=most;}
    if(f->seq_until<=.5) {
        if(f->seq_step>=f->phrase.steps)f->seq_step=0;
        if(key)seq_play(f,s,key,f->seq_step,0);
        f->seq_until+=seq_time(f,s,f->seq_step);f->seq_step=(f->seq_step+1)%f->phrase.steps;
    }
    double next=f->seq_until;
    for(int i=f->playing-1;i>=0;i--){if(f->seq_off[i]<=.5)seq_drop(f,s,i);else if(f->seq_off[i]<next)next=f->seq_off[i];}
    return next;
}
static void arp_step(BTPerform *f,BTSynth *s,int full_gate) {
    uint8_t notes[BT_HELD],next_note[BT_HELD],next_channel[BT_HELD];
    int n=bt_arp_notes(f,s->p,notes),octaves=bt_choice(ARP_OCTAVES,s->p[ARP_OCTAVES])+1;
    int mode=bt_choice(ARP_MODE,s->p[ARP_MODE]),total=n*octaves,count=1,index=0;
    if(mode==6) {count=n;index=(f->step%octaves)*n;}
    else if(mode==4) {
        f->random^=f->random<<13;f->random^=f->random>>17;f->random^=f->random<<5;
        index=(int)(f->random%(unsigned)total);if(total>1&&index==f->last_index)index=(index+1)%total;
    } else index=bt_arp_index(mode,f->step,total);
    f->last_index=index;f->step++;
    int velocity[BT_HELD];
    for(int i=0;i<count;i++) {
        int base=notes[(index+i)%n],note=base+12*((index+i)/n);while(note>127)note-=12;
        velocity[i]=100;next_channel[i]=0;next_note[i]=(uint8_t)note;
        for(int j=0;j<f->count;j++)if(!f->held[j].direct&&f->held[j].note==base){velocity[i]=f->held[j].velocity;next_channel[i]=f->held[j].channel;}
    }
    /* With a full gate different notes overlap, which lets mono presets slide. */
    int repeated=0;for(int i=0;i<count;i++)for(int j=0;j<f->playing;j++)repeated|=next_note[i]==f->playing_note[j];
    if(!full_gate||repeated)arp_silence(f,s);
    int old=f->playing;uint8_t old_note[BT_HELD],old_channel[BT_HELD];
    memcpy(old_note,f->playing_note,sizeof(old_note));memcpy(old_channel,f->playing_channel,sizeof(old_channel));
    for(int i=0;i<count;i++) {
        strike(f,s,s,next_channel[i],next_note[i],velocity[i],1);
        f->playing_note[i]=next_note[i];f->playing_channel[i]=next_channel[i];
    }
    f->playing=count;
    for(int i=0;i<old;i++)bt_owner_off(s,old_channel[i],old_note[i],1);
}
/* The distance of the chord bend changed: the pads that are down reach the new one at once. */
static int pad_id(const BTHeld *h) {return 1+h->source_channel*128+h->source_note;}
static void pad_reach(const BTPerform *f,const BTSynth *s,const BTHeld *h,float next[5],float previous[5]) {
    int far=f->pad_shift>0?f->pad_shift:1,note=h->source_note+h->raised+(h->source_channel==BT_CONSOLE?bt_choice(PAD_BASE,s->p[PAD_BASE]):0);
    bt_pad_neighbour(s->p,note,far,next);bt_pad_neighbour(s->p,note,-far,previous);
}
static void reach_again(BTPerform *f,BTSynth *s) {
    for(int k=0;k<f->count;k++) {
        const BTHeld *h=&f->held[k];if(!h->pad)continue;
        BTSynth *to=h->apart?f->pads:s;
        float next[5],previous[5];int size=h->chord_size?h->chord_size:1;const uint8_t *notes=h->chord_size?h->chord:&h->note;
        pad_reach(f,s,h,next,previous);
        for(int i=0;i<size;i++) {
            if(!h->chord_size&&to->source[notes[i]]){to->neighbour[notes[i]][0]=next[i];to->neighbour[notes[i]][1]=previous[i];}
            for(int j=0;j<BT_VOICES;j++) {
                BTVoice *v=&to->voice[j];
                if(!v->active||!v->key||!v->pad||v->channel!=h->channel||v->note!=notes[i]||(v->owner==2)!=(h->chord_size>0))continue;
                int others=0; /* a note shared with a pad still down belongs to that one */
                if(v->pad!=pad_id(h))for(int o=0;o<f->count;o++)others|=f->held[o].pad&&pad_id(&f->held[o])==v->pad;
                if(!others){v->next=next[i];v->previous=previous[i];}
            }
        }
    }
}
/* Follow parameter changes: switching the arpeggiator never leaves a note stuck. */
static void sync(BTPerform *f,BTSynth *s) {
    int on=mode_of(f,s),hold=holding(f,s);
    if(f->pad_shift!=f->was_shift){f->was_shift=f->pad_shift;reach_again(f,s);}
    if(on!=f->was_on) {
        f->was_on=on;f->pedal=0;hold=holding(f,s);
        seq_stop(f,s);f->seq_step=0;f->seq_until=0;f->seq_idle=1e9;f->seq_fresh=1;
        if(on) { /* keys already down move into the arpeggiator; pads are left alone */
            for(int c=0;c<16;c++)if(s->pedal[c])bt_midi(s,(uint8_t)(0xb0|c),64,0);
            for(int i=0;i<f->count;i++) {
                BTHeld *h=&f->held[i];if(h->pad||!h->direct)continue;
                h->direct=0;if(f->direct[0][h->channel][h->note]&&!--f->direct[0][h->channel][h->note])bt_note_off(s,h->channel,h->note);
            }
            f->step=0;f->until_step=0;f->last_index=-1;
        } else {
            for(int i=f->count-1;i>=0;i--)if(!f->held[i].direct)release_held(f,s,i);
        }
    }
    if(f->was_holding&&!hold)drop_latched(f,s);
    f->was_holding=hold;
    drop_silent(f,s);
}
void bt_perform_apart(BTPerform *f,BTSynth *s,int on) {
    if(!f->pads||on==f->apart)return;
    for(int i=f->count-1;i>=0;i--)if(f->held[i].pad)release_held(f,s,i);
    f->apart=on;f->slid_size=0;if(!on)bt_hush(f->pads);
}
static void note_off(BTPerform *f,BTSynth *s,int channel,int note) {
    for(int i=0;i<f->count;i++) {
        BTHeld *h=&f->held[i];
        if(h->source_channel!=channel||h->source_note!=note||!h->down)continue;
        if(!h->pad&&holding(f,s))h->down=0;else release_held(f,s,i);
        if(f->writing&&!f->preview&&!f->count&&f->chord_open){f->chord_open=0;f->at=(f->at+1)%f->phrase.steps;f->revision++;} /* the chord is written */
        return;
    }
}
static void note_on(BTPerform *f,BTSynth *s,int channel,int note,int velocity) {
    int console=channel==BT_CONSOLE,pad=console||bt_pad_is_pad(s->p,channel,note),selected=bt_choice(MIDI_CHANNEL,s->p[MIDI_CHANNEL]);
    if(!pad&&selected&&channel!=selected-1)return;
    for(int i=0;i<f->count;i++) /* a repeated Note On replaces the previous one */
        if(f->held[i].source_channel==channel&&f->held[i].source_note==note){release_held(f,s,i);break;}
    BTHeld h={(uint8_t)channel,(uint8_t)note,(uint8_t)channel,(uint8_t)note,(uint8_t)velocity,1,1,(uint8_t)pad,{0},0,(uint8_t)(pad&&f->apart),(uint8_t)(pad&&!console&&f->pad_raise&&note<120?8:0)};
    BTSynth *to=h.apart?f->pads:s;
    if(pad) {
        note+=console?bt_choice(PAD_BASE,s->p[PAD_BASE]):h.raised;
        if(console||bt_choice(PAD_FIXED,s->p[PAD_FIXED]))velocity=bt_choice(PAD_VELOCITY,s->p[PAD_VELOCITY])+1;
        h.velocity=(uint8_t)velocity;f->last_pad_velocity=velocity;h.chord_size=(uint8_t)bt_pad_chord(s->p,note,h.chord);
        /* pads follow pitch bend and modulation of the keyboard channel */
        h.note=(uint8_t)bt_pad_note(s->p,note);h.channel=(uint8_t)f->keys_channel;
        f->last_pad_in=note;f->last_pad_out=h.note;
    } else {
        f->keys_channel=channel;
        /* transposition: keys only, so the pads stay in the key shown on their page */
        h.note=(uint8_t)bt_key_note(s->p,note);f->last_key=note;
        if(holding(f,s)&&!keys_down(f))drop_latched(f,s); /* a new chord replaces the latched one */
        if(mode_of(f,s)!=DIRECT) {
            h.direct=0;
            if(!arp_count(f)){f->step=0;f->until_step=0;f->last_index=-1;}
            f->seq_fresh=1;
        }
    }
    if(f->count==BT_HELD)release_held(f,s,0);
    f->held[f->count++]=h;
    if(f->writing&&!f->preview) { /* the first note replaces the step, the others join it */
        if(h.chord_size)for(int i=0;i<h.chord_size;i++)bt_phrase_put(&f->phrase,f->at,h.chord[i],velocity,!f->chord_open&&!i);
        else bt_phrase_put(&f->phrase,f->at,h.note,velocity,!f->chord_open);
        f->chord_open=1;f->revision++;
    }
    if(pad) { /* each voice slides from the one that had its place in the pad before, and knows the chords beside it */
        float next[5],previous[5];int size=h.chord_size?h.chord_size:1;const uint8_t *notes=h.chord_size?h.chord:&h.note;
        pad_reach(f,s,&h,next,previous);
        for(int i=0;i<size;i++) {
            BTPadNote about={0,0,next[i],previous[i],pad_id(&h)};
            if(f->pad_slide>0&&f->slid_size){about.slide=f->pad_slide;about.from=f->slid[i<f->slid_size?i:f->slid_size-1];}
            if(h.chord_size)f->chord[h.apart][h.channel][notes[i]]++;else f->direct[h.apart][h.channel][notes[i]]++;
            to->pad=about;strike(f,s,to,h.channel,notes[i],velocity,h.chord_size?2:0);
        }
        memcpy(f->slid,notes,(size_t)size);f->slid_size=size;
    } else if(h.direct){f->direct[0][h.channel][h.note]++;strike(f,s,s,h.channel,h.note,velocity,0);}
}
void bt_perform_pad(BTPerform *f,BTSynth *s,int pad,int down) {
    sync(f,s);
    if(down)note_on(f,s,BT_CONSOLE,pad,127);else note_off(f,s,BT_CONSOLE,pad);
}
/* A pad that is down plays again, after its chord has changed; not while writing, it would be written twice. */
void bt_perform_again(BTPerform *f,BTSynth *s,int pad) {
    if(f->writing)return;
    sync(f,s);int raise=f->pad_raise,base=bt_choice(PAD_BASE,s->p[PAD_BASE]);
    for(int left=f->count,i=0;left>0;left--) { /* the ones played again go to the end */
        BTHeld h=f->held[i];int at=h.source_note+h.raised-(h.source_channel==BT_CONSOLE?0:base);
        if(at>=16&&at<24)at-=8;
        if(!h.pad||!h.down||at!=pad){i++;continue;}
        f->pad_raise=h.raised;note_on(f,s,h.source_channel,h.source_note,h.velocity);
    }
    f->pad_raise=raise;
}
void bt_perform_midi(BTPerform *f,BTSynth *s,uint8_t status,uint8_t a,uint8_t b) {
    sync(f,s);
    int kind=status&0xf0,channel=status&15,selected=bt_choice(MIDI_CHANNEL,s->p[MIDI_CHANNEL]);
    if(status==0xff){bt_perform_panic(f);bt_panic(s);return;}
    if(kind==0x80||(kind==0x90&&!b)){note_off(f,s,channel,a);return;}
    if(kind==0x90){note_on(f,s,channel,a,b);return;}
    if(selected&&channel!=selected-1)return;
    if(kind==0xb0&&a==64&&mode_of(f,s)!=DIRECT){f->pedal=b>=64;sync(f,s);return;} /* pedal latches the arpeggio */
    if(kind==0xb0&&(a==120||a==123)) {
        arp_silence(f,s);while(f->count)release_held(f,s,f->count-1);
    }
    if(f->pads&&kind==0xb0&&(a==7||a==11||a>=120))bt_midi(f->pads,(uint8_t)(0xb0|channel),a,b); /* volume and silence are for everything */
    bt_midi(s,status,a,b);
}
void bt_perform_render(BTPerform *f,BTSynth *s,float *out,int frames) {
    static const float beats[7]={1,.75f,.5f,1/3.f,.25f,1/6.f,.125f};
    sync(f,s);float peak=0,own=0; /* of what is heard, and of the keys alone */
    BTSynth *t=f->pads;int pads=t&&(f->apart||!t->idle);
    if(pads){t->p[ARP_BPM]=s->p[ARP_BPM];t->p[TUNING]=s->p[TUNING];t->p[MIDI_CHANNEL]=0;} /* a preset may carry its own tempo: here the tempo is one */
    while(frames>0) {
        int n=frames,mode=mode_of(f,s);
        if(mode==SEQUENCE) {
            double next=seq_advance(f,s);if(next<n)n=(int)ceil(next);
            if(n<1)n=1;
        } else if(mode==ARPEGGIO&&arp_count(f)) {
            double length=beats[bt_choice(ARP_RATE,s->p[ARP_RATE])]*60./(40+bt_choice(ARP_BPM,s->p[ARP_BPM]))*s->sample_rate;
            float gate=.05f+.95f*s->p[ARP_GATE];int full=gate>.995f;
            int rate=bt_choice(ARP_RATE,s->p[ARP_RATE]),triplet=rate==3||rate==5;double now=swung(s,f->step-1,triplet,length);
            if(f->until_step>now)f->until_step=now; /* tempo raised meanwhile */
            if(f->until_step<=0) {
                arp_step(f,s,full);f->until_step+=swung(s,f->step-1,triplet,length);f->until_gate=full?1e12:f->until_step*gate;
            }
            if(f->until_step<n)n=(int)ceil(f->until_step);
            if(f->playing&&f->until_gate<n)n=(int)ceil(f->until_gate);
            if(n<1)n=1;
        } else if(f->playing)arp_silence(f,s);
        int both=0;
        if(pads) { /* both before the soft limit, which then works on the sum: one synth playing all the notes */
            float more[2*BT_MIX];if(n>BT_MIX)n=BT_MIX;
            bt_render_raw(t,more,n);both=!t->idle;
            if(both) {
                bt_render_raw(s,out,n);float top=0;if(s->peak>own)own=s->peak;
                float gain=f->pads_now,slope=(f->pads_gain-gain)/n;f->pads_now=f->pads_gain;
                for(int i=0;i<n*2;i++){if(!(i&1))gain+=slope;float x=out[i]+gain*more[i];out[i]=.95f*x/(1+fabsf(x));top=fmaxf(top,fabsf(out[i]));}
                if(top>peak)peak=top;
            }
        }
        if(!both){bt_render(s,out,n);if(s->peak>peak)peak=s->peak;if(s->peak>own)own=s->peak;}
        out+=n*2;frames-=n;f->until_step-=n;f->until_gate-=n;
        if(f->until_step<-1e6)f->until_step=-1e6;
        if(mode==SEQUENCE){f->seq_until-=n;f->seq_idle+=n;for(int i=0;i<f->playing;i++)f->seq_off[i]-=n;}
        else if(f->playing&&f->until_gate<=0)arp_silence(f,s);
    }
    s->peak=own;f->peak=peak;
}
