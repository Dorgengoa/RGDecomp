/* rg-override: replaces game/src/main/sound/SoundVblankIntrHandler_1bd6f0.c sha256 4a06d5e0ffca4b73b06666336447dd5eb30cfdb855208e17f8fb5e5eae47e41f
 * why: C2 kernel boundary (emufinal av): semaphores / delays as rg_sync / rg_loop calls */
/* rgp:protos */
#define RGP_SELF_SoundVblankIntrHandler_1bd6f0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */

extern s32 D_00481504;
extern s32 D_00481508;
extern s32 D_0047E214;

s32 SoundVblankIntrHandler_1bd6f0(void)
{
    if (D_00481504 == 0) {
        D_00481504 = 1;
        if (rg_sync_poll(D_0047E214) < 0) {
            rg_sync_signal(D_0047E214);
        }
        D_00481504 = 0;
    }
    D_00481508++;
    return 0;
}
