/* rg-override: replaces game/src/main/effect/SwordTrailDraw_2d7230.c sha256 c67ae106a7266ffc8a1c14a5b0825083326eb300ffcfd2b7afb7125cc7a31629
 * why: emufinal lane world2d: GsPkt builder calls rewritten on the native 2D API rg2d (contract C1) */
/* rgp:protos */
#define RGP_SELF_SwordTrailDraw_2d7230 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

typedef f32 Vec[4];

typedef struct {
    s16 h0;
    s16 pad2;
    u8 *p4;
    s32 pad8;
    s32 padC;
    s32 n10;
    s32 pad14;
    s32 pad18;
    s32 n1C;
    f32 f20;
    s32 pad24;
    s32 pad28;
    f32 f2C;
} Obj;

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

void SwordTrailDraw_2d7230(Obj *obj, s32 arg1) {
    volatile s32 n;
    f32 scr1[4] __attribute__((aligned(16)));
    f32 scr0[4] __attribute__((aligned(16)));
    Vec c[512] __attribute__((aligned(16)));
    Vec d[512] __attribute__((aligned(16)));
    Vec a[64] __attribute__((aligned(16)));
    Vec b[64] __attribute__((aligned(16)));
    f32 tmp[4] __attribute__((aligned(16)));
    u8 *src;
    f32 *pa;
    void *h;
    f32 *pb;
    void *g;
    f32 step;
    f32 t;
    s32 k;
    s32 j;
    f32 *pc;
    s32 i;
    f32 *pd;



    if (obj->h0 != 0 && arg1 != 0 && obj->n10 >= 2) {
    src = obj->p4;
    pa = a[0];
    pb = b[0];
    i = 0;
    while (i < obj->n10) {
        sceVu0CopyVector(pa, src);
        sceVu0CopyVector(pb, src + 0x10);
        pa += 4;
        pb += 4;
        i++;
        src += 0x30;
    }
    n = SplineSampleCatmullRom_2d77c0(c, a, obj->n10, 10, 0, obj->n10);
    n = SplineSampleCatmullRom_2d77c0(d, b, obj->n10, 10, 0, obj->n10);
    n = n - obj->n1C;
    if (n > 0) {
        h = GetDrawCtx_15de80();
        g = DrawListBeginPrim_141b00(h);
        rg2d_origin_mode(g, 1);
        rg2d_textured(g, 1);
        rg2d_blend_on(g, 1);
        rg2d_blend_mode(g, 2);
        rg2d_atest_on(g, 1);
        rg2d_gouraud(g, 1);
        rg2d_filter(g, 1);
        rg2d_zwrite_mask(g, 1);
        rg2d_frame_mask(g, -1);
        rg2d_ztest_on(RG2D_H(g), 1);
        rg2d_use_uv(g, 1);
        pc = c[obj->n1C];
        step = 63.0f / n;
        pd = d[obj->n1C];
        t = 0.0f;
        rg2d_prims(g, RG2D_TRISTRIP);
        rg2d_texture_node(g, arg1);
        j = 0;
        while (j < n) {
            sceVu0SubVector(tmp, pc, pd);
            sceVu0ScaleVector(tmp, tmp, obj->f2C);
            sceVu0AddVector(pc, pd, tmp);
            if (ProjectToScreen_15d340(scr1, pc) != 0 && ProjectToScreen_15d340(scr0, pd) != 0) {
                k = (s32)t;
                rg2d_uv(g, 0, k);
                rg2d_rgbaq(g, 0x80, 0x80, 0x80, (s32)(160.0f * obj->f20));
                rg2d_xy_vi(g, (const int32_t *)(scr1));
                rg2d_uv(g, 0x3F, k);
                rg2d_rgbaq(g, 0x80, 0x80, 0x80, (s32)(160.0f * obj->f20));
                rg2d_xy_vi(g, (const int32_t *)(scr0));
                t += step;
            }
            j++;
            src += 0x30;
            pc += 4;
            pd += 4;
        }
        rg2d_flush(g);
        DrawListEndPrim_141a20(h);
    }
    }
}
