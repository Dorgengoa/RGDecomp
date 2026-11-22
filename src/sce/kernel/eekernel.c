/* SPDX-License-Identifier: CC0-1.0
 * EE kernel SDK surface: thin wrappers over ps2k (src/ps2/kernel), and the C2 kernel boundary
 * (include/port/rg_sync.h, rg_loop.h) forwarding to the same kernel.  The oracle twin, the default build
 * and the tests only: rg-game has the native game loop (src/native/threads/rg_loop.c, emurt lane kern),
 * which implements the C2 names itself, and no game source calls a libkernl name (emufinal lane kern r3).
 * Do not include <windows.h> here (see eekernel.h). */
#include "eekernel.h"

#include "ps2k.h"
#include "kcensus.h" /* RG_KCENSUS (docs/NATIVE-THREADS.md): one branch per call when off */
#include "rg_threads.h" /* frame driver (src/native/threads) */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../../../include/port/rg_sync.h" /* C2 (emufinal lane kern) */
#include "../../../include/port/rg_loop.h"

typedef char check_tp_size[sizeof(struct ThreadParam) == 48 || sizeof(void *) != 4 ? 1 : -1];
typedef char check_sp_size[sizeof(struct SemaParam) == 24 ? 1 : -1];

/* ---- threads --------------------------------------------------------- */

int CreateThread(struct ThreadParam *p)
{
    if (!p)
        return -1;
    int id = ps2k_create_thread((ps2k_entry_fn)p->entry, p->stack, p->stackSize, p->gpReg,
                                p->initPriority, p->attr, p->option);
    RG_KC("CT", id, p->initPriority, p->stackSize, p->entry);
    return id;
}

int DeleteThread(int id) { RG_KC("DT", id, 0, 0, 0); return ps2k_delete_thread(id); }
int StartThread(int id, void *arg)
{
    /* libkernl StartThread returns -1 when Status.IE == 0 (handler context)
     * instead of issuing the syscall. */
    if (ps2k_in_handler())
        return -1;
    RG_KC("ST", id, 0, 0, 0);
    return ps2k_start_thread(id, arg);
}
void ExitThread(void) { RG_KC("XT", 0, 0, 0, 0); ps2k_exit_thread(); }
void ExitDeleteThread(void) { RG_KC("XD", 0, 0, 0, 0); ps2k_exit_delete_thread(); }
int TerminateThread(int id) { RG_KC("TT", id, 0, 0, 0); return ps2k_terminate_thread(id, 0); }
int iTerminateThread(int id) { RG_KC("iTT", id, 0, 0, 0); return ps2k_terminate_thread(id, 1); }
int ChangeThreadPriority(int id, int prio) { RG_KC("CP", id, prio, 0, 0); return ps2k_change_thread_priority(id, prio, 0); }
int iChangeThreadPriority(int id, int prio) { RG_KC("iCP", id, prio, 0, 0); return ps2k_change_thread_priority(id, prio, 1); }
/* RG_THREADS=native|frame: a rotate (ThreadYield_1d2b70: RotateThreadReadyQueue(own
 * priority)) is a frame-driver point; natively a yield with no other flow ready waits
 * until anything else ran (docs/NATIVE-THREADS.md).  rg_loop_yield (C2) is the same. */
static int rotate_ready(int prio)
{
    if (rg_frame_native() && !ps2k_in_handler() && ps2k_get_thread_id() > 0) {
        rg_frame_yield(prio);
        return prio;
    }
    return ps2k_rotate_thread_ready_queue(prio, 0);
}
int RotateThreadReadyQueue(int prio)
{
    RG_KC("RQ", prio, 0, 0, 0);
    return rotate_ready(prio);
}
int iRotateThreadReadyQueue(int prio) { RG_KC("iRQ", prio, 0, 0, 0); return ps2k_rotate_thread_ready_queue(prio, 1); }
int ReleaseWaitThread(int id) { RG_KC("RW", id, 0, 0, 0); return ps2k_release_wait_thread(id, 0); }
int iReleaseWaitThread(int id) { RG_KC("iRW", id, 0, 0, 0); return ps2k_release_wait_thread(id, 1); }
int GetThreadId(void) { return ps2k_get_thread_id(); }

