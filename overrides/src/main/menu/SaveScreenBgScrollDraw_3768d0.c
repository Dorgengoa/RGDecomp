/* rg-override: replaces game/src/main/menu/SaveScreenBgScrollDraw_3768d0.c sha256 f3c44e40310bf3b03accc6269a6e31f2518faab33ebb36c8492b80d50907f20f
 * why: emufinal lane ui2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_SaveScreenBgScrollDraw_3768d0 1
#include "port/game_protos.h"
#line 1
/* PARK s17d try1: length 0x228 vs retail 0x230, 2 words short. */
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
extern u8 D_00463B20[0x400];
extern u8 D_004831F4;
extern f32 D_00483210;

void SaveScreenBgScrollDraw_3768d0(s32 arg0, f32 fparg0)
{
    f32 x;
    f32 y;
    s32 h;
    s32 w;
    s32 sess;
    s32 tex;

    if (arg0 == 0) {
        return;
    }
    sess = GetDrawCtx_15de80();
    w = DrawEnvGetWidth_1451e0(sess);
    h = DrawEnvGetHeight_1451d0(sess);
    tex = ((s32)NameTableFindByName_159fb0(GetDrawCtxNameTable_15de40(), &(*(u8 *)D_00463B20), -1));
    if (tex == 0) {
        return;
    }
    GsPktSetupUiDrawState_2932b0(arg0);
    rg2d_filter(arg0, 0);
    rg2d_prims(arg0, RG2D_SPRITE);
    rg2d_texture_node(arg0, tex);
    rg2d_rgbaq(arg0, 0x80, 0x80, 0x80, (s32)(128.0f * fparg0));
    if ((GetPauseStep_2f6660() == 0 || ((unsigned char)SaveIsBusy_376b00()) != 0) && D_004831F4 == 0) {
        D_00483210 += 0.5f;
    }
    if (256.0f <= D_00483210) {
        D_00483210 -= 256.0f;
    }
    for (x = D_00483210 - 256.0f; x < (f32)w; x += 256.0f) {
        for (y = D_00483210 - 256.0f; y < (f32)h; y += 256.0f) {
            rg2d_uv(arg0, 0, 0);
            rg2d_xyf(arg0, x, y, 0.0f);
            rg2d_uv(arg0, 0x100, 0x100);
            rg2d_xyf(arg0, 256.0f + x, 256.0f + y, 0.0f);
        }
    }
    rg2d_flush(arg0);
}
