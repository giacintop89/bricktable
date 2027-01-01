/* SPDX-License-Identifier: GPL-3.0-only */
/* Copyright (C) 2026 giacintop89 */
/* Wavetable import: WAV files with a "clm " chunk, plain rows of 2048-sample
   frames, or single cycles of any length. Files are only read. */
#include "synth.h"
#include <ctype.h>
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#define LARGEST (24u*1024*1024)
static uint32_t u32(const unsigned char *p) {return p[0]|p[1]<<8|p[2]<<16|(uint32_t)p[3]<<24;}
static unsigned u16(const unsigned char *p) {return p[0]|(unsigned)p[1]<<8;}
static float sample(const unsigned char *p,int format,int bits) {
    if(format==3) {
        float x;if(bits==64){double d;memcpy(&d,p,8);x=(float)d;}else memcpy(&x,p,4);
        return isfinite(x)?fmaxf(-8,fminf(8,x)):0;
    }
    if(bits==8)return (p[0]-128)/128.f;
    if(bits==16)return (int16_t)u16(p)/32768.f;
    if(bits==24)return (int32_t)((uint32_t)p[0]<<8|(uint32_t)p[1]<<16|(uint32_t)p[2]<<24)/2147483648.f;
    return (int32_t)u32(p)/2147483648.f;
}
int bt_import_wav(BTSynth *s,const char *path,int slot) {
    FILE *f=fopen(path,"rb");if(!f)return -1;
    unsigned char head[40],*data=NULL;float *mono=NULL;int result=-1;const char *problem="not a WAV file";
    long total=fseek(f,0,SEEK_END)?-1:ftell(f);rewind(f);
    if(total<44||(unsigned long)total>LARGEST){problem=total<44?problem:"file too large";goto end;}
    if(fread(head,1,12,f)!=12||memcmp(head,"RIFF",4)||memcmp(head+8,"WAVE",4))goto end;
    int format=0,channels=0,bits=0,size=0;size_t audio=0;uint32_t bytes=0;
    for(size_t at=12;at+8<=(size_t)total;) {
        unsigned char *c=head;memset(head,0,sizeof(head));if(fseek(f,(long)at,SEEK_SET)||fread(head,1,sizeof(head),f)<8)goto end;
        uint32_t n=u32(c+4),room=(uint32_t)((size_t)total-at-8);if(n>room)n=room;
        if(!memcmp(c,"fmt ",4)&&n>=16) {
            format=(int)u16(c+8);channels=(int)u16(c+10);bits=(int)u16(c+22);
            if(format==0xfffe&&n>=26)format=(int)u16(c+32); /* extensible */
        } else if(!memcmp(c,"clm ",4)&&n>=4) {
            char text[16]={0};memcpy(text,c+8,n<15?n:15);
            if(sscanf(text,"<!>%d",&size)!=1||size<8||size>65536)size=0;
        } else if(!memcmp(c,"data",4)&&!audio){audio=at+8;bytes=n;}
        at+=8+(size_t)n+(n&1);
    }
    problem="audio format not supported";
    if(!audio||channels<1||channels>8||!((format==1&&(bits==8||bits==16||bits==24||bits==32))||(format==3&&(bits==32||bits==64))))goto end;
    int stride=channels*bits/8,length=(int)(bytes/(uint32_t)stride);
    if(!size)size=length>=4096&&length%2048==0?2048:length; /* no marker: the usual size, else one cycle */
    problem="not a wavetable (it takes frames of 2048 samples or a single cycle)";
    if(size<8||length<size||(size==length&&size>8192&&size!=65536/2))goto end;
    int count=length/size;
    /* A large table has hundreds of frames and only BT_FRAMES of them are used: the others stay on the card. */
    int kept=count>BT_FRAMES?BT_FRAMES:count;size_t frame=(size_t)size*(size_t)stride;
    mono=malloc((size_t)kept*(size_t)size*sizeof(float));data=malloc(frame);if(!mono||!data)goto end;
    problem="reading failed";
    for(int k=0;k<kept;k++) {
        size_t from=audio+(size_t)(count>kept?bt_table_frame(k,count):k)*frame;
        if(fseek(f,(long)from,SEEK_SET)||fread(data,1,frame,f)!=frame)goto end;
        for(int i=0;i<size;i++)mono[(size_t)k*size+i]=sample(data+(size_t)i*(size_t)stride,format,bits);
    }
    bt_table_fill(s,slot,mono,kept,size);result=0;
end:
    if(result)fprintf(stderr,"Table ignored, %s: %s\n",problem,path);
    free(mono);free(data);fclose(f);return result;
}

