/* SPDX-License-Identifier: GPL-3.0-only */
/* Copyright (C) 2026 giacintop89 */
#include "synth.h"
#include <math.h>
#include <string.h>

#define PI 3.14159265358979323846f
#define NOMINAL .12f               /* peak of a note in the mix */
static float clamp(float x,float lo,float hi) {return x<lo?lo:x>hi?hi:x;}
void bt_effects_defaults(float *p) {
    static const float hz[BT_EQ_BANDS]={80,250,1000,3000,8000};
    p[DRIVE]=p[DRIVE_KIND]=p[COMP]=p[REVERB]=p[ECHO_SYNC]=0;p[REVERB_TIME]=.45f;p[PAN]=p[EQ_LEVEL]=.5f;p[FILTER_KIND]=0;p[EQ_ON]=1;
    for(int b=0;b<BT_EQ_BANDS;b++) {
        float *q=p+EQ_BAND+4*b;q[0]=0;q[1]=roundf(logf(hz[b]/20)/logf(1000)*120)/120;q[2]=.5f;q[3]=10/43.f;
    }
}
void bt_effects_style(float *p,int style) {
    static const struct { float drive;int kind;float comp,reverb,seconds;struct { int shape;float hz,db,q; } band[BT_EQ_BANDS]; } set[BT_STYLES]={
        [STYLE_SUB]      ={.40f,DRIVE_WARM,.40f,0,.45f,{{0},{0},{EQ_BELL,800,3,.7f}}}, /* harmonics that small speakers can play */
        [STYLE_BASS]     ={.35f,DRIVE_WARM,.40f,0,.45f,{{EQ_LOW_CUT,30,0,.7f},{EQ_BELL,250,-2,1},{EQ_BELL,1000,3,.8f}}},
        [STYLE_HARD]     ={.55f,DRIVE_HARD,.35f,0,.45f,{{EQ_LOW_CUT,35,0,.7f},{EQ_BELL,250,-3,1},{EQ_BELL,1300,4,.9f}}},
        [STYLE_FOLD]     ={.42f,DRIVE_FOLD,.35f,0,.45f,{{EQ_LOW_CUT,35,0,.7f},{EQ_BELL,260,-2,1},{EQ_BELL,1500,4,1}}},
        [STYLE_PAD]      ={0,DRIVE_WARM,0,.28f,.65f,{{EQ_LOW_CUT,110,0,.7f},{EQ_BELL,320,-2.5f,.8f},{0},{0},{EQ_HIGH_SHELF,7000,2,.7f}}}, /* leaves room for the bass */
        [STYLE_LEAD]     ={.30f,DRIVE_WARM,.25f,.10f,.45f,{{EQ_LOW_CUT,90,0,.7f},{0},{0},{EQ_BELL,2500,2.5f,.8f}}},
        [STYLE_LEAD_HARD]={.45f,DRIVE_HARD,.25f,.10f,.45f,{{EQ_LOW_CUT,90,0,.7f},{0},{0},{EQ_BELL,2200,3,.8f}}},
        [STYLE_ORGAN]    ={.45f,DRIVE_WARM,.25f,.12f,.45f,{{EQ_LOW_CUT,50,0,.7f},{0},{EQ_BELL,700,2,.7f}}},
        [STYLE_KEYS]     ={.20f,DRIVE_WARM,.25f,.14f,.40f,{{EQ_LOW_CUT,70,0,.7f},{EQ_BELL,300,-2,.8f}}},
        [STYLE_PLUCK]    ={0,DRIVE_WARM,0,.18f,.50f,{{EQ_LOW_CUT,100,0,.7f},{0},{0},{EQ_BELL,3500,2.5f,.7f}}}};
    bt_effects_defaults(p);p[DRIVE]=set[style].drive;p[DRIVE_KIND]=set[style].kind/(DRIVE_KINDS-1.f);p[COMP]=set[style].comp;p[REVERB]=set[style].reverb;if(style)p[REVERB_TIME]=set[style].seconds;
    for(int b=0;b<BT_EQ_BANDS;b++)if(set[style].band[b].shape) {
        float *q=p+EQ_BAND+BT_EQ_VALUES*b;q[0]=set[style].band[b].shape/(EQ_SHAPES-1.f);
        q[1]=roundf(log10f(set[style].band[b].hz/20)/3*120)/120;q[2]=.5f+set[style].band[b].db/36;q[3]=roundf(logf(set[style].band[b].q/.3f)/logf(40)*43)/43;
    }
}
/* ---- drive ---- */
void bt_drive_reset(BTEffects *e) {
    memset(e->side,0,sizeof(e->side));memset(e->low,0,sizeof(e->low));e->s1=e->s2=e->dc=e->dc_in=(BTPair){0,0};
    e->running=0;e->wet=0;e->cold=1;e->squeezing=-1;}
