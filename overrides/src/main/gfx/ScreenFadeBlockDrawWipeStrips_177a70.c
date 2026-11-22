/* rg-override: replaces game/src/main/gfx/ScreenFadeBlockDrawWipeStrips_177a70.c sha256 fd1cbd6956c49934494aea4579565ec4f7c1a9d8ee05cef005b732acb661b1f5
 * why: emufinal lane fx2d: the wipe strips of the screen fade (a raw block of the fade's raw session) said with the
 * native 2D API (include/port/rg2d.h, contract C1): the PACKED tag [UV, XYZF2] becomes rg2d_raw_strip_block + one
 * rg2d_uv_abs / rg2d_xyzf_abs per qword (z, fog 0, kick: the cleared z / w lanes); no GIF tag, no qword */
/* rgp:protos */
#define RGP_SELF_Clr 1
#define RGP_SELF_ScreenFadeBlockDrawWipeStrips_177a70 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

typedef struct {
    s32 x;
    s32 y;
    s32 z;
    s32 w;
} V177a70;

/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
extern f32 D_0047DF90;
extern f32 D_0047DF94;

static inline void Clr(u8 *p, u32 n)
{
    if (p != NULL) {
        while (n != 0) {
            *p = 0;
            n--;
            p++;
        }
    }
}

void ScreenFadeBlockDrawWipeStrips_177a70(s32 arg0, s32 arg1, s32 arg2, s32 arg3) {
    s32 off[2];
    V177a70 size __attribute__((aligned(16)));
    V177a70 b __attribute__((aligned(16)));
    V177a70 a __attribute__((aligned(16)));
    s32 obj;
    s32 step;
    s32 i;
    s32 y;

    obj = GetDrawCtx_15de80();
    rg2d_raw_strip_block(RG2D_H(arg0), RG2D_TRISTRIP);
    Clr((u8 *)&size, 16);
    size.x = DrawEnvGetCenterX_145130(obj) * 16;
    size.y = DrawEnvGetCenterY_145120(obj) * 16;
    step = DrawEnvGetHeight_1451d0(obj) / 16;
    Clr((u8 *)&b, 16);
    Clr((u8 *)&a, 16);
    ((f32 *)off)[0] = D_0047DF90;
    ((f32 *)off)[1] = D_0047DF94;
    for (i = 0; i < 17; i++) {
        if (arg3 == 0) {
            a.x = arg1 * 16;
        } else {
            a.x = (arg1 + off[i % 2]) * 16;
        }
        if (a.x < 0) {
            a.x = 0;
        }
        y = i * step * 16;
        a.y = y;
        rg2d_uv_abs(RG2D_H(arg0), a.x, a.y);
        b.x = a.x + size.x;
        b.y = a.y + size.y;
        rg2d_xyzf_abs(RG2D_H(arg0), b.x, b.y, 0, 0, 1);
        if (arg3 == 0) {
            a.x = (arg2 + off[i % 2]) * 16;
        } else {
            a.x = arg2 * 16;
        }
        if (a.x < 0) {
            a.x = 0;
        }
        a.y = y;
        rg2d_uv_abs(RG2D_H(arg0), a.x, a.y);
        b.x = a.x + size.x;
        b.y = a.y + size.y;
        rg2d_xyzf_abs(RG2D_H(arg0), b.x, b.y, 0, 0, 1);
    }
    rg2d_raw_end_block(RG2D_H(arg0));
}
