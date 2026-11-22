/* rg-override: replaces game/src/main/script/CfgVmRun_42fa20.c sha256 6067520e68f730143a925b998965d8cfeb67b226923025b1d32b83c1e1c1d044
 * why: C2 kernel boundary (emufinal lane kern): semaphore / VBlank / delay sites are rg_sync_* / rg_loop_* calls (tools/native/rg_sync_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_CfgVmRun_42fa20 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_loop.h" /* rg-override: C2 kernel boundary */

/*rgp*/

s32 CfgVmRun_42fa20(void *arg0) {
    s32 var_17;
    s32 ok;

    if ((*(s32 *)((u8 *)arg0 + 0) <= 0) || ((*(s32 *)((u8 *)arg0 + 0x408) == 0) || (*(s32 *)((u8 *)arg0 + 0x40C) <= 0))) return 0;
    *(s32 *)((u8 *)arg0 + 0x424) = 0;
    var_17 = 0;
    for (;;) {
        if (((((s32)CfgVmStep_42f6e0(arg0, 1)) != 0) ^ 1)) {
            break;
        }
        var_17 += 1;
        if (!(var_17 & 0xFF)) {
            rg_loop_wait_us(0xA);
        }
    }
    return 1;
}
