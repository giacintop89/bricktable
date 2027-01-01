/* SPDX-License-Identifier: GPL-3.0-only */
/* Copyright (C) 2026 giacintop89 */
/* Wavetable banks, computed at start-up. Every frame is a harmonic spectrum or a
   formula written for BrickTable: no sampled or third-party wavetable is used. */
#include "synth.h"
#include <math.h>
#include <string.h>
#define N 2048
#define HARMONICS 256
static const float TAU=6.28318530717958647692f;
const int bt_mip_bits[BT_MIPS]={11,11,10,9,8,8,8,8,8};
const int bt_mip_offset[BT_MIPS]={0,2049,4098,5123,5636,5893,6150,6407,6664};

static void fft(float *re,float *im,int n,const float *sine,int sign) {
    for(int i=1,j=0;i<n;i++) {
        int bit=n>>1;for(;j&bit;bit>>=1)j^=bit;
        j^=bit;
        if(i<j){float t=re[i];re[i]=re[j];re[j]=t;t=im[i];im[i]=im[j];im[j]=t;}
    }
    for(int len=2;len<=n;len<<=1)for(int k=0;k<len/2;k++) {
        int at=k*(BT_SINE/len);
        float c=sine[(at+BT_SINE/4)&(BT_SINE-1)],s=sign*sine[at];
        for(int i=k;i<n;i+=len) {
            int o=i+len/2;float x=re[o]*c-im[o]*s,y=re[o]*s+im[o]*c;
            re[o]=re[i]-x;im[o]=im[i]-y;re[i]+=x;im[i]+=y;
        }
    }
}
static float fract(float x){return x-floorf(x);}
static float bump(float x,float center,float width){float d=(x-center)/width;return 1/(1+d*d);}
static uint32_t lcg(uint32_t *s){*s=*s*1664525u+1013904223u;return *s>>8;}

