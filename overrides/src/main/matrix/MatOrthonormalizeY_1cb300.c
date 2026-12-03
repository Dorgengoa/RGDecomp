/* rg-override: replaces game/src/main/matrix/MatOrthonormalizeY_1cb300.c sha256 8332fe5592aee0fe3e8291f3a17312744ecf5d2b6be8388861cbb438b6710706
 * why: lane vseam 2026-11-25 (approved): the VU0 normaliser runs under round to nearest (RG_ORTHO_RN, default 1):
 * the Vedan mine wall crack of play-test 1124a; out/vseam/REPORT.md.  Was a direct edit of the generated file. */
/* rgp:protos */
#define RGP_SELF_MatOrthonormalizeY_1cb300 1
#include "port/game_protos.h"
#line 1
#include "port/vmath.h" /* rg:vu0bind */
#include "types.h"
#include "port/vmath.h" /* was libvu0.h */
typedef rg_u128 u128;
#pragma vu0_mmi_reg_binding on
typedef u128 __attribute__((aligned(4))) rgvb_vz_1cb300_t; /* rg:vu0bind vf0 */
/* #define vz_1cb300 RG_VU0_BIND_VF(0, rgvb_vz_1cb300_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v4_1cb300_t; /* rg:vu0bind vf4 */
/* #define v4_1cb300 RG_VU0_BIND_VF(4, rgvb_v4_1cb300_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v5_1cb300_t; /* rg:vu0bind vf5 */
/* #define v5_1cb300 RG_VU0_BIND_VF(5, rgvb_v5_1cb300_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v6_1cb300_t; /* rg:vu0bind vf6 */
/* #define v6_1cb300 RG_VU0_BIND_VF(6, rgvb_v6_1cb300_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v7_1cb300_t; /* rg:vu0bind vf7 */
/* #define v7_1cb300 RG_VU0_BIND_VF(7, rgvb_v7_1cb300_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_v8_1cb300_t; /* rg:vu0bind vf8 */
/* #define v8_1cb300 RG_VU0_BIND_VF(8, rgvb_v8_1cb300_t)  (rg:vu0plain: a local of each function) */

typedef u128 __attribute__((aligned(4))) rgvb_acc_1cb300_t; /* rg:vu0bind ACC */
/* #define acc_1cb300 RG_VU0_BIND_ACC(rgvb_acc_1cb300_t)  (rg:vu0plain: a local of each function) */

typedef float __attribute__((aligned(4))) rgvb_q_1cb300_t; /* rg:vu0bind Q */
/* #define q_1cb300 RG_VU0_BIND_Q(rgvb_q_1cb300_t)  (rg:vu0plain: a local of each function) */


/* (lane vseam, 2026-11-25) This VU0 normaliser runs with the host's round to nearest, not the EE mode
 * (round toward zero): under round toward zero a unit row comes out 1 ulp short (m[0][2] = 0.99999994),
 * MatToRotPos_1cade0's asin(-m[0][2]) turns that into a 3.45e-4 rad yaw error, and map pieces that
 * MapDataPlaceModel_1e6dd0 places at +-90 degrees moved up to 0.3 units: a crack in the Vedan mine wall
 * (play-test 1124a).  Round to nearest matches the reference (PCSX2) bit for bit there; checked against
 * retail EE RAM: 293 of the 739 words where the two modes differ become retail-identical, 2 of 8,660
 * stop being (out/vseam/REPORT.md).  Golden route run hash unchanged.  RG_ORTHO_RN=0: the EE mode, as before. */