static int refer_thread(int id, struct ThreadParam *out, int isr)
{
    ps2k_thread_info i;
    int r = ps2k_refer_thread_status(id, &i, isr);
    if (r >= 0 && out) {
        out->status = i.status;
        out->entry = i.entry;
        out->stack = i.stack;
        out->stackSize = i.stack_size;
        out->gpReg = i.gp;
        out->initPriority = i.init_priority;
        out->currentPriority = i.current_priority;
        out->attr = i.attr;
        out->option = i.option;
        out->waitType = i.wait_type;
        out->waitId = i.wait_id;
        out->wakeupCount = i.wakeup_count;
    }
    return r;
}

int ReferThreadStatus(int id, struct ThreadParam *out) { RG_KC("RT", id, 0, 0, 0); return refer_thread(id, out, 0); }
int iReferThreadStatus(int id, struct ThreadParam *out) { RG_KC("iRT", id, 0, 0, 0); return refer_thread(id, out, 1); }
/* Bring-up diagnostics (docs/BRINGUP.md "Diagnostics"): the code address
 * that last called a blocking kernel service, per guest thread id, so a stuck
 * thread can be located (rg_game_main RG_STATUS_THREADS, resolve the RVA with
 * rg-game.map).  Two frames: the direct caller and, when the direct caller is
 * a game-tree alias (DelayThread_117618), its caller. */
#define RG_WAIT_SLOTS 64
uintptr_t rg_kernel_wait_caller[RG_WAIT_SLOTS];
static void note_wait(void *ra)
{
    int t = ps2k_get_thread_id();
    if (t >= 0 && t < RG_WAIT_SLOTS)
        rg_kernel_wait_caller[t] = (uintptr_t)ra;
}
/* census rows carry the count and waiter number before the call (peeked,
 * no kernel call) */
#define KC_SEMA(kind, id)                                                        \
    do {                                                                         \
        if (rg_kcensus_on) {                                                     \
            int32_t c_ = -1, w_ = -1;                                            \
            ps2k_peek_sema((id), &c_, &w_);                                      \
            rg_kcensus_ev((kind), __builtin_return_address(0), (id), c_, w_, 0); \
        }                                                                        \
    } while (0)
int SleepThread(void) { RG_KC("SL", 0, 0, 0, 0); note_wait(__builtin_return_address(0)); return ps2k_sleep_thread(); }
int WakeupThread(int id) { RG_KC("WK", id, 0, 0, 0); return ps2k_wakeup_thread(id, 0); }
int iWakeupThread(int id) { RG_KC("iWK", id, 0, 0, 0); return ps2k_wakeup_thread(id, 1); }
int CancelWakeupThread(int id) { RG_KC("CW", id, 0, 0, 0); return ps2k_cancel_wakeup_thread(id, 0); }
int iCancelWakeupThread(int id) { RG_KC("iCW", id, 0, 0, 0); return ps2k_cancel_wakeup_thread(id, 1); }
int SuspendThread(int id) { RG_KC("SU", id, 0, 0, 0); return ps2k_suspend_thread(id, 0); }
int iSuspendThread(int id) { RG_KC("iSU", id, 0, 0, 0); return ps2k_suspend_thread(id, 1); }
int ResumeThread(int id) { RG_KC("RS", id, 0, 0, 0); return ps2k_resume_thread(id, 0); }
int iResumeThread(int id) { RG_KC("iRS", id, 0, 0, 0); return ps2k_resume_thread(id, 1); }
/* RG_THREADS=native: DelayThread is a frame-driver point + a timed wait
 * (docs/NATIVE-THREADS.md "Frame driver"); otherwise libkernl's algorithm. */
