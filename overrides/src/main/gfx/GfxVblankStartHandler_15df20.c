/* rg-override: replaces game/src/main/gfx/GfxVblankStartHandler_15df20.c sha256 f156c5fdee6227b18c353915abb05afc2985b8e68f9aca23e1c7def11df41980
 * why: the snapshot C (d784320c de-asm) declares the handler and the callback D_004810D0 with no
 * argument; retail passes $a0 (the INTC cause) through to the callback (jalr). Kept from the
 * retail-listing port: the field parity (was the GS CSR read; now nr_vsync_field, no register), handler-context calls
 * as C2 (port/rg_loop.h, port/rg_sync.h), `ei` = rg_loop_unmask() */
#include "types.h"
#include "port/rg_loop.h" /* rg-override: C2 kernel boundary */
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */

/* VBLANK_START handler, installed by GfxSysInit_15dd20 (C2 rg_loop_call_vblank; retail: sceGsSyncVCallback_109b18),
 * called as fn(cause) once per VBlank start.  gp = 0x485170:
 *   D_004810D4 (gp-0x409C)  busy flag, 1 while the handler runs
 *   D_004810D0 (gp-0x40A0)  optional per-vblank callback (SetVblankCallback_15df10)
 *   D_004810C8 (gp-0x40A8)  1 = GS CSR.FIELD (bit 13) is 0
 *   D_004810C4 (gp-0x40AC)  vblank counter (GetVsyncCount_15df00), wraps to 0 instead of negative
 *   D_004810C0 (gp-0x40B0)  "signal on next vblank" request (WaitVsyncCount_15de90)
 *   D_0047DF18 (gp-0x7258)  its semaphore */
extern s32 D_004810C0;
extern s32 D_004810C4;
extern s32 D_004810C8;
extern s32 D_004810D0;
extern s32 D_004810D4;
extern s32 D_0047DF18;

extern int nr_vsync_field(void);   /* src/native/render/nr_target.h */

s32 GfxVblankStartHandler_15df20(s32 cause)
{
    s32 cb;
    s32 n;

    D_004810D4 = 1;
    /* ld CSR; dsrl 13; andi 1; sltu; xori 1 */
    /* [port] (tgt4; emufinal) the field parity as a call, no CSR word */
    D_004810C8 = nr_vsync_field() == 0;
    cb = D_004810D0;
    if (cb != 0)
        ((void (*)(s32))(unsigned long)(u32)cb)(cause); /* jalr $2, $a0 still = cause */
    n = D_004810C4 + 1;
    D_004810C4 = n;
    if (n < 0)
        D_004810C4 = 0;
    D_004810D4 = 0; /* in the delay slot: cleared before the signal */
    if (D_004810C0 != 0) {
        rg_sync_signal(D_0047DF18);
        D_004810C0 = 0;
    }
    rg_loop_unmask(); /* sync; ei */
    return 0;
}
