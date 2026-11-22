/* rg-override: replaces game/src/main/thread/SemaHandleDelete_1c2150.c sha256 580ee2ff332688c385f8cc0f25cbab6326cc4ca5017fbddf15cffa169ddebd5c
 * why: C2 kernel boundary (emufinal lane kern): semaphore / VBlank / delay sites are rg_sync_* / rg_loop_* calls (tools/native/rg_sync_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_SemaHandleDelete_1c2150 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */

struct T1C2150 { s32 f0; };


void SemaHandleDelete_1c2150(struct T1C2150 *p)
{
    if (*(volatile s32 *)&p->f0 > 0) {
        rg_sync_delete(p->f0);
    }
    p->f0 = -1;
}
