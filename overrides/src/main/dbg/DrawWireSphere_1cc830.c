/* rg-override: replaces game/src/main/dbg/DrawWireSphere_1cc830.c sha256 99f1a57b00e06fd8f64bdeb93cd87f3321118e933c6e06f4e3b7c55a5000c82f
 * why: emufinal lane fx2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_DrawWireSphere_1cc830 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

typedef struct {
    f32 x;
    f32 y;
    f32 z;
    f32 w;
} Vec;

/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
extern f32 D_004B3190[16];
extern f32 D_004B31D0[16];

void DrawWireSphere_1cc830(void *arg0, s32 arg1, s32 arg2)
{
    Vec e0 __attribute__((aligned(16)));
    Vec d0 __attribute__((aligned(16)));
    Vec c0 __attribute__((aligned(16)));
    Vec b0 __attribute__((aligned(16)));
    Vec a0 __attribute__((aligned(16)));
    Vec v90 __attribute__((aligned(16)));
    s32 i;
    s32 j;
    s32 k;

    rg2d_prims(arg0, RG2D_LINE);
    rg2d_rgbaq_v(arg0, (const float *)(arg2));
    for (i = 1; i < 6; i++) {
        for (j = 0; j < 12; j++) {
            MatMulPointXyz_1cb780(&d0, arg1, D_004B3190[i] * D_004B3190[j], D_004B31D0[i], D_004B3190[i] * D_004B31D0[j]);
            MatMulPointXyz_1cb780(&e0, arg1, D_004B3190[i] * D_004B3190[j + 1], D_004B31D0[i], D_004B3190[i] * D_004B31D0[j + 1]);
            k = ProjectToScreen_15d340(&b0, &d0);
            if (k & ProjectToScreen_15d340(&c0, &e0)) {
                rg2d_xy_vi(arg0, (const int32_t *)(&b0));
                rg2d_xy_vi(arg0, (const int32_t *)(&c0));
            }
        }
    }
    for (i = 0; i < 6; i++) {
        for (j = 0; j < 12; j++) {
            MatMulPointXyz_1cb780(&d0, arg1, D_004B3190[j] * D_004B3190[i], D_004B31D0[j], D_004B3190[j] * D_004B31D0[i]);
            MatMulPointXyz_1cb780(&e0, arg1, D_004B3190[j + 1] * D_004B3190[i], D_004B31D0[j + 1], D_004B3190[j + 1] * D_004B31D0[i]);
            k = ProjectToScreen_15d340(&v90, &d0);
            if (k & ProjectToScreen_15d340(&a0, &e0)) {
                rg2d_xy_vi(arg0, (const int32_t *)(&v90));
                rg2d_xy_vi(arg0, (const int32_t *)(&a0));
            }
        }
    }
    rg2d_flush(arg0);
}
