/* SPDX-License-Identifier: GPL-3.0-only */
/* Copyright (C) 2026 giacintop89 */
#include "synth.h"
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
/* One preset per line: group|name|table A|table B|28 values from 0 to 1, in the order of the
   parameters, without MIDI channel, transposition and tables, then, for presets that have
   their own, tempo (- leaves it as it is), LFO 1 sync, LFO 2 rate, depth, destination and sync,
   shape and side of LFO 1, shape and side of LFO 2, drive and its kind, equalizer on, then shape,
   frequency, gain and Q of its bands, compressor, reverb and its length, echo in time, attack, sustain and release of the filter envelope, pan, kind of filter, level after the equalizer.
   What is missing at the end has its usual value. Lines starting with # are comments. */
#define NO_TEMPO -1
#define OLD_MORE 10
#define MORE (OLD_MORE+BT_LAST_SOUND-DRIVE+1)
#define FENV (OLD_MORE+FENV_ATTACK-DRIVE) /* these three: their usual value depends on the rest of the sound */
typedef struct { char name[BT_PRESET_NAME],group[BT_PRESET_NAME];int mine;unsigned id;float v[ARP_MODE],more[MORE]; } Item;
static int more_param(int i) {
    static const int old[OLD_MORE]={ARP_BPM,LFO_SYNC,LFO2_RATE,LFO2_DEPTH,LFO2_DEST,LFO2_SYNC,LFO_SHAPE,LFO_SIDE,LFO2_SHAPE,LFO2_SIDE};
    return i<OLD_MORE?old[i]:DRIVE+i-OLD_MORE;
}
static const float *usual(void) {
    static float all[BT_PARAMS],v[MORE]={NO_TEMPO,0,.35f,0,TO_FILTER/5.f};
    if(!all[EQ_ON]){bt_effects_defaults(all);for(int i=OLD_MORE;i<MORE;i++)v[i]=all[more_param(i)];}
    return v;
}
#define MINE "USER"
#define MINE_FILE "USER.txt"
#define FOLDER_LINE "#folder "
static Item *bank;static int bank_count;static unsigned last_id;
/* Folders in the order of the presets. The personal ones come last and are the groups of
   USER.txt; a line "#folder NAME" there keeps their order, and the empty ones. */
