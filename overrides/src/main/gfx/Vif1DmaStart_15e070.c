/* rg-override: replaces game/src/main/gfx/Vif1DmaStart_15e070.c sha256 df9f0f794594f3ef1b3b832c877fac53fa6438aadfc4dd516fc23080265839b0
 * why: (emufinal lane flist, CENSUS R1) the frame list's send is a call of the renderer (rg_fl_send, port/rg_fl.h):
 * no DMA channel object, transfer bit or cache flush.  (emufinal finish r2) no interrupt handler: the end of frame the list
 * carried is rg_fl_send's result, and the game's completion (Vif1IntcHandler_15e170) is called directly (C2
 * rg_loop_complete) by GfxEndFrame_141c20 after its T0 reset, where the posted VIF1 interrupt used to run it (the next
 * advance of the logic clock).  D_004810B0 = -1 marks a list that carried none (no completion, as before). */
/* rgp:protos */
#define RGP_SELF_Vif1DmaStart_15e070 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */

#include "port/rg_fl.h"   /* [port] (emufinal) rg_fl_send */
extern s32 D_0047DF10;
extern s32 D_0047DF14;
extern s32 D_004810A8;
extern s32 D_004810AC;
extern s32 D_004810B0;
extern u8 D_004810B8;
extern s32 D_004810BC;
/*rgp*/

void Vif1DmaStart_15e070(s32 arg0)
{
    volatile s32 sp4C;
    s32 sp30[6] __attribute__((aligned(16)));

    sp4C = D_0047DF10;
    rg_sync_wait(D_0047DF10);
    if (D_004810B8 != 0 && D_004810BC == 0) {
        D_004810BC = arg0;
        rg_sync_signal(sp4C);
        return;
    }
    if (D_004810AC != 0) {
        rg_sync_signal(sp4C);
        return;
    }
    D_004810B0 = 0;
    if (!rg_fl_send((u32)arg0))   /* [port] (emufinal) the frame list to the renderer (was: channel 1, CHCR.TTE, FlushCache, sceDmaSend) */
        D_004810B0 = -1;          /* [port] (finish r2) no end of frame: nothing to complete */
    sp30[1] = 1;
    sp30[2] = 0;
    sp30[5] = 0;
    D_0047DF14 = rg_sync_create(sp30[2], sp30[1], "Vif1DmaStart_15e070");
    D_004810AC = 1;
    /* [port] (finish r2) no AddIntcHandler(5) / EnableIntc(5): the completion is a direct call (D_004810A8 keeps no id) */
    rg_sync_signal(sp4C);
}
