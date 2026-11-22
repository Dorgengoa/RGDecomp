/* SPDX-License-Identifier: CC0-1.0
 * The native game loop (docs/NATIVE-THREADS.md "The native game loop"; rg-game only; rg_loop_host.h).
 *
 * The game's former threads are TASKS in one table (retail ids: the game stores them):
 *   - main: the one flow.  It runs on the game stack (src/savestate/ss_stack.h); each of its waits pumps
 *     the loop inline (pump()) and returns when main may continue.
 *   - steps: a former thread whose loop is "wait on a sync object, run a body" (rg_threads_convertible,
 *     include/port/native_threads.h: sys tick, disk watch, file requests, sound stream, stream slot).  It
 *     stays a real waiter on its sync object; when the object is signalled its body runs to completion at
 *     the next point the old frame driver ran it (a wait of main, the loop's pass, or at once on the
 *     signaller), in the retail priority order.
 *   - step machines: a former thread that waits in the middle of its work (the loading screen,
 *     rg_loop_task_steps): its function is a resumable machine that parks on a sync object or a field
 *     start; the loop runs it where the thread would have been switched in (the run order of the flows:
 *     priority, then the order they became runnable).
 * Sync objects are {count, max, waiters}; ids are kept as the plain numbers retail would have given
 * (next-fit task ids from 2, main 1; sync ids from 0, the last freed reused first).
 *
 * Logic time is a count of 1/16128 ns; a field (the oracle's NTSC field, 16,683,349.609375 ns) and a line
 * (a 262.5th of it) are whole numbers of that unit.  Field starts (VBLANK_START, line vblank_start_line) and
 * ends are computed from the field index; timed waits are a sorted list.  Equal times keep the order they
 * were set in.  Nothing costs logic time but a wait: when nothing can run, time jumps to the next due item.
 *
 * The VBlank phase functions (rg_loop_call_vblank) run in the loop's pass at their field edge, VBLANK_START
 * first; the field-start callbacks (E4, rg_loop_on_field) before them.  The game's T0 line clock
 * (rg_logic_t0_*) counts lines of logic time.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rg_loop_host.h"
#include "../../../include/port/rg_loop.h"
#include "../../../include/port/rg_sync.h"
#include "../../../include/port/native_threads.h"
#include "../../savestate/ss_stack.h"

#if defined(__i386__) || defined(__x86_64__) || defined(_M_IX86) || defined(_M_X64)
#include <xmmintrin.h>
#define RG_HAVE_CSR 1
#endif

/* ---- logic time ------------------------------------------------------------------------------------ */
#define LU_PER_NS 16128LL
#define FIELD_LU  269069062500LL /* 16,683,349.609375 ns */
#define LINE_LU   1025025000LL   /* FIELD_LU / 262.5 */
#define US_LU     16128000LL

/* ---- the table -------------------------------------------------------------------------------------- */
#define TASKS    256
#define SYNCS    256
#define PRIO_MAX 127
#define MAX_CONV    16
#define MAX_DRIVEN  16
#define MAX_FLOWREG 8
#define MAX_ONF     16
#define WAIT_SLOTS  64

/* task states (the retail status numbers: traced, and what rg_task_status reports) */
enum { ST_RUN = 0x01, ST_READY = 0x02, ST_WAIT = 0x04, ST_IDLE = 0x10 };
/* what a waiting task waits for */
enum { W_NONE = 0, W_SYNC, W_SLEEP, W_FIELD, W_TIME, W_POLL, W_STEP };
/* task kinds */
enum { K_FLOW = 0, K_STEP, K_MACHINE };

typedef struct task {
    int      used, id, state, wait, wait_id;
    int      init_prio, prio;
    void   (*fn)(void *);
    void    *arg;
    const char *name;
    int      kind;
    int    (*machine)(void *);
    int      wakeups;
    int      wait_result;
    int      driven;       /* 1: a registered step (marked), 2: parked (its body runs as a step) */
    int      driven_woken; /* parked: its sync wait returned */
    int      exited;       /* its function returned; dormant until deleted */
    int      poll_due;
    uint64_t poll_seen;
    int64_t  due;          /* W_TIME / W_POLL: due time; W_FIELD: the field count it waits for */
    uint64_t order;        /* runnable: the order it became runnable */
    int      wnext;        /* next waiter on the same sync object (0: none) */
    int      eie;
} task;

typedef struct syncobj {
    int     used, free_next;
    int32_t count, max, init, nwait;
    int     whead, wtail; /* task ids, 0 = none */
} syncobj;

typedef struct timer {
    int64_t  due;
    uint64_t seq;
    int      task;
} timer;

typedef struct dslot {
    int                   tid;
    const rg_thread_conv *conv;
    void                 *arg;
    uint64_t              steps;
    int                   sema;    /* the sync it is parked on (-2: not run yet) */
    int                   running; /* its body is on the stack */
} dslot;

/* game state: saved by the "loop" save-state hook (rg_loop_ss_*) */
static struct loopstate {
    uint32_t magic;
    int      inited, running, ended;
    uint32_t vbs_line;
    int      cur;        /* running task (0: the loop) */
    int      in_phase;   /* a VBlank phase function runs */
    int      in_step;    /* a step body runs as its task */
    int      in_machine; /* a step machine runs */
    int      eie, thread_eie;
    int      stop_req, stop_reason;
    int      main_id;
    task     t[TASKS];
    int      run[TASKS]; /* runnable tasks (ids) */
    int      nrun;
    uint64_t run_order;
    syncobj  s[SYNCS];
    int      sync_free;
    int      next_task_id, want_main_id;
    uint64_t activity;   /* task runs, phase runs, step bodies: what a condition wait waits for */
    /* clock */
    int64_t  now;
    uint64_t seq;
    timer    tm[TASKS];
    int      ntm;
    int64_t  vbs_k, vbe_k;      /* index of the next field start / end */
    uint64_t vbs_seq, vbe_seq;  /* their place among equal times */
    uint64_t field_count, field_end_count, field_until;
    int64_t  idle_since;
    int      kw[TASKS];         /* tasks in a field / timed / poll wait, in the order they began */
    int      nkw;
    struct { void (*fn)(void *); void *arg; int armed, due; } vbp[2];
    uint32_t lc_mode, lc_base;  /* the game's T0 line clock */
    int64_t  lc_line0;
    uint64_t trace_hash, trace_n;
    /* steps (the former frame driver) */
    dslot    ds[MAX_DRIVEN];
    int      nds, busy, depth, prio;
    uint64_t logic_ticks;
    uint64_t passes, flow_runs, delays, points, phases, driven_steps, sync_runs, eager_starts, block_runs,
             cond_waits, cond_wakes, yields, yield_switches, driven, spins;
    uint64_t conv_steps[MAX_CONV];
    int      flows_started;
    uintptr_t wait_caller[WAIT_SLOTS]; /* diagnostics: the code that last waited, per task id */
} L;
#define LOOP_MAGIC 0x504F4F4Cu /* "LOOP" */

/* registrations from constructors of the game-side overrides: identical in every process of one exe */
static const rg_thread_conv *g_conv[MAX_CONV];
static int g_nconv;
static struct { void *fn; const char *name; int (*machine)(void *); } g_flowreg[MAX_FLOWREG];
static int g_nflowreg;

/* host bindings: this process's (never saved; ss_map.c policy HOST) */
static struct hoststate {
    rg_loop_host_ops ops;
    void (*trace_fn)(const rg_loop_rec *r, void *user);
    void *trace_user;
    struct { void (*fn)(void *); void *arg; int order; } onf[MAX_ONF];
    int nonf;
    unsigned guest_csr, host_csr;
    int fptrap;
    int left;
    void (*main_entry)(void *);
    void *main_arg;
    size_t stack_bytes;
    int main_prio;
    int log;
} H;