/* Sine amplitude of harmonic h, or cosine too when the bank randomises phase. */
static int spectral(int bank,int frame,int h,float *sine_part,float *cosine_part,uint32_t *seed) {
    float w=0,m=frame/7.f;*cosine_part=0;
    if(bank==0)switch(frame) {
        case 0:w=h==1;break;
        case 1:w=(h&1)?((h&2)?-1.f:1.f)/((float)h*h):0;break;
        case 2:w=1.f/h;break;
        case 3:w=(h&1)?1.f/h:0;break;
        case 4:w=(h==1||h==4||h==7)?1.f/sqrtf(h):0;break;
        case 5:w=(expf(-.22f*(h-4)*(h-4))+.5f*expf(-.1f*(h-10)*(h-10))+.15f)/h;break;
        case 6:w=(h==1||h==3||h==8||h==13)?1.f/sqrtf(h):0;break;
        case 7:w=(h%3!=0)?1.f/sqrtf(h):0;break;
    } else if(bank==3) { /* U O A E I plus transitions, formants for a 110 Hz voice */
        static const float f[8][3]={{300,870,2240},{570,840,2410},{730,1090,2440},{660,1720,2410},
                                    {530,1840,2480},{270,2290,3010},{490,1350,1690},{440,1020,2240}};
        float hz=h*110.f;
        w=(bump(hz,f[frame][0],70)+.6f*bump(hz,f[frame][1],90)+.35f*bump(hz,f[frame][2],130)+.03f)/sqrtf(h);
        if(h==1)w+=.25f;
    } else if(bank==6) { /* a resonance travelling through a saw, as in early digital synths */
        float peak=1.5f*powf(24,m),d=(h-peak)/(1+peak*.12f);
        w=(1+7*expf(-d*d))/h;if(h>peak*2)w*=peak*2/h*(peak*2/h);
    } else if(bank==7) { /* drawbars 8' 4' 2 2/3' 2' 1 3/5' 1 1/3' 1'; SUB is the 16' */
        static const unsigned char bar[8][9]={{0,8,0,0,0,0,0,0,0},{0,8,4,0,0,0,0,0,0},{0,8,8,0,0,0,0,0,0},
            {0,8,6,8,0,0,0,0,0},{0,8,0,8,0,5,0,0,4},{0,8,8,4,6,0,0,0,6},{0,6,8,8,6,4,4,0,6},{0,8,8,8,8,8,8,0,8}};
        w=h<9?bar[frame][h]/8.f:0;
    } else if(bank==10) { /* ensemble: random phase, open vowel, brighter frame by frame */
        float a=powf(h,-1.7f+.9f*m)*(1+1.8f*bump(h*130.f,700+500*m,260)+.8f*bump(h*130.f,2700,500));
        float phase=TAU*(lcg(seed)&0xffff)/65536.f;*sine_part=a*cosf(phase);*cosine_part=a*sinf(phase);return 1;
    } else return 0;
    *sine_part=w;return 1;
}
static float formula(int bank,int frame,float x) {
    float m=frame/7.f,a=TAU*x;
    switch(bank) {
    case 1:return x<.5f-.45f*m?1:-1;                                   /* pulse width 50..5 % */
    case 2:return 1-2*fract(x*(1+2.9f*m));                              /* hard sync 1x..3.9x */
    case 4:return sinf(a+6.5f*powf(m,1.4f)*sinf(a));                    /* two operators, 1:1 */
    case 5:return .75f*sinf(a+.5f*m*sinf(a))+(.10f+.4f*m)*sinf(a+(.4f+2.2f*m)*sinf(14*a))
                  +.35f*m*sinf(4*a+m*sinf(7*a));                        /* electric piano..bell */
    case 8:{float y=sinf(a+3.2f*m*sinf(2*a)+1.6f*m*sinf(5*a+4*m));return tanhf(2.2f*y+.9f*sinf((3+frame)*a)*(.3f+m));}
    case 9:switch(frame) {
        case 0:return x<.5f?1:-1;
        case 1:return x<.25f?1:-1;
        case 2:return x<.125f?1:-1;
        case 3:return floorf((1-fabsf(4*x-2))*7.99f)/8;
        case 4:return 1-2*floorf(x*8)/7;
        case 5:return roundf(sinf(a)*3.5f)/3.5f;
        case 6:return .5f*(x<.25f?1:-1)+.5f*(fract(x*3)<.5f?1:-1);
        default:{uint32_t s=0x51u+(uint32_t)(x*32)*0x9e37u;lcg(&s);return (lcg(&s)&0xff)/127.5f-1;}
    }
    case 11:return sinf((1+5.5f*m)*1.5707963f*sinf(a)+.5f*m);           /* wave folder */
    }
    return 0;
}
/* Band-limited copies of one frame, from its spectrum. */
static void store_frame(BTSynth *s,int bank,int frame,const float *sines,const float *cosines) {
    float re[N],im[N],gain=1;
    for(int mip=0;mip<BT_MIPS;mip++) {
        int n=1<<bt_mip_bits[mip],top=HARMONICS>>mip;
        memset(re,0,n*sizeof(float));memset(im,0,n*sizeof(float));
        for(int h=1;h<=top;h++) {
            re[h]=re[n-h]=cosines[h]/2;im[h]=-sines[h]/2;im[n-h]=sines[h]/2;
        }
        fft(re,im,n,s->sine,1);
        float max=.0001f,sum=0;
        for(int i=0;i<n;i++){if(fabsf(re[i])>max)max=fabsf(re[i]);sum+=re[i]*re[i];}
        /* Bank 0 keeps the peak normalisation of 0.2; the others balance loudness. */
        if(bank==0)gain=1/max;else if(mip==0)gain=sum/n<1e-7f?0:fminf(1.4f/max,.55f/sqrtf(sum/n));
        float *out=s->table[bank][frame]+bt_mip_offset[mip];
        for(int i=0;i<n;i++)out[i]=re[i]*gain;
        out[n]=out[0];
    }
}
static void analyse(BTSynth *s,float *re,float *sines,float *cosines) {
    float im[N]={0};fft(re,im,N,s->sine,-1);
    for(int h=1;h<=HARMONICS;h++){cosines[h]=2*re[h]/N;sines[h]=-2*im[h]/N;}
}
void bt_tables(BTSynth *s) {
    for(int i=0;i<=BT_SINE;i++)s->sine[i]=sinf(TAU*(i&(BT_SINE-1))/BT_SINE);
    float re[N],sines[HARMONICS+1],cosines[HARMONICS+1];uint32_t seed=1980;
    for(int bank=0;bank<BT_BUILTIN;bank++)for(int frame=0;frame<BT_FRAMES;frame++) {
        if(bank==10)seed=1980; /* same phases in each frame, so morphing does not cancel */
        if(!spectral(bank,frame,1,&sines[1],&cosines[1],&seed)) {
            for(int i=0;i<N;i++)re[i]=formula(bank,frame,i/(float)N);
            analyse(s,re,sines,cosines);
        } else for(int h=2;h<=HARMONICS;h++)spectral(bank,frame,h,&sines[h],&cosines[h],&seed);
        store_frame(s,bank,frame,sines,cosines);
    }
    for(int i=0;i<BT_ENTRIES;i++)s->slot_of[i]=(int16_t)(i<BT_BUILTIN?i:-1);
    for(int i=0;i<BT_SLOTS;i++)s->slot_entry[i]=i<BT_BUILTIN?i:-1;
}
/* One sample of a periodic frame at any position, with a cubic through its neighbours. */
static float periodic(const float *x,int size,double at) {
    int i=(int)at;float t=(float)(at-i),a=x[(i+size-1)%size],b=x[i%size],c=x[(i+1)%size],d=x[(i+2)%size];
    return b+.5f*t*(c-a+t*(2*a-5*b+4*c-d+t*(3*(b-c)+d-a)));
}
/* Which of many frames becomes one of the 8: they are evenly spaced. */
int bt_table_frame(int frame,int count) {return (int)roundf(frame*(count-1)/(float)(BT_FRAMES-1));}
void bt_table_fill(BTSynth *s,int bank,const float *samples,int count,int size) {
    float re[N],sines[HARMONICS+1],cosines[HARMONICS+1];
    for(int frame=0;frame<BT_FRAMES;frame++) {
        /* More than 8 frames: 8 of them, evenly spaced. Fewer: morph between neighbours. */
        float place=frame*(count-1)/(float)(BT_FRAMES-1);
        if(count>=BT_FRAMES)place=(float)bt_table_frame(frame,count);
        int first=(int)place,second=first<count-1?first+1:first;float mix=place-first;
        const float *a=samples+(size_t)first*size,*b=samples+(size_t)second*size;
        for(int i=0;i<N;i++) {
            double at=(double)i*size/N;
            float x=periodic(a,size,at);re[i]=mix>0?x+(periodic(b,size,at)-x)*mix:x;
        }
        analyse(s,re,sines,cosines);store_frame(s,bank,frame,sines,cosines);
    }
}
