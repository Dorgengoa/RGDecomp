/* rg-override: replaces game/src/main/effect/ParticleSwirlDraw_17d7b0.c sha256 3f209e7c2e951397f4d7e8d28851fb6243859b0e6e8be3668295e28fe729d604
 * why: emufinal lane world2d: GsPkt builder calls rewritten on the native 2D API rg2d (contract C1) */
/* rgp:protos */
#define RGP_SELF_ParticleSwirlDraw_17d7b0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "vec.h"
#include "port/rg2d.h"

typedef struct View {
    s32 x0;
    s32 w;
    s32 h;
    s32 cx;
    s32 cy;
} View;

typedef struct Ent {
    f32 x;
    f32 y;
    f32 z;
    f32 pad0c;
    f32 r;
    s32 pad14;
    s32 on;
    s32 pad1c;
} Ent;

typedef struct Obj {
    s32 active;
    u8 pad04[0x1C];
    u8 x20[0x70];
    Ent ents[20];
} Obj;

typedef struct Mgr {
    u8 pad[0x270];
    View *view;
} Mgr;

typedef struct Pt {
    s32 x;
    s32 y;
    s32 z;
    s32 w;
} Pt;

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

void ParticleSwirlDraw_17d7b0(Obj *obj, s32 arg1, Vec4 *scale) {
    Pt ra __attribute__((aligned(16)));
    Pt rb __attribute__((aligned(16)));
    Vec4 v __attribute__((aligned(16)));
    volatile s32 a1v __attribute__((aligned(16)));
    Mgr *mgr;
    s32 ctx;
    View *view;
    s32 x0;
    s32 y0;
    s32 i;
    Ent *e;
    s32 ax;
    s32 ay;
    s32 bx;
    s32 by;
    f32 r;

    a1v = arg1;
    if (obj->active != 0) {
        mgr = ((Mgr *)GetDrawCtx_15de80());
        ctx = ((s32)DrawListBeginPrim_141b00(mgr));
        view = mgr->view;
        rg2d_ztest_on(RG2D_H(ctx), 1);
        rg2d_zwrite_mask(ctx, 1);
        rg2d_textured(ctx, 1);
        rg2d_blend_on(ctx, 1);
        rg2d_blend_mode(ctx, 1);
        rg2d_atest_on(ctx, 0);
        rg2d_origin_mode(ctx, 1);
        rg2d_prims(ctx, RG2D_SPRITE);
        rg2d_texture_node(ctx, obj->x20);
        rg2d_texa(ctx, 0x80, 0, 0x80);
        rg2d_rgbaq(ctx, 0x80, 0x80, 0x80, 0x20);
        x0 = (view->cx - view->w / 2) * 16;
        y0 = (view->cy - view->h / 2) * 16;
        for (i = 0; i < 20; i++) {
            e = &obj->ents[i];
            if (e->on <= 0) {
                continue;
            }
            v.x = e->x * scale->x;
            v.y = e->y * scale->y;
            v.z = e->z * scale->z;
            VecAdd_13be20(&v, a1v, e);
            v.w = 1.0f;
            r = e->r;
            if (CameraProjectBillboardRect_15cde0(&ra, &rb, r * scale->x, r * scale->y, &v) == 0) {
                continue;
            }
            if (ra.x < x0) {
                ra.x = x0;
            }
            if (ra.y < y0) {
                ra.y = y0;
            }
            ax = ra.x - x0 + 0x28;
            ay = ra.y - y0 + 0x28;
            bx = rb.x - x0 - 0x28;
            by = rb.y - y0 - 0x28;
            if (ax < 0) {
                ax = 0;
            }
            if (ay < 0) {
                ay = 0;
            }
            if (bx < 0) {
                bx = 0;
            }
            if (by < 0) {
                by = 0;
            }
            rg2d_uv16(ctx, ax, ay);
            rg2d_xy_vi(ctx, (const int32_t *)(&ra));
            rg2d_uv16(ctx, bx, by);
            rg2d_xy_vi(ctx, (const int32_t *)(&rb));
        }
        rg2d_flush(ctx);
        DrawListEndPrim_141a20(mgr);
    }
}
