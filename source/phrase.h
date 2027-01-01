/* SPDX-License-Identifier: GPL-3.0-only */
/* Copyright (C) 2026 giacintop89 */
#ifndef BRICKTABLE_PHRASE_H
#define BRICKTABLE_PHRASE_H
#include <stdint.h>
/* A phrase for the keyboard: up to 128 steps of up to four notes, written at the pitch of its base key.
   On the card each phrase is a standard MIDI file of the Phrases folder. */
#define BT_STEPS 128
#define BT_STEP_NOTES 4
#define BT_PHRASES 256
#define BT_PHRASE_NAME 25
#define BT_GRIDS 6
typedef struct { uint8_t count,length,velocity,note[BT_STEP_NOTES]; } BTStep; /* length in steps, 1 or more */
typedef struct {
    char name[BT_PHRASE_NAME]; /* "" until it is saved */
    int steps,grid,root;       /* root: the key that plays the phrase as it is written */
    int bpm;                   /* 0: it does not say */
    BTStep step[BT_STEPS];
} BTPhrase;
extern const char *bt_grid_names[BT_GRIDS];
float bt_grid_beats(int grid);
void bt_phrase_new(BTPhrase *);
int bt_phrase_empty(const BTPhrase *);
/* Writing a step. Notes never last beyond the next one or the end of the phrase: bt_phrase_tidy sees to it. */
void bt_phrase_put(BTPhrase *,int step,int note,int velocity,int first);
void bt_phrase_clear(BTPhrase *,int step);
void bt_phrase_tie(BTPhrase *,int step);        /* the note before lasts until the end of this step */
void bt_phrase_move(BTPhrase *,int step,int semitones);
void bt_phrase_stretch(BTPhrase *,int step,int by);
void bt_phrase_tidy(BTPhrase *);
#define BT_ACCENT 120                           /* from this velocity on a note is an accent */
int bt_phrase_accent(BTPhrase *,int step);      /* on and off, on the last note up to there: its step, or -1 */
int bt_phrase_repeat(BTPhrase *,int step);      /* the note before, again; returns its length, 0: there is none */
int bt_phrase_double(BTPhrase *);               /* twice as long, the second half as the first; 0: no room */
void bt_phrase_turn(BTPhrase *,int by);         /* every step moves by one, the last becomes the first */
int bt_phrase_transpose(BTPhrase *,int semitones); /* 0: a note would leave the range, nothing changes */
int bt_phrase_note_at(const BTPhrase *,int step); /* the step whose note is sounding there, or -1 */
/* Files. 0 when it worked; read: 1 when the file was longer than a phrase can be. */
int bt_phrase_read(BTPhrase *,const char *path);
int bt_phrase_write(const BTPhrase *,const char *path,int bpm);
int bt_phrase_scan(const char *folder);         /* returns how many there are */
int bt_phrase_count(void);
const char *bt_phrase_name(int);
int bt_phrase_find(const char *name);
#endif