static void fatal(const char *what, const char *why)
{
    fprintf(stderr, "rg_loop: %s: %s\n", what, why);
    fflush(stderr);
    abort();
}

/* ---- the event record (part of the run hash) ------------------------------------------------------- */
static int64_t now_ns(void) { return (L.now + LU_PER_NS - 1) / LU_PER_NS; }

static void fnv(uint64_t *h, uint64_t v, int bytes)
{
    for (int i = 0; i < bytes; i++) {
        *h ^= (uint8_t)(v >> (8 * i));
        *h *= 0x100000001b3ull;
    }
}

static void rec(int type, int a, int b)
{
    rg_loop_rec r;
    r.seq = L.trace_n++;
    r.time_ns = now_ns();
    r.type = type;
    r.a = a;
    r.b = b;
    fnv(&L.trace_hash, (uint64_t)r.time_ns, 8);
    fnv(&L.trace_hash, (uint32_t)type, 4);
    fnv(&L.trace_hash, (uint32_t)a, 4);
    fnv(&L.trace_hash, (uint32_t)b, 4);
    if (H.trace_fn)
        H.trace_fn(&r, H.trace_user);
}

uint64_t rg_loop_trace_hash(void) { return L.trace_hash; }
uint64_t rg_loop_trace_count(void) { return L.trace_n; }
void rg_loop_set_trace_hook(void (*fn)(const rg_loop_rec *r, void *user), void *user)
{
    H.trace_fn = fn;
    H.trace_user = user;
}

/* ---- float modes: the game's arithmetic runs under the EE FPU mode (round toward zero, no denormals:
 * docs/BRINGUP.md "Retail parity"); the host's work under its own --------------------------------------- */
static unsigned csr_get(void)
{
#ifdef RG_HAVE_CSR
    return _mm_getcsr();
#else
    return 0;
#endif
}
static void csr_set(unsigned v)
{
#ifdef RG_HAVE_CSR
    if (H.guest_csr)
        _mm_setcsr(v);
#else
    (void)v;
#endif
}
static void to_host(void)
{
    if (!H.guest_csr)
        return;
    csr_set(H.host_csr);
}
static void to_game(void)
{
    if (!H.guest_csr)
        return;
    H.host_csr = csr_get();
    csr_set(H.guest_csr);
#if !defined(_WIN64) && (defined(__i386__) || defined(_M_IX86))
    if (H.fptrap) { /* RG_FPTRAP: the x87 invalid / stack-fault exception unmasked in game code too */
        unsigned short cw;
        __asm__ volatile("fnclex; fnstcw %0" : "=m"(cw));
        cw &= ~1u;
        __asm__ volatile("fldcw %0" : : "m"(cw));
    }
#endif
}

void rg_loop_fp_trap(void)
{
    H.fptrap = 1;
    if (H.guest_csr)
        H.guest_csr &= ~0x80u;
}

/* ---- tasks ------------------------------------------------------------------------------------------ */
static task *task_get(int id)
{
    if (id <= 0 || id >= TASKS)
        return NULL;
    return L.t[id].used ? &L.t[id] : NULL;
}
static task *cur(void) { return L.cur ? &L.t[L.cur] : NULL; }

static void set_state(task *t, int st)
{
    t->state = st;
    rec(RG_LOOP_TR_TASK, t->id, st);
}

static void run_push(task *t)
{
    t->order = ++L.run_order;
    L.run[L.nrun++] = t->id;
}

static void run_remove(task *t)
{
    for (int i = 0; i < L.nrun; i++)
        if (L.run[i] == t->id) {
            memmove(&L.run[i], &L.run[i + 1], (size_t)(L.nrun - i - 1) * sizeof(int));
            L.nrun--;
            return;
        }
}

/* the runnable task that runs next: the highest priority (lowest number), then the earliest */
static task *run_top(void)
{
    task *best = NULL;
    for (int i = 0; i < L.nrun; i++) {
        task *t = &L.t[L.run[i]];
        if (!best || t->prio < best->prio || (t->prio == best->prio && t->order < best->order))
            best = t;
    }
    return best;
}

static int run_at(int prio)
{
    for (int i = 0; i < L.nrun; i++)
        if (L.t[L.run[i]].prio == prio)
            return 1;
    return 0;
}

/* a wait ended (signal, wake, field start, timer, sync object deleted) */
static void make_ready(task *t)
{
    if (t->driven == 2) { /* parked step: its sync wait returned; the step body runs later */
        t->wait = W_STEP;
        t->wait_id = 0;
        t->driven_woken = 1;
        rec(RG_LOOP_TR_TASK, t->id, ST_READY);
        return;
    }
    t->wait = W_NONE;
    t->wait_id = 0;
    set_state(t, ST_READY);
    run_push(t);
}

/* ---- timers and the field edges --------------------------------------------------------------------- */
static int64_t vbs_time(int64_t k) { return k * FIELD_LU + (int64_t)L.vbs_line * LINE_LU; }
static int64_t vbe_time(int64_t k) { return (k + 1) * FIELD_LU; }

static void timer_add(int64_t due, int task_id)
{
    timer e = {due, L.seq++, task_id};
    int i = L.ntm;
    while (i > 0 && L.tm[i - 1].due > due)
        i--;
    memmove(&L.tm[i + 1], &L.tm[i], (size_t)(L.ntm - i) * sizeof(timer));
    L.tm[i] = e;
    L.ntm++;
}

static void timer_remove(int task_id)
{
    int j = 0;
    for (int i = 0; i < L.ntm; i++)
        if (L.tm[i].task != task_id)
            L.tm[j++] = L.tm[i];
    L.ntm = j;
}

/* the next item due: 0 field start, 1 field end, 2 timer */
static int next_item(int64_t *due)
{
    int64_t ts = vbs_time(L.vbs_k), te = vbe_time(L.vbe_k);
    int w = 0;
    int64_t d = ts;
    uint64_t q = L.vbs_seq;
    if (te < d || (te == d && L.vbe_seq < q)) {
        w = 1;
        d = te;
        q = L.vbe_seq;
    }
    if (L.ntm && (L.tm[0].due < d || (L.tm[0].due == d && L.tm[0].seq < q))) {
        w = 2;
        d = L.tm[0].due;
    }
    *due = d;
    return w;
}

/* ---- kernel-side waits of the flows: field starts, timers, condition polls -------------------------- */
static void kw_remove(task *t)
{
    int j = 0;
    for (int i = 0; i < L.nkw; i++)
        if (L.kw[i] != t->id)
            L.kw[j++] = L.kw[i];
    L.nkw = j;
    if (t->wait == W_TIME || t->wait == W_POLL)
        timer_remove(t->id);
    if (t->wait == W_STEP)
        t->driven = 0;
    t->poll_due = 0;
}

static void kw_wake(int tid, int kind)
{
    for (int i = 0; i < L.nkw;) {
        task *t = &L.t[L.kw[i]];
        int due = t->used && t->state == ST_WAIT && t->wait == kind &&
                  (kind == W_TIME ? t->id == tid : (int64_t)L.field_count >= t->due);
        if (!due) {
            i++;
            continue;
        }
        memmove(&L.kw[i], &L.kw[i + 1], (size_t)(L.nkw - i - 1) * sizeof(int));
        L.nkw--;
        t->wait_result = 0;
        make_ready(t);
    }
}

static void poll_wake(int idle)
{
    for (int i = 0; i < L.nkw;) {
        task *t = &L.t[L.kw[i]];
        if (!(t->used && t->state == ST_WAIT && t->wait == W_POLL && t->poll_due &&
              (idle || L.activity != t->poll_seen))) {
            i++;
            continue;
        }
        memmove(&L.kw[i], &L.kw[i + 1], (size_t)(L.nkw - i - 1) * sizeof(int));
        L.nkw--;
        t->poll_due = 0;
        t->wait_result = 0;
        make_ready(t);
    }
}

