/* rg-override: replaces game/src/main/gfx/DrawBillboard32_2783c0.c sha256 140e157733c9e239b29e38cde9f256d9ef9a44b133329aa7d38e4e0ca6c596ef
 * why: emufinal lane fx2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_DrawBillboard32_2783c0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

/* Four stack quads: the LAST-declared local takes the LOWEST address, so
   v0=0xA0, v1=0x90, v2=0x80, v3=0x70.  The two "= 1" stores are hoisted
   constants; source order is v2 then v1. */

typedef struct Quad {
    s32 x;
    s32 y;
    s32 z;
    s32 w;
} Quad;

/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/

void DrawBillboard32_2783c0(s32 a0, s32 a1, s16 *a2, f32 x, f32 y, f32 z, f32 w)
{
    Quad v0 __attribute__((aligned(16)));
    Quad v1 __attribute__((aligned(16)));
    Quad v2 __attribute__((aligned(16)));
    Quad v3 __attribute__((aligned(16)));
    void *p;
    void *h;

    p = GetDrawCtx_15de80();
    if (a2 != 0) {
        DrawListAddTexLoad_1418c0(p, *a2, 1.0f);
    }
    h = DrawListBeginPrim_141b00(p);
    rg2d_blend_on(h, 1);
    rg2d_blend_mode(h, 1);
    rg2d_atest_on(h, 1);
    rg2d_atest(h, 6, 0x10);
    rg2d_ztest_on(RG2D_H(h), 1);
    rg2d_zwrite_mask(h, 0);
    rg2d_filter(h, 1);
    if (a2 != 0) {
        rg2d_textured(h, 1);
    } else {
        rg2d_textured(h, 0);
    }
    rg2d_origin_mode(h, 1);
    rg2d_prims(h, RG2D_TRISTRIP);
    if (CameraProjectBillboardRect_15cde0(&v0, &v3, x, y, a0) != 0) {
        if (a2 != 0) {
            rg2d_texture_node(h, a2);
        }
        rg2d_rgbaq_v(h, (const float *)(a1));
        v2.x = v0.x;
        v2.y = v3.y;
        v2.z = v0.z;
        v2.w = 1;
        v1.x = v3.x;
        v1.y = v0.y;
        v1.z = v3.z;
        v1.w = 1;
        rg2d_uv(h, (s32)z, (s32)w);
        rg2d_xy_vi(h, (const int32_t *)(&v0));
        rg2d_uv(h, (s32)z, (s32)(31.0f + w));
        rg2d_xy_vi(h, (const int32_t *)(&v2));
        rg2d_uv(h, (s32)(32.0f + z), (s32)w);
        rg2d_xy_vi(h, (const int32_t *)(&v1));
        rg2d_uv(h, (s32)(32.0f + z), (s32)(31.0f + w));
        rg2d_xy_vi(h, (const int32_t *)(&v3));
    }
    rg2d_flush(h);
    DrawListEndPrim_141a20(p);
}
