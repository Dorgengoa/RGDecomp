/* rg-override: replaces game/src/main/effect/StaticEffectLoadWait_2f5180.c sha256 eae54fc8755a0184a1de08d08d4f75e0b5c087a39feba6cebeaeda614af943a6
 * why: C2 kernel boundary (emufinal lane kern): semaphore / VBlank / delay sites are rg_sync_* / rg_loop_* calls (tools/native/rg_sync_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_StaticEffectLoadWait_2f5180 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_loop.h" /* rg-override: C2 kernel boundary */

/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/

void StaticEffectLoadWait_2f5180(void) {
    s32 t4;
    s32 t16;

    t4 = *((s16 *)SysGetModeMsg_1c39b0());
    if (t4 == 6 || t4 == 2) return;
        StaticEffectLoad_2014a0();
        t16 = ((s32)GetLoaderMgr_1f59d0());
        for (;;) {
            LoaderTickGlobal_2f74c0();
            EffectMgrLoadPollGlobal_2d8880();
            if (LoaderCountQueued_1cd620(t16) <= 0) {
                break;
            }
            rg_loop_wait_us(0xA);
        }
}