static int delay_thread(int usec)
{
    if (rg_frame_native())
        return rg_frame_delay((unsigned)usec);
    return ps2k_delay_thread((unsigned)usec);
}
int DelayThread(int usec) { RG_KC("DL", usec, 0, 0, 0); note_wait(__builtin_return_address(0)); return delay_thread(usec); }

/* ---- semaphores ------------------------------------------------------ */

int CreateSema(struct SemaParam *p)
{
    if (!p)
        return -1;
    int id = ps2k_create_sema(p->initCount, p->maxCount, p->attr, p->option);
    RG_KC("CS", id, p->initCount, p->maxCount, 0);
    return id;
}

int DeleteSema(int id) { KC_SEMA("DS", id); return ps2k_delete_sema(id, 0); }
int iDeleteSema(int id) { KC_SEMA("iDS", id); return ps2k_delete_sema(id, 1); }
int SignalSema(int id) { KC_SEMA("SS", id); return ps2k_signal_sema(id, 0); }
int iSignalSema(int id) { KC_SEMA("iSS", id); return ps2k_signal_sema(id, 1); }
int WaitSema(int id) { KC_SEMA("WS", id); note_wait(__builtin_return_address(0)); return ps2k_wait_sema(id); }
int PollSema(int id) { KC_SEMA("PS", id); return ps2k_poll_sema(id, 0); }
int iPollSema(int id) { KC_SEMA("iPS", id); return ps2k_poll_sema(id, 1); }

static int refer_sema(int id, struct SemaParam *out, int isr)
{
    ps2k_sema_info i;
    int r = ps2k_refer_sema_status(id, &i, isr);
    if (r >= 0 && out) {
        out->currentCount = i.current_count;
        out->maxCount = i.max_count;
        out->initCount = i.init_count;
        out->numWaitThreads = i.num_wait_threads;
        out->attr = i.attr;
        out->option = i.option;
    }
    return r;
}

int ReferSemaStatus(int id, struct SemaParam *out) { KC_SEMA("RS?", id); return refer_sema(id, out, 0); }
int iReferSemaStatus(int id, struct SemaParam *out) { KC_SEMA("iRS?", id); return refer_sema(id, out, 1); }

/* ---- interrupts ------------------------------------------------------ */

int AddIntcHandler(int cause, int (*h)(int), int next)
{
    int id = ps2k_add_intc_handler(cause, h, next);
    RG_KC("AI", cause, next, id, h);
    return id;
}
int AddIntcHandler2(int cause, int (*h)(int, void *, void *), int next, void *arg)
{
    int id = ps2k_add_intc_handler2(cause, h, next, arg);
    RG_KC("AI", cause, next, id, h);
    return id;
}
int RemoveIntcHandler(int cause, int id) { RG_KC("RI", cause, id, 0, 0); return ps2k_remove_intc_handler(cause, id); }
int AddDmacHandler(int ch, int (*h)(int), int next)
{
    int id = ps2k_add_dmac_handler(ch, h, next);
    RG_KC("AD", ch, next, id, h);
    return id;
}
int AddDmacHandler2(int ch, int (*h)(int, void *, void *), int next, void *arg)
{
    int id = ps2k_add_dmac_handler2(ch, h, next, arg);
    RG_KC("AD", ch, next, id, h);
    return id;
}
int RemoveDmacHandler(int ch, int id) { RG_KC("RD", ch, id, 0, 0); return ps2k_remove_dmac_handler(ch, id); }
int EnableIntc(int cause) { RG_KC("EI", cause, 0, 0, 0); return ps2k_enable_intc(cause, 0); }
int DisableIntc(int cause) { RG_KC("DI", cause, 0, 0, 0); return ps2k_disable_intc(cause, 0); }
int iEnableIntc(int cause) { RG_KC("iEI", cause, 0, 0, 0); return ps2k_enable_intc(cause, 1); }
int iDisableIntc(int cause) { RG_KC("iDI", cause, 0, 0, 0); return ps2k_disable_intc(cause, 1); }
int EnableDmac(int ch) { RG_KC("ED", ch, 0, 0, 0); return ps2k_enable_dmac(ch, 0); }
int DisableDmac(int ch) { RG_KC("DD", ch, 0, 0, 0); return ps2k_disable_dmac(ch, 0); }
int iEnableDmac(int ch) { RG_KC("iED", ch, 0, 0, 0); return ps2k_enable_dmac(ch, 1); }
int iDisableDmac(int ch) { RG_KC("iDD", ch, 0, 0, 0); return ps2k_disable_dmac(ch, 1); }
int DIntr(void) { RG_KC("DX", 0, 0, 0, 0); return ps2k_di(); }
int EIntr(void) { RG_KC("EX", 0, 0, 0, 0); return ps2k_ei(); }

