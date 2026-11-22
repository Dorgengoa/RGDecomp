/* rg-override: replaces game/src/main/gfx/CBlurTexClearMaybe_179020.c sha256 3dc49a88bcdd6b0bd8d2287fb398a769e4fe1b03d3aadc3258792d27af9d91b5
 * why: emufinal lane fx2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_CBlurTexClearMaybe_179020 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

typedef struct {
    u8 pad0[0x3BA0];
    s32 unk3BA0;
} Obj0Ctx;

typedef struct {
    s16 pad0[1];
    s16 unk2;
    s16 unk4;
} Elem0Ret;

typedef struct {
    s32 unk0;
    u8 pad4[0x68 - 0x4];
    s32 unk68;
    s32 unk6C;
} Obj0Arg0;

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

void CBlurTexClearMaybe_179020(Obj0Arg0 *arg0)
{
    Obj0Ctx *ctx;
    s32 k;
    Elem0Ret *a;
    Elem0Ret *b;
    s32 x;
    s32 y;
    s32 h;

    if (arg0->unk0 == 0) {
        return;
    }
    ctx = ((Obj0Ctx *)GetDrawCtx_15de80());
    k = ctx->unk3BA0;
    a = ((Elem0Ret *)NameTableFindByName_159fb0(k, (u8 *)arg0 + 8, -1));
    b = ((Elem0Ret *)NameTableFindByName_159fb0(k, (u8 *)arg0 + 0x28, -1));
    if (a == NULL || b == NULL) {
        return;
    }
    {
        x = a->unk2;
        y = a->unk4;
        DrawEnvPush_144830(ctx);
        DrawEnvSetFrameFromDesc_144fe0(ctx, a, 0);
        DrawListAddEnv_1421d0(ctx);
        h = ((s32)DrawListBeginPrim_141b00(ctx));
        rg2d_disable_tests(h);
        if ((arg0->unk68 == 0) && (arg0->unk6C == 0)) {
            rg2d_frame_mask(h, 2);
        }
        arg0->unk68 = 0;
        rg2d_prims(h, RG2D_SPRITE);
        rg2d_texture_node(h, a);
        rg2d_rgbaq(h, 0, 0, 0, 0);
        rg2d_xy(h, 0, 0, 0);
        rg2d_xy(h, x, y, 0);
        rg2d_flush(h);
        DrawListEndPrim_141a20(ctx);
        DrawEnvPop_144800(ctx);
        DrawListAddEnv_1421d0(ctx);
    }
}
