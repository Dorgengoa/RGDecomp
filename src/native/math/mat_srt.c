/* SPDX-License-Identifier: CC0-1.0 */
/* rgv_srt: the scale-rotate-translate matrix of MatFromSRTVu0_13bc90 / MatRotateVu0_13bc20
 * (port/vmath.h; docs/NATIVE-CPU.md section 9), as math:
 *
 *     rows 0-2 = diag(s) * Rx(r.x) * Ry(r.y) * Rz(r.z),   row 3 = (t.x, t.y, t.z, 1)
 *
 *     Rx = [1 0 0; 0 cx sx; 0 -sx cx]   Ry = [cy 0 -sy; 0 1 0; sy 0 cy]   Rz = [cz sz 0; -sz cz 0; 0 0 1]
 *
 * with the game's own sine / cosine approximation and its evaluation order, so the result is
 * bit-identical to the retail computation under port/vmath.h's float rules (ctest
 * native_math.srt compares against the oracle's transcription, src/sce/vu0/vu0_srt.c, on random
 * angles and the zero / zero-x-and-y cases).
 *
 * cos a (cos_poly): f = frac(|a| / 2pi) (range reduction: f = ceil(-|a| / 2pi) + |a| / 2pi),
 * u = |f - 1/2| - 1/4 in [-1/4, 1/4], cos a = sin(2 pi u) by the odd polynomial
 * 2pi u + P3 u^3 + P5 u^5 + P7 u^7 + P9 u^9; sin a = cos(a - pi/2).
 * Shortcuts: an angle that is zero (+-0 or a denormal) leaves its rotation out: x and y both
 * zero skip Rx * Ry, z zero skips Rz.
 * Signed zeros: every copied value goes through +0 + x (pz), as the retail computation does, and
 * the products by the rotations' 0 / 1 entries are carried out (they decide the signs of zeros).
 * (emurt fold: replaces src/native/vu0/vu0_srt.c + vmath_srt.c, the program transcription.) */
#ifdef RG_MATH_TEST   /* the comparison test links this next to the oracle's transcription */
#define rgv_srt rg_math_srt
#endif
#include "port/vmath.h"

typedef rgm_u32 u32;

#define ONE       0x3F800000u
#define HALF      0x3F000000u
#define QUARTER   0x3E800000u
#define HALF_PI   0x3FC90FD8u   /* 1.5707963 (one ulp under pi/2, the game's constant) */
#define M_INV_2PI 0xBE22F987u   /* -1/(2 pi) */
#define TWO_PI    0x40C90FDAu   /* 6.2831855 */
#define P3        0xC2255DE0u   /* -41.3417  ~ -(2pi)^3 / 3! */
#define P5        0x42A33457u   /*  81.6022  ~  (2pi)^5 / 5! */
#define P7        0xC2992661u   /* -76.575   ~ -(2pi)^7 / 7! */
#define P9        0x421ED7B7u   /*  39.7107  ~  (2pi)^9 / 9! */

static inline u32 pz(u32 x) { return rgm_add(0, x); }     /* +0 + x */
static inline u32 nz(u32 x) { return rgm_sub(0, x); }     /* +0 - x */
static inline u32 fabs_u(u32 x) { return x & 0x7FFFFFFFu; }
static inline u32 ceil_u(u32 x) { return rgm_f2u(__builtin_ceilf(rgm_u2f(x))); }
static inline int is_zero(u32 x) { return fabs_u(rgm_add(x, 0)) == 0; }

static u32 cos_poly(u32 a)
{
    u32 m = fabs_u(a);
    u32 n = ceil_u(rgm_mul(m, M_INV_2PI));                   /* -floor(|a| / 2pi) */
    u32 f = rgm_sub(n, rgm_mul(m, M_INV_2PI));               /* frac(|a| / 2pi) */
    u32 u = rgm_sub(fabs_u(rgm_sub(f, HALF)), QUARTER);
    u32 u2 = rgm_mul(u, u);
    u32 u4 = rgm_mul(u2, u2);
    u32 u8 = rgm_mul(u4, u4);
    u32 t3 = rgm_mul(rgm_mul(u, P3), u2);
    u32 t7 = rgm_mul(rgm_mul(u, P7), u2);
    u32 s = rgm_add(t3, rgm_mul(t7, u4));                     /* P3 u^3 + P7 u^7 */
    s = rgm_add(s, rgm_mul(rgm_mul(u, P5), u4));               /* + P5 u^5 */
    s = rgm_add(s, rgm_mul(u, TWO_PI));                        /* + 2pi u */
    return rgm_add(s, rgm_mul(rgm_mul(u, P9), u8));            /* + P9 u^9 */
}

/* row = row * R for R's rows a, b, c (3x3, w lane included): each lane a*x + b*y + c*z, left to right */
static void times3(u32 row[4], const u32 a[4], const u32 b[4], const u32 c[4])
{
    u32 x = row[0], y = row[1], z = row[2];
    int k;
    for (k = 0; k < 4; k++)
        row[k] = rgm_add(rgm_add(rgm_mul(a[k], x), rgm_mul(b[k], y)), rgm_mul(c[k], z));
}

void rgv_srt(rgv4 out[4], const rgv4 *s, const rgv4 *r, const rgv4 *t)
{
    u32 m[4][4] = {{pz(s->u[0]), 0, 0, 0},
                   {0, pz(s->u[1]), 0, 0},
                   {0, 0, pz(s->u[2]), 0},
                   {pz(t->u[0]), pz(t->u[1]), pz(t->u[2]), ONE}};
    int zx = is_zero(r->u[0]), zy = is_zero(r->u[1]), zz = is_zero(r->u[2]);
    int i;

    if (!(zx && zy)) {
        u32 ax = pz(r->u[0]), ay = pz(r->u[1]);
        u32 sx = cos_poly(rgm_sub(ax, HALF_PI)), cx = cos_poly(pz(ax));
        u32 sy = cos_poly(rgm_sub(ay, HALF_PI)), cy = cos_poly(rgm_mul(ONE, ay));
        u32 ya[4] = {pz(cy), 0, nz(sy), 0}, yb[4] = {0, ONE, 0, 0}, yc[4] = {pz(sy), 0, pz(cy), 0};
        u32 sy1 = m[1][1], sz2 = m[2][2];
        /* diag(s) * Rx: row 0 is (s.x, 0, 0) either way */
        m[1][1] = rgm_mul(sy1, cx);
        m[1][2] = pz(rgm_mul(sy1, sx));
        m[2][1] = nz(rgm_mul(sz2, sx));
        m[2][2] = rgm_mul(sz2, cx);
        for (i = 0; i < 3; i++)
            times3(m[i], ya, yb, yc);
    }
    if (!zz) {
        u32 az = pz(r->u[2]);
        u32 sz = cos_poly(rgm_sub(az, HALF_PI)), cz = cos_poly(pz(az));
        u32 za[4] = {pz(cz), pz(sz), 0, 0}, zb[4] = {nz(sz), pz(cz), 0, 0}, zc[4] = {0, 0, ONE, 0};
        for (i = 0; i < 3; i++)
            times3(m[i], za, zb, zc);
    }
    for (i = 0; i < 4; i++)
        __builtin_memcpy(&out[i], m[i], 16);
}
