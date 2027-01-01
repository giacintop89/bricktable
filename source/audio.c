/* SPDX-License-Identifier: GPL-3.0-only */
/* Copyright (C) 2026 giacintop89 */
#include "audio.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <glob.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int find_internal_codec(int *card,int *device) {
    glob_t paths;memset(&paths,0,sizeof(paths));int found=0;
    if(glob("/proc/asound/card*/id",0,NULL,&paths)==0)for(size_t i=0;i<paths.gl_pathc;i++) {
        FILE *f=fopen(paths.gl_pathv[i],"r");char id[128]={0};
        if(f){if(fgets(id,sizeof(id),f))for(char *p=id;*p;p++)*p=(char)tolower((unsigned char)*p);fclose(f);}
        if(strstr(id,"codec")&&sscanf(paths.gl_pathv[i],"/proc/asound/card%d/id",card)==1){found=1;break;}
    }
    globfree(&paths);if(!found)return 0;
    FILE *f=fopen("/proc/asound/pcm","r");char line[256];found=0;
    if(f){while(fgets(line,sizeof(line),f)){int c,d;if(sscanf(line,"%d-%d:",&c,&d)==2&&c==*card&&strstr(line,"playback")){*device=d;found=1;break;}}fclose(f);}
    return found;
}
/* SDL recovers from an underrun through snd_pcm_recover, which reports it: the library that SDL has loaded tells us instead
   of writing on the log. An estimate from the time of the callbacks gives false alarms and misses others. */
static atomic_int underruns=-1;
static void alsa_says(const char *file,int line,const char *function,int error,const char *format,...) {
    char said[160];va_list list;va_start(list,format);vsnprintf(said,sizeof(said),format,list);va_end(list);
    if(function&&!strcmp(function,"snd_pcm_recover")&&strstr(said,"underrun")){atomic_fetch_add(&underruns,1);return;}
    if(function&&!strncmp(function,"snd_pcm",7)) /* looking for devices it complains about its own configuration, all the time */
        fprintf(stderr,"ALSA %s:%d:(%s) %s (%d)\n",file?file:"",line,function,said,error);
}
static void watch_alsa(void) {
    if(atomic_load(&underruns)>=0)return;
    void *library=SDL_LoadObject("libasound.so.2");if(!library)return;
    typedef void (*Handler)(const char *,int,const char *,int,const char *,...);
    int (*set)(Handler)=(int (*)(Handler))SDL_LoadFunction(library,"snd_lib_error_set_handler");
    if(set&&!set(alsa_says))atomic_store(&underruns,0); /* the library stays loaded: it may call us until the end */
}
int bt_audio_underruns(void) {return atomic_load(&underruns);}
int bt_audio_open(BTAudio *out,SDL_AudioCallback callback,void *user,int requested) {
    memset(out,0,sizeof(*out));
    SDL_version version;SDL_GetVersion(&version);
    const char *driver=SDL_GetCurrentAudioDriver();if(!driver)driver="unknown";
    fprintf(stderr,"BrickTable 0.23.0 / SDL %u.%u.%u / audio driver %s\n",version.major,version.minor,version.patch,driver);
    if(!strcmp(driver,"alsa"))watch_alsa();
    char names[3][128];int count=0;
    const char *override=getenv("BRICKTABLE_AUDIO_DEVICE");if(!override||!*override)override=getenv("AUDIODEV");
    if(!strcmp(driver,"alsa")) {
        if(override&&*override)snprintf(names[count++],sizeof(names[0]),"%s",override);
        else {
            int card=0,device=0;
            if(find_internal_codec(&card,&device)) {
                snprintf(names[count++],sizeof(names[0]),"hw:%d,%d",card,device);
                snprintf(names[count++],sizeof(names[0]),"plughw:%d,%d",card,device);
            }
            snprintf(names[count++],sizeof(names[0]),"default");
        }
    }else snprintf(names[count++],sizeof(names[0]),"SDL default");
    int sizes[4]={128,256,512,1024};
    if(requested!=128&&requested!=256&&requested!=512&&requested!=1024&&requested!=2048)requested=256;
    for(int output=0;output<count;output++)for(int attempt=-1;attempt<4;attempt++) {
        int frames=attempt<0?requested:sizes[attempt];
        if(attempt>=0&&frames<=requested)continue;
        if(!strcmp(driver,"alsa"))setenv("AUDIODEV",names[output],1);
        SDL_AudioSpec desired;SDL_zero(desired);desired.freq=48000;desired.format=AUDIO_S16SYS;
        desired.channels=2;desired.samples=(Uint16)frames;desired.callback=callback;desired.userdata=user;
        fprintf(stderr,"Audio try: output=%s rate=48000 S16 stereo period=%d\n",names[output],frames);
        out->device=SDL_OpenAudioDevice(NULL,0,&desired,&out->spec,SDL_AUDIO_ALLOW_FREQUENCY_CHANGE|SDL_AUDIO_ALLOW_SAMPLES_CHANGE);
        if(out->device) {
            if(out->spec.format!=AUDIO_S16SYS||out->spec.channels!=2||out->spec.freq<16000||out->spec.freq>96000) {
                fprintf(stderr,"Unsupported obtained audio specification\n");SDL_CloseAudioDevice(out->device);out->device=0;continue;
            }
            snprintf(out->output,sizeof(out->output),"%s",names[output]);
            fprintf(stderr,"Audio obtained: %s %d Hz format=0x%x channels=%u callback=%u frames (%.3f ms per callback, NOT end-to-end latency)\n",
                    names[output],out->spec.freq,out->spec.format,out->spec.channels,out->spec.samples,out->spec.samples*1000./out->spec.freq);
            return 0;
        }
        fprintf(stderr,"Audio open failed: %s\n",SDL_GetError());
    }
    return -1;
}
void bt_audio_log_hw_params(void) {
    glob_t paths;memset(&paths,0,sizeof(paths));
    if(glob("/proc/asound/card*/pcm*p/sub*/hw_params",0,NULL,&paths)==0)for(size_t i=0;i<paths.gl_pathc;i++) {
        FILE *f=fopen(paths.gl_pathv[i],"r");char content[2048];size_t n=0;
        if(f){n=fread(content,1,sizeof(content)-1,f);fclose(f);}content[n]=0;
        if(n&&!strstr(content,"closed"))fprintf(stderr,"ALSA hw_params %s:\n%s\n",paths.gl_pathv[i],content);
    }
    globfree(&paths);
}
