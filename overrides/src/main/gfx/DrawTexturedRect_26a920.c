/* rg-override: replaces game/src/main/gfx/DrawTexturedRect_26a920.c sha256 895348cd7561ffed810556ca760135cd29c001ce17907a9a2cfc1393c7bcf234
 * why: emufinal lane fx2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_DrawTexturedRect_26a920 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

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

void DrawTexturedRect_26a920(s32 x, s32 y, s32 w, s32 h, s32 cr, s32 cg, s32 cb, s32 ca,
                  s16 *tex)
{
    void *ctx;
    void *dl;

    ctx = GetDrawCtx_15de80();
    if (tex != 0) {
        DrawListAddTexLoad_1418c0(ctx, tex[0], 1.0f);
        dl = DrawListBeginPrim_141b00(ctx);
        rg2d_blend_on(dl, 1);
        rg2d_blend_mode(dl, 1);
        rg2d_atest_on(dl, 1);
        rg2d_atest(dl, 1, 0);
        rg2d_ztest_on(RG2D_H(dl), 0);
        rg2d_zwrite_mask(dl, 1);
        rg2d_textured(dl, 1);
        rg2d_filter(dl, 0);
        rg2d_prims(dl, RG2D_SPRITE);
        rg2d_texture_node(dl, tex);
        rg2d_rgbaq(dl, cr, cg, cb, ca);
        rg2d_uv16(dl, 0, 0);
        rg2d_xy(dl, x, y, 0);
        rg2d_uv16(dl, ((tex[1] - 1) << 4) + 8, ((tex[2] - 1) << 4) + 8);
        rg2d_xy(dl, x + w - 1, y + h - 1, 0);
        rg2d_flush(dl);
        DrawListEndPrim_141a20(ctx);
    } else {
        dl = DrawListBeginPrim_141b00(ctx);
        rg2d_blend_on(dl, 1);
        rg2d_blend_mode(dl, 1);
        rg2d_atest_on(dl, 1);
        rg2d_atest(dl, 1, 0);
        rg2d_ztest_on(RG2D_H(dl), 0);
        rg2d_zwrite_mask(dl, 1);
        rg2d_textured(dl, 0);
        rg2d_prims(dl, RG2D_SPRITE);
        rg2d_texture_node(dl, 0);
        rg2d_rgbaq(dl, cr, cg, cb, ca);
        rg2d_xy(dl, x, y, 0);
        rg2d_xy(dl, x + w, y + h, 0);
        rg2d_flush(dl);
        DrawListEndPrim_141a20(ctx);
    }
}
