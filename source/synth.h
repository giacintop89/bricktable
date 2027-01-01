/* SPDX-License-Identifier: GPL-3.0-only */
/* Copyright (C) 2026 giacintop89 */
#ifndef BRICKTABLE_H
#define BRICKTABLE_H
#include <stdint.h>
#include "effects.h"
#define BT_VOICES 16
#define BT_PRESETS 96          /* built in; files of the Presets folder follow them */
#define BT_BANK 1024
#define BT_PRESET_NAME 15
#define BT_BUILTIN 12         /* banks computed at start-up */
#define BT_SLOTS 24           /* tables in memory: built-in ones, then a cache of library files */
#define BT_ENTRIES 1024       /* tables that can be listed: built-in ones, then library files */
#define BT_TABLE_NAME 25
#define BT_FRAMES 8
#define BT_MIPS 9
#define BT_FRAME_FLOATS 6921 /* all band-limited copies of one frame, guards included */
#define BT_SINE 2048
#define BT_DELAY 131072      /* power of two: 0.87 s at 96 kHz */
#define BT_CHORUS 4096       /* power of two */
#define BT_BLOCK 16          /* control-rate block */
#define BT_EXTRAS 4          /* additional unison oscillators */
enum { WT_A, WT_B, MIX_B, DETUNE, SUB, NOISE, CUTOFF, RESONANCE, ATTACK,
       DECAY, SUSTAIN, RELEASE, LFO_RATE, LFO_DEPTH, LFO_DEST, MIDI_CHANNEL,
       TRANSPOSE, VELOCITY, ECHO_MIX, ECHO_TIME, ECHO_FEEDBACK, CHORUS, VOLUME, WIDTH,
       /* 0.3: appended so that settings files of 0.2 keep their meaning */
       TABLE_A, TABLE_B, UNISON, GLIDE, FENV_AMOUNT, FENV_DECAY,
       /* performance parameters: independent of the preset */
       ARP_MODE, ARP_BPM, ARP_RATE, ARP_OCTAVES, ARP_GATE, ARP_HOLD,
       PAD_ROOT, PAD_SCALE, PAD_OCTAVE, PAD_INPUT, PAD_BASE, PAD_FIXED, PAD_VELOCITY, PAD_CHORD,
       PAD_KIND, PAD_KIND_LAST=PAD_KIND+15,    /* chord of each single pad; 0 follows PAD_CHORD and the scale */
       LFO_SYNC, LFO2_RATE, LFO2_DEPTH, LFO2_DEST, LFO2_SYNC,
       LFO_SHAPE, LFO_SIDE, LFO2_SHAPE, LFO2_SIDE, /* these belong to the sound */
       SEQ_ON, SEQ_FOLLOW, SEQ_GATE, SEQ_AGAIN, /* performance; the arpeggiator and the sequencer exclude each other */
       DRIVE, DRIVE_KIND, EQ_ON, EQ_BAND, EQ_BAND_LAST=EQ_BAND+BT_EQ_BANDS*BT_EQ_VALUES-1, /* these belong to the sound too */
       COMP, REVERB, REVERB_TIME, ECHO_SYNC, FENV_ATTACK, FENV_SUSTAIN, FENV_RELEASE, PAN, FILTER_KIND, EQ_LEVEL, BT_LAST_SOUND=EQ_LEVEL, /* and these */
       SHUFFLE, TUNING, /* performance again */
       PAD_NEAR,                               /* pads without an inversion of their own take the one nearest to the first pad */
       PAD_TURN, PAD_TURN_LAST=PAD_TURN+15,    /* inversion of each pad: 0 not chosen, then BT_TURNS below to BT_TURNS above */
       BT_PARAMS };
#define BT_FIRST_PERFORMANCE ARP_MODE
#define BT_KINDS 22
#define BT_TURNS 3 /* a chord of four notes has three inversions, and the same an octave below */
extern const char *bt_kind_names[BT_KINDS];
typedef struct {
    int active, note, channel, key, stage, rising, fresh, owner; /* stage: of the volume; rising: the filter envelope is in its attack */
    uint64_t age;
    uint32_t phase_a, phase_b, phase_sub, phase_x[BT_EXTRAS], noise;
    float env, fenv, velocity, semi, target, base, ic1, ic2, pan;
    float left, right, a1, a2, a3, octave, resonance, position_a, position_b, out;
    float slide, rate;                       /* seconds a pad takes to slide here, semitones per sample while it does */
    float next, previous;                    /* semitones to its note in the next and in the previous chord */
    int pad;                                 /* the pad that started it, 0: none */
} BTVoice;
/* What the stick throws into a delay of its own, apart from that of the sound: what is thrown rings on when the stick is
   back, and costs nothing once it has faded. thin: the low cut, two integrators for each side. sweep: the chorus it adds. */
