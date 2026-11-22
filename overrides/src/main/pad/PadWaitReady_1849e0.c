/* rg-override: replaces game/src/main/pad/PadWaitReady_1849e0.c sha256 8262afd64f9eca0ed82e83cdaedb513cabdd2eff4eef8f472f5d9a172dab3e2e
 * why: the pad state is the game pad record (include/port/rg_pad.h, lane emurt dev): the wait
 *      gives up when the open, reported port has no controller (the game's link value 0). */
#include "port/rg_pad.h"
/* rgp:protos */
#define RGP_SELF_PadWaitReady_1849e0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_loop.h" /* rg-override: C2 kernel boundary */
/* Same materialised-boolean guard as FileReqThreadShutdown_182a50. */
/*rgp*/
void PadWaitReady_1849e0(u8 *p)
{
    const rg_gamepad *g;
    rg_loop_wait_fields(1);
    while ((s32)!(PadUpdateConnection_184a50(p + 4, *(s32 *)(p + 0xB4), *(s32 *)(p + 0xB8),
                               *(s32 *)(p + 0xBC)) > 0) != 0) {
        rg_loop_wait_fields(1);
        g = rg_gamepad_port(*(s32 *)(p + 0xB4));
        if (g && g->open && !g->fresh && !g->connected) {
            break;
        }
    }
}
