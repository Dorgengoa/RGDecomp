/* rg-override: replaces game/src/main/sound/SoundStreamSlotShutdown_1bdfd0.cpp sha256 7f60c0e8b98a410bd2f8d7f58d17ef7dc0acb4914c668d3d4ffab692a61476df
 * why: C2 kernel boundary (emufinal av): semaphores / delays as rg_sync / rg_loop calls; the slot
 *      kick (was SoundRpcWorkerKick_1bd6a0, the RPC worker wake) is the slot-step wake here (R18) */
#include "types.h"
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */
#include "port/native_threads.h" /* rg-override: rg_frame_point */
#pragma inline_depth(4)

extern "C" s32 D_0047E214;   /* slot wake semaphore */
extern "C" s32 D_00481504;   /* kick in progress */

/* (emufinal av, R18) wake the stream slot step (the retail SignalSema switched to the higher-priority
 * slot thread at once); the woken step, and what it wakes, runs at the frame point here, so this busy
 * loop sees the slot state move (Insectron return-to-title hang, BRINGUP-HISTORY 2026-10-25).
 * (emufinal av r3) file-local: its only caller is this function; it stands outside the extern "C" block.
 * (emufinal fix r3) a native name (no SIF RPC is left: tools/native/emu_census.py game counts SoundRpc* as
 * sif/iop); the alias line below tells tools/census/driven_wait.py that the retail kick the two inner
 * `while (busy) kick();` loops call (0x1BE05C / 0x1BE20C) is this driver point.
 * rg-dp-alias: SoundRpcWorkerKick_1bd6a0 = SoundStreamSlotKick */
static void SoundStreamSlotKick(void) {
    if (D_00481504 == 0) {
        D_00481504 = 1;
        if (rg_sync_poll(D_0047E214) < 0) {
            rg_sync_signal(D_0047E214);
        }
        D_00481504 = 0;
        rg_frame_point();
    }
}
extern "C" {

typedef struct Q {
    u8 pad0[4];
    s32 w4;
    u8 pad8[4];
    volatile s32 sema;
    u8 pad10[0x3C];
    s8 b4C;
    u8 b4D;
    u8 pad4E[2];
    u8 b50;
    u8 pad51[3];
    u32 head;
    u32 tail;
    u8 buf[24];
} Q;

void SoundStreamSlotInit_1be9f0(Q *);
s32 GetSoundStreamTable_1bf7c0(void);
void SoundStreamCloseByHandle_1bf7d0(s32, s32 *);
void SemaHandleDelete_1c2150(volatile s32 *);

struct Lock {
    volatile s32 *s;
};

static inline bool IsEmpty(Q *q) {
    return q->b50 != 0 && q->head == q->tail;
}

static inline bool BusyA(Q *q) {
    s32 r = 0;
    if (q->sema > 0) {
        rg_sync_wait(q->sema);
    }
    if (q->b4D != 0 || !IsEmpty(q)) {
        r = 1;
    }
    if (q->sema > 0) {
        rg_sync_signal(q->sema);
    }
    return r;
}

static inline bool Busy(Q *q) {
    s32 r = 0;
    if (q->sema > 0) {
        rg_sync_wait(q->sema);
    }
    if (q->b4D != 0 || !IsEmpty(q)) {
        r = 1;
    }
    if (q->sema > 0) {
        rg_sync_signal(q->sema);
    }
    return r ? r != 0 : 0;
}

static inline s32 StateIs(Q *q, s32 st) {
    volatile Lock lk __attribute__((aligned(16)));
    volatile s32 *t;
    s32 v;
    bool r;

    t = &q->sema;
    v = *t;
    lk.s = t;
    if (v > 0) {
        rg_sync_wait(*t);
    }
    r = q->b4C == st;
    t = lk.s;
    if (*t > 0) {
        rg_sync_signal(*t);
    }
    return r;
}

static inline void Push(Q *q, u8 cmd) {
    volatile Lock lk __attribute__((aligned(16)));
    volatile s32 *t;
    s32 v;

    t = &q->sema;
    v = *t;
    lk.s = t;
    if (v > 0) {
        rg_sync_wait(*t);
    }
    if (q->b50 != 0 || q->head != q->tail) {
        q->buf[q->tail] = cmd;
        q->tail = (q->tail + 1) % 24;
        q->b50 = 0;
    }
    t = lk.s;
    if (*t > 0) {
        rg_sync_signal(*t);
    }
}

static inline void PushW(Q *q, u8 cmd) { Push(q, cmd); }
void SoundStreamSlotShutdown_1bdfd0(Q *q) {
    s32 sp4C;
    s32 h;

    while ((Busy(q) ? 0 : StateIs(q, 0)) == 0) {
        PushW(q, 2);
        for (;;) {
            if (!BusyA(q)) {
                break;
            }
            SoundStreamSlotKick();
        }
    }
    while ((Busy(q) ? 0 : StateIs(q, 7)) == 0) {
        PushW(q, 0xA);
        for (;;) {
            if (!BusyA(q)) {
                break;
            }
            SoundStreamSlotKick();
        }
    }
    SemaHandleDelete_1c2150(&q->sema);
    h = GetSoundStreamTable_1bf7c0();
    sp4C = q->w4;
    SoundStreamCloseByHandle_1bf7d0(h, &sp4C);
    SoundStreamSlotInit_1be9f0(q);
}

}
