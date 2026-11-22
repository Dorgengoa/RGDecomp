/* rg-override: replaces game/src/main/ui/TaskDrawIconStealth_202630.c sha256 7de6b8848ccd283958fa1ac81b767eecb9e93e1a4aecb832e6950b50dbb1f61f
 * why: emufinal lane ui2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_TaskDrawIconStealth_202630 1
#define RGP_SELF_fab 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

typedef union Rect { struct { s32 x, y, w, h; }; f32 f[4]; } Rect;
typedef struct Sub { u8 pad0[0x250]; f32 m250; } Sub;
typedef struct Own { u8 pad0[0x20]; Sub *m20; } Own;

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
extern u8 D_0045C340[0x400];
extern f32 D_0047D804;
extern f32 D_0047D83C;
typedef struct Quad { f32 a, b, c, d; } Quad;
extern Quad D_0047E5D0 __attribute__((section(".sdata")));
extern f32 D_0047E5D4;
extern f32 D_0047E5D8;
extern f32 D_0047E5DC;
extern f32 D_00481B94;

static inline f32 fab(f32 x) { return x < 0.0f ? -x : x; }

void TaskDrawIconStealth_202630(void)
{
    Rect r __attribute__((aligned(16)));
    Own *own;
    f32 t;
    f32 v;
    f32 k;
    s32 h;
    void *dp;
    s32 tex;
    s32 y;
    s32 w;
    s32 hh;

    if (D_00481B94 <= 0.0f) return;
    own = ((Own *)GetGameData_1fede0());
    if (CharaSysStealthActive_3a1d90(own->m20) == 0) return;
    k = D_00481B94;
    if (!(own->m20->m250 <= 0.0f) && ((unsigned char)PartyHasStealthMember_3a1d70()) == 0) {
        t = own->m20->m250;
        t = t / 30.0f;
        if (t < 3.0f) {
            v = fab(Cosf_128d30(AngleWrap_1cbf30(D_0047D83C * t)));
            k = D_00481B94 * v;
        } else if (t < 10.0f) {
            v = fab(Cosf_128d30(AngleWrap_1cbf30(D_0047D804 * (t - 3.0f))));
            k = D_00481B94 * v;
        }
    }
    if (k <= 0.0f) return;
    h = GetDrawCtx_15de80();
    DrawListAddTexLoad_1418c0(h, 0x32B, 1.0f);
    dp = DrawListBeginPrim_141b00(h);
    tex = GetDrawCtxNameTable_15de40();
    rg2d_origin_mode(dp, 0);
    rg2d_blend_on(dp, 1);
    rg2d_blend_mode(dp, 1);
    rg2d_atest_on(dp, 1);
    rg2d_zwrite_mask(dp, 1);
    rg2d_frame_mask(dp, 1);
    rg2d_ztest_on(RG2D_H(dp), 0);
    rg2d_filter(dp, 1);
    rg2d_textured(dp, 1);
    rg2d_use_uv(dp, 1);
    rg2d_prims(dp, RG2D_SPRITE);
    rg2d_texture_node(dp, ((s32)NameTableFindByName_159fb0(tex, D_0045C340, 0x32B)));
    *(Quad *)&r = D_0047E5D0;
    rg2d_rgbaq(dp, 0x80, 0x80, 0x80, (s32)(128.0f * k));
    y = r.y;
    rg2d_uv16(dp, TexelToUVFixed_205e20(r.x), TexelToUVFixed_205e20(y));
    rg2d_xy16(dp, 0x1B00, 0x180, 0);
    hh = r.h;
    w = r.w;
    rg2d_uv16(dp, TexelToUVFixed_205e20(r.x + w), TexelToUVFixed_205e20(y + hh));
    rg2d_xy16(dp, (w + 0x1B0) * 16, (hh + 0x18) * 16, 0);
    rg2d_flush(dp);
    DrawListEndPrim_141a20(h);
}
