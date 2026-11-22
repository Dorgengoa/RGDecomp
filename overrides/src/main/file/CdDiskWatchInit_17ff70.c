/* rg-override: replaces game/src/main/file/CdDiskWatchInit_17ff70.c sha256 0f1f4634706428d92c07ea4ab48936b13aebd582bf83d79d29411ff4f93825ee
 * why: native files (docs/NATIVE-FS.md, PLAN.md D9): no libcdvd power-off callback (the PS2
 *      power button; host shutdown does not go through it); the watch thread is unchanged. */
/* rgp:protos */
#define RGP_SELF_CdDiskWatchInit_17ff70 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */
#include "port/rg_loop.h" /* rg-override: C2 kernel boundary */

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

extern s32 D_00481218;
extern s32 D_00481220;
extern s32 D_00481224;
extern s32 D_00481228;
extern s32 D_0047E038;
extern s32 D_0047E034;
extern u8 D_0049C100[0x800];
extern s32 D_00485170;

/*rgp*/
/*rgp*/


s32 CdDiskWatchInit_17ff70(void *a0)
{
    Sema sp __attribute__((aligned(16)));
    ThreadParam tp __attribute__((aligned(16)));
    s32 sid;
    s32 tid;

    if (D_00481218 != 0) {
        return 0;
    }
    sp.m04 = 1;
    sp.m08 = 0;
    sp.m14 = 0;
    sid = rg_sync_create(sp.m08, sp.m04, "CdDiskWatchInit_17ff70");
    D_0047E038 = sid;
    if (sid < 0) {
        return 0;
    }
    tp.stackSize = 0x800;
    tp.arg = a0;
    tp.gp = &D_00485170;
    tp.entry = (void *)CdDiskWatchThread_17fdc0;
    tp.stack = D_0049C100;
    tid = rg_task_create("CdDiskWatchThread_17fdc0", (void (*)(void *))CdDiskWatchThread_17fdc0, 0,
                         (s32)(intptr_t)tp.arg); /* rg-override: C2 task (a driven step); tp.arg = the priority */
    D_0047E034 = tid;
    if (tid < 0) {
        rg_sync_delete(D_0047E038);
        return 0;
    }
    D_00481220 = 0;
    D_00481218 = 1;
    D_00481224 = 0;
    D_00481228 = 0;
    rg_task_start(tid); /* rg-override */
    /* rg-override: was sceCdPOffCallback_129690((void *)CdDiskWatchPowerOffCb_180050, 0); */
    return 1;
}
