/* rg-override: replaces game/src/main/sys/SysTickThreadStart_1c3470.c sha256 27b6e063b5e6de3f3dbe874dc79c15c63c2273fb86523b04beadc3513fe3be0b
 * why: C2 kernel boundary: the tick thread is a C2 task (rg_task_create / rg_task_start); its body is a step of
 *      the loop (SysTickThreadMain_1c33f0.c registers it).  (emurt kern) the oracle twin's RG_THREADS=service
 *      registration is the oracle library's (src/native/threads/rg_frame.c), not this function's */
/* rgp:protos */
#define RGP_SELF_SysTickThreadStart_1c3470 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */
#include "port/rg_loop.h" /* rg-override: C2 kernel boundary */

/* Sema/ThreadParam layout matches sibling src/ax8/CdDiskWatchInit_17ff70.c. */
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

typedef struct ThreadParam {
    s32 m00;
    void *entry;
    void *stack;
    s32 stackSize;
    void *gp;
    void *arg;
    s32 pad18;
    s32 pad1C;
    s32 pad20;
    s32 pad24;
    s32 pad28;
    s32 pad2C;
} ThreadParam;

extern s32 D_0047DF30;
extern s32 D_0047E248;
extern s32 D_0047E24C;
extern u8 D_00485170;
extern u8 D_004A3F80[];
/*rgp*/

void SysTickThreadStart_1c3470(void)
{
    Sema sp __attribute__((aligned(16)));
    ThreadParam tp __attribute__((aligned(16)));
    s32 tid;

    sp.m04 = 1;
    sp.m08 = 0;
    sp.m14 = 0;
    D_0047E248 = rg_sync_create(sp.m08, sp.m04, "SysTickThreadStart_1c3470");
    tp.pad20 = 0;
    tp.entry = (void *) SysTickThreadMain_1c33f0;
    tp.stack = D_004A3F80;
    tp.stackSize = 0x1000;
    tp.gp = &D_00485170;
    tp.arg = (void *) (D_0047DF30 - 2);
    tid = rg_task_create("SysTickThreadMain_1c33f0", (void (*)(void *))SysTickThreadMain_1c33f0, 0,
                         D_0047DF30 - 2); /* rg-override: C2 task (a driven step); = tp.arg, the priority */
    D_0047E24C = tid;
    rg_task_start(tid); /* rg-override */
}
