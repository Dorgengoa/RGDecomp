/* rg-override: replaces game/src/main/sound/RingBufReset_1c1810.c sha256 742ecae7e846cb960f76a1676dadc13b10a2a57501b00de51aed87db600f7a26
 * why: C2 kernel boundary (emufinal av): semaphores / delays as rg_sync / rg_loop calls */
/* rgp:protos */
#define RGP_SELF_RingBufReset_1c1810 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */

struct Lock {
    volatile s32 *s;
};

void RingBufReset_1c1810(void *arg0) {
    volatile s32 *t;
    s32 v;
    volatile struct Lock lk __attribute__((aligned(16)));

    *(s32 *)((u8 *)arg0 + 0x10) = 0;
    *(s32 *)((u8 *)arg0 + 0x14) = 0;
    *(u8 *)((u8 *)arg0 + 0x18) = 1;
    *(u8 *)((u8 *)arg0 + 0x1A) = 0;
    *(u8 *)((u8 *)arg0 + 0x19) = 0;
    *(s32 *)((u8 *)arg0 + 0x20) = 0;
    *(s32 *)((u8 *)arg0 + 0x1C) = 0;
    t = (s32 *)((u8 *)arg0 + 0xC);
    v = *t;
    lk.s = t;
    if (v > 0) {
        rg_sync_wait(*t);
    }
    *(s32 *)((u8 *)arg0 + 0x24) = 0;
    t = lk.s;
    if (*t > 0) {
        rg_sync_signal(*t);
    }
}