/* ---- field-start callbacks (E4) ------------------------------------------------------------------- */
void rg_loop_off_field(void (*fn)(void *), void *arg)
{
    for (int i = 0; i < H.nonf; i++)
        if (H.onf[i].fn == fn && H.onf[i].arg == arg) {
            memmove(&H.onf[i], &H.onf[i + 1], (size_t)(H.nonf - i - 1) * sizeof H.onf[0]);
            H.nonf--;
            return;
        }
}

void rg_loop_on_field(void (*fn)(void *), void *arg, int order)
{
    if (!fn)
        return;
    rg_loop_off_field(fn, arg);
    if (H.nonf >= MAX_ONF)
        fatal("rg_loop_on_field", "no slot left");
    int i = H.nonf;
    while (i > 0 && H.onf[i - 1].order > order)
        i--;
    memmove(&H.onf[i + 1], &H.onf[i], (size_t)(H.nonf - i) * sizeof H.onf[0]);
    H.onf[i].fn = fn;
    H.onf[i].arg = arg;
    H.onf[i].order = order;
    H.nonf++;
}

static void field_callbacks(void)
{
    int n = H.nonf;
    struct { void (*fn)(void *); void *arg; } snap[MAX_ONF];
    for (int i = 0; i < n; i++) {
        snap[i].fn = H.onf[i].fn;
        snap[i].arg = H.onf[i].arg;
    }
    for (int i = 0; i < n; i++)
        snap[i].fn(snap[i].arg);
}

/* ---- the due items --------------------------------------------------------------------------------- */
static void process_due(void)
{
    for (;;) {
        int64_t d;
        int w = next_item(&d);
        if (d > L.now)
            break;
        if (w == 0) {
            L.field_count++;
            L.vbp[0].due = 1;
            rec(RG_LOOP_TR_EDGE, 0, 0);
            L.vbs_k++;
            L.vbs_seq = L.seq++;
            field_callbacks();
        } else if (w == 1) {
            L.field_end_count++;
            L.vbp[1].due = 1;
            rec(RG_LOOP_TR_EDGE, 1, 0);
            L.vbe_k++;
            L.vbe_seq = L.seq++;
        } else {
            timer e = L.tm[0];
            L.ntm--;
            memmove(&L.tm[0], &L.tm[1], (size_t)L.ntm * sizeof(timer));
            task *t = task_get(e.task);
            if (t && t->wait == W_POLL) {
                t->poll_due = 1;
                poll_wake(0);
            } else {
                kw_wake(e.task, W_TIME);
            }
        }
    }
}

/* the VBlank phase functions due and set (VBLANK_START first), then the field waits */
static void deliver(void)
{
    if (L.in_phase)
        return;
    for (int p = 0; p < 2; p++) {
        if (!(L.vbp[p].due && L.vbp[p].armed))
            continue;
        L.vbp[p].due = 0;
        rec(RG_LOOP_TR_PHASE, p, L.vbp[p].fn ? 1 : 0);
        if (L.vbp[p].fn) {
            int saved = L.eie;
            L.in_phase = 1;
            L.eie = 0;
            L.activity++;
            L.vbp[p].fn(L.vbp[p].arg);
            L.in_phase = 0;
            L.eie = saved;
        }
    }
    kw_wake(0, W_FIELD);
    poll_wake(0);
}

void rg_loop_call_vblank(void (*fn)(void *), void *arg, int phase)
{
    int p = phase == RG_VBLANK_END;
    if (L.in_phase)
        fatal("rg_loop_call_vblank", "called from a VBlank phase function");
    if (!fn) {
        L.vbp[p].fn = NULL;
        L.vbp[p].arg = NULL;
        L.vbp[p].armed = 0;
        return;
    }
    L.vbp[p].fn = fn;
    L.vbp[p].arg = arg;
    L.vbp[p].armed = 1;
}

void rg_loop_complete(int what, void (*fn)(void *), void *arg)
{
    (void)what;
    if (fn)
        fn(arg);
}

/* ---- steps (the former frame driver: docs/NATIVE-THREADS.md "Driven threads") ----------------------- */
static void phase_hook(void);
static void signal_hook(int sync);
static void parked_hook(int id);
static void block_hook(int sync);

static int conv_index(const rg_thread_conv *c)
{
    for (int i = 0; i < g_nconv; i++)
        if (g_conv[i] == c)
            return i;
    return -1;
}

void rg_threads_convertible(const rg_thread_conv *c)
{
    if (!c || !c->entry || !c->wait || !c->step || conv_index(c) >= 0)
        return;
    if (g_nconv >= MAX_CONV)
        fatal("rg_threads_convertible", "too many step registrations");
    g_conv[g_nconv++] = c;
}

static int flowreg_find(void *fn)
{
    for (int i = 0; i < g_nflowreg; i++)
        if (g_flowreg[i].fn == fn)
            return i;
    return -1;
}

void rg_threads_flow(void *entry, const char *name)
{
    if (!entry || flowreg_find(entry) >= 0 || g_nflowreg >= MAX_FLOWREG)
        return;
    g_flowreg[g_nflowreg].fn = entry;
    g_flowreg[g_nflowreg].name = name ? name : "?";
    g_nflowreg++;
}

void rg_loop_task_steps(void *fn, const char *name, int (*machine)(void *))
{
    int i = flowreg_find(fn);
    if (i < 0) {
        if (g_nflowreg >= MAX_FLOWREG)
            fatal("rg_loop_task_steps", "too many registrations");
        i = g_nflowreg++;
        g_flowreg[i].fn = fn;
    }
    g_flowreg[i].name = name ? name : "?";
    g_flowreg[i].machine = machine;
}

int rg_frame_native(void) { return 1; }

static task *any_task(int id) { return task_get(id); }

static int driven_state(int id)
{
    task *t = any_task(id);
    if (!t || !t->driven)
        return 0;
    return t->driven == 2 && t->state == ST_WAIT ? 2 : 1;
}

static syncobj *sync_get(int id);
static void sync_unlink(task *t);

/* a parked step's loop condition: a real waiter on `id` (as WaitSema at the top of its loop) */
static void driven_wait(int tid, int id)
{
    task *t = any_task(tid);
    if (!t || t->driven != 2 || t->state != ST_WAIT || t->wait == W_SYNC)
        return;
    syncobj *s = sync_get(id);
    t->driven_woken = 0;
    if (!s || s->count > 0) { /* the wait returns at once (an invalid id: an error return) */
        if (s)
            s->count--;
        t->driven_woken = 1;
        return;
    }
    t->wnext = 0;
    if (s->wtail)
        L.t[s->wtail].wnext = t->id;
    else
        s->whead = t->id;
    s->wtail = t->id;
    s->nwait++;
    t->wait = W_SYNC;
    t->wait_id = id;
    t->wait_result = -1;
    rec(RG_LOOP_TR_SYNC_WAIT, id, t->id);
}

static int driven_take(int tid)
{
    task *t = any_task(tid);
    if (!t || t->driven != 2 || !t->driven_woken)
        return 0;
    t->driven_woken = 0;
    return 1;
}

static int driven_woken(int tid)
{
    task *t = any_task(tid);
    return t && t->driven == 2 && t->driven_woken;
}

static void driven_exit(int tid, int del)
{
    task *t = any_task(tid);
    if (!t || t->driven != 2 || t->state != ST_WAIT)
        return;
    sync_unlink(t);
    t->wait = W_NONE;
    t->driven = 0;
    t->driven_woken = 0;
    set_state(t, ST_IDLE);
    if (del)
        memset(t, 0, sizeof *t);
}

