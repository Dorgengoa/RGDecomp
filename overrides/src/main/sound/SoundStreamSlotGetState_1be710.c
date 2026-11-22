/* rg-override: replaces game/src/main/sound/SoundStreamSlotGetState_1be710.c sha256 d45aea8c6b8c9db182adec918651eda262952d0f3fe8e42c3c7566959f194712
 * why: C2 kernel boundary (emufinal av): semaphores / delays as rg_sync / rg_loop calls */
/* rgp:protos */
#define RGP_SELF_SoundStreamSlotGetState_1be710 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */


#define RET(k) { t = lk.s; if (*t > 0) rg_sync_signal(*t); return k; }

s32 SoundStreamSlotGetState_1be710(u8 *arg0) {
    volatile struct Lock { volatile s32 *s; } lk;
    volatile s32 *t;
    s32 n;

    t = (volatile s32 *)(arg0 + 0xC);
    n = *t;
    lk.s = t;
    if (n > 0) {
        rg_sync_wait(*t);
    }
    if (*(u8 *)(arg0 + 0x4D) != 0) {
        RET(-1);
    }
    switch (*(s8 *)(arg0 + 0x4C)) {
    case -1:
        RET(-2);
    case 0:
        RET(0);
    case 1:
    case 2:
    case 3:
        RET(-1);
    case 4:
        RET(1);
    case 5:
        RET(2);
    case 7:
        RET(4);
    default:
        RET(-2);
    }
}
