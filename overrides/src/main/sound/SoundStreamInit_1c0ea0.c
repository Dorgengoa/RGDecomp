/* rg-override: replaces game/src/main/sound/SoundStreamInit_1c0ea0.c sha256 51f094bfa06530c8d853e7d0fb19d0ba1e81adc5d3d2fec101773f1799fedfde
 * why: C2 kernel boundary (emufinal av): semaphores / delays as rg_sync / rg_loop calls */
/* rgp:protos */
#define RGP_SELF_SoundStreamInit_1c0ea0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */
#include "port/rg_loop.h" /* rg-override: C2 task (emufinal fix r2) */

typedef struct {
    u8 pad0[0x38];
    s32 unk38;
    s32 unk3C;
    s32 unk40;
    u8 unk44;
    u8 pad48[0x64 - 0x48];
    s8 *unk64;
} Obj001C0EA0;

typedef struct {
    s32 status;
    void *func;
    s32 stack;
    s32 stack_size;
    s32 gp_reg;
    s32 prio;
    s32 cur_prio;
    s32 attr;
    s32 option;
} ThreadParam001C0EA0;

typedef struct {
    s32 count;
    s32 max_count;
    s32 init_count;
    s32 wait_threads;
    s32 attr;
    s32 option;
} SemaParam001C0EA0;

/*rgp*/                /* extern */
extern s32 D_0047E220;
extern s32 D_00485170;
/*rgp*/

s32 SoundStreamInit_1c0ea0(Obj001C0EA0 *arg0, s8 *arg1, u32 arg2) {
    ThreadParam001C0EA0 sp90 __attribute__((aligned(16)));
    SemaParam001C0EA0 sp70 __attribute__((aligned(16)));
    SemaParam001C0EA0 sp50 __attribute__((aligned(16)));
    s32 temp_16;
    s32 temp_2;
    s32 temp_5;

    if (arg2 < 0x2B00U) {
        return 0;
    }
    arg0->unk64 = arg1;
    *arg1 = 0;
    temp_16 = ((s32)(arg1 + 0x100) + 0x3F) & ~0x3F;
    sp90.stack_size = 0x1000;
    sp90.gp_reg = (s32) &D_00485170;
    sp90.stack = temp_16;
    sp90.func = SoundStreamThreadMain_1c1050;
    sp90.prio = D_0047E220;
    temp_2 = rg_task_create("SoundStreamThreadMain_1c1050", (void (*)(void *))SoundStreamThreadMain_1c1050, arg0, sp90.prio); /* rg-override: C2 task (emufinal fix r2) */
    arg0->unk38 = temp_2;
    if (temp_2 < 0) {
        return 0;
    }
    temp_5 = ((s32)((s8 *)temp_16 + 0x1000) + 0x3F) & ~0x3F;
    RingBufInit_1c1710((u8 *) arg0 + 4, temp_5, ((s32) arg1 + (s32) arg2) - temp_5);
    if (arg0->unk40 <= 0) {
        sp70.init_count = 1;
        sp70.max_count = 1;
        sp70.option = 0;
        arg0->unk40 = rg_sync_create(sp70.init_count, sp70.max_count, "SoundStreamInit_1c0ea0");
    }
    if (arg0->unk3C <= 0) {
        sp50.max_count = 1;
        sp50.init_count = 0;
        sp50.option = 0;
        arg0->unk3C = rg_sync_create(sp50.init_count, sp50.max_count, "SoundStreamInit_1c0ea0");
    }
    rg_task_start(arg0->unk38); /* rg-override: C2 task (emufinal fix r2) */
    arg0->unk44 = 0;
    return 1;
}
