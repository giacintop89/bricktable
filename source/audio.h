/* SPDX-License-Identifier: GPL-3.0-only */
/* Copyright (C) 2026 giacintop89 */
#ifndef BRICKTABLE_AUDIO_H
#define BRICKTABLE_AUDIO_H
#include <SDL.h>
typedef struct {SDL_AudioDeviceID device;SDL_AudioSpec spec;char output[128];} BTAudio;
int bt_audio_open(BTAudio *,SDL_AudioCallback,void *,int);
void bt_audio_log_hw_params(void);
/* Times ALSA has found the output dry since the program started, or -1 where it cannot tell. Safe in the callback. */
int bt_audio_underruns(void);
#endif
