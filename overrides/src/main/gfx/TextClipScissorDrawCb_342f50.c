/* rg-override: replaces game/src/main/gfx/TextClipScissorDrawCb_342f50.c sha256 3a074b71226b0e6f9bccf1400eed0fd7e14ca750b4e5cdaf505a66cb41a2b8a6
 * why: emufinal lane fx2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_Reset 1
#define RGP_SELF_Setup 1
#define RGP_SELF_TextClipScissorDrawCb_342f50 1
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
extern u8 D_004DB150[];


static inline void Setup(void *p) {
    if (p != 0) {
        TextStyleSetClipRect_26f620(p, 0, 0x200, 0xD2, 0x17E);
    }
}

static inline void Reset(void *p) {
    if (p != 0) {
        TextStyleClearClipRect_26f600(p);
    }
}

s32 TextClipScissorDrawCb_342f50(s32 arg0, s32 a1, s32 a2, s32 a3, s32 arg4)
{
    s32 id;
    s32 w;
    s32 h;
    void *p;

    p = D_004DB150;
    if (arg4 != 0) {
        Setup(p);
        if (arg0 != 0) {
            rg2d_prims(arg0, RG2D_SPRITE);
            rg2d_scissor(arg0, 0, 0xD2, 0x1FF, 0x17E);
            rg2d_flush(arg0);
        }
    } else {
        Reset(p);
        id = GetDrawCtx_15de80();
        w = DrawEnvGetWidth_1451e0(id);
        h = DrawEnvGetHeight_1451d0(id);
        if (arg0 != 0) {
            rg2d_prims(arg0, RG2D_SPRITE);
            rg2d_scissor(arg0, 0, 0, w - 1, h - 1);
            rg2d_flush(arg0);
        }
    }
    return 1;
}
