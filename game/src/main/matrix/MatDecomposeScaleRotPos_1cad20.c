/* rgp:protos */
#define RGP_SELF_MatDecomposeScaleRotPos_1cad20 1
#define RGP_SELF_RowLength 1
#include "port/game_protos.h"
#line 1
#include "port/vmath.h" /* rg:vu0bind */
#include "types.h"
#include "port/vmath.h" /* was libvu0.h */

typedef rg_u128 u128;

#pragma vu0_mmi_reg_binding on
typedef u128 __attribute__((aligned(4))) rgvb_vf0_1cad20_t; /* rg:vu0bind vf0 */
/* #define vf0_1cad20 RG_VU0_BIND_VF(0, rgvb_vf0_1cad20_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_vf4_1cad20_t; /* rg:vu0bind vf4 */
/* #define vf4_1cad20 RG_VU0_BIND_VF(4, rgvb_vf4_1cad20_t)  (rg:vu0plain: a local of each function) */


/*rgp*/

/* |row.xyz| */
static inline f32 RowLength(rg_u128 *rgp_vf4, float *rgp_q, rg_u128 *rgp_g5, void *v)
{

    f32 r;
    *rgp_vf4 = *(u128 *)v;
    *rgp_vf4 = rgv_mul(*rgp_vf4, RGV_XYZ, *rgp_vf4, *rgp_vf4);
    *rgp_vf4 = rgv_addbc(*rgp_vf4, RGV_X, *rgp_vf4, *rgp_vf4, RGV_FY);
    *rgp_vf4 = rgv_addbc(*rgp_vf4, RGV_X, *rgp_vf4, *rgp_vf4, RGV_FZ);
    do { *rgp_q = rgv_sqrt(*rgp_vf4, RGV_FX); *rgp_g5 = rgv_w32(*rgp_g5, rgm_f2u(*rgp_q)); (r) = rgv_f(*rgp_g5, 0); } while (0);
    return r;

}

/* Decompose mtx: scale = row lengths (w = 0), rot via MatToRotPos_1cade0, pos = (row3.xyz, 1). */
void MatDecomposeScaleRotPos_1cad20(f32 *scale, void *rot, void *pos, u8 *mtx)
{  rg_u128 vf4_1cad20 = 0; float vq = 0.0f; rg_u128 g_a1 = 0;
    u8 tmp[16] __attribute__((aligned(16)));
    scale[0] = RowLength(&vf4_1cad20, &vq, &g_a1, mtx);
    scale[1] = RowLength(&vf4_1cad20, &vq, &g_a1, mtx + 0x10);
    scale[2] = RowLength(&vf4_1cad20, &vq, &g_a1, mtx + 0x20);
    ((s32 *)scale)[3] = 0;
    MatToRotPos_1cade0(rot, tmp, mtx);
    vf4_1cad20 = *(u128 *)(mtx + 0x30);
    vf4_1cad20 = rgv_mul(vf4_1cad20, RGV_W, RGV_VF0, RGV_VF0);
    *(u128 *)pos = vf4_1cad20;
}