static inline float shape(float x,int kind,float bias,float rest) {
    if(kind==DRIVE_FOLD) { /* a sine that turns back at the limits; its period is four */
        x-=4*floorf((x+2)*.25f);float a=fabsf(x);return x*(2-a);
    }
    if(kind==DRIVE_HARD){x*=.8f;return x>1?1:x<-1?-1:1.5f*x-.5f*x*x*x;}
    x=clamp(x+bias,-3,3);return x*(27+x*x)/(27+9*x*x)-rest;
}
#define BIAS .4f
static float at_rest(void) {return BIAS*(27+BIAS*BIAS)/(27+9*BIAS*BIAS);}
/* Halfband filter of 23 taps: every other one is zero, the central one is a half, the others are symmetric. */
static const float half[BT_DRIVE_TAPS/2]={-.001311f,.005788f,-.016461f,.038805f,-.089228f,.312406f};
#define PAST (BT_DRIVE_TAPS-1)
static void half_band(const float *x,float *y,int n) { /* x: the newest sample of the first result, after PAST older ones */
    for(int i=0;i<n;i++)y[i]=half[0]*(x[i]+x[i-PAST]);
    for(int j=1;j<BT_DRIVE_TAPS/2;j++)for(int i=0;i<n;i++)y[i]+=half[j]*(x[i-j]+x[i-PAST+j]);
}
/* One loop for each kind, so that the compiler can work on four samples at a time. */
static void bend(const float *restrict x,float *restrict y,float push,int kind,float rest,int n) {
    if(kind==DRIVE_FOLD)for(int i=0;i<n;i++)y[i]=shape(x[i]*push,DRIVE_FOLD,BIAS,rest);
    else if(kind==DRIVE_HARD)for(int i=0;i<n;i++)y[i]=shape(x[i]*push,DRIVE_HARD,BIAS,rest);
    else for(int i=0;i<n;i++)y[i]=shape(x[i]*push,DRIVE_WARM,BIAS,rest);
}
static float level(float amount) {return .1f*powf(10,amount*2.3f);}
/* The volume of a note of average level stays the same, whatever the amount. Strong drive also makes decays longer,
   which is heard as louder: the trim was measured over the built-in presets. */
