/* rg-override: replaces game/src/main/sys/WaitVsyncCount_15de90.c sha256 9858a845bbc499572c41250676265f57ac26c50cf3d23ceae98324dcde4ddcef
 * why: native frame driver (docs/NATIVE-THREADS.md "Frame driver"): the frame wait of every
 *      game flow is a driver point; with RG_THREADS=native the driven steps (VBlank services)
 *      run at the top of each round, so right after the VBLANK_START wake and before the flow
 *      continues (the order the HLE gave the higher-priority service threads).  The vsync
 *      semaphore protocol itself is unchanged; other modes run the generated loop. */
/* rgp:protos */
#define RGP_SELF_WaitVsyncCount_15de90 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_loop.h" /* rg-override: C2 kernel boundary */
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */
#include "port/native_threads.h" /* rg-override */

/* Spin until D_004810C4 has advanced `b` past `a`, signalling the IOP each
   time round. */

extern s32 D_004810C4;
extern s32 D_004810C0;
extern s32 D_0047DF18;

void WaitVsyncCount_15de90(s32 a, s32 b)
{
    s32 t;
    int drv = rg_frame_native(); /* rg-override */

    if (drv) /* rg-override: a logic tick (main flow; paced mode reports them) */
        rg_frame_frame_wait();

    for (;;) {
        if (drv) /* rg-override: driver point */
            rg_frame_point();
        if (D_004810C4 - a >= b) {
            break;
        }
        t = rg_loop_mask();
        D_004810C0 = 1;
        if (t != 0) {
            rg_loop_unmask();
        }
        rg_sync_wait(D_0047DF18);
    }
}