#define PERSONAL 32
typedef char Name[BT_PRESET_NAME];
static struct { Name name;int first,count,mine; } folder[BT_FOLDERS];static int folder_count;
static Name mine[PERSONAL];static int mine_count;
/* Lines of USER.txt that are not presets today: comments, tables that are missing, mistakes. */
static char *kept[BT_BANK];static int kept_count;static long long known_size;
static int stored(int param) {return param!=MIDI_CHANNEL&&param!=TRANSPOSE&&param!=TABLE_A&&param!=TABLE_B;}
static int parse(char *line,Item *o) {
    char *field[5],*at=line;
    for(int i=0;i<5;i++){field[i]=at;if(i<4){at=strchr(at,'|');if(!at)return 0;*at++=0;}}
    if(!*field[0]||!*field[1]||strlen(field[0])>=sizeof(o->group)||strlen(field[1])>=sizeof(o->name))return 0;
    for(int i=0;i<2;i++)for(char *c=field[i];*c;c++)if(*c<32||*c>126)return 0;
    memset(o,0,sizeof(*o));strcpy(o->group,field[0]);strcpy(o->name,field[1]);
    at=field[4];
    for(int i=0;i<ARP_MODE;i++)if(stored(i)) {
        char *end;float x=strtof(at,&end);if(end==at||!isfinite(x)||x<0||x>1)return 0;
        o->v[i]=x;at=end;
    }
    if(fabsf(o->v[LFO_DEST]-.5f)<.001f)o->v[LFO_DEST]=bt_lfo_dest(TO_FILTER); /* files up to 0.7 had three destinations */
    memcpy(o->more,usual(),sizeof(o->more));int given=0;
    for(int i=0;i<MORE;i++) {
        while(*at==' ')at++;
        if(!i&&*at=='-'){at++;given++;continue;}
        char *end;float x=strtof(at,&end);if(end==at||!isfinite(x)||x<0||x>1)break;
        o->more[i]=x;at=end;given++;
    }
    if(given<FENV+3){float all[BT_PARAMS];memcpy(all,o->v,sizeof(o->v));bt_fenv_usual(all);for(int i=FENV;i<FENV+3;i++)o->more[i]=all[more_param(i)];}
    for(int k=0;k<2;k++){int entry=bt_library_find(field[2+k]);if(entry<0)return -1;o->v[TABLE_A+k]=entry/(float)(BT_ENTRIES-1);}
    return 1;
}
static int add_mine(const char *name) { /* index among the personal folders, -1 when full */
    for(int i=0;i<mine_count;i++)if(!strcmp(mine[i],name))return i;
    if(mine_count==PERSONAL)return -1;
    strcpy(mine[mine_count],name);return mine_count++;
}
static void add_folder(const char *name,int first,int is_mine) {
    if(folder_count==BT_FOLDERS)return;
    strcpy(folder[folder_count].name,name);folder[folder_count].first=first;folder[folder_count].count=0;folder[folder_count++].mine=is_mine;
}
/* Personal presets sorted by folder, keeping their order inside it; then the list of folders. */
static void arrange(void) {
    int start=0;while(start<bank_count&&!bank[start].mine)start++;
    for(int i=start+1;i<bank_count;i++) {
        Item o=bank[i];int at=i,want=add_mine(o.group);
        while(at>start&&add_mine(bank[at-1].group)>want){bank[at]=bank[at-1];at--;}
        bank[at]=o;
    }
    folder_count=0;
    for(int i=0;i<BT_PRESETS+start;i++) {
        if(!i||strcmp(bt_preset_group(i),bt_preset_group(i-1)))if(folder_count<BT_FOLDERS-PERSONAL)add_folder(bt_preset_group(i),i,0);
        folder[folder_count-1].count++;
    }
    for(int k=0,at=start;k<mine_count;k++) {
        add_folder(mine[k],BT_PRESETS+at,1);
        while(at<bank_count&&!strcmp(bank[at].group,mine[k])){at++;folder[folder_count-1].count++;}
    }
}
static int by_name(const void *a,const void *b) { /* personal presets last: saving one moves no other */
    int x=!strcasecmp(a,MINE_FILE),y=!strcasecmp(b,MINE_FILE);
    return x!=y?x-y:strcasecmp(a,b);
}
static int valid(const char *name) {
    size_t n=strlen(name);if(!n||n>=BT_PRESET_NAME||*name=='#'||*name==' '||name[n-1]==' ')return 0;
    for(;*name;name++)if(*name<32||*name>126||*name=='|')return 0;
    return 1;
}
static void keep(const char *line) {if(kept_count<BT_BANK&&(kept[kept_count]=strdup(line)))kept_count++;}
static long long size_of(const char *path) {struct stat info;return stat(path,&info)?-1:(long long)info.st_size;}
int bt_bank_load(const char *directory) {
    static char files[32][256];int count=0,missing=0,bad=0;
    while(kept_count)free(kept[--kept_count]);
    free(bank);bank_count=mine_count=0;known_size=-1;
    bank=calloc(BT_BANK,sizeof(*bank));arrange();if(!bank)return BT_PRESETS;
    DIR *d=opendir(directory);if(!d)return BT_PRESETS;
    for(struct dirent *e;count<32&&(e=readdir(d));) {
        size_t n=strlen(e->d_name);
        if(e->d_name[0]!='.'&&n>4&&n<sizeof(files[0])&&!strcasecmp(e->d_name+n-4,".txt"))memcpy(files[count++],e->d_name,n+1);
    }
    closedir(d);qsort(files,(size_t)count,sizeof(files[0]),by_name);
    for(int i=0;i<count;i++) {
        char path[1024],line[2048],raw[2048];int n=snprintf(path,sizeof(path),"%s/%s",directory,files[i]),personal=!strcasecmp(files[i],MINE_FILE);
        FILE *f=n>0&&n<(int)sizeof(path)?fopen(path,"r"):NULL;if(!f)continue;
        if(personal)known_size=size_of(path);
        while(fgets(line,sizeof(line),f)) {
            line[strcspn(line,"\r\n")]=0;if(!*line)continue;
            if(personal&&!strncmp(line,FOLDER_LINE,strlen(FOLDER_LINE))&&valid(line+strlen(FOLDER_LINE))&&add_mine(line+strlen(FOLDER_LINE))>=0)continue;
            strcpy(raw,line);
            int ok=*line=='#'?0:bank_count<BT_BANK?parse(line,&bank[bank_count]):-1;
            if(ok&&personal) { /* parse left the folder name at the start of the line */
                line[strcspn(line,"|")]=0;if(!valid(line)||add_mine(line)<0)ok=0;
            }
            if(ok>0){bank[bank_count].mine=personal;bank[bank_count++].id=++last_id;}
            else {if(*raw!='#'){if(ok<0)missing++;else bad++;}if(personal)keep(raw);}
        }
        fclose(f);
    }
    arrange();
    fprintf(stderr,"Presets: %d built in, %d from files, %d without their table, %d not valid\n",BT_PRESETS,bank_count,missing,bad);
    return bt_preset_count();
}
int bt_preset_count(void) {return BT_PRESETS+bank_count;}
const char *bt_preset_name(int i) {return i<0||i>=bt_preset_count()?"?":i<BT_PRESETS?bt_builtin_name(i):bank[i-BT_PRESETS].name;}
const char *bt_preset_group(int i) {return i<0||i>=bt_preset_count()?"":i<32?"BASE":i<64?"CLASSIC":i<80?"RHYTHM":i<BT_PRESETS?"EVOLVE":bank[i-BT_PRESETS].group;}
int bt_preset_find(const char *name) {
    for(int i=0;i<bt_preset_count();i++)if(!strcmp(bt_preset_name(i),name))return i;
    return -1;
}
int bt_folder_count(void) {if(!folder_count)arrange();return folder_count;}
const char *bt_folder_name(int i) {return i<0||i>=folder_count?"?":folder[i].name;}
int bt_folder_mine(int i) {return i>=0&&i<folder_count&&folder[i].mine;}
int bt_folder_size(int i) {return i<0||i>=folder_count?0:folder[i].count;}
int bt_folder_first(int i) {return i<0||i>=folder_count?0:folder[i].first;}
int bt_folder_of(int preset) {
    for(int i=0;i<bt_folder_count();i++)if(preset>=folder[i].first&&preset<folder[i].first+folder[i].count)return i;
    return 0;
}
int bt_preset_jump(int from,int direction) {
    int at=bt_folder_of(from);
    if(direction<0&&from!=folder[at].first)return folder[at].first; /* first of this folder, then of the one before */
    do at=(at+(direction>0?1:folder_count-1))%folder_count; while(!folder[at].count);
    return folder[at].first;
}
void bt_bank_apply(int index,float *p) {
    const Item *o=&bank[index-BT_PRESETS];
    for(int i=0;i<ARP_MODE;i++)if(i!=MIDI_CHANNEL&&i!=TRANSPOSE)p[i]=o->v[i];
    for(int i=0;i<MORE;i++)if(i||o->more[0]!=NO_TEMPO)p[more_param(i)]=o->more[i];
}
void bt_preset_tables(int i,int entry[2]) {
    entry[0]=entry[1]=0; /* built-in presets use built-in tables, always loaded */
    if(i>=BT_PRESETS&&i<bt_preset_count())for(int k=0;k<2;k++)entry[k]=bt_choice(TABLE_A+k,bank[i-BT_PRESETS].v[TABLE_A+k]);
}
/* Positions change when folders do: the synth stays on the preset it had. */
static unsigned identity(const BTSynth *s) {return s->preset>=BT_PRESETS&&s->preset<bt_preset_count()?bank[s->preset-BT_PRESETS].id:0;}
static int locate(unsigned id) {for(int i=0;i<bank_count;i++)if(bank[i].id==id)return BT_PRESETS+i;return -1;}
static void rearrange(BTSynth *s,unsigned id) {arrange();if(id)s->preset=locate(id);}
unsigned bt_preset_id(int i) {return i>=BT_PRESETS&&i<bt_preset_count()?bank[i-BT_PRESETS].id:0;}
int bt_preset_of(unsigned id) {return id?locate(id):-1;}
int bt_preset_mine(int i) {return i>=BT_PRESETS&&i<bt_preset_count()&&bank[i-BT_PRESETS].mine;}
int bt_bank_put(BTSynth *s,int into) {
    int at=s->preset,own=bt_preset_mine(at);
    if(into>=0&&!bt_folder_mine(into))return BT_NOT_ALLOWED;
    if(!bank)return BT_FULL;
    if(!own||(into>=0&&into!=bt_folder_of(at))) { /* a copy: "ACID 303" becomes "ACID 303 2" */
        if(bank_count>=BT_BANK)return BT_FULL;
        if(into<0&&!mine_count)add_mine(MINE);
        Name base;char name[32];strcpy(base,bt_preset_name(at));
        size_t digits=strlen(base);while(own&&digits&&strchr("0123456789",base[digits-1]))digits--; /* not "ACID 303 2 2" */
        if(own&&digits>1&&base[digits]&&base[digits-1]==' ')base[digits-1]=0;
        for(int n=2;;n++) {
            char tail[12];int length=snprintf(tail,sizeof(tail)," %d",n);
            snprintf(name,sizeof(name),"%.*s%s",BT_PRESET_NAME-1-length,base,tail);
            if(bt_preset_find(name)<0)break;
        }
        Item *o=&bank[bank_count++];memset(o,0,sizeof(*o));strcpy(o->group,into<0?mine[0]:folder[into].name);strcpy(o->name,name);
        o->mine=1;o->id=++last_id;unsigned id=o->id;rearrange(s,id);at=s->preset;
    }
    Item *o=&bank[at-BT_PRESETS];
    for(int i=0;i<ARP_MODE;i++)o->v[i]=s->p[i];
    for(int i=0;i<MORE;i++)o->more[i]=s->p[more_param(i)];
    return at;
}
int bt_bank_rename(int preset,const char *name) {
    int same=bt_preset_find(name);
    if(!bt_preset_mine(preset)||!valid(name))return BT_NOT_ALLOWED;
    if(same>=0&&same!=preset)return BT_NAME_USED;
    strcpy(bank[preset-BT_PRESETS].name,name);return 0;
}
int bt_bank_move(BTSynth *s,int preset,int into) {
    if(!bt_preset_mine(preset)||!bt_folder_mine(into))return BT_NOT_ALLOWED;
    unsigned current=identity(s),id=bank[preset-BT_PRESETS].id;
    strcpy(bank[preset-BT_PRESETS].group,folder[into].name);rearrange(s,current);return locate(id);
}
int bt_bank_remove(BTSynth *s,int preset) {
    if(!bt_preset_mine(preset))return BT_NOT_ALLOWED;
    unsigned current=identity(s);int at=preset-BT_PRESETS,playing=s->preset==preset;
    memmove(bank+at,bank+at+1,(size_t)(--bank_count-at)*sizeof(*bank));
    rearrange(s,playing?0:current);
    if(playing)bt_preset(s,preset<bt_preset_count()?preset:bt_preset_count()-1); /* its neighbour */
    return 0;
}
static int folder_named(const char *name) {for(int i=0;i<bt_folder_count();i++)if(!strcasecmp(folder[i].name,name))return i;return -1;}
int bt_folder_new(const char *name) {
    if(!valid(name))return BT_NOT_ALLOWED;
    if(folder_named(name)>=0)return BT_NAME_USED;
    if(add_mine(name)<0)return BT_FULL;
    arrange();return folder_count-1;
}
int bt_folder_rename(int i,const char *name) {
    int same=folder_named(name);Name old;
    if(!bt_folder_mine(i)||!valid(name))return BT_NOT_ALLOWED;
    if(same>=0&&same!=i)return BT_NAME_USED;
    strcpy(old,folder[i].name);size_t n=strlen(old);
    for(int k=0;k<bank_count;k++)if(bank[k].mine&&!strcmp(bank[k].group,old))strcpy(bank[k].group,name);
    for(int k=0;k<kept_count;k++)if(!strncmp(kept[k],old,n)&&kept[k][n]=='|') { /* also presets waiting for their table */
        size_t size=strlen(kept[k])+BT_PRESET_NAME;char *line=malloc(size);if(!line)continue;
        snprintf(line,size,"%s%s",name,kept[k]+n);free(kept[k]);kept[k]=line;
    }
    for(int k=0;k<mine_count;k++)if(!strcmp(mine[k],old))strcpy(mine[k],name);
    arrange();return 0;
}
int bt_folder_remove(int i) {
    if(!bt_folder_mine(i))return BT_NOT_ALLOWED;
    size_t n=strlen(folder[i].name);int k=0;
    if(folder[i].count)return BT_NOT_EMPTY;
    for(int j=0;j<kept_count;j++)if(!strncmp(kept[j],folder[i].name,n)&&kept[j][n]=='|')return BT_NOT_EMPTY;
    while(strcmp(mine[k],folder[i].name))k++;
    memmove(mine+k,mine+k+1,(size_t)(--mine_count-k)*sizeof(*mine));arrange();return 0;
}
static void print_item(FILE *f,const Item *o) {
    fprintf(f,"%s|%s",o->group,o->name);
    for(int k=0;k<2;k++){int entry=bt_choice(TABLE_A+k,o->v[TABLE_A+k]);fprintf(f,"|%s",entry<BT_BUILTIN?bt_library_name(entry):bt_library_path(entry));}
    fputc('|',f);
    for(int i=0;i<ARP_MODE;i++)if(stored(i))fprintf(f," %.6g",o->v[i]);
    for(int i=0;i<MORE;i++)if(!i&&o->more[0]==NO_TEMPO)fputs(" -",f);else fprintf(f," %.6g",o->more[i]);
    fputc('\n',f);
}
/* The old file is replaced only once the new one is complete. If somebody else changed it
   since it was read, it is set aside instead of being lost. */
