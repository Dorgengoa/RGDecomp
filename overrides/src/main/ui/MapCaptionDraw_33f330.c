/* rg-override: replaces game/src/main/ui/MapCaptionDraw_33f330.c sha256 d545a6b941422bdb88d1facce9da7ef7e39fa7492461e86143873017f3d83e73
 * why: emufinal lane ui2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_MapCaptionDraw_33f330 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

typedef struct {
    u8 pad0[0x18];
    s32 unk18;
    u8 pad1C[0x20 - 0x1C];
    f32 unk20;
} Obj;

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
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/

void MapCaptionDraw_33f330(Obj *arg0) {
    s32 sp7C;
    s32 sp78;
    s32 a;
    s32 b;
    s32 c;
    s32 d;
    s32 e;
    s32 x;
    s32 y;
    s32 t;

    t = arg0->unk18;
    if (t != 4) {
        return;
    }
    a = ((s32)GetCaptionCfg_340430());
    b = GetDrawCtx_15de80();
    c = GetDrawCtxNameTable_15de40();
    DrawListAddTexLoad_1418c0(b, 0x1C8, 1.0f);
    d = ((s32)NameTableFindByName_159fb0(c, CaptionCfgGetTexName_340220(a), 0x1C8));
    if (d == 0) {
        return;
    }
    e = ((s32)DrawListBeginPrim_141b00(b));
    rg2d_textured(e, 1);
    rg2d_use_uv(e, 1);
    rg2d_origin_mode(e, 0);
    rg2d_blend_on(e, 1);
    rg2d_blend_mode(e, 1);
    rg2d_atest_on(e, 1);
    rg2d_zwrite_mask(e, 0);
    rg2d_ztest_on(RG2D_H(e), 0);
    x = CaptionCalcBottomY_33f250(arg0, 0x50);
    x += MapCaptionGetOffsetY_33f1e0(arg0);
    CaptionCalcCenterX_33f2c0();
    y = 0x10;
    y += MapCaptionGetOffsetX_33f1c0(arg0);
    MapCaptionGetImageSize_33f200(arg0, &sp7C, &sp78);
    if (MapCaptionGetImageMode_33f1a0(arg0) == 1) {
        rg2d_prims(e, RG2D_SPRITE);
        rg2d_texture_node(e, d);
        rg2d_rgbaq(e, 0x80, 0x80, 0x80, (s32)(128.0f * arg0->unk20));
        rg2d_uv(e, 0, 0);
        rg2d_xy(e, y, x, 0);
        rg2d_uv(e, sp7C - 1, sp78 - 1);
        rg2d_xy(e, y + sp7C, x + sp78, 0);
        rg2d_flush(e);
    } else {
        t = ((s32)GetCaptionPanel_340420());
        if (t != 0) {
            UiPanelDraw_33ddc0(t);
        }
    }
    DrawListEndPrim_141a20(b);
}
