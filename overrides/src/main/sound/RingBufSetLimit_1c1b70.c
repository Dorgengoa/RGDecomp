/* rg-override: replaces game/src/main/sound/RingBufSetLimit_1c1b70.c sha256 1be60754ce2c18a8f6ab960a6b0a179b0bfc9624a648b2570090efda70fc401a
 * why: C2 kernel boundary (emufinal av): semaphores / delays as rg_sync / rg_loop calls */
/* rgp:protos */
#define RGP_SELF_RingBufSetLimit_1c1b70 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */

struct Lock {
    volatile s32 *s;
};

void RingBufSetLimit_1c1b70(void *self, s32 v_)
{
    volatile s32 *t;
    s32 v;
    volatile struct Lock lk __attribute__((aligned(16)));

    t = (s32 *)((u8 *)self + 0xC);
    v = *t;
    lk.s = t;
    if (v > 0) {
        rg_sync_wait(*t);
    }
    *(s32 *)((u8 *)self + 0x24) = v_;
    t = lk.s;
    if (*t > 0) {
        rg_sync_signal(*t);
    }
}
