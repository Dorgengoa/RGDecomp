/* SPDX-License-Identifier: CC0-1.0
 * The game stack (docs/NATIVE-THREADS.md "The native game loop"; docs/TEST-FIXTURES.md "Save states").
 *
 * rg-game runs the game's main flow on ONE stack of its own.  With save states on it sits at a fixed
 * address inside the state arena (rg_ss_arena): a raw save state (R24, docs/TEST-FIXTURES.md) holds the
 * main flow's live call chain (return addresses, saved registers, pointers to its own locals), which only
 * comes back if the stack does, at the same address.  Without save states the stack is an ordinary host
 * reservation.
 *
 * One context switch connects it to the host thread's own stack:
 *   rg_gstack_enter(fn, arg)  host: start fn(arg) on the game stack; returns when the game leaves
 *   rg_gstack_leave()         game: back to the host (the game stack keeps its frames; a later
 *                             rg_gstack_resume continues right after this call)
 *   rg_gstack_resume()        host: continue the game where it left -- in this process, or in a process
 *                             that wrote a save state back (the restored stack and header)
 * The loop leaves the game stack only to have the host save a state, and at the end of a run; nothing
 * switches per wait (the loop runs the host's field work inline, src/native/threads/rg_loop.c).
 *
 * The header page at the start of the range holds the saved stack pointer and the stack bounds; a save is
 * the header plus the live part [sp, hi) while the game is out (rg_gstack_saved).  The switch keeps the
 * callee-saved registers, the x87 control word and MXCSR, and on Windows the TEB's stack bounds (and on
 * i686 the SEH head), so the game stack is a stack Windows recognises while it runs.
 * Windows i686 / x64, Linux i686 / x86-64 and macOS x86-64; elsewhere rg_gstack_init fails.
 */
#ifndef RG_SS_STACK_H
#define RG_SS_STACK_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* base/size: the fixed-address range (save states on; 64 KiB aligned), or NULL/0: a host reservation of
 * stack_bytes anywhere.  0 ok, -1 unsupported / bad range / already set. */
int  rg_gstack_init(void *base, size_t size, size_t stack_bytes);
int  rg_gstack_fixed(void);          /* the stack is at a fixed address (save states) */
int  rg_gstack_started(void);        /* the game stack holds a context (entered once, or written back) */
int  rg_gstack_in_game(void);        /* running on the game stack now */
void rg_gstack_enter(void (*fn)(void *), void *arg);
void rg_gstack_leave(void);
void rg_gstack_resume(void);
/* save states: the header page and the live part of the stack while the game is out */
void rg_gstack_header(void **p, size_t *n);
int  rg_gstack_saved(uintptr_t *lo, uintptr_t *hi);
int  rg_gstack_commit(uintptr_t lo, uintptr_t hi);  /* before writing a range of the stack area back */
int  rg_gstack_contains(uintptr_t lo, uintptr_t hi);

#ifdef __cplusplus
}
#endif
#endif
