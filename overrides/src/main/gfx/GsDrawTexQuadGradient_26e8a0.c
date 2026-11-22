/* rg-override: replaces game/src/main/gfx/GsDrawTexQuadGradient_26e8a0.c sha256 09f2599d824165b2e2f671925cc21a0b7837056a39ec82ef2f6cbdc0b4f02b04
 * why: emufinal lane api2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_GsDrawTexQuadGradient_26e8a0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

typedef struct {
    s32 x;
    s32 y;
    s32 w;
    s32 h;
} Rect;

typedef union {
    u64 v;
    struct {
        u8 r;
        u8 g;
        u8 b;
        u8 a;
    } c;
} Color;

/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/

void GsDrawTexQuadGradient_26e8a0(void *ctx, s32 tex, Rect *pa, Rect *pb, s32 mode, u64 c1v, u64 c2v, s32 alpha, s32 z)
{
    Rect a __attribute__((aligned(16)));
    Rect b __attribute__((aligned(16)));
    Color col[2] __attribute__((aligned(16)));
    s32 ay;
    s32 byv;
    s32 x2;
    s32 y2;
    s32 bx2;
    s32 by2;
    s32 al;
    s32 bl;
    s32 g;
    s32 r;

    col[0].v = c1v;
    col[1].v = c2v;
    a = *pa;
    b = *pb;
    if (ctx == NULL) {
        return;
    }
    rg2d_prims(ctx, RG2D_TRISTRIP);
    if (tex != 0) {
        rg2d_texture_node(ctx, tex);
    }
    x2 = a.x + a.w;
    ay = a.y;
    y2 = ay + a.h - 1;
    bx2 = b.x + b.w - 1;
    byv = b.y;
    by2 = byv + b.h - 2;
    al = alpha * col[0].c.a / 128;
    bl = col[0].c.b;
    g = col[0].c.g;
    r = col[0].c.r;
    rg2d_rgbaq(ctx, r, g, bl, al);
    rg2d_uv(ctx, a.x, ay);
    rg2d_xy(ctx, b.x, byv, z);
    if (mode == 1) {
        rg2d_rgbaq(ctx, col[1].c.r, col[1].c.g, col[1].c.b, alpha * col[1].c.a / 128);
    }
    rg2d_uv(ctx, x2, ay);
    rg2d_xy(ctx, bx2, byv, z);
    if (mode == 2) {
        rg2d_rgbaq(ctx, col[1].c.r, col[1].c.g, col[1].c.b, alpha * col[1].c.a / 128);
    }
    rg2d_uv(ctx, a.x, y2);
    rg2d_xy(ctx, b.x, by2, z);
    if (mode == 1) {
        rg2d_rgbaq(ctx, r, g, bl, al);
    }
    rg2d_uv(ctx, x2, y2);
    rg2d_xy(ctx, bx2, by2, z);
    rg2d_flush(ctx);
}
