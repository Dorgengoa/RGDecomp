/* rg-override: replaces game/src/main/gfx/GfxSysInit_15dd20.c sha256 d800722e1bdc9c01da87086c19b8d45c45143d6174715ba050b0a1132c9a6f49
 * why: C2 kernel boundary (emufinal lane kern): semaphore / VBlank / delay sites are rg_sync_* / rg_loop_* calls (tools/native/rg_sync_rewrite.py) */
/* (emufinal lane flist) no libdma channel / environment calls: the frame list and GIF blocks are typed transfers (libdma_native.c)
 * (finish r2) the GS input reset is port/rg_disp.h rg_disp_paths_reset; the VBlank-start handler is a VBlank phase
 * call of the loop (C2 rg_loop_call_vblank, RG_VBLANK_START; was sceGsSyncVCallback = AddIntcHandler(2) + EnableIntc):
 * the handler still gets the cause (2) it got from the interrupt chain. */
/* rgp:hwaccess */ #include "port/hwaccess.h"
#line 1
/* rgp:protos */
#define RGP_SELF_GfxSysInit_15dd20 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_loop.h" /* rg-override: C2 kernel boundary */
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */

/* Graphics/DMA bring-up.  D_004918B0 and D_004955E0 are reached with %hi/%lo,
   so they are incomplete arrays; D_004810A4 and the D_0047DFxx / D_004810Cx
   flags are gp_rel scalars.  Stack locals go in REVERSE declaration order:
   env (sp+0x70), sp1 (sp+0x50), sp2 (sp+0x30). */

typedef struct DmaEnv {
    s32 m00;
    s16 m04;
    s16 m06;
    s32 m08;
    s32 m0C;
    s32 m10;
    s32 m14;
    s32 m18;
    s32 m1C;
} DmaEnv;

typedef struct Sema {
    s32 m00;
    s32 m04;
    s32 m08;
    s32 m0C;
    s32 m10;
    s32 m14;
    s32 m18;
    s32 m1C;
} Sema;

extern u8 D_004918B0[];
extern u8 D_004955E0[];
extern u8 *D_004810A4;
extern s32 D_0047DF10;
extern s32 D_0047DF14;
extern s32 D_0047DF18;
extern s32 D_004810C4;
extern s32 D_004810CC;
extern s32 D_004810D0;
extern s32 D_004810D4;

#include "port/rg_disp.h"   /* [port] (finish r2) */
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/

/* [port] (finish r2) the VBlank-start phase: the game's handler with the INTC cause it was installed for */
static void gfx_vblank_start(void *a)
{
    (void)a;
    ((s32 (*)(s32))GfxVblankStartHandler_15df20)(2);   /* (the definition takes the cause; game_protos.h declares it (void)) */
}

void GfxSysInit_15dd20(void *arg)
{
    Sema sp1 __attribute__((aligned(16)));
    Sema sp2 __attribute__((aligned(16)));
    s32 t;

    t = rg_loop_mask();
    rg_disp_paths_reset();
    rg_logic_t0_set_mode(0x83);
    if (t != 0) {
        rg_loop_unmask();
    }
    D_004810A4 = D_004918B0;
    DrawCtxInit_145a10(D_004918B0);
    *(u8 **)(D_004810A4 + 0x3BA0) = D_004955E0;
    GfxSetVideoMode_1451f0(D_004810A4, arg);
    DrawCtxNameTableResetMaybe_1459d0(D_004810A4);
    DrawCtxCameraRecInit_143190(D_004810A4);
    sp1.m04 = 1;
    sp1.m08 = 0;
    sp1.m14 = 0;
    D_0047DF18 = rg_sync_create(sp1.m08, sp1.m04, "GfxSysInit_15dd20");
    D_0047DF14 = -1;
    D_004810C4 = 0;
    D_004810CC = 0;
    rg_loop_call_vblank(gfx_vblank_start, 0, RG_VBLANK_START);   /* [port] (finish r2) */
    sp2.m08 = 1;
    sp2.m04 = 1;
    D_004810D0 = 0;
    D_004810D4 = 0;
    sp2.m14 = 0;
    D_0047DF10 = rg_sync_create(sp2.m08, sp2.m04, "GfxSysInit_15dd20");
    Vif0SendInitPacketMaybe_13bcc0();
}