/* ---- alarms ---------------------------------------------------------- */

int SetAlarm(unsigned short time, void (*h)(int, unsigned short, void *), void *arg)
{
    RG_KC("SA", time, 0, 0, h);
    return ps2k_set_alarm(time, (ps2k_alarm_fn)h, arg, 0);
}
int iSetAlarm(unsigned short time, void (*h)(int, unsigned short, void *), void *arg)
{
    RG_KC("iSA", time, 0, 0, h);
    return ps2k_set_alarm(time, (ps2k_alarm_fn)h, arg, 1);
}
int ReleaseAlarm(int id) { RG_KC("RA", id, 0, 0, 0); return ps2k_release_alarm(id, 0); }
int iReleaseAlarm(int id) { RG_KC("iRA", id, 0, 0, 0); return ps2k_release_alarm(id, 1); }

/* ---- cache ----------------------------------------------------------- */

/* FlushCache(mode) writes back (0) / invalidates (2) the EE data or
 * instruction cache before DMA or after loading code (FixedTexUploadImpl,
 * GfxEndFrame, Vif1DmaStart, crt0, the overlay loader, ...).  Host memory is
 * coherent and the DMA models read it directly: a no-op.  (Moved here from
 * src/crt/crt_ee.c.)  iFlushCache is the handler-context form. */
void FlushCache(int mode) { (void)mode; }
/* SyncDCache(start, end) / InvalidDCache: the same for an address range
 * (GfxFlipBuffersMaybe_143650 syncs its DBuff before the GS reads it):
 * no-ops for the same reason. */
void SyncDCache(void *start, void *end) { (void)start; (void)end; }
void iSyncDCache(void *start, void *end) { (void)start; (void)end; }
void InvalidDCache(void *start, void *end) { (void)start; (void)end; }
void iInvalidDCache(void *start, void *end) { (void)start; (void)end; }

/* ---- C2 kernel boundary (include/port/rg_sync.h, rg_loop.h; emufinal lane kern) ----------
 * The game reaches the kernel's synchronisation and the loop through these calls (converted
 * sites: tools/native/rg_sync_rewrite.py).  rg-game: the native kernel table (src/native/threads);
 * rg-game-oracle: the same calls forward to the HLE kernel, so its kernel oracle sees the same
 * objects.  Ids are the kernel's (retail numbering: the game stores them). */

int rg_sync_create(int init, int max, const char *name)
{
    (void)name;
    int id = ps2k_create_sema(init, max, 0, 0);
    RG_KC("CS", id, init, max, 0);
    return id;
}
void rg_sync_delete(int id)
{
    KC_SEMA("DS", id);
    ps2k_delete_sema(id, ps2k_in_handler());
}
void rg_sync_wait(int id)
{
    KC_SEMA("WS", id);
    note_wait(__builtin_return_address(0));
    ps2k_wait_sema(id);
}
int rg_sync_poll(int id)
{
    KC_SEMA("PS", id);
    return ps2k_poll_sema(id, ps2k_in_handler());
}
void rg_sync_signal(int id)
{
    KC_SEMA("SS", id);
    ps2k_signal_sema(id, ps2k_in_handler());
}
int rg_sync_count(int id)
{
    ps2k_sema_info i;
    int r = ps2k_refer_sema_status(id, &i, ps2k_in_handler());
    return r < 0 ? r : i.current_count;
}