static uintptr_t step_enter(int tid)
{
    task *t = any_task(tid);
    if (!t || t->driven != 2 || L.in_phase)
        return 0;
    uintptr_t tok = ((uintptr_t)L.cur << 2) | (uintptr_t)(L.in_step ? 1 : 0) | 2u;
    L.cur = tid;
    L.in_step = 1;
    L.activity++;
    return tok;
}

static void step_leave(uintptr_t tok)
{
    if (!tok)
        return;
    L.cur = (int)(tok >> 2);
    L.in_step = (int)(tok & 1);
}

static uintptr_t enter_ctx(dslot *d) { return d->tid > 0 ? step_enter(d->tid) : 0; }

static int slot_top(dslot *d)
{
    if (d->sema == -2 && d->conv->prologue)
        d->conv->prologue(d->arg); /* the function's code before its loop: once */
    int s = d->conv->wait(d->arg);
    if (s < 0) {
        if (d->conv->exit_tail)
            d->conv->exit_tail(d->arg);
        driven_exit(d->tid, d->conv->exit_delete);
        d->tid = 0;
        return 0;
    }
    d->sema = s;
    if (s != RG_CONV_READY)
        driven_wait(d->tid, s);
    return 1;
}

static void run_slot(dslot *d)
{
    if (d->running)
        return;
    if (d->tid > 0 && d->sema != -2 && d->sema != RG_CONV_READY && driven_state(d->tid) == 2 &&
        !driven_woken(d->tid))
        return; /* nothing due */
    d->running = 1;
    int saved = L.prio;
    L.depth++;
    L.prio = d->conv->order;
    uintptr_t ctx = enter_ctx(d);
    if (!(d->tid > 0 && d->sema == -2 && driven_state(d->tid) == 2 && !slot_top(d))) {
        for (;;) {
            if (d->tid <= 0 || driven_state(d->tid) != 2) {
                d->tid = 0; /* ended by the game */
                break;
            }
            if (d->sema != RG_CONV_READY && !driven_take(d->tid))
                break;
            d->conv->step(d->arg);
            d->steps++;
            L.driven_steps++;
            L.conv_steps[conv_index(d->conv)]++;
            if (!slot_top(d))
                break;
        }
    }
    step_leave(ctx);
    L.prio = saved;
    L.depth--;
    d->running = 0;
}

static void compact(void)
{
    int j = 0;
    for (int i = 0; i < L.nds; i++)
        if (L.ds[i].tid > 0)
            L.ds[j++] = L.ds[i];
    L.nds = j;
    for (int i = 1; i < L.nds; i++)
        for (int k = i; k > 0 && (L.ds[k - 1].conv->order > L.ds[k].conv->order ||
                                  (L.ds[k - 1].conv->order == L.ds[k].conv->order && L.ds[k - 1].tid > L.ds[k].tid));
             k--) {
            dslot x = L.ds[k - 1];
            L.ds[k - 1] = L.ds[k];
            L.ds[k] = x;
        }
}

static void run_due(int pass)
{
    L.busy = 1;
    if (!pass)
        for (int i = 0; i < g_nconv; i++) /* host job completions enter game state here */
            if (g_conv[i]->point)
                g_conv[i]->point(NULL);
    for (int i = 0; i < L.nds; i++)
        if (!pass || L.ds[i].conv->anywhere)
            run_slot(&L.ds[i]);
    compact();
    L.busy = 0;
}

/* a driver point of a flow (its waits): the steps that are due */
void rg_frame_point(void)
{
    if (L.busy || g_nconv == 0 || L.in_phase || L.in_step || L.cur <= 0)
        return;
    L.points++;
    run_due(0);
}

/* the loop's pass, after the phase functions: the steps that may run anywhere */
static void phase_hook(void)
{
    if (L.busy || g_nconv == 0)
        return;
    L.phases++;
    run_due(1);
}

/* a step started: it ran up to its first wait at once when it outranked the starter */
static void parked_hook(int id)
{
    int prio = L.depth ? L.prio : (cur() ? cur()->prio : -1);
    for (int i = 0; i < L.nds; i++) {
        dslot *d = &L.ds[i];
        if (d->tid != id || d->sema != -2 || d->running || d->conv->order >= prio)
            continue;
        int outer = !L.busy;
        L.busy = 1;
        L.eager_starts++;
        run_slot(d);
        if (outer) {
            compact();
            L.busy = 0;
        }
        return;
    }
}

/* a step would wait on a sync object with no count: the other woken steps run first (they may signal it) */
static void block_hook(int sync)
{
    (void)sync;
    L.block_runs++;
    int outer = !L.busy;
    L.busy = 1;
    for (int i = 0; i < L.nds; i++)
        if (!L.ds[i].running)
            run_slot(&L.ds[i]);
    if (outer) {
        compact();
        L.busy = 0;
    }
}

/* a signal woke a parked step that outranks the signaller: its body runs at once on the signaller */
static void signal_hook(int sync)
{
    if (L.in_phase)
        return;
    int prio = L.depth ? L.prio : (cur() ? cur()->prio : -1);
    int outer = !L.busy;
    for (int i = 0; i < L.nds; i++) {
        dslot *d = &L.ds[i];
        if (!d->conv->sync || d->tid <= 0 || d->running || d->conv->order >= prio)
            continue;
        if (d->sema == -2 && driven_state(d->tid) == 2) {
            d->running = 1;
            uintptr_t ctx = enter_ctx(d);
            slot_top(d);
            step_leave(ctx);
            d->running = 0;
        }
        if (d->tid <= 0 || d->sema != sync)
            continue;
        L.busy = 1;
        L.sync_runs++;
        if (d->conv->point)
            d->conv->point(NULL);
        run_slot(d);
        if (outer) {
            compact();
            L.busy = 0;
        }
        return;
    }
}

/* rg_task_start of a registered step: parked (no stack, never runnable) */
static int start_hook(task *t)
{
    const rg_thread_conv *c = NULL;
    for (int i = 0; i < g_nconv; i++)
        if (g_conv[i]->entry == (void *)t->fn)
            c = g_conv[i];
    if (!c || (c->allowed && !c->allowed())) {
        int f = flowreg_find((void *)t->fn);
        if (t->id == L.main_id)
            return 0;
        if (f >= 0 && g_flowreg[f].machine) {
            t->kind = K_MACHINE;
            t->machine = g_flowreg[f].machine;
            L.flows_started++;
            if (H.log)
                fprintf(stderr, "rg_loop: task %d (%s) runs as a step machine\n", t->id, g_flowreg[f].name);
            return 0;
        }
        fprintf(stderr, "rg_loop: task %d (%s, function %p) has no step form; this build runs main as its only "
                        "flow (docs/NATIVE-THREADS.md \"The native game loop\")\n",
                t->id, t->name ? t->name : "?", (void *)t->fn);
        fflush(stderr);
        abort();
    }
    t->kind = K_STEP;
    t->driven = 1;
    int k;
    for (k = 0; k < L.nds; k++)
        if (L.ds[k].tid == t->id)
            break;
    if (k == L.nds) {
        if (L.nds >= MAX_DRIVEN)
            fatal("rg_task_start", "too many steps");
        L.nds++;
    }
    L.ds[k].tid = t->id;
    L.ds[k].conv = c;
    L.ds[k].arg = t->arg;
    L.ds[k].steps = 0;
    L.ds[k].sema = -2;
    L.ds[k].running = 0;
    while (!L.busy && k > 0 && (L.ds[k - 1].conv->order > c->order ||
                                (L.ds[k - 1].conv->order == c->order && L.ds[k - 1].tid > t->id))) {
        dslot x = L.ds[k - 1];
        L.ds[k - 1] = L.ds[k];
        L.ds[k] = x;
        k--;
    }
    L.driven++;
    if (H.log)
        fprintf(stderr, "rg_loop: task %d (%s) is a step\n", t->id, c->name);
    return 1;
}