int bt_bank_write(const char *directory) {
    char path[1024],fresh[1040],old[1040];
    int n=snprintf(path,sizeof(path),"%s/%s",directory,MINE_FILE);if(n<0||n>=(int)sizeof(path))return -1;
    snprintf(fresh,sizeof(fresh),"%s.new",path);snprintf(old,sizeof(old),"%s.bak",path);
    FILE *out=fopen(fresh,"w");if(!out)return -1;
    int comments=0;
    for(int k=0;k<kept_count;k++)if(*kept[k]=='#'){fprintf(out,"%s\n",kept[k]);comments++;}
    if(!comments)fputs("# Personal presets of BrickTable: folder|name|table A|table B|values\n",out);
    for(int k=0;k<mine_count;k++)fprintf(out,"%s%s\n",FOLDER_LINE,mine[k]);
    for(int k=0;k<bank_count;k++)if(bank[k].mine)print_item(out,&bank[k]);
    for(int k=0;k<kept_count;k++)if(*kept[k]!='#')fprintf(out,"%s\n",kept[k]);
    int bad=fflush(out)||ferror(out)||fsync(fileno(out));bad|=fclose(out)!=0;
    if(bad){remove(fresh);return -1;}
    long long size=size_of(path);if(size>=0&&size!=known_size)rename(path,old);
    if(rename(fresh,path)){remove(fresh);return -1;}
    known_size=size_of(path);return 0;
}
