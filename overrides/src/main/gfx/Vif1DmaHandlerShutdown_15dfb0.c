/* rg-override: replaces game/src/main/gfx/Vif1DmaHandlerShutdown_15dfb0.c sha256 4ed39e3ea24bb5ba61a991aaa13827a9ce77c8431740bc5bcd6470adc8484ccb
 * why: C2 kernel boundary (emufinal lane kern): semaphore / VBlank / delay sites are rg_sync_* / rg_loop_* calls (tools/native/rg_sync_rewrite.py) */
/* (emufinal lane flist) no libdma channel / environment calls: the frame list and GIF blocks are typed transfers (libdma_native.c)
 * (finish r2) no interrupt handler to remove or disable (Vif1DmaStart_15e070 installs none): a completion still pending
 * (the list started here, the deferred start) is called directly before its semaphore is waited on, where the posted
 * VIF1 interrupt ran it (the wait advanced the clock) */
/* rgp:protos */
#define RGP_SELF_Vif1DmaHandlerShutdown_15dfb0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */

#include "port/rg_loop.h"

extern s32 D_0047DF10;
extern s32 D_0047DF14;
extern s32 D_004810A8;
extern s32 D_004810AC;
extern s32 D_004810B0;
extern u8 D_004810B8;
extern s32 D_004810BC;

/* [port] (finish r2) the frame list's end of frame: the game's completion as a direct call */
static void vif1_done(void *a)
{
    (void)a;
    Vif1IntcHandler_15e170(5);
}

void Vif1DmaHandlerShutdown_15dfb0(void) {
    volatile s32 sp1C;

    if ((D_004810B8 != 0) && (D_004810BC != 0)) {
        Vif1DmaStart_15e070(D_004810BC);
        D_004810BC = 0;
    }
    sp1C = D_0047DF10;
    rg_sync_wait(D_0047DF10);
    if (D_004810AC == 0) {
        rg_sync_signal(sp1C);
        return;
    }
    if (D_0047DF14 >= 0) {
        if (D_004810B0 == 0)   /* [port] (finish r2) started, not completed yet */
            rg_loop_complete(RG_COMPLETE_FRAME, vif1_done, 0);
        rg_sync_wait(D_0047DF14);
        rg_sync_delete(D_0047DF14);
        D_004810A8 = -1;
        D_0047DF14 = -1;
    }
    D_004810AC = 0;
    rg_sync_signal(sp1C);
}
