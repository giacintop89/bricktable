/* SPDX-License-Identifier: GPL-3.0-only */
/* Copyright (C) 2026 giacintop89 */
#ifndef BRICKTABLE_EFFECTS_H
#define BRICKTABLE_EFFECTS_H
/* Drive, compressor, reverb and equalizer of the whole sound. The drive leaves the lowest notes clean: it works above 150 Hz, at twice the
   sample rate. The equalizer has five bands of any shape. The compressor has one knob;
   the reverb leaves the lows alone. None costs anything while it is off. */
#define BT_EQ_BANDS 5
#define BT_EQ_VALUES 4           /* shape, frequency, gain, q */
#define BT_DRIVE_TAPS 12
enum { EQ_OFF, EQ_BELL, EQ_LOW_SHELF, EQ_HIGH_SHELF, EQ_LOW_CUT, EQ_HIGH_CUT, EQ_NOTCH, EQ_SHAPES };
enum { DRIVE_WARM, DRIVE_HARD, DRIVE_FOLD, DRIVE_KINDS };
typedef float BTPair __attribute__((vector_size(8))); /* left and right go through a filter together */
typedef struct { float in[BT_DRIVE_TAPS-1],even[BT_DRIVE_TAPS-1],odd[BT_DRIVE_TAPS-1]; } BTDriveSide; /* what the filters remember */
typedef struct { float a1,a2,a3,m0,m1,m2; } BTFilter;
typedef struct {
    int shape,steep,known;         /* what it is now; a change fades the band out and in again */
    float wet,octave,gain,q;
    BTFilter stage[2];
    float state[2][2][2];          /* stage, integrator, side */
} BTBand;
typedef struct {
    BTDriveSide side[2];BTPair low[BT_DRIVE_TAPS-1],s1,s2,dc,dc_in;int kind,running,cold; /* cold: nothing is sounding, so what starts needs no fade */
    float wet,amount,made,made_for;/* made: gain that keeps the volume, computed for this amount */
    BTBand band[BT_EQ_BANDS];int eq_cold;float loud;
    float squeeze,reduction,gain;int squeezing; /* compressor (-1: silence until now): amount, dB taken away now, gain at the end of the last block */
} BTEffects;
#define BT_ROOM 8192               /* power of two: longest line at 96 kHz is 5498 */
#define BT_LINES 8
typedef struct {
    float line[BT_LINES][BT_ROOM],spread[4][BT_ROOM/4],damp[BT_LINES],feed[BT_LINES],low[2],wet,made_for,level;
    unsigned at,valid;
} BTReverb;
void bt_effects_defaults(float *p);
/* Ready-made settings of drive and equalizer that the factory presets share. */
enum { PLAIN, STYLE_SUB, STYLE_BASS, STYLE_HARD, STYLE_FOLD, STYLE_PAD, STYLE_LEAD, STYLE_LEAD_HARD, STYLE_ORGAN, STYLE_KEYS, STYLE_PLUCK, BT_STYLES };
void bt_effects_style(float *p,int style);
void bt_drive_reset(BTEffects *);
void bt_eq_reset(BTEffects *);
/* All: at most BT_BLOCK samples at a time. */
void bt_drive(BTEffects *,const float *p,float rate,float *left,float *right,int n);
void bt_comp(BTEffects *,const float *p,float rate,float *left,float *right,int n);
float bt_reverb(BTReverb *,const float *p,float rate,float *left,float *right,int n); /* returns how loud its tail is */
float bt_reverb_seconds(float p);
void bt_eq(BTEffects *,const float *p,float rate,float *left,float *right,int n);
float bt_eq_hz(float p);
float bt_eq_db(float p);
float bt_eq_level(float p);         /* dB of the whole sound after the bands */
float bt_eq_q(float p);
float bt_eq_response(const float *p,int band,float rate,float hz); /* dB; band -1: all of them */
#endif
