/* rg-override: replaces game/src/main/ui/ItemSpriteSpinDrawCb_2b3bb0.c sha256 204325045805f7cb8bee40749bd5dae39adf1c8e946b93954257d3d3f7de502f
 * why: emufinal lane ui2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_ItemSpriteSpinDrawCb_2b3bb0 1
#include "port/game_protos.h"
#line 1
#pragma opt_lifetimes off
#include "types.h"
#include "port/rg2d.h"

typedef struct Pt {
    f32 x;
    f32 y;
    s32 z;
    s32 w;
} Pt;

typedef struct UV {
    s16 u;
    s16 v;
} UV;

typedef struct Rect {
    u8 pad0[4];
    s16 w;
    s16 h;
    s16 u;
    s16 v;
    s16 du;
    s16 dv;
} Rect;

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
extern u8 D_004614B0[];
extern f32 D_0047D1DC __attribute__((section(".sdata")));
extern f32 D_0047D490;
extern f32 D_0047D494;
extern f32 D_004824E8 __attribute__((section(".sdata")));

s32 ItemSpriteSpinDrawCb_2b3bb0(s32 arg0, Rect *rc, s32 x, s32 y) {
    Pt pts[4] __attribute__((aligned(16)));
    s32 j;
    UV uv[4] __attribute__((aligned(16)));
    f32 t;
    s32 res;
    s32 ctx;
    s32 gs;
    s32 tex;
    f32 hx;
    f32 hy;
    s32 u;
    s32 v;
    s32 du;
    s32 dv;
    f32 sn;
    f32 cs;
    f32 k;
    s32 i;
    Pt *p;
    f32 px;
    f32 py;
    u8 *q;
    u32 n;

    t = D_004824E8 - D_0047D1DC;
    *(f32 *)&D_004824E8 = t;
    if (t <= 0.0f) {
        *(f32 *)&D_004824E8 = D_0047D490;
    }
    res = GetDrawCtxNameTable_15de40();
    ctx = GetDrawCtx_15de80();
    gs = ((s32)DrawListBeginPrim_141b00(ctx));
    rg2d_blend_mode(gs, 1);
    rg2d_blend_on(gs, 1);
    rg2d_antialias(gs, 0);
    rg2d_atest_on(gs, 1);
    rg2d_ztest_on(RG2D_H(gs), 0);
    rg2d_textured(gs, 1);
    rg2d_use_uv(gs, 1);
    rg2d_origin_mode(gs, 0);
    rg2d_filter(gs, 0);
    rg2d_zwrite_mask(gs, 1);
    rg2d_gouraud(gs, 0);
    tex = ((s32)NameTableFindByName_159fb0(res, D_004614B0, 0x32D));
    rg2d_prims(gs, RG2D_TRISTRIP);
    rg2d_texture_node(gs, tex);
    hx = (f32)rc->w / 2.0f;
    u = rc->u;
    v = rc->v;
    du = rc->du;
    dv = rc->dv;
    hy = (f32)rc->h / 2.0f;
    sn = Sinf_128fd0(*(f32 *)&D_004824E8);
    cs = Cosf_128d30(*(f32 *)&D_004824E8);
    pts[0].x = -hx;
    pts[0].y = -hy;
    pts[0].z = 0;
    pts[0].w = 0;
    pts[1].x = hx;
    pts[1].y = -hy;
    pts[1].z = 0;
    pts[1].w = 0;
    pts[2].x = -hx;
    pts[2].y = hy;
    pts[2].z = 0;
    pts[2].w = 0;
    pts[3].x = hx;
    pts[3].y = hy;
    pts[3].z = 0;
    pts[3].w = 0;
    for (j = 0; j < 4; j++) {
        p = &pts[j];
        px = p->x;
        py = p->y;
        p->x = px * cs + py * sn;
        p->y = D_0047D494 * (px * -sn + py * cs);
    }
    rg2d_rgbaq(gs, 0x80, 0x80, 0x80, 0x80);
    q = (u8 *)uv;
    n = 0x10;
    if (q != 0) {
        do {
            *q = 0;
            q++;
        } while (--n != 0);
    }
    uv[0].u = u;
    uv[0].v = v;
    uv[1].u = u + du;
    uv[1].v = v;
    uv[2].u = u;
    uv[2].v = v + dv;
    uv[3].u = u + du;
    uv[3].v = v + dv;
    for (i = 0; i < 4; i++) {
        rg2d_uv(gs, uv[i].u, uv[i].v);
        rg2d_xyf(gs, (f32)x + pts[i].x, (f32)y + pts[i].y, 0.0f);
    }
    rg2d_flush(gs);
    DrawListEndPrim_141a20(ctx);
    return 1;
}
