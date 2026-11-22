/* rg-override: replaces game/src/main/menu/InsectCageStatusPanelDraw_3884b0.c sha256 625d885e6a628ec6826e522a8b0af3faf2ee9761a17acfea87f4d44036bb021c
 * why: emufinal lane ui2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_InsectCageStatusPanelDraw_3884b0 1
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
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
extern u8 D_0048335C;
extern u8 D_00463F40[];
extern s16 D_0047FCA0;
extern s16 D_0047FCA2;
extern s16 D_0047FCA8;
extern s16 D_0047FCAA;
extern f32 D_004832E0;

void InsectCageStatusPanelDraw_3884b0(void) {
    s32 obj;
    s16 *res;
    s32 ctx;
    s32 w;
    s16 *py;
    s16 *px;
    s32 a;
    s32 b;
    s32 c;
    s32 alpha;
    f32 r;

    if (BitArrayTest_384320(&D_0048335C, 2) == 0) return;
    obj = InsectCageMenuGetCursorObj_390f70();
    res = ((s16 *)NameTableFindByName_159fb0(GetDrawCtxNameTable_15de40(), D_00463F40, -1));
    if (res == 0 || obj == 0) return;
    ctx = GetDrawCtx_15de80();
    DrawListAddTexLoad_1418c0(ctx, *res, 1.0f);
    w = ((s32)DrawListBeginPrim_141b00(ctx));
    GsPktSetup2DState_3892a0(w);
    rg2d_origin_mode(w, 0);
    rg2d_filter(w, 0);
    a = MenuObjInsectIsAdult_386c90(obj, 0, 0, 0);
    b = MenuObjInsectGetSex_386cf0(obj, 0, 0, 0);
    c = MenuObjInsectGetSatiety_386c00(obj, 0, 0, 0);
    rg2d_prims(w, RG2D_SPRITE);
    rg2d_texture_node(w, res);
    rg2d_rgbaq(w, 0x80, 0x80, 0x80, 0x80);
    py = &(&D_0047FCAA)[b * 2];
    px = &(&D_0047FCA8)[b * 2];
    rg2d_uv(w, *px, *py);
    rg2d_xy(w, 0x26, 0x56, 0);
    rg2d_uv(w, *px + 0x2A, *py + 0x16);
    rg2d_xy(w, 0x50, 0x6C, 0);
    py = &(&D_0047FCA2)[a * 2];
    px = &(&D_0047FCA0)[a * 2];
    rg2d_uv(w, *px, *py);
    rg2d_xy(w, 0x26, 0x6C, 0);
    rg2d_uv(w, *px + 0x2A, *py + 0x16);
    rg2d_xy(w, 0x50, 0x82, 0);
    alpha = (s32)(64.0f * Sinf_128fd0(D_004832E0)) + 0x80;
    if (MenuObjInsectSatietyUnderCap_386bd0(obj, 0, 0, 0) != 0) {
        rg2d_rgbaq(w, (s32)(100.0f * Sinf_128fd0(D_004832E0)) + 0x80, 0x80, 0x80, 0x80);
    } else {
        rg2d_rgbaq(w, 0x80, 0x80, 0x80, 0x80);
    }
    rg2d_uv(w, 0x54, 0x22);
    rg2d_xy(w, 0x22, 0x82, 0);
    rg2d_uv(w, 0x86, 0x34);
    rg2d_xy(w, 0x54, 0x94, 0);
    rg2d_uv(w, 0xA8, 0xAE);
    rg2d_xy(w, 0x22, 0x94, 0);
    rg2d_uv(w, 0xDA, 0xB8);
    rg2d_xy(w, 0x54, 0x9E, 0);
    rg2d_flush(w);
    rg2d_filter(w, 1);
    rg2d_prims(w, RG2D_SPRITE);
    if ((void *)MenuObjInsectSatietyUnderCap_386bd0(obj, 0, 0, 0) != 0) {
        rg2d_rgbaq(w, 0x80, 0x80, 0x80, alpha);
    }
    r = (f32)c / 100.0f;
    if (1.0f <= r) r = 1.0f;
    rg2d_uv(w, 0xAA, 0xBC);
    rg2d_xyf(w, 37.0f, 151.0f, 0.0f);
    rg2d_uv(w, 0xD8, 0xC2);
    rg2d_xyf(w, 37.0f + 47.0f * r, 157.0f, 0.0f);
    rg2d_flush(w);
    DrawListEndPrim_141a20(ctx);

}