int rg_frame_is_driven(void *entry)
{
    for (int i = 0; i < L.nds; i++)
        if (L.ds[i].tid > 0 && L.ds[i].conv->entry == entry && driven_state(L.ds[i].tid) == 2)
            return 1;
    return 0;
}

void rg_loop_field_drain(void)
{
    for (int i = 0; i < g_nconv; i++)
        if (g_conv[i]->drain)
            g_conv[i]->drain();
}

/* ---- the pump ---------------------------------------------------------------------------------------- */
static void leave(int why)
{
    H.left = why;
    rg_gstack_leave();
}

static void end_run(int reason)
{
    rg_loop_field_drain();
    L.running = 0;
    L.ended = 1;
    to_host();
    leave(RG_LOOP_LEFT_END + reason);
    fatal("rg_loop", "an ended run was resumed");
}

/* the host's field work, inline (host MXCSR).  The game stack is left only when the host asks: to save a state
 * (SAVE: resumed here by this process, or by one that wrote the state back) or to stop for now (STOP: a later
 * rg_loop_continue goes on here). */
static void field_boundary(void)
{
    rg_loop_field_drain(); /* no host job in flight at a field boundary */
    to_host();
    int f = H.ops.field_end ? H.ops.field_end(H.ops.user) : 0;
    if (f & RG_LOOP_HOST_STOP)
        leave(RG_LOOP_LEFT_STOP);
    else if (f & RG_LOOP_HOST_SAVE)
        leave(RG_LOOP_LEFT_SAVE);
    if (H.ops.field_begin)
        H.ops.field_begin(H.ops.user);
    to_game();
    L.field_until = L.field_count + 1;
}

static void run_machine(task *t)
{
    L.in_machine = t->id;
    int r = t->machine(t->arg);
    L.in_machine = 0;
    if (r == RG_LOOP_DONE) {
        set_state(t, ST_IDLE);
        t->exited = 1;
        return;
    }
    if (t->state != ST_WAIT)
        fatal(t->name ? t->name : "step machine", "returned without parking");
}

static void reap(void)
{
    for (int i = 1; i < TASKS; i++)
        if (L.t[i].used && L.t[i].exited)
            L.t[i].exited = 0;
}

/* Run the loop until main may continue.  The pass: the due items, the phase functions, the steps that may
 * run anywhere; at a field boundary the host's field work; then the runnable task that runs next (main:
 * return; a step machine: run it until it parks); with none, logic time jumps to the next due item. */
static void pump(void)
{
    for (;;) {
        reap();
        if (L.stop_req)
            end_run(L.stop_reason);
        process_due();
        deliver();
        L.passes++;
        phase_hook();
        deliver();
        if (L.stop_req)
            continue;
        if (L.field_count >= L.field_until) {
            field_boundary();
            continue;
        }
        poll_wake(0);
        task *t = run_top();
        if (t) {
            run_remove(t);
            set_state(t, ST_RUN);
            L.cur = t->id;
            L.eie = L.thread_eie;
            L.activity++;
            L.flow_runs++;
            rec(RG_LOOP_TR_RUN, t->id, t->prio);
            if (t->id == L.main_id)
                return;
            if (t->kind != K_MACHINE)
                fatal("rg_loop", "a runnable task that is neither main nor a step machine");
            run_machine(t);
            L.thread_eie = L.eie;
            L.cur = 0;
            L.eie = 1;
            L.idle_since = L.now;
            continue;
        }
        int64_t next;
        next_item(&next);
        if (next > L.now) {
            if (H.ops.pacing) {
                to_host();
                H.ops.pacing(now_ns(), (next + LU_PER_NS - 1) / LU_PER_NS, H.ops.user);
                to_game();
            }
            L.now = next;
            rec(RG_LOOP_TR_IDLE, (int)(uint32_t)now_ns(), (int)(uint32_t)((uint64_t)now_ns() >> 32));
        }
    }
}

/* the running task waits: main pumps the loop; a step or a step machine cannot block here */
static int block_current(void)
{
    task *c = cur();
    if (L.in_step) {
        fprintf(stderr, "rg_loop: the step of task %d blocked (wait %d/%d); a step runs to completion "
                        "(docs/NATIVE-THREADS.md \"Driven threads\")\n", c ? c->id : 0, c ? c->wait : 0,
                c ? c->wait_id : 0);
        fflush(stderr);
        abort();
    }
    if (!c || c->id != L.main_id) {
        fprintf(stderr, "rg_loop: task %d (%s) waited outside its step machine's parking points (wait %d/%d)\n",
                c ? c->id : 0, c && c->name ? c->name : "?", c ? c->wait : 0, c ? c->wait_id : 0);
        fflush(stderr);
        abort();
    }
    L.thread_eie = L.eie;
    L.cur = 0;
    L.eie = 1;
    L.idle_since = L.now;
    pump();
    return c->wait_result;
}

/* main gives way to an equal-or-higher-priority runnable task (it is runnable itself) */
static void yield_current(void)
{
    task *c = cur();
    if (!c || c->id != L.main_id)
        return; /* a step machine's yield: nothing else can run inside it */
    L.thread_eie = L.eie;
    L.cur = 0;
    L.eie = 1;
    L.idle_since = L.now;
    pump();
}

/* ---- waits of the running task ----------------------------------------------------------------------- */
static void kw_begin(task *c, int kind, int64_t arg)
{
    if (L.nkw >= TASKS)
        fatal("rg_loop", "wait list full");
    if (kind == W_TIME || kind == W_POLL)
        timer_add(arg, c->id);
    L.kw[L.nkw++] = c->id;
    c->wait = kind;
    c->wait_id = 0;
    c->due = arg;
    c->poll_due = 0;
    c->wait_result = -1;
    set_state(c, ST_WAIT);
}

static int kwait(int kind, int64_t arg)
{
    task *c = cur();
    if (!c || L.in_phase)
        return -1;
    if (kind == W_TIME && arg <= L.now)
        return 0;
    if (kind == W_FIELD && (int64_t)L.field_count >= arg)
        return 0;
    kw_begin(c, kind, arg);
    return block_current() < 0 ? -1 : 0;
}

static int wait_until(int64_t t)
{
    if (L.in_phase || !cur())
        return -1;
    return kwait(W_TIME, t);
}

/* until anything else ran (a condition wait's re-check) */
static int wait_poll(int64_t time)
{
    task *c = cur();
    if (L.in_phase || !c)
        return -1;
    int kind = L.activity != c->poll_seen ? W_TIME : W_POLL;
    int r;
    if (kind == W_POLL && time <= L.now) { /* due already: the next activity ends it (no timer) */
        if (L.nkw >= TASKS)
            fatal("rg_loop", "wait list full");
        L.kw[L.nkw++] = c->id;
        c->wait = W_POLL;
        c->wait_id = 0;
        c->due = time;
        c->poll_due = 1;
        c->wait_result = -1;
        set_state(c, ST_WAIT);
        r = block_current() < 0 ? -1 : 0;
    } else {
        r = kwait(kind, time);
    }
    cur()->poll_seen = L.activity;
    return r;
}

static void note_wait(void *ra)
{
    if (L.cur > 0 && L.cur < WAIT_SLOTS)
        L.wait_caller[L.cur] = (uintptr_t)ra;
}

/* ---- sync objects ------------------------------------------------------------------------------------ */
static syncobj *sync_get(int id)
{
    if (id < 0 || id >= SYNCS)
        return NULL;
    return L.s[id].used ? &L.s[id] : NULL;
}