typedef struct {
    float delay[2][BT_DELAY],thin[2][2],sweep;
    unsigned at,valid,quiet;
    int echo;                                /* sounding */
} BTThrow;
/* What a pad says about the note it is about to start; used by one Note On and forgotten. */
typedef struct { float slide, from, next, previous; int pad; } BTPadNote;
typedef struct {
    float p[BT_PARAMS];
    float now[BT_PARAMS];                    /* p, smoothed: a turned knob must not click */
    float stick[2], stick_now[2];            /* live gestures, -1..1: without the lows or driven, with more chorus or into the delay */
    float touch[4], touch_now[4];            /* the same in play mode: semitones of bend, modulation, chord bend, expression of the pads; -1..1 */
    BTPadNote pad;
    float neighbour[128][2];int source[128]; /* next, previous and pad of the notes of the mono line */
    float last[2], tail[2];                  /* fades out whatever is cut abruptly */
    int snap;
    float bend[16], mod[16], channel_volume[16], expression[16];
    int pedal[16];
    BTVoice voice[BT_VOICES];
    int stack[16], stack_count;              /* held notes of the mono mode */
    float sine[BT_SINE + 1];
    int16_t slot_of[BT_ENTRIES];             /* where an entry is loaded, -1 not loaded, -2 unusable */
    int slot_entry[BT_SLOTS], slot[2];       /* entry held by each slot; slots oscillators A and B use */
    unsigned slot_used[BT_SLOTS], slot_clock;
    float table[BT_SLOTS][BT_FRAMES][BT_FRAME_FLOATS];
    float delay[2][BT_DELAY], chorus[2][BT_CHORUS];
    unsigned delay_pos, chorus_pos, delay_valid, chorus_valid, quiet;
    float lfo_phase[2], lfo_now[2], lfo_from[2], lfo_to[2]; /* now: smoothed; from, to: random shapes */
    uint32_t lfo_seed;
    BTEffects effects;BTReverb reverb;
    BTThrow thrown;
    float echo_side;                         /* the right echo is this much longer than the left one */
    float chorus_phase, octave, peak;
    float mix[3];                            /* how much of its input, band and low output the filter lets through */
    float duck;                              /* what the LFOs add to the output level: -1 silence, 0 nothing */
    float pan[4];                            /* gains of the output: left to left, right to left, left to right, right to right */
    int sample_rate, preset, last_note, idle;
    uint64_t clock;
} BTSynth;
typedef void (*BTMidiHandler)(void *, uint8_t, uint8_t, uint8_t);
typedef struct { uint8_t running, needed, count, data[2], sysex, common; } BTMidiParser;
const char *bt_builtin_name(int);
extern const char *bt_param_names[BT_PARAMS];
/* Table library: entries 0..BT_BUILTIN-1 are built in, the rest are WAV files of a folder. */
int bt_library_scan(const char *folder);         /* lists files, subfolders included; returns entries */
int bt_library_count(void);
const char *bt_library_name(int entry);
const char *bt_library_path(int entry);          /* relative to the folder; "" for built-in tables */
int bt_library_find(const char *path_or_name);
/* Loading a file: reserve a slot and publish it with the audio locked, read it unlocked. */
int bt_slot_reserve(BTSynth *);
int bt_library_read(BTSynth *, int entry, int slot);
void bt_slot_publish(BTSynth *, int entry, int slot, int ok);
int bt_import_wav(BTSynth *, const char *path, int slot);
void bt_table_fill(BTSynth *, int slot, const float *samples, int count, int size);
int bt_table_frame(int frame, int count); /* of `count` frames, the one that becomes `frame` of the 8 */
void bt_init(BTSynth *, int);
void bt_tables(BTSynth *);
void bt_preset(BTSynth *, int);
/* Preset files, read after the table library: a preset whose table is missing is left out. */
int bt_bank_load(const char *folder);            /* returns the number of presets, built-in ones included */
int bt_preset_count(void);
const char *bt_preset_name(int);
const char *bt_preset_group(int);
int bt_preset_find(const char *name);
unsigned bt_preset_id(int);                      /* of a preset from a file, the same wherever it moves; 0: built in */
int bt_preset_of(unsigned id);                   /* its index now, -1 when it is gone */
int bt_preset_jump(int from, int direction);     /* first preset of the next or previous group */
void bt_bank_apply(int index,float *p);          /* writes the sound of a preset from a file, and its tempo if it has one */
/* Folders: the factory ones, then the personal ones, whose presets live in USER.txt and are the
   only ones that change. What modifies them needs the audio locked, because positions move;
   bt_bank_write then saves the file, unlocked. Negative results are the errors below. */
#define BT_FOLDERS 96
enum { BT_NAME_USED=-1, BT_FULL=-2, BT_NOT_ALLOWED=-3, BT_NOT_EMPTY=-4 };
int bt_folder_count(void);
const char *bt_folder_name(int);
int bt_folder_mine(int);
int bt_folder_size(int);
int bt_folder_first(int);                        /* index of its first preset */
int bt_folder_of(int preset);
int bt_folder_new(const char *name);             /* returns its index */
int bt_folder_rename(int,const char *name);
int bt_folder_remove(int);                       /* only when empty */
int bt_preset_mine(int);
/* The current sound and tempo become a new preset of that folder, or replace the current one if
   it is already there; -1: its own folder, or the first personal one. Returns its index. */