/* sceGsSyncV(0) without the field parity: the kernel-private VBlank wait, then a driver point */
void rg_loop_wait_fields(int n)
{
    static int warned;
    for (int k = 0; k < n; k++) {
        if (ps2k_get_thread_id() == 0 || ps2k_in_handler()) {
            if (!warned++)
                fprintf(stderr, "rg_loop_wait_fields: not called from a game flow; not waiting\n");
        } else if (ps2k_wait_vblank() < 0 && !warned++) {
            fprintf(stderr, "rg_loop_wait_fields: no VBLANK_START can arrive (VBlank events off?)\n");
        }
        if (rg_frame_native())
            rg_frame_point();
    }
}

int rg_loop_field(void) { return (int)ps2k_vblank_count(); }

/* logic time: bus cycles (147.456 MHz) x 15625 / 2304 = ns, rounded up (so ns * 48000 / 1e9 rounded
 * down is exactly cycles / 3072: the audio frame clock); field n starts at n * 1001e9 / 60000 */
int64_t rg_loop_time_ns(void)
{
    uint64_t c = ps2k_now();
    return (int64_t)((c / 2304u) * 15625u + ((c % 2304u) * 15625u + 2303u) / 2304u); /* ceil */
}

int rg_loop_wait_us(unsigned int us)
{
    RG_KC("DL", (int)us, 0, 0, 0);
    note_wait(__builtin_return_address(0));
    return delay_thread((int)us);
}

void rg_loop_yield(void)
{
    ps2k_thread_info i;
    if (ps2k_refer_thread_status(ps2k_get_thread_id(), &i, 0) < 0)
        return;
    RG_KC("RQ", i.current_priority, 0, 0, 0);
    rotate_ready(i.current_priority);
}

/* the game's critical sections (DisableIntr / EnableIntr): the previous state is returned as before */
int rg_loop_mask(void)
{
    RG_KC("DX", 0, 0, 0, 0);
    return ps2k_di();
}
int rg_loop_unmask(void)
{
    RG_KC("EX", 0, 0, 0, 0);
    return ps2k_ei();
}

int rg_task_priority(int id, int prio)
{
    RG_KC("CP", id, prio, 0, 0);
    return ps2k_change_thread_priority(id, prio, ps2k_in_handler());
}

/* tasks: a former game thread.  The task IS the retail thread function: the kernel object keeps its
 * retail id (next-fit numbering, the game stores it) and its priority; under the native loop a thread
 * whose function has a registered conversion (rg_threads_convertible) runs as a driven step of the
 * loop, a registered flow (rg_threads_flow: the loading screen) as a flow; the oracle kernel runs it as
 * a thread.  No game stack / gp: the native table never ran on them (host stacks), and no game code
 * reads them back (ReferThreadStatus has no game caller). */
#define RG_TASK_MAX 32
static struct rg_task_slot {
    int id;
    void *arg;
    const char *name;
} rg_tasks[RG_TASK_MAX];

static struct rg_task_slot *rg_task_find(int id)
{
    for (int i = 0; i < RG_TASK_MAX; i++)
        if (rg_tasks[i].name && rg_tasks[i].id == id)
            return &rg_tasks[i];
    return 0;
}

int rg_task_create(const char *name, void (*step)(void *), void *arg, int prio)
{
    int id = ps2k_create_thread((ps2k_entry_fn)step, 0, 0, 0, prio, 0, 0);
    RG_KC("CT", id, prio, 0, (void *)step);
    if (id < 0)
        return id;
    struct rg_task_slot *t = rg_task_find(id);
    for (int i = 0; !t && i < RG_TASK_MAX; i++)
        if (!rg_tasks[i].name)
            t = &rg_tasks[i];
    if (!t) {
        fprintf(stderr, "rg_task_create(%s): no task slot left\n", name ? name : "?");
        ps2k_delete_thread(id);
        return -1;
    }
    t->id = id;
    t->arg = arg;
    t->name = name ? name : "task";
    return id;
}

