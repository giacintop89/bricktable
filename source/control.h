/* SPDX-License-Identifier: GPL-3.0-only */
/* Copyright (C) 2026 giacintop89 */
#ifndef BRICKTABLE_CONTROL_H
#define BRICKTABLE_CONTROL_H
#include "synth.h"
#include "perform.h"
enum { BT_PADS_LEAST=-24, BT_PADS_MOST=12 };
typedef struct {
    int bindings[128], learn;
    int position[128];      /* last value of each CC, -1 when unknown */
    int arp_mode;           /* mode restored by the encoder click */
    int last_encoder;       /* 0 none, 1 pattern, 2 phrase, 3 arpeggiator, 4 sequencer */
    int phrase_steps;       /* turns of the encoder over the phrases, which the main loop reads from the card */
    char phrase[BT_PHRASE_NAME]; /* phrase in use, saved with the settings */
    char pads[32];          /* the same for the sound of the pads, "" when it is that of the keys */
    int pads_level;         /* dB of that sound against the keys, BT_PADS_LEAST to BT_PADS_MOST */
    int bend;               /* play mode: range of the right stick, semitones */
    int slide;              /* slide between pads, 0 off, 1..5: 1/32 to 1/2 */
    int shift;              /* play mode: how many pads away the right stick reaches */
    int buffer;             /* audio period chosen on the SET page, 0: default */
    int display;            /* text on the MiniLab's display */
    int spectrum;           /* spectrum on the EQ page */
    int minilab_shift;      /* Shift of the MiniLab is down: its display is busy with the functions of the pads */
    int refused;            /* Learn was tried on a fader: faders are always the envelopes */
    int last_cc, last_value, last_channel, last_destination, last_ignored;
} BTControls;
void bt_controls_init(BTControls *);
void bt_controls_profile(BTControls *); /* only what each control of the MiniLab moves goes back to the start */
void bt_controls_seq(BTControls *,BTSynth *,int on); /* the arpeggiator will come back in the mode it had */
float bt_controls_slide(const BTControls *,const float *p); /* seconds, at the current tempo */
/* "K1".."K8", "F1".."F4", "D1".."D8" for the knobs of DAW, "CC22" or "" for the control assigned to a parameter. */
void bt_controls_label(const BTControls *,int param,char *,int);
int bt_controls_is_shift(int cc);
int bt_controls_place(int cc); /* 1..8 a knob of the MiniLab, 9..12 a fader, in any of its programs; 0 anything else */
int bt_controls_program(int cc); /* 1 for a knob or fader of ARTURIA, 2 of DAW, 0 anything else */
void bt_controls_restore(BTControls *,int,const int *,const unsigned char *);
void bt_controls_midi(BTControls *,BTPerform *,BTSynth *,uint8_t,uint8_t,uint8_t);
int bt_controls_load(BTControls *,BTSynth *,const char *);
int bt_controls_save(const BTControls *,const float *p,int preset,const char *);
#endif