static float make_up(float amount,int kind) {
    static const float wave[8]={.382683f,.923880f,.923880f,.382683f,-.382683f,-.923880f,-.923880f,-.382683f};
    float push=level(amount),trim=powf(10,-(kind==DRIVE_FOLD?10:7)/20.f*fmaxf(0,amount-.4f)),in=0,out=0,rest=at_rest();
    for(int k=0;k<3;k++) { /* what the shape does to three levels of a sine */
        float y[8],mean=0,a=.35f*(float)(1<<k);
        for(int i=0;i<8;i++){float x=a*wave[i];y[i]=shape(x*push,kind,BIAS,rest);mean+=y[i]/8;in+=x*x;}
        for(int i=0;i<8;i++)out+=(y[i]-mean)*(y[i]-mean);
    }
    return trim*sqrtf(in/(out+1e-9f));
}
void bt_drive(BTEffects *e,const float *p,float rate,float *left,float *right,int n) {
    float amount=p[DRIVE];int kind=bt_choice(DRIVE_KIND,p[DRIVE_KIND]),on=amount>0;
    if(!on&&!e->running){e->cold=0;return;}
    if(!e->running){int cold=e->cold;bt_drive_reset(e);e->cold=0;e->wet=(float)cold;e->running=1;e->kind=kind;e->amount=amount;e->made_for=-1;}
    int change=e->kind!=kind;float to=on&&!change?1:0,step=1/(rate*.004f); /* 4 ms in and out, and between two kinds */
    if(on)e->amount+=(amount-e->amount)*(fabsf(amount-e->amount)<.0005f?1:.15f);
    if(e->made_for!=e->amount||change){e->made=make_up(e->amount,e->kind);e->made_for=e->amount;}
    float push=level(e->amount)/NOMINAL,back=e->made*NOMINAL,rest=at_rest(),wet=e->wet;
    float g=tanf(PI*150/rate),k=2,a1=1/(1+g*(g+k)),a2=g*a1,a3=g*a2,block=1-2*PI*12/rate;
    BTDriveSide *d=e->side;BTPair s1=e->s1,s2=e->s2,dc=e->dc,dc_in=e->dc_in,clean[BT_BLOCK],high[BT_BLOCK];float y[2][BT_BLOCK];
    for(int i=0;i<n;i++) {
        BTPair x={left[i],right[i]},v3=x-s2,v1=a1*s1+a2*v3,v2=s2+a2*s1+a3*v3;s1=2*v1-s1;s2=2*v2-s2;clean[i]=v2;high[i]=x-v2;
    }
    for(int ch=0;ch<2;ch++,d++) {
        float in[PAST+BT_BLOCK],even[PAST+BT_BLOCK],odd[PAST+BT_BLOCK];
        memcpy(in,d->in,sizeof(d->in));memcpy(even,d->even,sizeof(d->even));memcpy(odd,d->odd,sizeof(d->odd));
        for(int i=0;i<n;i++)in[PAST+i]=high[i][ch];
        half_band(in+PAST,y[ch],n);
        bend(y[ch],even+PAST,2*push,e->kind,rest,n);bend(in+PAST-5,odd+PAST,push,e->kind,rest,n);
        half_band(even+PAST,y[ch],n);
        for(int i=0;i<n;i++)y[ch][i]+=.5f*odd[PAST+i-6];
        memcpy(d->in,in+n,sizeof(d->in));memcpy(d->even,even+n,sizeof(d->even));memcpy(d->odd,odd+n,sizeof(d->odd));
    }
    for(int i=0;i<n;i++) {
        BTPair x={y[0][i],y[1][i]};dc=x-dc_in+block*dc;dc_in=x;
        BTPair low=i<PAST?e->low[i]:clean[i-PAST];x=dc*back+low; /* the filters take PAST samples: so does what is clean */
        if(wet!=1||to!=1) {
            wet=to>wet?fminf(to,wet+step):fmaxf(to,wet-step);
            BTPair dry={left[i],right[i]};x=dry+wet*(x-dry);
        }
        left[i]=x[0];right[i]=x[1];
    }
    for(int i=0;i<PAST;i++)e->low[i]=i+n<PAST?e->low[i+n]:clean[i+n-PAST];
    for(int c=0;c<2;c++)if(fabsf(dc[c])<1e-15f)dc[c]=0;
    e->s1=s1;e->s2=s2;e->dc=dc;e->dc_in=dc_in;
    e->wet=wet;
    if(wet==0&&change){e->kind=kind;e->made_for=-1;}
    if(wet==0&&!on)e->running=0;
}
/* ---- compressor ---- */
/* One knob: threshold and ratio go together, and a note of average level (-23 dB) keeps its volume. It listens to both
   sides at once, sixteen samples at a time. */
