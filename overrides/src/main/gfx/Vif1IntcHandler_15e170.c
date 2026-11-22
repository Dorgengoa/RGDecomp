/* rg-override: replaces game/src/main/gfx/Vif1IntcHandler_15e170.c sha256 dfc971996a20c81b1aada37dd3a21e2163f901c5be2e47709d9747909afbbf8e
 * why: (emufinal lane flist, CENSUS R12) no VIF1_FBRST stall cancel after the end-of-frame completion: nothing
 * stalls natively (the register model is gone); otherwise the game file unchanged.
 * (finish r2) no longer an interrupt handler: the game's end-of-frame completion, called directly (C2 rg_loop_complete,
 * GfxEndFrame_141c20 / Vif1DmaHandlerShutdown_15dfb0) with cause 5; no ExitHandler. */
/* rgp:hwaccess */ #include "port/hwaccess.h"
#line 1
/* rgp:protos */
#define RGP_SELF_Vif1IntcHandler_15e170 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */

extern s32 D_0047DF14;
extern s32 D_004810B0;
extern s32 D_004810B4;

s32 Vif1IntcHandler_15e170(s32 cause)
{
    if (cause == 5) {
        if (D_0047DF14 >= 0) {
            D_004810B4 = ((s32)rg_logic_t0_count());
            rg_sync_signal(D_0047DF14);
        }
        D_004810B0++;
    }
    return 0;
}