static unsigned ortho_rn_enter(void)
{
    static int on = -1;
    unsigned o = __builtin_ia32_stmxcsr();
    if (on < 0) {
        extern char *getenv(const char *);
        const char *e = getenv("RG_ORTHO_RN");
        on = !(e && e[0] == '0');
    }
    if (on && (o & 0x6000u)) {   /* rounding control != nearest: the EE mode */
        __builtin_ia32_ldmxcsr(o & ~0xE040u);
        __asm__ volatile("" ::: "memory");
        return o | 0x80000000u;
    }
    return 0;
}
static void ortho_rn_leave(const unsigned *o)
{
    if (*o & 0x80000000u) {
        __asm__ volatile("" ::: "memory");
        __builtin_ia32_ldmxcsr(*o & 0x7FFFFFFFu);
    }
}
void MatOrthonormalizeY_1cb300(u128 *d, u128 *m)
{   unsigned ortho_rn_o_ __attribute__((cleanup(ortho_rn_leave), unused)) = ortho_rn_enter();  rg_u128 v4_1cb300 = 0; rg_u128 v5_1cb300 = 0; rg_u128 v6_1cb300 = 0; rg_u128 v7_1cb300 = 0; rg_u128 v8_1cb300 = 0; rg_u128 acc_1cb300 = 0; float q_1cb300 = 0.0f;
    v5_1cb300 = m[1];
    v6_1cb300 = m[2];
    v7_1cb300 = m[3];
    if (d) {
        d = (u128 *)(s32)(u32)d;
    }
    v8_1cb300 = rgv_mul(v8_1cb300, RGV_XYZ, v5_1cb300, v5_1cb300);
    v8_1cb300 = rgv_addbc(v8_1cb300, RGV_X, v8_1cb300, v8_1cb300, RGV_FY);
    v8_1cb300 = rgv_addbc(v8_1cb300, RGV_X, v8_1cb300, v8_1cb300, RGV_FZ);
    do { q_1cb300 = rgv_sqrt(v8_1cb300, RGV_FX); v4_1cb300 = rgv_sub(v4_1cb300, RGV_W, RGV_VF0, RGV_VF0); } while (0);
    v8_1cb300 = rgv_adds(v8_1cb300, RGV_X, RGV_VF0, q_1cb300);
    v5_1cb300 = rgv_sub(v5_1cb300, RGV_W, RGV_VF0, RGV_VF0);
    q_1cb300 = rgv_div(RGV_VF0, RGV_FW, v8_1cb300, RGV_FX);
    v5_1cb300 = rgv_muls(v5_1cb300, RGV_XYZ, v5_1cb300, q_1cb300);
    acc_1cb300 = rgv_opmula(acc_1cb300, v5_1cb300, v6_1cb300);
    v4_1cb300 = rgv_opmsub(v4_1cb300, acc_1cb300, v6_1cb300, v5_1cb300);
    v8_1cb300 = rgv_mul(v8_1cb300, RGV_XYZ, v4_1cb300, v4_1cb300);
    v8_1cb300 = rgv_addbc(v8_1cb300, RGV_X, v8_1cb300, v8_1cb300, RGV_FY);
    v8_1cb300 = rgv_addbc(v8_1cb300, RGV_X, v8_1cb300, v8_1cb300, RGV_FZ);
    do { q_1cb300 = rgv_sqrt(v8_1cb300, RGV_FX); v6_1cb300 = rgv_sub(v6_1cb300, RGV_W, RGV_VF0, RGV_VF0); } while (0);
    v8_1cb300 = rgv_adds(v8_1cb300, RGV_X, RGV_VF0, q_1cb300);
    v7_1cb300 = rgv_mul(v7_1cb300, RGV_W, RGV_VF0, RGV_VF0);
    q_1cb300 = rgv_div(RGV_VF0, RGV_FW, v8_1cb300, RGV_FX);
    v4_1cb300 = rgv_muls(v4_1cb300, RGV_XYZ, v4_1cb300, q_1cb300);
    acc_1cb300 = rgv_opmula(acc_1cb300, v4_1cb300, v5_1cb300);
    v6_1cb300 = rgv_opmsub(v6_1cb300, acc_1cb300, v5_1cb300, v4_1cb300);
    if (d) {
        d = (u128 *)(s32)(u32)d;
    }
    d[0] = v4_1cb300;
    d[1] = v5_1cb300;
    d[2] = v6_1cb300;
    d[3] = v7_1cb300;
}