static void sync_unlink(task *t)
{
    if (t->state == ST_READY) {
        run_remove(t);
    } else if (t->state == ST_WAIT && t->wait == W_SYNC) {
        syncobj *s = &L.s[t->wait_id];
        int prev = 0, x = s->whead;
        while (x && x != t->id) {
            prev = x;
            x = L.t[x].wnext;
        }
        if (x) {
            if (prev)
                L.t[prev].wnext = t->wnext;
            else
                s->whead = t->wnext;
            if (s->wtail == t->id)
                s->wtail = prev;
            s->nwait--;
        }
        t->wnext = 0;
    } else if (t->state == ST_WAIT && (t->wait == W_FIELD || t->wait == W_TIME || t->wait == W_POLL ||
                                       t->wait == W_STEP)) {
        kw_remove(t);
    }
}

int rg_sync_create(int init, int max, const char *name)
{
    (void)name;
    if (L.in_phase)
        fatal("rg_sync_create", "called from a VBlank phase function");
    if (init < 0)
        return -1;
    int i = L.sync_free;
    if (i < 0)
        return -1;
    syncobj *s = &L.s[i];
    L.sync_free = s->free_next;
    memset(s, 0, sizeof *s);
    s->free_next = -1;
    s->used = 1;
    s->count = init;
    s->init = init;
    s->max = max;
    return i;
}

void rg_sync_delete(int id)
{
    syncobj *s = sync_get(id);
    if (!s)
        return;
    int w = s->whead;
    s->whead = s->wtail = 0;
    s->nwait = 0;
    s->used = 0;
    s->free_next = L.sync_free;
    L.sync_free = id;
    while (w) {
        task *t = &L.t[w];
        w = t->wnext;
        t->wnext = 0;
        t->wait_result = -1;
        make_ready(t);
    }
}

void rg_sync_signal(int id)
{
    syncobj *s = sync_get(id);
    if (!s)
        return;
    if (s->whead) {
        task *w = &L.t[s->whead];
        s->whead = w->wnext;
        if (!s->whead)
            s->wtail = 0;
        w->wnext = 0;
        s->nwait--;
        w->wait_result = id;
        rec(RG_LOOP_TR_SIGNAL, id, w->id);
        make_ready(w);
        if (w->driven == 2 && !L.in_phase && L.cur)
            signal_hook(id); /* a parked step woke: it may run here, on the signaller */
        return;
    }
    s->count++; /* no cap (VALIDATION.md 2b) */
    rec(RG_LOOP_TR_SIGNAL, id, 0);
}

void rg_sync_wait(int id)
{
    note_wait(__builtin_return_address(0));
    if (L.in_phase)
        fatal("rg_sync_wait", "called from a VBlank phase function");
    if (!cur())
        fatal("rg_sync_wait", "called outside a task");
    syncobj *s = sync_get(id);
    if (!s)
        return;
    if (s->count <= 0 && L.in_step) {
        block_hook(id); /* a step would wait: the other woken steps first */
        s = sync_get(id);
        if (!s)
            return;
    }
    if (s->count > 0) {
        s->count--;
        return;
    }
    task *c = cur();
    c->wnext = 0;
    if (s->wtail)
        L.t[s->wtail].wnext = c->id;
    else
        s->whead = c->id;
    s->wtail = c->id;
    s->nwait++;
    c->wait = W_SYNC;
    c->wait_id = id;
    c->wait_result = -1;
    rec(RG_LOOP_TR_SYNC_WAIT, id, c->id);
    set_state(c, ST_WAIT);
    block_current();
}

int rg_sync_poll(int id)
{
    syncobj *s = sync_get(id);
    if (!s || s->count <= 0)
        return -1;
    s->count--;
    return id;
}

int rg_sync_count(int id)
{
    syncobj *s = sync_get(id);
    return s ? s->count : -1;
}

/* ---- step machines: their parking points -------------------------------------------------------------- */
int rg_loop_park_sync(int id)
{
    task *c = cur();
    if (!c || c->kind != K_MACHINE || L.in_machine != c->id)
        fatal("rg_loop_park_sync", "not inside a step machine");
    syncobj *s = sync_get(id);
    if (!s)
        return 1; /* an invalid id returns at once */
    if (s->count > 0) {
        s->count--;
        return 1;
    }
    c->wnext = 0;
    if (s->wtail)
        L.t[s->wtail].wnext = c->id;
    else
        s->whead = c->id;
    s->wtail = c->id;
    s->nwait++;
    c->wait = W_SYNC;
    c->wait_id = id;
    c->wait_result = -1;
    rec(RG_LOOP_TR_SYNC_WAIT, id, c->id);
    set_state(c, ST_WAIT);
    return 0;
}

int rg_loop_park_field(void)
{
    task *c = cur();
    if (!c || c->kind != K_MACHINE || L.in_machine != c->id)
        fatal("rg_loop_park_field", "not inside a step machine");
    kw_begin(c, W_FIELD, (int64_t)L.field_count + 1);
    return 0;
}

/* ---- the loop's waits (C2) ---------------------------------------------------------------------------- */
void rg_loop_wait_fields(int n)
{
    static int warned;
    for (int k = 0; k < n; k++) {
        if (L.cur <= 0 || L.in_phase) {
            if (!warned++)
                fprintf(stderr, "rg_loop_wait_fields: not called from the game's main flow; not waiting\n");
        } else {
            kwait(W_FIELD, (int64_t)L.field_count + 1);
        }
        rg_frame_point();
    }
}

int rg_loop_field(void) { return (int)L.field_count; }
int64_t rg_loop_time_ns(void) { return now_ns(); }
int64_t rg_loop_time(void) { return now_ns(); }
uint64_t rg_loop_field_starts(void) { return L.field_count; }
uint64_t rg_loop_field_ends(void) { return L.field_end_count; }

#define DELAY_E_DISABLED ((int)0x80008008u) /* the wait made with the loop masked (libkernl's code) */

int rg_frame_delay(unsigned int usec)
{
    if (L.in_phase)
        return DELAY_E_DISABLED; /* a phase function runs masked (libkernl's answer) */
    if (!cur())
        fatal("rg_loop_wait_us", "called outside a task");
    if (!L.eie)
        return DELAY_E_DISABLED;
    if (L.in_step)
        fatal("rg_loop_wait_us", "called from a step");
    L.delays++;
    rg_frame_point();
    wait_until(L.now + (int64_t)usec * US_LU);
    rg_frame_point();
    return 0;
}

int rg_loop_wait_us(unsigned int us)
{
    note_wait(__builtin_return_address(0));
    return rg_frame_delay(us);
}

void rg_frame_wait_cond(int (*cond)(void *arg), void *arg, const char *what)
{
    (void)what;
    L.cond_waits++;
    for (;;) {
        rg_frame_point();
        if (cond(arg))
            break;
        wait_poll(L.now);
        L.cond_wakes++;
    }
}

void rg_frame_frame_wait(void)
{
    if (L.cur == L.main_id && !L.in_step)
        L.logic_ticks++;
}
uint64_t rg_loop_logic_ticks(void) { return L.logic_ticks; }

/* ThreadYield (rotate the running task's own priority): a driver point, then the next runnable task of
 * that priority runs first; with none it returns at once */
void rg_loop_yield(void)
{
    task *c = cur();
    if (!c || L.in_phase)
        return;
    L.yields++;
    rg_frame_point();
    c = cur();
    if (!c)
        return;
    if (c->state == ST_RUN) {
        if (!run_at(c->prio))
            return; /* nothing else of its priority: returns at once */
        if (c->id != L.main_id)
            fatal(c->name ? c->name : "step machine", "yielded to another task");
        L.yield_switches++;
        set_state(c, ST_READY);
        run_push(c);
        yield_current();
        return;
    }
    /* a step's yield: the earliest runnable task of that priority goes to the end of it */
    task *h = NULL;
    int n = 0;
    for (int i = 0; i < L.nrun; i++) {
        task *t = &L.t[L.run[i]];
        if (t->prio != c->prio)
            continue;
        n++;
        if (!h || t->order < h->order)
            h = t;
    }
    if (h && n > 1)
        h->order = ++L.run_order;
}

