/* rg-override: replaces game/src/main/gfx/FrameAlphaClear_179b20.c sha256 aa0492d6f42a2dddaa7903b5330f107e8b933b5c7b5a2501924243f1fddcf380
 * why: emufinal lane fx2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_FrameAlphaClear_179b20 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

typedef rg_u128 u128;
typedef struct { __extension__ unsigned int lo:32; unsigned int  : 0, f:32; } __attribute__((aligned(8))) Bits;
typedef struct { u8 pad[0x80]; Bits b; } Sub;
typedef struct { u8 pad[0x270]; Sub *s; } Obj;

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

void FrameAlphaClear_179b20(void) {
    Obj *o;
    s32 g;
    s32 r[4] __attribute__((aligned(16)));

    o = ((Obj *)GetDrawCtx_15de80());
    o->s->b.f = 0xFFFFFF;
    DrawEnvGetFrameRect_145040(o, r);
    g = ((s32)DrawListBeginPrim_141b00(o));
    rg2d_ztest_on(RG2D_H(g), 0);
    rg2d_zwrite_mask(g, 1);
    rg2d_ztest(g, 0);
    rg2d_textured(g, 0);
    rg2d_blend_on(g, 0);
    rg2d_datest_on(g, 1);
    rg2d_datest_mode(g, 1);
    rg2d_frame_mask(g, 2);
    rg2d_prims(g, RG2D_SPRITE);
    rg2d_rgbaq(g, 100, 0, 0, 0);
    rg2d_xy(g, r[1], r[0], 0);
    rg2d_xy(g, r[3], r[2], 0);
    rg2d_flush(g);
    DrawListEndPrim_141a20(o);
}