int bt_bank_put(BTSynth *,int folder);
int bt_bank_rename(int preset,const char *name);
int bt_bank_move(BTSynth *,int preset,int folder); /* returns its new index */
int bt_bank_remove(BTSynth *,int preset);
int bt_bank_write(const char *directory);        /* 0 when written */
void bt_preset_tables(int index, int entry[2]);  /* library entries it needs */
void bt_panic(BTSynth *);
void bt_set(BTSynth *, int, float);
void bt_adjust(BTSynth *, int, int);
int bt_steps(int);              /* 0: continuous, otherwise number of steps */
int bt_choice(int, float);      /* discrete value of a stepped parameter */
void bt_note_on(BTSynth *, int, int, int);
void bt_note_off(BTSynth *, int, int);
/* Owner 0: keys and pads, 1: arpeggiator, 2: pad chords, polyphonic even in mono presets.
   A Note Off only releases voices of its owner. */
void bt_owner_on(BTSynth *, int, int, int, int);
void bt_owner_off(BTSynth *, int, int, int);
void bt_pad_off(BTSynth *,int channel,int note,int pad);
int bt_steal(BTSynth *,int released); /* fades the oldest voice out, or the oldest already released; 0 when there is none */
void bt_hush(BTSynth *);              /* panic, but what was sounding fades in 4 ms */
void bt_midi(BTSynth *, uint8_t, uint8_t, uint8_t);
void bt_render(BTSynth *, float *, int);
void bt_render_raw(BTSynth *, float *, int); /* before the soft limit: to be added to another and limited by the caller */
int bt_active(const BTSynth *);
float bt_wave(const BTSynth *, int, int, float, float);
void bt_fenv_usual(float *p);     /* the filter envelope of sounds made before it had stages of its own */
float bt_cutoff(const float *p); /* Hz, as set by the knob */
enum { LOW_PASS, BAND_PASS, HIGH_PASS, NOTCH_PASS, BT_FILTERS };
float bt_filter_response(const float *p,float ratio); /* dB, at that many times the cutoff */
float bt_tuning(const float *p);  /* Hz of the A above middle C */
void bt_midi_feed(BTMidiParser *, uint8_t, BTMidiHandler, void *);
void bt_value(const BTSynth *, int, char *, int);
void bt_format_value(int,float,char *,int);
void bt_format_param(const float *p,int param,char *,int); /* the same, where the text depends on other parameters */
/* Length of a synced LFO cycle, slow to fast. */
enum { BARS4, BARS2, BAR, HALF_D, HALF, QUARTER_D, HALF_T, QUARTER, EIGHTH_D, QUARTER_T, EIGHTH, SIXTEENTH_D, EIGHTH_T,
       SIXTEENTH, SIXTEENTH_T, THIRTYSECOND, BT_DIVISIONS };
enum { SINE, TRIANGLE, SAW, SQUARE, SIDECHAIN, SIDECHAIN_FAST, RANDOM, DRIFT, BT_SHAPES };
float bt_lfo_shape(int choice);                       /* its parameter value: the shapes that were there before keep theirs */
enum { SWING, FLIPPED, UPWARD, DOWNWARD, BT_SIDES }; /* both ways, both ways inverted, only up, only down */
float bt_lfo_curve(const float *p,int which,float phase,float from,float to); /* -1..1; from, to: random values */
typedef struct { float rate;int sync,shape,side;float depth;int to; } BTLfo;
#define FREE(rate) rate,0            /* 0..1 as on the knob */
#define BEAT(division) (division)/(float)(BT_DIVISIONS-1),1
void bt_lfo_write(float *p,int which,const BTLfo *);
float bt_lfo_hz(const float *p,int which);
/* Destinations of an LFO. Each wavetable position belongs to one LFO at a time. */
enum { TO_OPPOSITE, TO_A, TO_B, TO_BOTH, TO_FILTER, TO_PITCH, TO_PAN, TO_VOLUME, TO_DRIVE, TO_EQ_HZ, TO_EQ_DB=TO_EQ_HZ+BT_EQ_BANDS, BT_DESTINATIONS=TO_EQ_DB+BT_EQ_BANDS };
float bt_lfo_dest(int choice);                        /* its parameter value; the first six keep what files up to 0.10 say */
int bt_lfo_wt(const float *p,int which);              /* bit 0: moves position A, bit 1: position B */
int bt_lfo_free(const float *p,int which,int choice); /* may this LFO take that destination? */
int bt_lfo_idle(const float *p,int choice);           /* nothing to move there: 1, the band is off; 2, its shape has no gain */
float bt_lfo_reach(const float *p,int which);         /* 0..1: where its destination is among those it may take */
void bt_lfo_settle(BTSynth *,int which);              /* after a direct write: nearest free destination */
#endif