/* a busy-wait iteration (the spin stage's sites, docs/SPIN.md): the loop is pumped once -- a driver point, then
 * one iteration's worth of logic time passes (SPIN_LU, about 217 ns: the iteration cost the oracle charges) with
 * the loop's pass running meanwhile.  Time has to pass: some sites wait for a clock (the audio position), and a
 * yield with nothing else runnable would return at once.  No time passes in a step or a phase function (they
 * cannot wait). */
#define SPIN_LU 3500000LL
void rg_spin_hint(uint32_t site)
{
    (void)site;
    L.spins++;
    rg_frame_point();
    if (cur() && !L.in_phase && !L.in_step)
        wait_until(L.now + SPIN_LU);
}

void rg_spin_halt(uint32_t site)
{
    fprintf(stderr, "rg_loop: the game entered a halt loop at site 0x%08X (image %u, retail 0x%07X)\n",
            (unsigned)site, (unsigned)(site >> 28), (unsigned)(site & 0x0FFFFFFF));
    fflush(stderr);
    abort();
}

int rg_loop_mask(void)
{
    if (!L.cur && !L.in_phase)
        return 1;
    int old = L.eie;
    L.eie = 0;
    return old;
}

int rg_loop_unmask(void)
{
    if (!L.cur && !L.in_phase)
        return 1;
    int old = L.eie;
    L.eie = 1;
    return old;
}

/* ---- tasks (C2) --------------------------------------------------------------------------------------- */
int rg_task_create(const char *name, void (*step)(void *), void *arg, int prio)
{
    if (L.in_phase)
        fatal("rg_task_create", "called from a VBlank phase function");
    if (!step || prio < 0 || prio > PRIO_MAX)
        return -1;
    int i = -1;
    if (L.want_main_id && !L.t[L.want_main_id].used) {
        i = L.want_main_id;
    } else {
        for (int n = 0; n < TASKS - 1; n++) { /* next-fit from the cursor (2 at the start; main 1), wrapping */
            int c = 1 + (L.next_task_id - 1 + n) % (TASKS - 1);
            if (!L.t[c].used) {
                i = c;
                break;
            }
        }
        if (i < 0)
            return -1;
        L.next_task_id = 1 + i % (TASKS - 1);
    }
    task *t = &L.t[i];
    memset(t, 0, sizeof *t);
    t->used = 1;
    t->id = i;
    t->fn = step;
    t->arg = arg;
    t->name = name ? name : "task";
    t->init_prio = t->prio = prio;
    t->eie = 1;
    set_state(t, ST_IDLE);
    return i;
}

void rg_task_start(int id)
{
    if (L.in_phase)
        return; /* libkernl: StartThread from a handler returns -1 */
    task *t = task_get(id);
    if (!t || t->state != ST_IDLE || t->exited)
        return;
    t->prio = t->init_prio;
    t->wakeups = 0;
    t->eie = 1;
    t->wait = W_NONE;
    t->wait_id = 0;
    if (start_hook(t)) { /* a step: parked */
        t->driven = 2;
        t->driven_woken = 0;
        t->wait = W_STEP;
        set_state(t, ST_WAIT);
        parked_hook(id);
        return;
    }
    set_state(t, ST_READY);
    run_push(t);
}

void rg_task_wake(int id)
{
    task *t = task_get(id);
    if (!t || t->state == ST_IDLE || (!L.in_phase && L.cur == id))
        return;
    if (t->state == ST_WAIT && t->wait == W_SLEEP) {
        t->wait_result = t->id;
        make_ready(t);
        rec(RG_LOOP_TR_WAKE, t->id, -1);
    } else {
        t->wakeups++;
        rec(RG_LOOP_TR_WAKE, t->id, t->wakeups);
    }
}

static void stop_main(void)
{
    if (!L.stop_req) {
        L.stop_req = 1;
        L.stop_reason = RG_LOOP_END_MAIN_EXIT;
    }
}

void rg_loop_main_exit(void)
{
    task *c = cur();
    if (!c || c->id != L.main_id)
        fatal("rg_loop_main_exit", "not the main flow");
    set_state(c, ST_IDLE);
    stop_main();
    block_current(); /* the pump ends the run */
    fatal("rg_loop", "main resumed after its exit");
}

void rg_task_delete(int id)
{
    if (L.in_phase)
        fatal("rg_task_delete", "called from a VBlank phase function");
    if (id == L.cur) {
        if (id == L.main_id)
            rg_loop_main_exit();
        fatal("rg_task_delete", "a step deleted its own task");
    }
    task *t = task_get(id);
    if (!t)
        return;
    if (t->state != ST_IDLE) { /* terminate */
        sync_unlink(t);
        t->driven = 0;
        t->driven_woken = 0;
        t->wait = W_NONE;
        t->wait_id = 0;
        set_state(t, ST_IDLE);
        if (t->id == L.main_id)
            stop_main();
    }
    memset(t, 0, sizeof *t); /* delete */
}

int rg_task_self(void) { return L.cur; }

int rg_task_priority(int id, int prio)
{
    task *t = id == 0 ? cur() : task_get(id);
    if (!t || t->state == ST_IDLE || prio < 0 || prio > PRIO_MAX)
        return -1;
    int old = t->prio;
    t->prio = prio;
    if (t->state == ST_READY) { /* to the end of its (new) priority */
        run_remove(t);
        run_push(t);
    }
    if (t == cur() && t->id == L.main_id && t->state == ST_RUN && !L.in_phase && !L.in_step) {
        task *h = run_top();
        if (h && h->prio <= t->prio) {
            set_state(t, ST_READY);
            run_push(t);
            rec(RG_LOOP_TR_YIELD, t->id, h->id);
            yield_current();
        }
    }
    return old;
}

int rg_task_status(int id, int *state, int *prio, int *wait, int *wait_id, uintptr_t *caller)
{
    task *t = task_get(id);
    if (!t)
        return -1;
    if (state)
        *state = t->state;
    if (prio)
        *prio = t->prio;
    if (wait)
        *wait = t->wait;
    if (wait_id)
        *wait_id = t->wait_id;
    if (caller)
        *caller = id < WAIT_SLOTS ? L.wait_caller[id] : 0;
    return 0;
}

int rg_loop_task_id(void) { return L.cur; }
int rg_loop_in_phase(void) { return L.in_phase; }

/* ---- the game's T0 frame line clock (rg_logic_t0_*: CLKS = lines, 16 bit) ---------------------------- */
static int64_t line_index(void) { return L.now / LINE_LU; }
static uint32_t lc_count(void)
{
    if (!(L.lc_mode & 0x80))
        return L.lc_base;
    return (uint32_t)((L.lc_base + (uint64_t)(line_index() - L.lc_line0)) & 0xFFFFu);
}
unsigned int rg_logic_t0_count(void) { return lc_count(); }
void rg_logic_t0_set_count(unsigned int v)
{
    L.lc_base = v & 0xFFFFu;
    L.lc_line0 = line_index();
}
void rg_logic_t0_set_mode(unsigned int v)
{
    if ((v & 0x3u) != 0x3u || (v & 0x340u))
        fprintf(stderr, "rg_loop: T0 mode %#x is not the frame line clock (0x83)\n", v);
    L.lc_base = lc_count();
    L.lc_mode = v & 0x3FFu;
    L.lc_line0 = line_index();
}

