/* rg-override: replaces game/src/main/thread/SemaHandleCreate_1c2190.c sha256 432990e09cc57f0fdbc074ccc1af839fbbf8fb0c77755935f6382edcb96e2da4
 * why: C2 kernel boundary (emufinal lane kern): semaphore / VBlank / delay sites are rg_sync_* / rg_loop_* calls (tools/native/rg_sync_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_SemaHandleCreate_1c2190 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */

struct Sema1C2190 { s32 f00; s32 f04; s32 f08; s32 f0C; s32 f10; s32 f14; };
struct T1C2190 { s32 f00; };


void SemaHandleCreate_1c2190(struct T1C2190 *p)
{
    struct Sema1C2190 s __attribute__((aligned(16)));

    if (p->f00 > 0) return;
    s.f08 = 1;
    s.f04 = 1;
    s.f14 = 0;
    p->f00 = rg_sync_create(s.f08, s.f04, "SemaHandleCreate_1c2190");
}
