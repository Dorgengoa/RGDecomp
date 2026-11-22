/* rg-override: replaces game/src/main/sound/RingBufSetLoop_1c1670.c sha256 26f93e4a29175e2e1ef398221db26f55569491e9104e197cd119849ac5560fbe
 * why: C2 kernel boundary (emufinal av): semaphores / delays as rg_sync / rg_loop calls */
/* rgp:protos */
#define RGP_SELF_RingBufSetLoop_1c1670 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */
#pragma divbyzerocheck on


void RingBufSetLoop_1c1670(void *self, u32 v)
{
    u8 *p = (u8 *)self;
    volatile struct Lock { volatile s32 *s; } lk;
    volatile s32 *t;
    s32 n;

    t = (volatile s32 *)(p + 0xC);
    n = *t;
    lk.s = t;
    if (n > 0) {
        rg_sync_wait(*t);
    }
    *(u8 *)(p + 0x28) = 1;
    *(u32 *)(p + 0x2C) = *(u32 *)(p + 0x0) * (v / *(u32 *)(p + 0x0));
    *(u32 *)(p + 0x30) = v % *(u32 *)(p + 0x0);
    t = lk.s;
    if (*t > 0) {
        rg_sync_signal(*t);
    }
}
