/* SPDX-License-Identifier: CC0-1.0
 * The native game loop, host side (docs/NATIVE-THREADS.md "The native game loop"; rg-game only).
 *
 * The game side is the C2 / E4 surface (include/port/rg_loop.h, rg_sync.h) plus the step registrations of
 * include/port/native_threads.h; this header is what the runtime (src/runtime/runtime.c), the save states
 * (src/savestate) and the recorders (src/trace) use.
 *
 * One flow: the game's main.  It runs on the game stack (src/savestate/ss_stack.h) and every wait it makes
 * (rg_loop_wait_fields, rg_loop_wait_us, rg_sync_wait, a condition wait, a spin) PUMPS the loop inline: the
 * timers and field edges that are due, the game's VBlank phase functions, the field-start callbacks (E4),
 * the steps (the former driven threads and the loading screen) and, at each field boundary, the host's
 * field work (events, present, pacing) -- then main continues.  Logic time moves only in the pump.
 *
 * The run: rg_loop_run() enters the game stack and returns when the game stack was left:
 *   RG_LOOP_LEFT_SAVE  the host's field_end asked to save a state: save it, then rg_loop_continue()
 *   RG_LOOP_LEFT_STOP  the host's field_end asked to stop
 *   RG_LOOP_LEFT_END + reason (RG_LOOP_END_*): main returned, nothing can wake main, ...
 * A process that wrote a save state back continues with rg_loop_continue() instead of rg_loop_run().
 */
#ifndef RG_LOOP_HOST_H
#define RG_LOOP_HOST_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct rg_loop_config {
    uint32_t vblank_start_line; /* the line VBLANK_START is raised on (240) */
    int      main_priority;     /* the main task's retail priority (1) */
    size_t   stack_bytes;       /* the game stack (0: 16 MiB) */
} rg_loop_config;
void rg_loop_default_config(rg_loop_config *c);
int  rg_loop_init(const rg_loop_config *c); /* a fresh loop: ids from retail's first values, clock 0 */
void rg_loop_shutdown(void);

/* the host's field work, run inline by the loop at each field boundary under the host's MXCSR */
#define RG_LOOP_HOST_STOP 1 /* field_end: end the run here */
#define RG_LOOP_HOST_SAVE 2 /* field_end: leave the game stack now (a save state), then field_begin */
typedef struct rg_loop_host_ops {
    int  (*field_end)(void *user);   /* the field that just ended; RG_LOOP_HOST_* flags */
    void (*field_begin)(void *user); /* before the next field runs */
    void (*pacing)(int64_t from_ns, int64_t to_ns, void *user); /* an idle jump of logic time (may sleep) */
    void *user;
} rg_loop_host_ops;
void rg_loop_set_host(const rg_loop_host_ops *ops);

enum { RG_LOOP_END_MAIN_EXIT = 0, RG_LOOP_END_STOPPED, RG_LOOP_END_TIME_LIMIT, RG_LOOP_END_DEADLOCK,
       RG_LOOP_END_STALL, RG_LOOP_END_ERROR };
#define RG_LOOP_LEFT_SAVE 0x100
#define RG_LOOP_LEFT_STOP 0x200
#define RG_LOOP_LEFT_END  0x300 /* + RG_LOOP_END_* */
int rg_loop_run(void (*main_entry)(void *), void *arg); /* host: start main (task 1) on the game stack */
int rg_loop_continue(void);                             /* host: after a SAVE leave, or a state written back */
int rg_loop_running(void);                              /* run started and not ended */
void rg_loop_main_exit(void);                           /* crt0: main returned (never returns) */

/* counters and the run hash parts */
int64_t  rg_loop_time(void);          /* = rg_loop_time_ns() */
uint64_t rg_loop_field_starts(void);  /* VBLANK_START edges processed */
uint64_t rg_loop_field_ends(void);    /* VBLANK_END edges processed */
uint64_t rg_loop_logic_ticks(void);   /* the main flow's frame waits (paced mode) */
uint64_t rg_loop_trace_hash(void);    /* the loop's event record (part of the run hash) */
uint64_t rg_loop_trace_count(void);
typedef struct rg_loop_rec {
    uint64_t seq;
    int64_t  time_ns;
    int      type, a, b;
} rg_loop_rec;
enum { RG_LOOP_TR_RUN = 1, RG_LOOP_TR_IDLE, RG_LOOP_TR_PHASE, RG_LOOP_TR_TASK, RG_LOOP_TR_SIGNAL, RG_LOOP_TR_SYNC_WAIT,
       RG_LOOP_TR_WAKE, RG_LOOP_TR_YIELD, RG_LOOP_TR_EDGE };
void rg_loop_set_trace_hook(void (*fn)(const rg_loop_rec *r, void *user), void *user);
int  rg_loop_task_id(void);           /* the running task (0: host / the loop itself) */
int  rg_loop_in_phase(void);          /* inside a VBlank phase function */
void rg_loop_field_drain(void);       /* host jobs of the steps finished (field boundary, save states) */
void rg_loop_report(FILE *f);         /* RG_THREADS_LOG */

/* save states (the "loop" section; src/savestate/ss_hooks.c) */
size_t rg_loop_ss_size(void);
int    rg_loop_ss_save(void *buf, size_t cap);
int    rg_loop_ss_load(const void *buf, size_t n);

#ifdef __cplusplus
}
#endif
#endif