void rg_task_start(int id)
{
    struct rg_task_slot *t = rg_task_find(id);
    if (ps2k_in_handler()) /* libkernl: StartThread from a handler returns -1 */
        return;
    RG_KC("ST", id, 0, 0, 0);
    ps2k_start_thread(id, t ? t->arg : 0);
}

void rg_task_wake(int id) { ps2k_wakeup_thread(id, ps2k_in_handler()); }

void rg_task_delete(int id)
{
    struct rg_task_slot *t = rg_task_find(id);
    if (t)
        t->name = 0;
    if (id == ps2k_get_thread_id()) {
        RG_KC("XD", 0, 0, 0, 0);
        ps2k_exit_delete_thread();
        return;
    }
    RG_KC("TT", id, 0, 0, 0);
    ps2k_terminate_thread(id, 0);
    RG_KC("DT", id, 0, 0, 0);
    ps2k_delete_thread(id);
}

int rg_task_self(void) { return ps2k_get_thread_id(); }

/* VBlank phases (native table: a direct phase call, no chain) and completions */
static struct { void (*fn)(void *); void *arg; int id; } rg_vbp[2];
static int rg_vbp_start(int c) { (void)c; if (rg_vbp[0].fn) rg_vbp[0].fn(rg_vbp[0].arg); return 0; }
static int rg_vbp_end(int c) { (void)c; if (rg_vbp[1].fn) rg_vbp[1].fn(rg_vbp[1].arg); return 0; }

void rg_loop_call_vblank(void (*fn)(void *), void *arg, int phase)
{
    int p = phase == RG_VBLANK_END;
    int cause = p ? PS2K_INTC_VBLANK_END : PS2K_INTC_VBLANK_START;
    if (!fn) {
        if (rg_vbp[p].id > 0) {
            ps2k_disable_intc(cause, ps2k_in_handler());
            ps2k_remove_intc_handler(cause, rg_vbp[p].id);
        }
        rg_vbp[p].fn = 0;
        rg_vbp[p].id = 0;
        return;
    }
    rg_vbp[p].fn = fn;
    rg_vbp[p].arg = arg;
    if (rg_vbp[p].id <= 0) {
        rg_vbp[p].id = ps2k_add_intc_handler(cause, p ? rg_vbp_end : rg_vbp_start, 0);
        ps2k_enable_intc(cause, ps2k_in_handler());
    }
}

/* E4 (emurt kern): field-start callbacks over the kernel's VBlank observer (it runs where every VBlank observer
 * runs, at the VBLANK_START edge before the game's handler; rg-game: src/native/threads/rg_loop.c) */
#define RG_ONF_MAX 16
static struct rg_onf { void (*fn)(void *); void *arg; int order; } rg_onf[RG_ONF_MAX];
static int rg_onf_n, rg_onf_obs;
static void rg_onf_run(int which, uint64_t field, void *user)
{
    (void)field;
    (void)user;
    if (which != PS2K_VBLANK_START)
        return;
    struct rg_onf snap[RG_ONF_MAX];
    int n = rg_onf_n;
    memcpy(snap, rg_onf, sizeof snap);
    for (int i = 0; i < n; i++)
        snap[i].fn(snap[i].arg);
}
void rg_loop_off_field(void (*fn)(void *), void *arg)
{
    for (int i = 0; i < rg_onf_n; i++)
        if (rg_onf[i].fn == fn && rg_onf[i].arg == arg) {
            memmove(&rg_onf[i], &rg_onf[i + 1], (size_t)(rg_onf_n - i - 1) * sizeof rg_onf[0]);
            rg_onf_n--;
            return;
        }
}
void rg_loop_on_field(void (*fn)(void *), void *arg, int order)
{
    if (!fn)
        return;
    rg_loop_off_field(fn, arg);
    if (rg_onf_n >= RG_ONF_MAX) {
        fprintf(stderr, "rg_loop_on_field: no slot left\n");
        return;
    }
    int i = rg_onf_n;
    while (i > 0 && rg_onf[i - 1].order > order)
        i--;
    memmove(&rg_onf[i + 1], &rg_onf[i], (size_t)(rg_onf_n - i) * sizeof rg_onf[0]);
    rg_onf[i].fn = fn;
    rg_onf[i].arg = arg;
    rg_onf[i].order = order;
    rg_onf_n++;
    if (rg_onf_obs <= 0) /* the runtime registers after ps2k_init (which clears observers) */
        rg_onf_obs = ps2k_add_vblank_observer(rg_onf_run, NULL);
}

