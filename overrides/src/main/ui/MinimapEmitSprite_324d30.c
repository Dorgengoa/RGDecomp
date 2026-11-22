/* rg-override: replaces game/src/main/ui/MinimapEmitSprite_324d30.c sha256 685403b364a241c8a39ea60bf130add1f1c79599ff14ecd73d8712206197c2a6
 * why: emufinal lane ui2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_MinimapEmitSprite_324d30 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

/*rgp*/
/*rgp*/

void MinimapEmitSprite_324d30(s32 a0, void *obj, f32 *p, f32 *q, s32 dx, s32 dy,
                  s32 x, s32 y, s32 ox, s32 oy)
{
    rg2d_uv(obj, x, y);
    rg2d_xyf(obj, (f32)dx + p[0], (f32)dy + p[1], 0.0f);
    rg2d_uv(obj, x + ox, y + oy);
    rg2d_xyf(obj, (f32)dx + q[0], (f32)dy + q[1], 0.0f);
}
