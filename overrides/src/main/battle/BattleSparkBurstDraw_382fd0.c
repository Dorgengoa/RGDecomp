/* rg-override: replaces game/src/main/battle/BattleSparkBurstDraw_382fd0.c sha256 32c210d2a865c312dcbcae8567b99c6355c4a3d3cdafe7f1cdd743133b3bac53
 * why: emufinal lane ui2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_BattleSparkBurstDraw_382fd0 1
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
/*rgp*/
extern u8 D_00463E00[];

void BattleSparkBurstDraw_382fd0(u8 *arg0) {
    s32 h;
    s32 g;
    u8 *p;
    s32 k;
    s32 x;
    s32 y;
    s32 i;
    s32 tex;

    if (*(s16 *)(arg0 + 0x284) > 0) {
        h = GetDrawCtx_15de80();
        tex = ((s32)NameTableFindByName_159fb0(GetDrawCtxNameTable_15de40(), D_00463E00, 0x32B));
        g = ((s32)DrawListBeginPrim_141b00(h));
        rg2d_origin_mode(g, 0);
        rg2d_textured(g, 1);
        rg2d_blend_on(g, 1);
        rg2d_blend_mode(g, 1);
        rg2d_atest_on(g, 1);
        rg2d_filter(g, 1);
        rg2d_zwrite_mask(g, 0);
        rg2d_ztest_on(RG2D_H(g), 0);
        p = arg0 + 4;
        i = 0;
        do {
            if (*(s16 *)(p + 0x10) > 0) {
                rg2d_prims(g, RG2D_SPRITE);
                rg2d_texture_node(g, tex);
                rg2d_rgbaq(g, 0x80, 0x80, 0x80, 0x80);
                x = *(s16 *)(arg0 + 0) + (s32)*(f32 *)(p + 0);
                y = *(s16 *)(arg0 + 2) + (s32)*(f32 *)(p + 4);
                k = (i % 4) * 6 + 2;
                rg2d_uv(g, k, 0x1C);
                rg2d_xy(g, x, y, 0);
                rg2d_uv(g, k + 3, 0x1F);
                rg2d_xy(g, x + 4, y + 4, 0);
                rg2d_flush(g);
            }
            i++;
            p += 0x14;
        } while (i < 0x20);
        DrawListEndPrim_141a20(h);
    }
}