/* (emurt kern) step machines: the oracle runs the task's function as a thread, so the machine's parking points
 * wait and return 1 (go on); the registration is the native loop's */
void rg_loop_task_steps(void *fn, const char *name, int (*machine)(void *arg))
{
    (void)fn;
    (void)name;
    (void)machine;
}
int rg_loop_park_sync(int id)
{
    KC_SEMA("WS", id);
    note_wait(__builtin_return_address(0));
    ps2k_wait_sema(id);
    return 1;
}
int rg_loop_park_field(void)
{
    if (ps2k_get_thread_id() != 0 && !ps2k_in_handler())
        ps2k_wait_vblank();
    return 1;
}
/* RG_FPTRAP (src/game/rg_game_main.c): invalid operations unmasked in game code (the kernel step's MXCSR, and
 * each flow's own MXCSR / x87 control word when it resumes: rg_nk.c) */
extern unsigned nk_guest_csr;
extern volatile int nk_fpdiag;
void rg_loop_fp_trap(void)
{
    if (nk_guest_csr)
        nk_guest_csr &= ~0x80u;
    nk_fpdiag |= 2;
}
int rg_task_status(int id, int *state, int *prio, int *wait, int *wait_id, uintptr_t *caller)
{
    ps2k_thread_info ti;
    if (ps2k_refer_thread_status(id, &ti, 0) < 0)
        return -1;
    if (state)
        *state = (int)ti.status;
    if (prio)
        *prio = (int)ti.current_priority;
    if (wait)
        *wait = (int)ti.wait_type;
    if (wait_id)
        *wait_id = (int)ti.wait_id;
    if (caller)
        *caller = id >= 0 && id < RG_WAIT_SLOTS ? rg_kernel_wait_caller[id] : 0;
    return 0;
}

void rg_loop_complete(int what, void (*fn)(void *), void *arg)
{
    (void)what;
    if (fn)
        fn(arg);
}

/* ---- game-tree symbol names ------------------------------------------ */
/* Each logs its own census row so the row's caller is the game function. */

int StartThread_1176e0(int id, void *arg)
{
    if (ps2k_in_handler())
        return -1;
    RG_KC("ST", id, 0, 0, 0);
    return ps2k_start_thread(id, arg);
}
int DelayThread_117618(int usec) { RG_KC("DL", usec, 0, 0, 0); note_wait(__builtin_return_address(0)); return delay_thread(usec); }
int EnableIntc_1170e8(int cause) { RG_KC("EI", cause, 0, 0, 0); return ps2k_enable_intc(cause, 0); }
int DisableIntc_117080(int cause) { RG_KC("DI", cause, 0, 0, 0); return ps2k_disable_intc(cause, 0); }
int EnableDmac_1171b8(int ch) { RG_KC("ED", ch, 0, 0, 0); return ps2k_enable_dmac(ch, 0); }
int DisableDmac_117150(int ch) { RG_KC("DD", ch, 0, 0, 0); return ps2k_disable_dmac(ch, 0); }
int DisableIntr_120660(void) { RG_KC("DX", 0, 0, 0, 0); return ps2k_di(); }
int EnableIntr_1206b0(void) { RG_KC("EX", 0, 0, 0, 0); return ps2k_ei(); }
int CpuIntrDisabled_117070(void) { return (ps2k_cop0_status() & 1u) == 0; }