void bt_comp(BTEffects *e,const float *p,float rate,float *left,float *right,int n) {
    float amount=p[COMP];if(amount<=0&&e->squeezing<=0){e->squeezing=0;return;}
    if(e->squeezing<=0){e->squeeze=e->squeezing<0?amount:0;e->squeezing=1;e->gain=1;e->reduction=-1;}
    e->squeeze+=(amount-e->squeeze)*(fabsf(amount-e->squeeze)<.0005f?1:.1f);
    float slope=1-1/(1+5*e->squeeze),limit=-22-16*e->squeeze,made=slope*(-23-limit),power=0;if(made<0)made=0;
    if(e->reduction<0)e->reduction=made; /* a first note starts at its own volume */
    for(int i=0;i<n;i++)power+=left[i]*left[i]+right[i]*right[i];
    float over=10*log10f(power/(2*n)+1e-9f)-limit,want=over<-3?0:over>3?slope*over:slope*(over+3)*(over+3)/12;
    e->reduction+=(want-e->reduction)*(1-expf(-n/(rate*(want>e->reduction?.006f:.14f))));
    float to=amount<=0&&e->squeeze<=0?1:powf(10,(made-e->reduction)/20),gain=e->gain;
    if(amount<=0&&e->squeeze<=0){float gap=1-gain;to=fabsf(gap)<.002f?1:gain+gap*.1f;}
    float step=(to-gain)/n;for(int i=0;i<n;i++){gain+=step;left[i]*=gain;right[i]*=gain;}
    e->gain=to;if(to==1&&amount<=0&&e->squeeze<=0)e->squeezing=0;
}
/* ---- reverb ---- */
/* Eight delay lines that feed each other, after four short all-pass filters which thicken the first echoes. Every line is
   much longer than a block, so whole blocks are read and written at once. */
