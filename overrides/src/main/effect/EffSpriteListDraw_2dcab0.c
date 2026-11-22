/* rg-override: replaces game/src/main/effect/EffSpriteListDraw_2dcab0.c sha256 94662f1472adda0ea0549795c098160f515d4b0646e8a92e793d7c2240f0bbc0
 * why: emufinal lane world2d: GsPkt builder calls rewritten on the native 2D API rg2d (contract C1) */
/* rgp:protos */
#define RGP_SELF_EffSpriteListDraw_2dcab0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "vec.h"
#include "port/rg2d.h"

typedef struct Ent {
    u8 pad0[4];
    void *tex;      /* 0x04 */
    s32 flags;      /* 0x08 */
    s32 page;       /* 0x0C */
    f32 x;          /* 0x10 */
    f32 y;          /* 0x14 */
    f32 w;          /* 0x18 */
    f32 h;          /* 0x1C */
    u8 pad20[8];
    f32 sx;         /* 0x28 */
    f32 sy;         /* 0x2C */
    u8 pad30[8];
    f32 a;          /* 0x38 */
    f32 b;          /* 0x3C */
    f32 ang;        /* 0x40 */
    u8 pad44[0xA0 - 0x44];
    Vec4 pos;       /* 0xA0 */
    Vec4 col;       /* 0xB0 */
} Ent;

typedef struct Obj {
    u8 pad0[0x40];
    Vec4 org;       /* 0x40 */
    u8 pad50[0x244 - 0x50];
    u8 *list;       /* 0x244 */
    s16 count;      /* 0x248 */
} Obj;

typedef struct F4 { f32 a, b, c, d; } F4;
extern F4 D_0047EF30 __attribute__((section(".sdata")));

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

void EffSpriteListDraw_2dcab0(Obj *o, s32 dl)
{
    s16 r[4];
    Vec4 z __attribute__((aligned(16)));
    Vec4 g __attribute__((aligned(16)));
    Vec4 pos __attribute__((aligned(16)));
    Vec4 q[4] __attribute__((aligned(16)));
    Vec4 t __attribute__((aligned(16)));
    u8 *p;
    u32 n;
    s32 page;
    u8 *e;
    s32 i;

    p = (u8 *)&z;
    n = 0x10;
    if (p != 0) {
        do {
            *p = 0;
            n--;
            p++;
        } while (n != 0);
    }
    *(F4 *)&g = D_0047EF30;
    rg2d_origin_mode(dl, 1);
    rg2d_prims(dl, RG2D_TRI);
    e = o->list;
    page = 0;
    for (i = 0; i < o->count; i++, e += 0xC0) {
        Ent *en = (Ent *)e;
        f32 fa;
        f32 fb;

        if (en->flags & 1) {
            continue;
        }
        if (*(f32 *)(e + 0xBC) <= 0.0f) {
            continue;
        }
        if (en->page != page) {
            rg2d_flush(dl);
            rg2d_blend_on(dl, 1);
            rg2d_blend_mode(dl, en->page);
            rg2d_atest_on(dl, 0);
            rg2d_prims(dl, RG2D_TRI);
            page = en->page;
        }
        if (en->tex != 0) {
            rg2d_texture_node(dl, en->tex);
        }
        sceVu0CopyVector(&pos, &en->pos);
        VecAdd_13be20(&pos, &pos, &o->org);
        fa = en->a * en->sx;
        fb = en->b * en->sy;
        p = (u8 *)r;
        n = 8;
        if (p != 0) {
            do {
                *p = 0;
                n--;
                p++;
            } while (n != 0);
        }
        r[0] = (s32)en->x;
        r[1] = (s32)en->y;
        r[2] = (s16)(s32)en->w + r[0];
        r[3] = (s16)(s32)en->h + r[1];
        if (BillboardProjectQuad_2dcdc0(q, &pos, fa, fb, en->ang) != 0) {
            VecMax_13dfe0(&t, &z, &en->col);
            VecMin_13df90(&t, &g, &t);
            rg2d_rgbaq_v(dl, (const float *)(&t));
            rg2d_uv(dl, r[0], r[1]);
            rg2d_xy_vi(dl, (const int32_t *)(&q[0]));
            rg2d_uv(dl, r[0], r[3]);
            rg2d_xy_vi(dl, (const int32_t *)(&q[1]));
            rg2d_uv(dl, r[2], r[1]);
            rg2d_xy_vi(dl, (const int32_t *)(&q[2]));
            rg2d_uv(dl, r[2], r[3]);
            rg2d_xy_vi(dl, (const int32_t *)(&q[3]));
            rg2d_uv(dl, r[0], r[3]);
            rg2d_xy_vi(dl, (const int32_t *)(&q[1]));
            rg2d_uv(dl, r[2], r[1]);
            rg2d_xy_vi(dl, (const int32_t *)(&q[2]));
        }
    }
}
