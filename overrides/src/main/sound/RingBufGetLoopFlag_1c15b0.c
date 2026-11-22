/* rg-override: replaces game/src/main/sound/RingBufGetLoopFlag_1c15b0.c sha256 5acf1bcbecbe25228537901b224b7c1ad1615ba3166942b8ae18580f2a29d228
 * why: C2 kernel boundary (emufinal av): semaphores / delays as rg_sync / rg_loop calls */
/* rgp:protos */
#define RGP_SELF_RingBufGetLoopFlag_1c15b0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */

struct Lock {
    volatile s32 *s;
};

typedef struct Obj001c15b0 {
    u8 pad0[0xC];
    s32 unkC;
    u8 pad10[0x28 - 0x10];
    u8 unk28;
} Obj001c15b0;

u8 RingBufGetLoopFlag_1c15b0(Obj001c15b0 *self)
{
    volatile s32 *t;
    s32 v;
    volatile struct Lock lk __attribute__((aligned(16)));
    u8 ret;

    t = (s32 *)((u8 *)self + 0xC);
    v = *t;
    lk.s = t;
    if (v > 0) {
        rg_sync_wait(*t);
    }
    ret = self->unk28;
    t = lk.s;
    if (*t > 0) {
        rg_sync_signal(*t);
    }
    return ret;
}
