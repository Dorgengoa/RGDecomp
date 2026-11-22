/* rg-override: replaces game/src/main/file/CdDiskWatchWakeIsr_17ff10.c sha256 c1076bba04704e7c1849eb9bcbce0f64109f526ddd4a6e12e0fe22f5fa15bd39
 * why: C2 kernel boundary (emufinal lane kern): semaphore / VBlank / delay sites are rg_sync_* / rg_loop_* calls (tools/native/rg_sync_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_CdDiskWatchWakeIsr_17ff10 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */


/* Decoded by the pass-11 symbolic executor (build/w1_gen11.py):
   stores in listing order, return value read off $v0 at the jr,
   field types by ACCESS WIDTH.  The BUILD arbitrates -- this unit
   is here because its bytes are retail's bytes. */

extern s32 D_0047E038;
extern s32 D_00481218;
extern s32 D_0048121C;
extern s32 D_00481228;

void CdDiskWatchWakeIsr_17ff10(void)
{
    s32 r1;
    s32 rv3;
    s32 r2;

    if (D_00481218 != 0) {
        if (D_0048121C != 0 && D_0047E038 >= 0 && D_00481228 == 0) {
            r1 = rg_sync_poll(D_0047E038);
            rv3 = r1;
            if (r1 < 0) {
                r2 = (rg_sync_signal(D_0047E038), (D_0047E038));
                rv3 = r2;
            }
            return;
        }
        return;
    }
}