/* ---- lifetime and the run ------------------------------------------------------------------------------ */
static void report_at_exit(void) { rg_loop_report(stderr); }
void rg_loop_default_config(rg_loop_config *c)
{
    memset(c, 0, sizeof *c);
    c->vblank_start_line = 240;
    c->main_priority = 1;
    c->stack_bytes = 16u << 20;
}

int rg_loop_init(const rg_loop_config *c)
{
    rg_loop_config d;
    if (!c) {
        rg_loop_default_config(&d);
        c = &d;
    }
    if (L.running)
        return -1;
    memset(&L, 0, sizeof L);
    L.magic = LOOP_MAGIC;
    L.vbs_line = c->vblank_start_line ? c->vblank_start_line : 240;
    L.trace_hash = 0xcbf29ce484222325ull;
    L.eie = 1;
    L.thread_eie = 1;
    for (int i = 0; i < SYNCS; i++) /* sync ids from 0, the last freed reused first (VALIDATION.md 2c) */
        L.s[i].free_next = i + 1 < SYNCS ? i + 1 : -1;
    L.sync_free = 0;
    L.next_task_id = 2; /* task ids from 2; main takes 1 */
    L.vbs_seq = L.seq++;
    L.vbe_seq = L.seq++;
    L.inited = 1;
    H.stack_bytes = c->stack_bytes ? c->stack_bytes : (16u << 20);
    H.main_prio = c->main_priority >= 0 && c->main_priority <= PRIO_MAX ? c->main_priority : 1;
    H.log = getenv("RG_THREADS_LOG") != NULL;
    if (H.log) {
        static int reg;
        if (!reg++)
            atexit(report_at_exit);
    }
    {
        /* the EE FPU mode for game code (round toward zero + FTZ + DAZ, the retail rounding: docs/BRINGUP.md
         * "Retail parity"); RG_EE_FPU=ieee: the host's round to nearest */
        const char *m = getenv("RG_EE_FPU");
        H.guest_csr = (m && !strcmp(m, "ieee")) ? 0u : (0x1F80u | 0x6000u | 0x8040u);
    }
    return 0;
}

void rg_loop_shutdown(void)
{
    if (L.running)
        return;
    memset(&L, 0, sizeof L);
}

void rg_loop_set_host(const rg_loop_host_ops *ops)
{
    if (ops)
        H.ops = *ops;
    else
        memset(&H.ops, 0, sizeof H.ops);
}

int rg_loop_running(void) { return L.running; }

static void game_main(void *unused)
{
    (void)unused;
    to_game();
    pump(); /* main runs when it is first picked */
    H.main_entry(H.main_arg);
    rg_loop_main_exit();
}

int rg_loop_run(void (*main_entry)(void *), void *arg)
{
    if (!L.inited || L.running || L.ended || !main_entry)
        return RG_LOOP_LEFT_END + RG_LOOP_END_ERROR;
    {
        void *p;
        size_t n;
        rg_gstack_header(&p, &n); /* save states set the fixed-address one up (rg_ss_stacks_on) */
        if (!p && rg_gstack_init(NULL, 0, H.stack_bytes) != 0) {
            fprintf(stderr, "rg_loop: no game stack on this platform\n");
            return RG_LOOP_LEFT_END + RG_LOOP_END_ERROR;
        }
    }
    H.main_entry = main_entry;
    H.main_arg = arg;
    L.running = 1;
    L.want_main_id = 1; /* retail: the main thread is id 1 */
    int id = rg_task_create("main", main_entry, arg, H.main_prio);
    L.want_main_id = 0;
    if (id < 0)
        return RG_LOOP_LEFT_END + RG_LOOP_END_ERROR;
    L.main_id = id;
    L.t[id].kind = K_FLOW;
    rg_task_start(id);
    L.idle_since = L.now;
    L.field_until = L.field_count + 1;
    rg_gstack_enter(game_main, NULL);
    return H.left;
}

int rg_loop_continue(void)
{
    if (!L.running || !rg_gstack_started() || rg_gstack_in_game())
        return RG_LOOP_LEFT_END + RG_LOOP_END_ERROR;
    rg_gstack_resume();
    return H.left;
}

/* ---- diagnostics ---------------------------------------------------------------------------------------- */
void rg_loop_report(FILE *f)
{
    fprintf(f,
            "rg_loop: passes=%llu task_runs=%llu points=%llu phases=%llu steps=%llu sync_runs=%llu eager_starts=%llu "
            "block_runs=%llu delays=%llu cond_waits=%llu cond_wakes=%llu yields=%llu yield_switches=%llu spins=%llu "
            "machines_started=%d fields=%llu\n",
            (unsigned long long)L.passes, (unsigned long long)L.flow_runs, (unsigned long long)L.points,
            (unsigned long long)L.phases, (unsigned long long)L.driven_steps, (unsigned long long)L.sync_runs,
            (unsigned long long)L.eager_starts, (unsigned long long)L.block_runs, (unsigned long long)L.delays,
            (unsigned long long)L.cond_waits, (unsigned long long)L.cond_wakes, (unsigned long long)L.yields,
            (unsigned long long)L.yield_switches, (unsigned long long)L.spins, L.flows_started,
            (unsigned long long)L.field_count);
    for (int i = 0; i < g_nconv; i++)
        fprintf(f, "rg_loop:   %-36s steps=%llu\n", g_conv[i]->name, (unsigned long long)L.conv_steps[i]);
}

/* ---- save states: the "loop" section ------------------------------------------------------------------- */
typedef struct loop_ss_hdr {
    uint32_t magic;
    uint32_t bytes;
    uint32_t fixed_stack;
    uint32_t pad;
} loop_ss_hdr;
#define LOOP_SS_MAGIC 0x31504F4Cu /* "LOP1" */

size_t rg_loop_ss_size(void) { return sizeof(loop_ss_hdr) + sizeof L; }

int rg_loop_ss_save(void *buf, size_t cap)
{
    if (cap < rg_loop_ss_size() || L.cur || L.in_phase || L.in_step)
        return -1;
    loop_ss_hdr h = {LOOP_SS_MAGIC, (uint32_t)sizeof L, (uint32_t)rg_gstack_fixed(), 0};
    memcpy(buf, &h, sizeof h);
    memcpy((uint8_t *)buf + sizeof h, &L, sizeof L);
    return (int)rg_loop_ss_size();
}

int rg_loop_ss_load(const void *buf, size_t n)
{
    loop_ss_hdr h;
    if (n < sizeof h)
        return -1;
    memcpy(&h, buf, sizeof h);
    if ((h.magic & 0xFFFFFFu) == 0x4B4E4Eu) { /* the kernel table section of a build before the native loop */
        static int told;
        if (!told++)
            fprintf(stderr, "save state: this state holds the kernel table of an earlier build (version %c), which this "
                            "build cannot load (it has the native game loop, section \"loop\"); make a new state "
                            "(memory-card saves are unaffected)\n", (char)(h.magic >> 24));
        return -1;
    }
    if (h.magic != LOOP_SS_MAGIC || h.bytes != sizeof L || n != rg_loop_ss_size()) {
        static int told2;
        if (!told2++)
            fprintf(stderr, "save state: loop section %08x / %u bytes from another build (this build: %08x / %u); "
                            "make a new state (memory-card saves are unaffected)\n", h.magic, h.bytes,
                    LOOP_SS_MAGIC, (unsigned)sizeof L);
        return -1;
    }
    if (!h.fixed_stack || !rg_gstack_fixed() || L.cur || L.in_phase || !L.inited)
        return -1;
    const struct loopstate *s = (const struct loopstate *)(const void *)((const uint8_t *)buf + sizeof h);
    if (s->vbs_line != L.vbs_line)
        return -1;
    memcpy(&L, s, sizeof L);
    L.cur = 0;
    L.in_phase = 0;
    L.in_step = 0;
    return 0;
}
