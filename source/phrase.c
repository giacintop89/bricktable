/* SPDX-License-Identifier: GPL-3.0-only */
/* Copyright (C) 2026 giacintop89 */
#include "phrase.h"
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

const char *bt_grid_names[BT_GRIDS]={"1/4","1/8","1/8T","1/16","1/16T","1/32"};
static const int per_beat[BT_GRIDS]={1,2,3,4,6,8};
float bt_grid_beats(int grid) {return 1.f/per_beat[grid<0||grid>=BT_GRIDS?3:grid];}
void bt_phrase_new(BTPhrase *f) {memset(f,0,sizeof(*f));f->steps=16;f->grid=3;f->root=60;}
int bt_phrase_empty(const BTPhrase *f) {for(int i=0;i<f->steps;i++)if(f->step[i].count)return 0;return 1;}
void bt_phrase_tidy(BTPhrase *f) {
    int next=f->steps;
    for(int i=f->steps-1;i>=0;i--) {
        BTStep *s=&f->step[i];if(!s->count)continue;
        if(s->length<1)s->length=1;
        if(i+s->length>next)s->length=(uint8_t)(next-i);
        next=i;
    }
}
int bt_phrase_note_at(const BTPhrase *f,int at) {
    for(int i=at;i>=0;i--)if(f->step[i].count)return i+f->step[i].length>at?i:-1;
    return -1;
}
void bt_phrase_put(BTPhrase *f,int at,int note,int velocity,int first) {
    if(at<0||at>=f->steps||note<0||note>127)return;
    BTStep *s=&f->step[at];
    if(first||!s->count){memset(s,0,sizeof(*s));s->length=1;s->velocity=(uint8_t)(velocity<1?1:velocity>127?127:velocity);}
    for(int i=0;i<s->count;i++)if(s->note[i]==note)return;
    if(s->count<BT_STEP_NOTES)s->note[s->count++]=(uint8_t)note;
    bt_phrase_tidy(f);
}
void bt_phrase_clear(BTPhrase *f,int at) {
    if(at<0||at>=f->steps)return;
    int from=bt_phrase_note_at(f,at);
    if(from>=0&&from<at)f->step[from].length=(uint8_t)(at-from); /* the pause ends the note that was sounding */
    memset(&f->step[at],0,sizeof(BTStep));
}
void bt_phrase_tie(BTPhrase *f,int at) {
    if(at<1||at>=f->steps)return;
    int from=at-1;while(from>=0&&!f->step[from].count)from--;
    if(from<0)return;
    memset(&f->step[at],0,sizeof(BTStep));f->step[from].length=(uint8_t)(at-from+1);bt_phrase_tidy(f);
}
void bt_phrase_move(BTPhrase *f,int at,int by) {
    if(at<0||at>=f->steps)return;
    BTStep *s=&f->step[at];
    if(!s->count) { /* an empty step starts from the note before it */
        int from=at;while(from>=0&&!f->step[from].count)from--;
        bt_phrase_put(f,at,from>=0?f->step[from].note[0]:f->root,from>=0?f->step[from].velocity:100,1);return;
    }
    for(int i=0;i<s->count;i++)if(s->note[i]+by<0||s->note[i]+by>127)return;
    for(int i=0;i<s->count;i++)s->note[i]=(uint8_t)(s->note[i]+by);
}
void bt_phrase_stretch(BTPhrase *f,int at,int by) {
    if(at<0||at>=f->steps||!f->step[at].count)return;
    int length=f->step[at].length+by;if(length<1)length=1;
    if(length>BT_STEPS)length=BT_STEPS;
    f->step[at].length=(uint8_t)length;bt_phrase_tidy(f);
}
static int note_before(const BTPhrase *f,int at) {while(at>=0&&!f->step[at].count)at--;return at;}
int bt_phrase_accent(BTPhrase *f,int at) {
    if(at<0||at>=f->steps||(at=note_before(f,at))<0)return -1;
    f->step[at].velocity=f->step[at].velocity>=BT_ACCENT?100:127;return at;
}
int bt_phrase_repeat(BTPhrase *f,int at) {
    if(at<1||at>=f->steps)return 0;
    int from=note_before(f,at-1);if(from<0)return 0;
    f->step[at]=f->step[from];bt_phrase_tidy(f);return f->step[at].length;
}
int bt_phrase_double(BTPhrase *f) {
    if(f->steps*2>BT_STEPS)return 0;
    memcpy(&f->step[f->steps],f->step,(size_t)f->steps*sizeof(BTStep));f->steps*=2;return 1;
}
void bt_phrase_turn(BTPhrase *f,int by) {
    BTStep old[BT_STEPS];memcpy(old,f->step,sizeof(old));
    for(int i=0;i<f->steps;i++)f->step[((i+by)%f->steps+f->steps)%f->steps]=old[i];
    bt_phrase_tidy(f);
}
int bt_phrase_transpose(BTPhrase *f,int by) {
    for(int i=0;i<f->steps;i++)for(int k=0;k<f->step[i].count;k++)if(f->step[i].note[k]+by<0||f->step[i].note[k]+by>127)return 0;
    for(int i=0;i<f->steps;i++)for(int k=0;k<f->step[i].count;k++)f->step[i].note[k]=(uint8_t)(f->step[i].note[k]+by);
    return 1;
}
/* ---- MIDI files ---- */
typedef struct { const uint8_t *at,*end;int bad; } Reader;
static int byte(Reader *r) {if(r->at>=r->end){r->bad=1;return 0;}return *r->at++;}
static uint32_t number(Reader *r) {uint32_t v=0;for(int i=0;i<4;i++){int b=byte(r);v=v<<7|(uint32_t)(b&127);if(!(b&128))return v;}r->bad=1;return 0;}
static uint32_t big(const uint8_t *p,int n) {uint32_t v=0;while(n--)v=v<<8|*p++;return v;}
typedef struct { uint32_t from,to;uint8_t note,velocity,channel,open; } Event;
#define EVENTS 4096
typedef struct {
    Event *event;int count,bpm,key,bar_num,bar_den;uint32_t end;
    int our_root,our_grid,our_steps;
} Song;
static void track(Reader *r,Song *s) {
    uint32_t now=0;int running=0;
    while(r->at<r->end&&!r->bad) {
        now+=number(r);int b=byte(r);
        if(now>0x7fffffffu){r->bad=1;break;}
        if(b==0xff) {
            int kind=byte(r);uint32_t n=number(r);const uint8_t *p=r->at;
            if(r->bad||n>(uint32_t)(r->end-r->at)){r->bad=1;break;}
            r->at+=n;running=0;
            if(kind==0x2f)break;
            if(kind==0x51&&n==3&&!s->bpm&&big(p,3))s->bpm=(int)lround(60000000./big(p,3));
            if(kind==0x58&&n>=2&&!s->bar_num&&p[0]&&p[1]<6){s->bar_num=p[0];s->bar_den=1<<p[1];}
            if(kind==0x59&&n==2&&s->key<0&&(int8_t)p[0]>=-7&&(int8_t)p[0]<=7)s->key=((int8_t)p[0]*7+84+(p[1]==1?9:0))%12;
            if(kind==1&&n<40){char text[40];memcpy(text,p,n);text[n]=0;sscanf(text,"BrickTable root %d grid %d steps %d",&s->our_root,&s->our_grid,&s->our_steps);}
            continue;
        }
        if(b==0xf0||b==0xf7){uint32_t n=number(r);if(r->bad||n>(uint32_t)(r->end-r->at)){r->bad=1;break;}r->at+=n;running=0;continue;}
        int first=b;
        if(b&128){running=b;if((b&0xf0)==0xf0){r->bad=1;break;}first=byte(r);}
        if(!running){r->bad=1;break;}
        int kind=running&0xf0,second=kind==0xc0||kind==0xd0?0:byte(r);
        if(r->bad||first>127||second>127){r->bad=1;break;}
        if(kind!=0x90&&kind!=0x80)continue;
        if((running&15)==9)continue; /* drums */
        for(int i=s->count-1;i>=0;i--) { /* a note ends at its Note Off, or where it is played again */
            Event *e=&s->event[i];
            if(e->open&&e->note==first&&e->channel==(running&15)){e->open=0;e->to=now;break;}
        }
        if(kind==0x90&&second&&s->count<EVENTS)s->event[s->count++]=(Event){now,now,(uint8_t)first,(uint8_t)second,(uint8_t)(running&15),1};
    }
    for(int i=0;i<s->count;i++)if(s->event[i].open){s->event[i].open=0;s->event[i].to=now;}
    if(now>s->end)s->end=now;
}
static int parse(BTPhrase *f,const uint8_t *data,size_t size) {
    if(size<14||memcmp(data,"MThd",4)||big(data+4,4)<6)return -1;
    int tracks=(int)big(data+10,2),division=(int)big(data+12,2);
    if(!division||division&0x8000)return -1; /* time in frames, not in beats */
    Song s={.key=-1,.our_root=-1,.our_grid=-1,.our_steps=0};s.event=malloc(EVENTS*sizeof(Event));if(!s.event)return -1;
    size_t at=8+(size_t)big(data+4,4);int damaged=0;
    while(tracks>0&&at+8<=size) {
        size_t n=big(data+at+4,4),left=size-at-8;if(n>left){n=left;damaged=1;}
        if(!memcmp(data+at,"MTrk",4)){Reader r={data+at+8,data+at+8+n,0};track(&r,&s);damaged|=r.bad;tracks--;}
        at+=8+n;
    }
    if(damaged||!s.count){free(s.event);return -1;}
    /* silence before the first note stays only as a part of its bar */
    uint32_t bar=(uint32_t)(division*4/(s.bar_den?s.bar_den:4)*(s.bar_num?s.bar_num:4)),first=UINT32_MAX,last=0;
    if(!bar)bar=(uint32_t)division*4;
    for(int i=0;i<s.count;i++){if(s.event[i].from<first)first=s.event[i].from;if(s.event[i].to>last)last=s.event[i].to;}
    first=first/bar*bar;
    /* the widest grid on which every note begins; small shifts of a played phrase are allowed */
    int grid=s.our_grid;double least=1e9;
    if(grid<0||grid>=BT_GRIDS) {
        grid=3;
        for(int g=0;g<BT_GRIDS;g++) {
            double worst=0,total=0,step=division/(double)per_beat[g];
            for(int i=0;i<s.count;i++) {
                double x=(s.event[i].from-first)/step,off=fabs(x-round(x))*step/division;total+=off;if(off>worst)worst=off;
                double length=(s.event[i].to-s.event[i].from)/step;if(length<.45)total+=.02; /* its notes would become longer */
            }
            if(worst<=.021){grid=g;break;}
            total=total/s.count+.004*per_beat[g];if(total<least){least=total;grid=g;}
        }
    }
    double step=division/(double)per_beat[grid];
    int length=(int)ceil((last-first)/step-.3),of_bar=(int)lround(bar/step),cut=0;
    if(s.our_steps>0)length=s.our_steps;
    else if(of_bar>0){if((s.end>first)&&s.end-first>(uint32_t)(length*step))length=(int)lround((s.end-first)/step);length=(length+of_bar-1)/of_bar*of_bar;}
    if(length<1)length=1;
    if(length>BT_STEPS){length=BT_STEPS;cut=1;}
    bt_phrase_new(f);f->grid=grid;f->steps=length;f->bpm=s.bpm<40||s.bpm>240?0:s.bpm;
    int earliest=0;
    for(int i=0;i<s.count;i++) {
        const Event *e=&s.event[i];int where=(int)lround((e->from-first)/step),lasts=(int)lround((e->to-e->from)/step);
        if(where>=length)continue;
        BTStep *k=&f->step[where];
        if(!k->count){k->length=(uint8_t)(lasts<1?1:lasts>BT_STEPS?BT_STEPS:lasts);k->velocity=e->velocity;}
        else if(lasts>k->length)k->length=(uint8_t)(lasts>BT_STEPS?BT_STEPS:lasts);
        int known=0;for(int j=0;j<k->count;j++)known|=k->note[j]==e->note;
        if(!known&&k->count<BT_STEP_NOTES)k->note[k->count++]=e->note;
        if(e->from<s.event[earliest].from||(e->from==s.event[earliest].from&&e->note<s.event[earliest].note))earliest=i;
    }
    bt_phrase_tidy(f);
    if(s.our_root>=0&&s.our_root<128)f->root=s.our_root;
    else { /* the tonic of the key signature, or else the first note, in the octave nearest to the notes */
        int tonic=s.key>=0?s.key:s.event[earliest].note%12;double middle=0;
        for(int i=0;i<s.count;i++)middle+=s.event[i].note;
        middle/=s.count;f->root=tonic;while(f->root+6<middle&&f->root+12<128)f->root+=12;
    }
    free(s.event);return cut;
}
int bt_phrase_read(BTPhrase *f,const char *path) {
    FILE *in=fopen(path,"rb");if(!in)return -1;
    size_t size=0,room=1<<20;uint8_t *data=malloc(room);
    if(data)size=fread(data,1,room,in);
    int result=data&&size<room?parse(f,data,size):-1;
    free(data);fclose(in);
    if(result>=0) {
        const char *name=strrchr(path,'/');name=name?name+1:path;
        snprintf(f->name,sizeof(f->name),"%s",name);char *dot=strrchr(f->name,'.');if(dot&&strlen(dot)<=5)*dot=0;
    }
    return result;
}
typedef struct { uint8_t data[8192];size_t size; } Writer;
static void put(Writer *w,int n,uint32_t v) {while(n--)if(w->size<sizeof(w->data))w->data[w->size++]=(uint8_t)(v>>(8*n));}
static void put_time(Writer *w,uint32_t v) {if(v>=16384)put(w,1,128|(v>>14));if(v>=128)put(w,1,128|(v>>7&127));put(w,1,v&127);}
#define PPQ 96
int bt_phrase_write(const BTPhrase *f,const char *path,int bpm) {
    Writer *w=calloc(1,sizeof(*w));if(!w)return -1;
    char text[64];uint32_t step=(uint32_t)(PPQ/per_beat[f->grid]),wrote=0;
    put_time(w,0);put(w,3,0xff5103);put(w,3,60000000u/(uint32_t)(bpm>0?bpm:120));
    snprintf(text,sizeof(text),"BrickTable root %d grid %d steps %d",f->root,f->grid,f->steps);
    put_time(w,0);put(w,2,0xff01);put_time(w,(uint32_t)strlen(text));for(const char *c=text;*c;c++)put(w,1,(uint8_t)*c);
    for(int i=0;i<f->steps;i++) {
        const BTStep *s=&f->step[i];if(!s->count)continue;
        for(int j=0;j<s->count;j++){put_time(w,(uint32_t)i*step-wrote);wrote=(uint32_t)i*step;put(w,1,0x90);put(w,1,s->note[j]);put(w,1,s->velocity);}
        for(int j=0;j<s->count;j++){uint32_t to=(uint32_t)(i+s->length)*step;put_time(w,to-wrote);wrote=to;put(w,1,0x80);put(w,1,s->note[j]);put(w,1,64);}
    }
    put_time(w,(uint32_t)f->steps*step-wrote);put(w,3,0xff2f00);
    uint8_t head[22]={'M','T','h','d',0,0,0,6,0,0,0,1,0,PPQ,'M','T','r','k'};
    for(int i=0;i<4;i++)head[18+i]=(uint8_t)(w->size>>(8*(3-i)));
    FILE *out=fopen(path,"wb");int bad=!out||w->size>=sizeof(w->data);
    if(out){bad|=fwrite(head,1,sizeof(head),out)!=sizeof(head)||fwrite(w->data,1,w->size,out)!=w->size;bad|=fclose(out)!=0;}
    free(w);return bad?-1:0;
}
static char names[BT_PHRASES][BT_PHRASE_NAME];static int found;
static int order(const void *a,const void *b) {return strcasecmp(a,b);}
int bt_phrase_scan(const char *folder) {
    DIR *d=opendir(folder);found=0;if(!d)return 0;
    for(struct dirent *e;(e=readdir(d))&&found<BT_PHRASES;) {
        size_t n=strlen(e->d_name);
        if(e->d_name[0]=='.'||n<5||strcasecmp(e->d_name+n-4,".mid")||n-4>=BT_PHRASE_NAME)continue;
        memcpy(names[found],e->d_name,n-4);names[found++][n-4]=0;
    }
    closedir(d);qsort(names,(size_t)found,sizeof(names[0]),order);return found;
}
int bt_phrase_count(void) {return found;}
const char *bt_phrase_name(int i) {return i>=0&&i<found?names[i]:"";}
int bt_phrase_find(const char *name) {for(int i=0;i<found;i++)if(!strcasecmp(names[i],name))return i;return -1;}
