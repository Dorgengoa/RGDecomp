/* rg-override: replaces game/src/main/sys/SysTickThreadSignalIsr_1c34f0.c sha256 ebf2a63bf0d1365f5112a7161cba7cc9fd238d30eea812324a002a3aca8d7d6d
 * why: C2 kernel boundary (emufinal lane kern): semaphore / VBlank / delay sites are rg_sync_* / rg_loop_* calls (tools/native/rg_sync_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_SysTickThreadSignalIsr_1c34f0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */


/* Decoded by the pass-11 symbolic executor (build/w1_gen11.py):
   stores in listing order, return value read off $v0 at the jr,
   field types by ACCESS WIDTH.  The BUILD arbitrates -- this unit
   is here because its bytes are retail's bytes. */

extern s32 D_0047E248;
extern s32 D_0047E250;

void SysTickThreadSignalIsr_1c34f0(void)
{
    s32 t0;
    s32 t1;

    t0 = D_0047E250;
    if (t0 != 0) {
        t1 = D_0047E248;
        rg_sync_signal(t1);
        D_0047E250 = 0;
        return;
    }
}
