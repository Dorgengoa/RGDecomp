/* rg-override: replaces game/src/main/file/FileReqThreadInit_182af0.c sha256 4995a32e51c674c79cde70d5bd2e03baf62d62e62456ab98cd09e368356d284f
 * why: C2 kernel boundary (emufinal lane kern): semaphore / VBlank / delay sites are rg_sync_* / rg_loop_* calls (tools/native/rg_sync_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_FileReqThreadInit_182af0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */
#include "port/rg_loop.h" /* rg-override: C2 kernel boundary */

typedef struct {
    s32 status;
    void *func;
    void *stack;
    s32 stack_size;
    void *gp_reg;
    s32 initial_priority;
    s32 current_priority;
    u32 attr;
    u32 option;
} ThreadParam00182AF0;

typedef struct {
    s32 count;
    s32 max_count;
    s32 init_count;
    s32 wait_threads;
    u32 attr;
    u32 option;
} SemaParam00182AF0;

typedef struct {
    u8 pad0[0x120];
    s32 unk120;
    u8 pad124[4];
} Slot00182AF0;

/*rgp*/
extern s32 D_0047E01C;
extern s32 D_0047E020;
extern s32 D_0047E024;
extern s32 D_004811E8;
extern s32 D_004811EC;
extern s32 D_004811F0;
extern s32 D_004811F4;
extern s32 D_004811F8;
extern s32 D_004811FC;
extern s32 D_00481200;
extern s32 D_00481204;
extern u8 D_00485170;
extern Slot00182AF0 D_00495FD0[0x20];
extern u8 D_00498500[0x400];

s32 FileReqThreadInit_182af0(s32 arg0)
{
    SemaParam00182AF0 sp __attribute__((aligned(16)));
    ThreadParam00182AF0 tp __attribute__((aligned(16)));
    s32 i;

    if (D_004811F4 != 0) {
        return 0;
    }
    for (i = 0; i < 0x20; i++) {
        D_00495FD0[i].unk120 = 0;
    }
    D_004811EC = -1;
    D_004811F0 = 0;
    sp.max_count = 1;
    D_004811E8 = 0;
    sp.init_count = 0;
    sp.option = 0;
    D_0047E020 = rg_sync_create(sp.init_count, sp.max_count, "FileReqThreadInit_182af0");
    if (D_0047E020 < 0) {
        return 0;
    }
    D_0047E024 = rg_sync_create(sp.init_count, sp.max_count, "FileReqThreadInit_182af0");
    if (D_0047E024 < 0) {
        rg_sync_delete(D_0047E020);
        return 0;
    }
    tp.stack_size = 0x2000;
    tp.initial_priority = arg0;
    tp.gp_reg = &D_00485170;
    tp.func = FileReqThread_182c30;
    tp.stack = D_00498500;
    D_00481200 = arg0;
    D_0047E01C = rg_task_create("FileReqThread_182c30", (void (*)(void *))FileReqThread_182c30, &D_0047E020,
                                tp.initial_priority); /* rg-override: C2 task (a driven step) */
    if (D_0047E01C < 0) {
        rg_sync_delete(D_0047E020);
        return 0;
    }
    D_00481204 = 0;
    D_004811F4 = 1;
    D_004811F8 = 1;
    D_004811FC = 0;
    D_004811E8 = 0;
    rg_task_start(D_0047E01C); /* rg-override */
    return 1;
}
