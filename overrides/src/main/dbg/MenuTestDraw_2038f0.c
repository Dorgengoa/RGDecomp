/* rg-override: replaces game/src/main/dbg/MenuTestDraw_2038f0.c sha256 27409ab39ed5fb388b86690dc840d2e28f4cd69b4cd1c68737c9867de1127fe2
 * why: emufinal lane fx2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_MenuTestDraw_2038f0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

extern s32 D_00481C58;
extern s32 D_00481C54;
extern struct { void *v; s32 pad[3]; } D_0044B774;
extern s16 D_0044B778[];
extern s16 D_0044B77A[];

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
/*rgp*/
/*rgp*/
/*rgp*/

void MenuTestDraw_2038f0(void)
{
    void *s;
    void *ctx;
    void *dl;
    s16 *h;
    s32 i;

    if (D_00481C58 == 0) {
        return;
    }
    s = GetDrawCtxNameTable_15de40();
    ctx = GetDrawCtx_15de80();
    dl = DrawListBeginPrim_141b00(ctx);
    D_00481C54 = 0;
    h = ((s16 *)NameTableFindByName_159fb0(s, D_0044B774.v, -1));
    if (h != 0) {
        DrawListAddTexLoad_1418c0(ctx, h[0], 1.0f);
    }
    rg2d_blend_mode(dl, 1);
    rg2d_blend_on(dl, 1);
    rg2d_antialias(dl, 0);
    rg2d_atest_on(dl, 1);
    rg2d_ztest_on(RG2D_H(dl), 0);
    rg2d_textured(dl, 1);
    rg2d_use_uv(dl, 1);
    rg2d_origin_mode(dl, 0);
    rg2d_filter(dl, 0);
    rg2d_zwrite_mask(dl, 0);
    rg2d_gouraud(dl, 0);
    rg2d_prims(dl, RG2D_SPRITE);
    rg2d_texture_node(dl, h);
    rg2d_rgbaq(dl, 0x80, 0x80, 0x80, 0x80);
    rg2d_uv(dl, 0, 0);
    rg2d_xy(dl, 0, 0, 0);
    i = D_00481C54;
    rg2d_uv(dl, D_0044B778[i * 6], D_0044B77A[i * 6]);
    rg2d_xy(dl, 0x200, 0x1C0, 0);
    rg2d_flush(dl);
    DrawListEndPrim_141a20(ctx);
}
