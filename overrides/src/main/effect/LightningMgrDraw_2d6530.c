/* rg-override: replaces game/src/main/effect/LightningMgrDraw_2d6530.c sha256 db7150e73344122ad572196a68e652873a06dde6cd82bd9bd1262ba4c9919fcf
 * why: emufinal lane world2d: GsPkt builder calls rewritten on the native 2D API rg2d (contract C1) */
/* rgp:protos */
#define RGP_SELF_LightningMgrDraw_2d6530 1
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

void LightningMgrDraw_2d6530(void *p)
{
    u8 *q;
    void *ctx;
    void *dl;
    u8 *it;
    s32 i;

    q = (u8 *)p;
    if (*(s32 *)q != 0) {
        ctx = GetDrawCtx_15de80();
        dl = DrawListBeginPrim_141b00(ctx);
        DrawListAddTexLoad_1418c0(ctx, *(s16 *)(q + 8), 1.0f);
        rg2d_blend_on(dl, 1);
        rg2d_blend_mode(dl, 2);
        rg2d_atest_on(dl, 1);
        rg2d_ztest_on(RG2D_H(dl), 1);
        rg2d_zwrite_mask(dl, 1);
        rg2d_textured(dl, 1);
        rg2d_use_uv(dl, 1);
        rg2d_origin_mode(dl, 1);
        rg2d_filter(dl, 1);
        it = *(u8 **)q;
        for (i = 0; i < 0x40; i++) {
            LightningBoltDraw_2d67a0(it, dl, *(s32 *)(q + 4));
            it += 0xD0;
        }
        DrawListEndPrim_141a20(ctx);
    }
}
