/* rg-override: replaces game/src/main/ui/MinimapEmitQuadTris_324e20.c sha256 9968a87970820d5645fe424d94995423d3ab56c0a0bcb2d194b786ba2f7952fb
 * why: emufinal lane ui2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_MinimapEmitQuadTris_324e20 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

/*rgp*/
/*rgp*/

void MinimapEmitQuadTris_324e20(s32 unused, void *h, f32 *v0, f32 *v1, f32 *v2, f32 *v3,
                  s32 ox, s32 oy, s32 u, s32 v, s32 du, s32 dv)
{
    rg2d_uv(h, u, v);
    rg2d_xyf(h, (f32)ox + v0[0], (f32)oy + v0[1], 0.0f);
    rg2d_uv(h, u + du, v);
    rg2d_xyf(h, (f32)ox + v1[0], (f32)oy + v1[1], 0.0f);
    rg2d_uv(h, u, v + dv);
    rg2d_xyf(h, (f32)ox + v2[0], (f32)oy + v2[1], 0.0f);
    rg2d_uv(h, u + du, v);
    rg2d_xyf(h, (f32)ox + v1[0], (f32)oy + v1[1], 0.0f);
    rg2d_uv(h, u, v + dv);
    rg2d_xyf(h, (f32)ox + v2[0], (f32)oy + v2[1], 0.0f);
    rg2d_uv(h, u + du, v + dv);
    rg2d_xyf(h, (f32)ox + v3[0], (f32)oy + v3[1], 0.0f);
}
