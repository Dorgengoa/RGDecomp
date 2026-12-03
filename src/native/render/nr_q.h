/* SPDX-License-Identifier: CC0-1.0 */
/* The native renderer's worker queue (nr_q.c; docs/NATIVE-RENDER.md "Checkpoint 10"): a single-producer ring of calls
 * one worker thread runs in order (the device, the immediate draws' records, presentation). */
#ifndef RG_NR_Q_H
#define RG_NR_Q_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*nr_q_fn)(void *user, const void *data);
int nr_q_start(void);
void nr_q_stop(void);
void nr_q_drain(void);
int nr_q_on(void);
/* fn(user, copy of data) after everything queued so far (without the worker: at once) */
void nr_q_call(nr_q_fn fn, void *user, const void *data, uint32_t bytes);
/* the same with the data in two pieces (a header and a payload), copied once */
void nr_q_call2(nr_q_fn fn, void *user, const void *a, uint32_t abytes, const void *b, uint32_t bbytes);
/* (lane updedup) nr_q_call2, then post(payload, abytes + bbytes) on the entry's copy of the bytes before the worker can see it
 * (the producer adds what it derives from them: nr_texstore.c's upload hash) */
void nr_q_call2_post(nr_q_fn fn, void *user, const void *a, uint32_t abytes, const void *b, uint32_t bbytes,
                     void (*post)(uint8_t *payload, uint32_t bytes));
/* keep = the call that may leave the immediate draws' batch open (nr_imm.c); flush draws it before any other call;
 * tick(1) / tick(0) sets it aside around a tick */
void nr_q_set_batch_hooks(nr_q_fn keep, void (*flush)(void), void (*tick)(int begin));
uint64_t nr_q_mark(void);
void nr_q_wait_mark(uint64_t mark);
/* entries, payload bytes, drains that waited, 0 */
void nr_q_stats(uint64_t out[4]);
/* The tick (docs/NATIVE-RENDER.md "Interpolation throughput (2026-10-30)"): fn runs on the worker between calls and
 * while it is idle, once the time it asked for has come; it returns the ms until it wants to run again (< 0: only
 * after nr_q_tick_kick).  Never while the producer holds the device: nr_q_drain holds ticks off (and waits for one in
 * progress) until the next nr_q_call.  NULL turns it off (the call drains). */
typedef double (*nr_q_tick_fn)(void *user);
void nr_q_set_tick(nr_q_tick_fn fn, void *user);
void nr_q_tick_kick(void);   /* run the tick at the next chance (any thread) */
uint64_t nr_q_ticks(void);
double nr_q_wait_ms(void);

#ifdef __cplusplus
}
#endif
#endif
