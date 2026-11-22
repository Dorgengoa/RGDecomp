/* rg-override: replaces game/src/main/pad/PadPortOpen_184ed0.c sha256 7d61f89b435ab297339e721d101b692fdc84df316bead5f4e7e0501aa59f95c9
 * why: the port opens on the game pad record (include/port/rg_pad.h, lane emurt dev); the two
 *      field waits after a successful open stay (the game's own pacing: the record reports the
 *      controller from the next field latch on). */
#include "port/rg_pad.h"
/* rgp:protos */
#define RGP_SELF_PadPortOpen_184ed0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */
#include "port/rg_loop.h" /* rg-override: C2 kernel boundary */
/* if/else with the error arm laid out LAST: both guards branch away to the
   shared -1 block, so it is an && with an else, not two early returns. */
extern s32 D_0047E03C;
/*rgp*/
void PadPortOpen_184ed0(u8 *p, s32 port, s32 slot, void *addr)
{
    s32 r;
    PadStateInit_184f90(p);
    *(s32 *)(p + 0xB4) = port;
    *(s32 *)(p + 0xB8) = slot;
    if (slot >= 0 && *(s32 *)(p + 0xB4) >= 0) {
        rg_sync_wait(D_0047E03C);
        r = rg_gamepad_open(*(s32 *)(p + 0xB4));
        rg_sync_signal(D_0047E03C);
        if (r == 1) {
            rg_loop_wait_fields(1);
            rg_loop_wait_fields(1);
        }
    } else {
        *(s32 *)(p + 0xB4) = -1;
        *(s32 *)(p + 0xB8) = -1;
    }
}
