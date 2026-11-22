/* rg-override: replaces game/src/main/sound/RingBufClearLoop_1c1610.c sha256 fa79936ddb49d1ed7b86580fc6070263dac701acc12df020c2e9826691015df9
 * why: C2 kernel boundary (emufinal av): semaphores / delays as rg_sync / rg_loop calls */
/* rgp:protos */
#define RGP_SELF_RingBufClearLoop_1c1610 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */

struct Lock {
    volatile s32 *s;
};

void RingBufClearLoop_1c1610(void *arg0) {
    volatile s32 *t;
    s32 v;
    volatile struct Lock lk __attribute__((aligned(16)));

    t = (s32 *)((u8 *)arg0 + 0xC);
    v = *t;
    lk.s = t;
    if (v > 0) {
        rg_sync_wait(*t);
    }
    *(u8 *)((u8 *)arg0 + 0x28) = 0;
    *(s32 *)((u8 *)arg0 + 0x2C) = 0;
    *(s32 *)((u8 *)arg0 + 0x30) = 0;
    t = lk.s;
    if (*t > 0) {
        rg_sync_signal(*t);
    }
}
