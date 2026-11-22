/* rg-override: replaces game/src/main/gs/GsClearDoubleBuffers_15e600.c sha256 f5c8794ba9746ed58bac0109a08c9a494e89ba5d1c38f6311dc71fa5facc0567
 * why: C2 kernel boundary (emufinal lane kern): semaphore / VBlank / delay sites are rg_sync_* / rg_loop_* calls (tools/native/rg_sync_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_GsClearDoubleBuffers_15e600 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_loop.h" /* rg-override: C2 kernel boundary */

#include "port/rg_disp.h"   /* [port] (emufinal lane flist, finish r2) the draw environments through port/rg_disp.h */

void GsClearDoubleBuffers_15e600(void)
{
    u8 db[0x230] __attribute__((aligned(16)));

    rg_disp_dbuff_defaults(db, 0, 0x280, 0x1C0, 2, 0x31, 1);
    rg_loop_wait_fields(1);
    rg_draw_env(db + 0x50);
    rg_gs_drain();
    rg_draw_env(db + 0x140);
    rg_gs_drain();
}
