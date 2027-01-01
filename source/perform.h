/* SPDX-License-Identifier: GPL-3.0-only */
/* Copyright (C) 2026 giacintop89 */
#ifndef BRICKTABLE_PERFORM_H
#define BRICKTABLE_PERFORM_H
#include "synth.h"
#include "phrase.h"
/* Two independent functions sit between MIDI input and the synth:
   - pad scale map: notes of the pad channel become degrees of a scale, played directly;
   - arpeggiator or sequencer: work on keyboard notes only and never receive the pads. The sequencer plays a phrase
     as long as a key is held, transposed on that key.
   HOLD keeps what the keys started, until other keys replace it; never the pads.
   The pads may have a sound of their own: a second synth, which only plays stored presets. The two share the voices and
   the output, as if they were one; knobs, faders, strips and pedal of the controller stay with the keys. */
#define BT_HELD 32
typedef struct { uint8_t source_channel,source_note,channel,note,velocity,down,direct,pad,chord[5],chord_size,apart,raised; } BTHeld; /* apart: plays the synth of the pads; raised: pads above its own */
typedef struct {
    BTHeld held[BT_HELD];int count;
    BTSynth *pads;int apart;       /* the synth of the pads, if there is one, and whether they use it */
    float peak;                    /* of both */
    float pads_gain,pads_now;      /* level of the pads against the keys, when they have their own sound; now: on its way there */
    uint8_t chord[2][16][128];     /* the same for the notes of pad chords */
    uint8_t direct[2][16][128];    /* how many keys or pads hold each direct note, of either synth */
    uint8_t playing_channel[BT_HELD],playing_note[BT_HELD];int playing;
    double until_step,until_gate;
    int step,last_index,was_on,was_holding,pedal,keys_channel;
    uint32_t random;
    float pad_slide;               /* seconds from one pad to the next, 0: no slide */
    int pad_shift;                 /* pads between a note and the end of its chord bend, 0: one; notes already held follow it */
    int was_shift;
    int pad_raise;                 /* the pads of the controller play the row above, as those of the console do by themselves */
    BTPhrase phrase;               /* what the sequencer plays */
    int seq_step,seq_key,seq_fresh;/* next step; key the sounding notes were transposed on, -1: silent */
    double seq_until,seq_length,seq_idle; /* samples to the next step, of a step, since the last key went up */
    double seq_off[BT_HELD];       /* samples to the end of each note of the phrase */
    int seq_velocity,seq_channel,seq_step_length;
    int writing,at,chord_open;     /* editing: the keys play as they are and write at this step */
    int preview;                   /* the phrase is heard whatever is switched on */
    unsigned revision;             /* changes with every note written */
    uint8_t slid[5];int slid_size; /* the notes of the last pad */
    int last_pad_in,last_pad_out,last_pad_velocity,last_key;  /* for the screen */
} BTPerform;
void bt_perform_init(BTPerform *);
void bt_perform_panic(BTPerform *);                 /* the synth of the pads too */
void bt_perform_apart(BTPerform *,BTSynth *,int on); /* the pads leave the sound of the keys, or go back to it */
void bt_perform_again(BTPerform *,BTSynth *,int pad); /* one of the 16, if it is down: its chord has changed */
/* Accepts any channel message; the note filter for MIDI_CHANNEL is applied here. */
void bt_perform_midi(BTPerform *,BTSynth *,uint8_t,uint8_t,uint8_t);
/* One of the 16 pads played on the console: always at PAD_VELOCITY, whatever the MIDI pad settings. */
void bt_perform_pad(BTPerform *,BTSynth *,int pad,int down);
#define BT_CONSOLE 16 /* source channel of those pads: no MIDI channel, so the controller cannot release them */
void bt_perform_render(BTPerform *,BTSynth *,float *,int);
int bt_key_note(const float *p,int note);                  /* key after transposition */
int bt_pad_is_pad(const float *p,int channel,int note);
int bt_pad_note(const float *p,int note);
int bt_pad_transpose(BTSynth *,int semitones);             /* moves tonic and octave together; 0 at the ends */
/* Semitones from each voice of a pad to its place in the chord `side` pads later, or earlier when negative. */
void bt_pad_neighbour(const float *p,int note,int side,float out[5]);
int bt_pad_chord(const float *p,int note,uint8_t out[5]);  /* notes of the chord from the bass up, 0 when chords are off */
int bt_pad_root_chord(const float *p,int note,uint8_t out[5]); /* the same without inversion: what names it */
int bt_pad_turn(const float *p,int note,int *tones);        /* inversion it plays, negative: below; tones: how many can be the bass */
void bt_chord_name(const uint8_t *notes,int count,char *out,int size); /* without the root: MIN7, SUS4... */
/* Note of the phrase when a key is held: the exact interval, or the same degree of the scale of the pads. */
int bt_seq_note(const float *p,const BTPhrase *,int note,int key);
int bt_seq_playing(const BTPerform *);          /* step being heard, -1: none */
void bt_seq_rewind(BTPerform *,BTSynth *);      /* after the phrase was replaced */
int bt_arp_index(int mode,int step,int total); /* position in the sequence; random excluded */
int bt_arp_notes(const BTPerform *,const float *p,uint8_t notes[BT_HELD]);
#endif
