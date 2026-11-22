/* rg-override: replaces game/src/main/dbg/TextGridDrawGlyphMaybe_312da0.c sha256 943c32551f05858c43d649e2d0d95c2f10cb616180158ce735fe1e5116b18b56
 * why: emufinal lane fx2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_TextGridDrawGlyphMaybe_312da0 1
#define RGP_SELF_getch 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

typedef struct Line {
    s32 x;
    s32 y;
    s8 *str;
} Line;

typedef struct Font {
    Line lines[0x80];
    s32 n;
    s32 ctx;
    s32 tex;
    s32 cx;
    s32 cy;
    s32 adv;
    s32 lineh;
    s32 gw;
    s32 gh;
    s32 space;
    u8 pad628[8];
    s32 r;
    s32 g;
    s32 b;
    s32 a;
    f32 alpha;
} Font;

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

static inline s32 getch(s8 *s) { if (*s == 0) return 0; return *s; }
void TextGridDrawGlyphMaybe_312da0(Font *o)
{
    s32 c;
    s32 g;
    s32 x0;
    s8 *s;
    s32 i;
    s8 **ps;
    Line *l;
    s32 x;
    s32 ch;
    s32 u;
    s32 *py;
    s32 v;

    if (o->n <= 0) return;
    c = GetDrawCtx_15de80();
    DrawListAddTexLoad_1418c0(c, o->ctx, 1.0f);
    g = ((s32)DrawListBeginPrim_141b00(c));
    rg2d_blend_on(g, 1);
    rg2d_blend_mode(g, 1);
    rg2d_atest_on(g, 1);
    rg2d_ztest_on(RG2D_H(g), 0);
    rg2d_textured(g, 1);
    rg2d_origin_mode(g, 0);
    rg2d_gouraud(g, 1);
    rg2d_prims(g, RG2D_SPRITE);
    rg2d_texture_node(g, o->tex);
    rg2d_rgbaq(g, o->r, o->g, o->b, (s32)((f32)o->a * o->alpha));
    x0 = o->cx;
    for (i = 0; i < o->n; i++) {
        l = &o->lines[i];
        x = l->x;
        ps = &l->str;
        s = l->str;
        if (x != -1 || (py = &l->y, *py != -1)) {
            o->cx = x;
            x0 = x;
            py = &o->lines[(u32)i].y;
            o->cy = o->lines[(u32)i].y;
        }
        while (*s != 0 && (ch = *s) != 0) {
            if (ch == '\n') {
                s++;
                o->cy += o->lineh;
                o->cx = x0;
            } else if (ch == ' ') {
                s++;
                o->cx += o->space;
            } else {
                u = (ch - 0x20) % 16 * o->gw;
                v = (ch - 0x20) / 16 * o->gh;
                rg2d_uv(g, u, v);
                rg2d_xy(g, o->cx, o->cy, 0);
                rg2d_uv(g, u + o->gw, v + o->gh);
                rg2d_xy(g, o->cx + o->gw, o->cy + o->gh, 0);
                s++;
                o->cx += o->adv;
            }
        }
        l = &o->lines[(u32)i];
        *py = -1;
        l->x = -1;
        *ps = 0;
    }
    rg2d_flush(g);
    DrawListEndPrim_141a20(c);
    o->n = 0;
    o->cy = 0;
    o->cx = 0;
}
