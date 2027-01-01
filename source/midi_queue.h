/* SPDX-License-Identifier: GPL-3.0-only */
/* Copyright (C) 2026 giacintop89 */
#ifndef BRICKTABLE_MIDI_QUEUE_H
#define BRICKTABLE_MIDI_QUEUE_H
#include <stdatomic.h>
#include <stdint.h>
#define BT_MIDI_QUEUE_SIZE 1024u
typedef struct { uint64_t counter;uint32_t milliseconds;uint8_t status,a,b; } BTMidiEvent;
typedef struct {
    atomic_uint write,read;
    atomic_int panic;
    atomic_ullong dropped;
    BTMidiEvent event[BT_MIDI_QUEUE_SIZE];
} BTMidiQueue;
static inline void bt_queue_init(BTMidiQueue *q) {
    atomic_init(&q->write,0);atomic_init(&q->read,0);atomic_init(&q->panic,0);atomic_init(&q->dropped,0);
}
/* Exactly one producer: the raw-MIDI reader. The audio callback is the consumer. */
static inline int bt_queue_push(BTMidiQueue *q,BTMidiEvent e) {
    unsigned w=atomic_load_explicit(&q->write,memory_order_relaxed);
    unsigned r=atomic_load_explicit(&q->read,memory_order_acquire);
    if(w-r>=BT_MIDI_QUEUE_SIZE){atomic_fetch_add(&q->dropped,1);atomic_store(&q->panic,1);return 0;}
    q->event[w&(BT_MIDI_QUEUE_SIZE-1)]=e;
    atomic_store_explicit(&q->write,w+1,memory_order_release);return 1;
}
static inline unsigned bt_queue_snapshot(BTMidiQueue *q) {return atomic_load_explicit(&q->write,memory_order_acquire);}
static inline void bt_queue_flush(BTMidiQueue *q) {
    atomic_store_explicit(&q->read,bt_queue_snapshot(q),memory_order_release);
}
static inline int bt_queue_pop_until(BTMidiQueue *q,unsigned end,BTMidiEvent *e) {
    unsigned r=atomic_load_explicit(&q->read,memory_order_relaxed);
    if(r==end)return 0;
    *e=q->event[r&(BT_MIDI_QUEUE_SIZE-1)];
    atomic_store_explicit(&q->read,r+1,memory_order_release);return 1;
}
#endif
