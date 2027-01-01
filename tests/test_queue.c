/* SPDX-License-Identifier: GPL-3.0-only */
/* Copyright (C) 2026 giacintop89 */
#include "midi_queue.h"
#include <assert.h>
#include <limits.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
static BTMidiQueue queue;
enum { EVENTS=200000 };
static void *producer(void *unused) {
    (void)unused;
    for(unsigned i=0;i<EVENTS;i++) {
        while(atomic_load(&queue.write)-atomic_load(&queue.read)>=BT_MIDI_QUEUE_SIZE)sched_yield();
        BTMidiEvent e={i,i^0x5a5a,(uint8_t)(0x90+i%16),(uint8_t)(i%128),(uint8_t)((i*17)%128)};
        assert(bt_queue_push(&queue,e));
    }
    return NULL;
}
int main(void) {
    bt_queue_init(&queue);
    atomic_store(&queue.read,UINT_MAX-128);atomic_store(&queue.write,UINT_MAX-128);
    pthread_t thread;assert(pthread_create(&thread,NULL,producer,NULL)==0);
    unsigned received=0;
    while(received<EVENTS) {
        unsigned end=bt_queue_snapshot(&queue);BTMidiEvent e;int any=0;
        while(bt_queue_pop_until(&queue,end,&e)) {
            assert(e.counter==received&&e.milliseconds==(received^0x5a5a));
            assert(e.status==0x90+received%16&&e.a==received%128&&e.b==(received*17)%128);
            received++;any=1;
        }
        if(!any)sched_yield();
    }
    assert(pthread_join(thread,NULL)==0);
    assert(atomic_load(&queue.dropped)==0&&atomic_load(&queue.panic)==0);
    printf("PASS: 200000 concurrent MIDI events ordered and intact across counter wrap; no drops\n");
    return 0;
}