typedef float Four __attribute__((vector_size(16)));
float bt_reverb_seconds(float p) {return .4f*powf(20,clamp(p,0,1));}
float bt_reverb(BTReverb *r,const float *p,float rate,float *left,float *right,int n) {
    static const int line_length[BT_LINES]={1117,1321,1511,1747,1973,2203,2467,2749},spread_length[4]={142,379,107,277};
    static const Four side[2][2]={{{1,-1,1,1},{-1,1,-1,1}},{{1,1,-1,1},{1,-1,-1,1}}};
    if(p[REVERB]<=0&&r->wet<=0){r->valid=0;return 0;}
    if(!r->valid){memset(r->damp,0,sizeof(r->damp));r->low[0]=r->low[1]=0;r->at=0;if(r->wet<=0)r->wet=0;}
    float scale=rate/48000,seconds=bt_reverb_seconds(p[REVERB_TIME]);
    if(r->made_for!=seconds*rate) {
        r->made_for=seconds*rate;for(int i=0;i<BT_LINES;i++)r->feed[i]=powf(10,-3*line_length[i]*scale/(seconds*rate));
        r->level=.42f*powf(seconds,-.35f); /* a longer tail is not a louder one */
    }
    float in[2][BT_BLOCK],cut=1-expf(-6.2831853f*180/rate),soft=1-expf(-6.2831853f*5500/rate);unsigned at=r->at,mask=BT_ROOM-1,small=BT_ROOM/4-1;
    for(int ch=0;ch<2;ch++) {
        const float *x=ch?right:left;float low=r->low[ch];
        for(int i=0;i<n;i++){low+=(x[i]-low)*cut;in[ch][i]=x[i]-low;}
        r->low[ch]=fabsf(low)<1e-15f?0:low;
        for(int k=0;k<2;k++) {
            float *room=r->spread[ch*2+k];unsigned length=(unsigned)(spread_length[ch*2+k]*scale);int heard=r->valid>=length;
            for(int i=0;i<n;i++){float d=heard?room[(at+i-length)&small]:0,y=d-.6f*in[ch][i];room[(at+i)&small]=in[ch][i]+.6f*y;in[ch][i]=y;}
        }
    }
    float x[BT_BLOCK][BT_LINES];
    for(int k=0;k<BT_LINES;k++) {
        unsigned length=(unsigned)(line_length[k]*scale);
        if(r->valid<length)for(int i=0;i<n;i++)x[i][k]=0;
        else for(int i=0;i<n;i++)x[i][k]=r->line[k][(at+i-length)&mask];
    }
    Four damp[2],feed[2];memcpy(damp,r->damp,sizeof(damp));memcpy(feed,r->feed,sizeof(feed));
    float wet=r->wet,to=p[REVERB],step=clamp(to-wet,-.02f,.02f)/n,loud=0;
    for(int i=0;i<n;i++) {
        Four a,b;memcpy(&a,x[i],16);memcpy(&b,x[i]+4,16);
        damp[0]+=(a-damp[0])*soft;damp[1]+=(b-damp[1])*soft;a=damp[0]*feed[0];b=damp[1]*feed[1];
        Four l=a*side[0][0]+b*side[0][1],q=a*side[1][0]+b*side[1][1],all=a+b;
        float sum=.25f*(all[0]+all[1]+all[2]+all[3]);
        a+=(Four){in[0][i],in[1][i],-in[0][i],in[1][i]}-sum;b+=(Four){in[0][i],-in[1][i],in[0][i],in[1][i]}-sum;
        memcpy(x[i],&a,16);memcpy(x[i]+4,&b,16);
        float yl=(l[0]+l[1]+l[2]+l[3])*r->level,yr=(q[0]+q[1]+q[2]+q[3])*r->level;
        loud=fmaxf(loud,fmaxf(fabsf(yl),fabsf(yr)));wet+=step;left[i]+=wet*yl;right[i]+=wet*yr;
    }
    for(int k=0;k<BT_LINES;k++)for(int i=0;i<n;i++)r->line[k][(at+i)&mask]=x[i][k];
    for(int k=0;k<8;k++)if(fabsf(damp[k/4][k%4])<1e-15f)damp[k/4][k%4]=0;
    memcpy(r->damp,damp,sizeof(damp));r->wet=fabsf(to-wet)<.0001f?to:wet;r->at=at+n;if(r->valid<BT_ROOM)r->valid+=n;
    return loud;
}
/* ---- equalizer ---- */
float bt_eq_hz(float p) {return 20*powf(1000,clamp(p,0,1));}
float bt_eq_db(float p) {return (clamp(p,0,1)-.5f)*36;}
float bt_eq_level(float p) {return (clamp(p,0,1)-.5f)*24;}
float bt_eq_q(float p) {return .3f*powf(40,clamp(p,0,1));}
void bt_eq_reset(BTEffects *e) {memset(e->band,0,sizeof(e->band));e->eq_cold=1;}
static BTFilter filter(int kind,float hz,float db,float q,float rate) {
    float A=powf(10,db/40),g=tanf(PI*clamp(hz/rate,.0002f,.49f)),k=1/q;BTFilter f={0,0,0,1,0,0};
    if(kind==EQ_BELL){k/=A;f.m1=k*(A*A-1);}
    if(kind==EQ_LOW_SHELF){g/=sqrtf(A);f.m1=k*(A-1);f.m2=A*A-1;}
    if(kind==EQ_HIGH_SHELF){g*=sqrtf(A);f.m0=A*A;f.m1=k*(1-A)*A;f.m2=1-A*A;}
    if(kind==EQ_LOW_CUT){f.m1=-k;f.m2=-1;}
    if(kind==EQ_HIGH_CUT){f.m0=0;f.m2=1;}
    if(kind==EQ_NOTCH)f.m1=-k;
    f.a1=1/(1+g*(g+k));f.a2=g*f.a1;f.a3=g*f.a2;return f;
}
static int cuts(int shape) {return shape==EQ_LOW_CUT||shape==EQ_HIGH_CUT;}
static int stages(int shape,int steep,float hz,float db,float q,float rate,BTFilter out[2]) {
    if(cuts(shape)&&steep){out[0]=filter(shape,hz,0,.5412f,rate);out[1]=filter(shape,hz,0,1.3066f*q/.7071f,rate);return 2;}
    out[0]=filter(shape,hz,db,q,rate);return 1;
}
void bt_eq(BTEffects *e,const float *p,float rate,float *left,float *right,int n) {
    int on=bt_choice(EQ_ON,p[EQ_ON]);
    for(int b=0;b<BT_EQ_BANDS;b++) {
        BTBand *o=&e->band[b];const float *q=p+EQ_BAND+4*b;
        int want=on?bt_choice(EQ_BAND+4*b,q[0]):0,steep=cuts(want)&&q[2]>.501f;
        if(!want&&!o->shape)continue;
        if(!o->shape) {memset(o->state,0,sizeof(o->state));o->shape=want;o->steep=steep;o->wet=(float)e->eq_cold;o->known=0;}
        int same=want==o->shape&&steep==o->steep;
        if(!o->known||fabsf(o->octave-q[1])>1e-6f||fabsf(o->gain-q[2])>1e-6f||fabsf(o->q-q[3])>1e-6f) {
            float follow=o->known?.12f:1;
            o->octave+=(q[1]-o->octave)*(fabsf(q[1]-o->octave)<.0001f?1:follow);
            o->gain+=(q[2]-o->gain)*(fabsf(q[2]-o->gain)<.0001f?1:follow);
            o->q+=(q[3]-o->q)*(fabsf(q[3]-o->q)<.0001f?1:follow);o->known=1;
            stages(o->shape,o->steep,bt_eq_hz(o->octave),bt_eq_db(o->gain),bt_eq_q(o->q),rate,o->stage);
        }
        float to=same?1:0,step=1/(rate*.004f),wet=o->wet;BTPair y[BT_BLOCK];
        for(int i=0;i<n;i++)y[i]=(BTPair){left[i],right[i]};
        for(int k=0;k<=o->steep;k++) {
            const BTFilter f=o->stage[k];BTPair s1,s2;memcpy(&s1,o->state[k][0],sizeof(s1));memcpy(&s2,o->state[k][1],sizeof(s2));
            for(int i=0;i<n;i++) {
                BTPair v3=y[i]-s2,v1=f.a1*s1+f.a2*v3,v2=s2+f.a2*s1+f.a3*v3;
                s1=2*v1-s1;s2=2*v2-s2;y[i]=f.m0*y[i]+f.m1*v1+f.m2*v2;
            }
            for(int c=0;c<2;c++){if(fabsf(s1[c])<1e-15f)s1[c]=0;if(fabsf(s2[c])<1e-15f)s2[c]=0;}
            memcpy(o->state[k][0],&s1,sizeof(s1));memcpy(o->state[k][1],&s2,sizeof(s2));
        }
        if(wet==1&&same)for(int i=0;i<n;i++){left[i]=y[i][0];right[i]=y[i][1];}
        else for(int i=0;i<n;i++) {
            wet=to>wet?fminf(to,wet+step):fmaxf(to,wet-step);
            left[i]+=wet*(y[i][0]-left[i]);right[i]+=wet*(y[i][1]-right[i]);
        }
        o->wet=wet;if(!same&&wet==0)o->shape=0;
    }
    float level=on?bt_eq_level(p[EQ_LEVEL]):0,to=fabsf(level)<.01f?1:powf(10,level/20),loud=e->eq_cold?to:e->loud,gap=to-loud;
    if(fabsf(gap)>.0005f)to=loud+gap*.1f;
    if(loud!=1||to!=1){float step=(to-loud)/n;for(int i=0;i<n;i++){loud+=step;left[i]*=loud;right[i]*=loud;}}
    e->loud=to;e->eq_cold=0;
}
float bt_eq_response(const float *p,int band,float rate,float hz) {
    float total=band<0?bt_eq_level(p[EQ_LEVEL]):0,w=tanf(PI*clamp(hz/rate,.0001f,.499f));
    for(int b=band<0?0:band;b<(band<0?BT_EQ_BANDS:band+1);b++) {
        const float *q=p+EQ_BAND+4*b;int shape=bt_choice(EQ_BAND+4*b,q[0]);BTFilter f[2];if(!shape)continue;
        int count=stages(shape,cuts(shape)&&q[2]>.501f,bt_eq_hz(q[1]),bt_eq_db(q[2]),bt_eq_q(q[3]),rate,f);
        for(int k=0;k<count;k++) { /* m0 + (m1 s + m2) / (s2 + k s + 1), s = j w / g */
            float g=f[k].a3/f[k].a2,damp=(1/f[k].a1-1)/g-g,u=w/g,re=1-u*u,im=damp*u,den=re*re+im*im+1e-12f;
            float a=(f[k].m2*re+f[k].m1*u*im)/den+f[k].m0,c=(f[k].m1*u*re-f[k].m2*im)/den;
            total+=10*log10f(a*a+c*c+1e-9f);
        }
    }
    return total;
}
