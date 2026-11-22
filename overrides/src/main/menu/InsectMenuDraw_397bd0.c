/* rg-override: replaces game/src/main/menu/InsectMenuDraw_397bd0.c sha256 68c5ed93b6836c9a6a420c8b4234f16ed017f2600b7c0166f4ca717b03fceabd
 * why: emufinal lane ui2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_InsectMenuDraw_397bd0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

extern s16 D_00483504;
extern u8 D_0048352C;
extern u8 D_0048350C;
extern u8 D_004E95C0[];
extern void *D_00483518;
extern f32 D_00483520;
extern f32 D_00483524;
extern f32 D_0047FF44;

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

void InsectMenuDraw_397bd0(void)
{
    void *ctx;
    void *a;
    void *b;
    void *dl;

    if (D_00483504 == 0) {
        return;
    }
    UiDrawWidgets_291910(D_004E95C0);
    if (D_0048352C == 0) {
        return;
    }
    if (D_0048350C == 0) {
        return;
    }
    ctx = GetDrawCtx_15de80();
    a = DrawEnvGetWidth_1451e0(ctx);
    b = DrawEnvGetHeight_1451d0(ctx);
    dl = DrawListBeginPrim_141b00(ctx);
    rg2d_default_state(dl);
    rg2d_ztest_on(RG2D_H(dl), 0);
    rg2d_ztest(dl, 0);
    rg2d_zwrite_mask(dl, 0);
    rg2d_textured(dl, 0);
    rg2d_blend_on(dl, 0);
    rg2d_frame_mask(dl, 2);
    rg2d_prims(dl, RG2D_SPRITE);
    rg2d_rgbaq(dl, 0, 0, 0, 0);
    rg2d_xy(dl, 0, 0, 0);
    rg2d_xy(dl, (s32)a, (s32)b, 0);
    rg2d_flush(dl);
    DrawListEndPrim_141a20(ctx);
    *(f32 *)((u8 *)D_00483518 + 0x448) = D_0047FF44;
    DrawModelPreview_28be80(D_00483518, D_00483520, D_00483524);
}