/* ---- library ---- */
static const char *builtin[BT_BUILTIN]={"BASE","PULSE","SYNC","VOICE","FM","FM BELL","DIGITAL 80","ORGAN","GROWL","8 BIT","CHOIR","FOLD"};
static char *files[BT_ENTRIES],names[BT_ENTRIES][BT_TABLE_NAME],root[512];static int file_count;
static void clean_name(const char *path,char *out) {
    const char *base=strrchr(path,'/');base=base?base+1:path;int n=0;
    size_t length=strlen(base);if(length>4)length-=4; /* .wav */
    for(size_t i=0;i<length&&n<BT_TABLE_NAME-1;i++) {
        int c=toupper((unsigned char)base[i]);
        if(c=='_')c=' ';
        if(c<128&&(isalnum(c)||strchr("-+.#() ",c))&&!(c==' '&&(!n||out[n-1]==' ')))out[n++]=(char)c;
    }
    while(n&&out[n-1]==' ')n--;
    out[n]=0;if(!n)strcpy(out,"TABLE");
}
static void scan(const char *relative,int depth) {
    char path[1024];int n=snprintf(path,sizeof(path),"%s/%s",root,relative);if(n<0||n>=(int)sizeof(path))return;
    DIR *d=opendir(path);if(!d)return;
    for(struct dirent *e;(e=readdir(d));) {
        if(e->d_name[0]=='.')continue; /* also the ._ files macOS leaves on the card */
        char item[768],full[1024];struct stat info;
        n=snprintf(item,sizeof(item),"%s%s%s",relative,*relative?"/":"",e->d_name);if(n<0||n>=(int)sizeof(item))continue;
        n=snprintf(full,sizeof(full),"%s/%s",root,item);if(n<0||n>=(int)sizeof(full)||stat(full,&info))continue;
        size_t length=strlen(item);
        if(S_ISDIR(info.st_mode)){if(depth<4)scan(item,depth+1);}
        else if(length>4&&!strcasecmp(item+length-4,".wav")&&file_count<BT_ENTRIES-BT_BUILTIN) {
            char *copy=malloc(length+1);if(copy){memcpy(copy,item,length+1);files[file_count++]=copy;}
        }
    }
    closedir(d);
}
static int order(const void *a,const void *b) {return strcasecmp(*(char*const*)a,*(char*const*)b);}
int bt_library_scan(const char *folder) {
    while(file_count)free(files[--file_count]);
    snprintf(root,sizeof(root),"%s",folder);scan("",0);
    qsort(files,(size_t)file_count,sizeof(files[0]),order);
    for(int i=0;i<file_count;i++)clean_name(files[i],names[i]);
    return bt_library_count();
}
int bt_library_count(void) {return BT_BUILTIN+file_count;}
const char *bt_library_name(int entry) {
    return entry<0||entry>=bt_library_count()?"?":entry<BT_BUILTIN?builtin[entry]:names[entry-BT_BUILTIN];
}
const char *bt_library_path(int entry) {return entry<BT_BUILTIN||entry>=bt_library_count()?"":files[entry-BT_BUILTIN];}
int bt_library_find(const char *text) {
    for(int i=0;i<bt_library_count();i++)if(!strcmp(i<BT_BUILTIN?builtin[i]:files[i-BT_BUILTIN],text))return i;
    return -1;
}
int bt_slot_reserve(BTSynth *s) {
    int wanted[2]={bt_choice(TABLE_A,s->p[TABLE_A]),bt_choice(TABLE_B,s->p[TABLE_B])},best=-1;
    for(int i=BT_BUILTIN;i<BT_SLOTS;i++) { /* least recently used, never one that is sounding or about to */
        int held=s->slot_entry[i];
        if(i==s->slot[0]||i==s->slot[1]||(held>=0&&(held==wanted[0]||held==wanted[1])))continue;
        if(best<0||s->slot_used[i]<s->slot_used[best])best=i;
    }
    if(s->slot_entry[best]>=0)s->slot_of[s->slot_entry[best]]=-1;
    s->slot_entry[best]=-1;return best;
}
int bt_library_read(BTSynth *s,int entry,int slot) {
    if(entry<BT_BUILTIN||entry>=bt_library_count())return 0;
    char path[1024];snprintf(path,sizeof(path),"%s/%s",root,files[entry-BT_BUILTIN]);
    return bt_import_wav(s,path,slot)==0;
}
void bt_slot_publish(BTSynth *s,int entry,int slot,int ok) {
    if(ok){s->slot_entry[slot]=entry;s->slot_used[slot]=++s->slot_clock;}
    s->slot_of[entry]=(int16_t)(ok?slot:-2);
}
