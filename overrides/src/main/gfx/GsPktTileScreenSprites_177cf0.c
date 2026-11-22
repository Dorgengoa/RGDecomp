/* rg-override: replaces game/src/main/gfx/GsPktTileScreenSprites_177cf0.c sha256 e725a1a60fb883eeb9d81e162e7021c67dd4e889435baab9311e82d3277914ff
 * why: emufinal lane api2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1);
 * the PACKED tag (UV, XYZF2) and its qwords as typed raw-block calls: the UV / XYZF2 values the qwords carried */
/* rgp:protos */
#define RGP_SELF_GsPktTileScreenSprites_177cf0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"
typedef rg_u128 u128;

#define ZERO16(d) { u8 *p_ = (u8 *)(d); u32 n_ = 0x10; if (p_ != 0) while (n_) { *p_ = 0; n_--; p_++; } }

typedef struct Rect { s32 x, y, w, h; } __attribute__((aligned(16))) Rect;

/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/

void GsPktTileScreenSprites_177cf0(s32 o)
{
    Rect sz __attribute__((aligned(16)));
    Rect r __attribute__((aligned(16)));
    Rect p __attribute__((aligned(16)));
    s32 t;
    s32 i;
    s32 j;

    t = GetDrawCtx_15de80();
    rg2d_raw_strip_block(RG2D_H(o), RG2D_SPRITE);
    ZERO16(&sz);
    sz.x = DrawEnvGetLeft_1450f0(t) * 16;
    sz.y = DrawEnvGetTop_1450c0(t) * 16;
    ZERO16(&r);
    ZERO16(&p);
    for (i = 0; i < DrawEnvGetWidth_1451e0(t); i += 0x40) {
        for (j = 0; j < DrawEnvGetHeight_1451d0(t); j += 0x20) {
            p.y = j * 16;
            p.x = i * 16;
            *(u128 *)&r = *(u128 *)&sz;
            rg2d_uv_abs(RG2D_H(o), p.x, p.y);
            r.x = p.x + sz.x;
            r.y = p.y + sz.y;
            rg2d_xyzf_abs(RG2D_H(o), r.x, r.y, (u32)r.w >> 4, r.h >> 4, !((r.h >> 15) & 1));
            p.y = (j + 0x20) * 16;
            p.x = (i + 0x40) * 16;
            rg2d_uv_abs(RG2D_H(o), p.x, p.y);
            r.x = p.x + sz.x;
            r.y = p.y + sz.y;
            rg2d_xyzf_abs(RG2D_H(o), r.x, r.y, (u32)r.w >> 4, r.h >> 4, !((r.h >> 15) & 1));
        }
    }
    rg2d_raw_end_block(RG2D_H(o));
}
