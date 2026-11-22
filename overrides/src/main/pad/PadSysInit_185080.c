/* rg-override: replaces game/src/main/pad/PadSysInit_185080.c sha256 5bb8413cd0afa2580f197a95b4be7c9c87cc8d0673bf5b45372a84e84c25e51c
 * why: the pad starts on the game pad record (include/port/rg_pad.h, lane emurt dev): every port
 *      closed; the game's pad lock is a C2 sync object. */
#include "port/rg_pad.h"
/* rgp:protos */
#define RGP_SELF_PadSysInit_185080 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */
typedef struct ee_sema {
    s32 count;                /* +0x0 */
    s32 max_count;            /* +0x4 */
    s32 init_count;           /* +0x8 */
    s32 wait_threads;         /* +0xC */
    s32 attr;                 /* +0x10 */
    s32 option;               /* +0x14 */
} ee_sema;
extern s32 D_0047E03C;
void PadSysInit_185080(void)
{
    ee_sema sema __attribute__((aligned(16)));
    s32 id;
    sema.init_count = 1;
    sema.max_count = 1;
    sema.option = 0;
    id = rg_sync_create(sema.init_count, sema.max_count, "PadSysInit_185080");
    D_0047E03C = id;
    if (id >= 0) {
        rg_gamepad_init();
    }
}
