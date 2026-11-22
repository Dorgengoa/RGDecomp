/* SPDX-License-Identifier: CC0-1.0
 * include/port/rg_loop.h -- kernel boundary, the game loop (emufinal contract C2, owner lane kern).
 *
 * Replaces the VBlank waits, the bus-cycle clock reads, the thread objects of driven threads and the
 * interrupt / DMA handler chains.  Plain C types only.
 *
 *   rg_loop_wait_fields(n)       sceGsSyncV(0) (n = 1) / n of them; a frame-driver point after each field
 *   rg_loop_field()              the logic field counter (VBLANK_START edges since boot)
 *   rg_loop_time_ns()            logic time in ns (the field is the oracle's NTSC field, 16,683,349.609375 ns;
 *                                VBLANK_START at line 240 of 262.5): the movie / audio / card / pad clocks
 *   rg_task_create(name, step, arg, prio)
 *                                a former game thread as a step of the loop; prio = the retail priority
 *                                (orders steps woken in the same pass); returns the id the game stores
 *                                (retail thread numbering kept)
 *   rg_task_start(id)            StartThread (the first step runs when the retail thread would have run)
 *   rg_task_wake(id)             the wake (WakeupThread / the signal the thread's loop waited on)
 *   rg_task_delete(id)           TerminateThread + DeleteThread / ExitDeleteThread
 *   rg_task_self()               GetThreadId inside a step (the task's stored id), else the flow's id
 *   rg_loop_call_vblank(fn, arg, phase)
 *                                a VBlank phase handler called directly (phase RG_VBLANK_START / RG_VBLANK_END);
 *                                fn == 0 removes it
 *   rg_loop_complete(what, fn, arg)
 *                                a VIF1 / GS / SIF0 completion: the producer calls the game's completion
 *                                function directly at its place in the order (fn may be 0: the event only)
 *
 * Additions after M1 (out/emufinal/kern/drop/CHANGES.txt):
 *   rg_loop_wait_us(us)          DelayThread(us) in a polling loop: a driver point + a timed wait of the loop
 *   rg_loop_yield()              ThreadYield / RotateThreadReadyQueue(own priority): a driver point
 *   rg_loop_mask() / rg_loop_unmask()
 *                                DisableIntr / EnableIntr (DIntr / EIntr): the game's critical sections; the
 *                                previous state is returned as before.  In the native loop nothing is ever
 *                                delivered inside a flow (only in the loop's pass), so they guard nothing there;
 *                                the oracle kernel keeps their meaning
 *   rg_task_priority(id, prio)   ChangeThreadPriority (the game's own priority bookkeeping: retail values kept)
 *
 * E4 (emurt, owner lane kern; consumers: dev (input latch), gsin (display / present work)):
 *   rg_loop_on_field(fn, arg, order)
 *                                fn(arg) once per field start (the logic time of VBLANK_START), before the game's
 *                                VBlank-start function runs; callbacks run in ascending `order` (equal orders: in
 *                                registration order).  Host-side work only: no C2 wait inside.  rg_loop_field()
 *                                already counts the field that starts.  Registering the same (fn, arg) again only
 *                                changes its order.
 *   rg_loop_off_field(fn, arg)   removes it (addition after M1)
 *
 * Additions (emurt kern, after M1; out/emurt/kern/drop/CHANGES.txt):
 *   rg_loop_task_steps(fn, name, machine)
 *                                the task whose function is `fn` is a STEP MACHINE in the native loop: a former thread
 *                                that waits in the middle of its work (the loading screen).  machine(arg) runs until
 *                                it parks and returns RG_LOOP_PARKED, or RG_LOOP_DONE when the function would have
 *                                returned; the loop runs it where the thread would have been switched in.  The oracle
 *                                twin ignores the registration and runs `fn` as a thread (its fn loops over machine)
 *   rg_loop_park_sync(id)        inside a machine: rg_sync_wait(id) as a parking point: 1 = it returned (go on),
 *                                0 = parked (the machine returns RG_LOOP_PARKED and continues at the same point when
 *                                woken).  The oracle: waits, returns 1
 *   rg_loop_park_field()         inside a machine: the wait of rg_loop_wait_fields(1) without its driver point (the
 *                                machine calls rg_frame_point after it): 0 = parked; the oracle: waits, returns 1
 *   rg_loop_fp_trap()            diagnostics (RG_FPTRAP): invalid-operation exceptions unmasked in game code
 *   rg_task_status(id, ...)      diagnostics (RG_STATUS_THREADS): state, priority, what it waits for, the code that
 *                                last waited; -1 = no such task
 */
#ifndef RG_PORT_RG_LOOP_H
#define RG_PORT_RG_LOOP_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RG_VBLANK_START 0
#define RG_VBLANK_END   1

#define RG_COMPLETE_FRAME 0   /* the frame list's end (fixer r1: was RG_COMPLETE_VIF1) */
#define RG_COMPLETE_GS   1
#define RG_COMPLETE_SIF0 2

void    rg_loop_wait_fields(int n);
int     rg_loop_field(void);
int64_t rg_loop_time_ns(void);

int  rg_task_create(const char *name, void (*step)(void *), void *arg, int prio);
void rg_task_start(int id);
void rg_task_wake(int id);
void rg_task_delete(int id);
int  rg_task_self(void);

void rg_loop_call_vblank(void (*fn)(void *), void *arg, int phase);
void rg_loop_complete(int what, void (*fn)(void *), void *arg);

/* additions (CHANGES.txt) */
int  rg_loop_wait_us(unsigned int us);
void rg_loop_yield(void);
int  rg_loop_mask(void);
int  rg_loop_unmask(void);
int  rg_task_priority(int id, int prio);

/* E4 (emurt kern) */
void rg_loop_on_field(void (*fn)(void *), void *arg, int order);
void rg_loop_off_field(void (*fn)(void *), void *arg);

#define RG_LOOP_PARKED 0
#define RG_LOOP_DONE   (-1)
void rg_loop_task_steps(void *fn, const char *name, int (*machine)(void *arg));
int  rg_loop_park_sync(int id);
int  rg_loop_park_field(void);
void rg_loop_fp_trap(void);
int  rg_task_status(int id, int *state, int *prio, int *wait, int *wait_id, uintptr_t *caller);

#ifdef __cplusplus
}
#endif
#endif
