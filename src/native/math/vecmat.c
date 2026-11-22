/* SPDX-License-Identifier: CC0-1.0 */
/* The game's vector / matrix library (docs/NATIVE-CPU.md section 9, PLAN.md D9): the 17
 * functions it calls under Sony's libvu0 names (sceVu0AddVector, sceVu0MulMatrix, ...; the game
 * objects call them by those names), written as plain float math on float[4] / float[4][4].
 *
 * Float rules: port/vmath.h's rgm_* (R22: IEEE single, round per MXCSR, the clamp rules where game
 * code can see them; docs/NATIVE-CPU.md section 2).  Values are carried as bit patterns (rgm_u32)
 * so a clamped maximum passes through unchanged.  Every function keeps the retail routine's
 * operation order and rounding steps, so the results are bit-identical to the retail routines
 * (ctest native_math.vecmat compares against the oracle library's transcription,
 * src/sce/vu0/libvu0.c, on random and edge inputs).  Two details of the retail arithmetic are
 * kept on purpose because they show in the results:
 *   - pz(x) = +0 + x where the retail routine copies a value through an add: -0 comes out +0;
 *   - sums are left to right, every product rounded before it is added (never fused).
 * Aliasing as retail: every source value is read before the destination is written
 * (sceVu0MulMatrix(m, m, m), sceVu0RotMatrix(m, m, r), ...).
 * (emurt fold: replaces src/native/vu0/libvu0_native.c, which was written on VU lanes.) */
#include "port/vmath.h"

#include <string.h>

#ifdef RG_MATH_TEST   /* the comparison test links this next to the oracle's libvu0.c */
#define VECMAT(n) rg_math_##n
#else
#define VECMAT(n) sceVu0##n
#endif

typedef rgm_u32 u32;
typedef float vec4[4];
typedef float mat4[4][4];

#define ONE 0x3F800000u

static inline u32 bits(float f) { return rgm_f2u(f); }
static inline void get4(u32 d[4], const float *p) { memcpy(d, p, 16); }
static inline void put4(float *p, const u32 s[4]) { memcpy(p, s, 16); }
static inline u32 pz(u32 x) { return rgm_add(0, x); }     /* +0 + x */
static inline u32 nz(u32 x) { return rgm_sub(0, x); }     /* +0 - x */

/* ---- vectors ------------------------------------------------------------ */

void VECMAT(AddVector)(vec4 v0, vec4 v1, vec4 v2)
{
    u32 a[4], b[4], d[4];
    int k;
    get4(a, v1);
    get4(b, v2);
    for (k = 0; k < 4; k++)
        d[k] = rgm_add(a[k], b[k]);
    put4(v0, d);
}

void VECMAT(SubVector)(vec4 v0, vec4 v1, vec4 v2)
{
    u32 a[4], b[4], d[4];
    int k;
    get4(a, v1);
    get4(b, v2);
    for (k = 0; k < 4; k++)
        d[k] = rgm_sub(a[k], b[k]);
    put4(v0, d);
}

void VECMAT(ScaleVector)(vec4 v0, vec4 v1, float t)
{
    u32 a[4], s = bits(t);
    int k;
    get4(a, v1);
    for (k = 0; k < 4; k++)
        a[k] = rgm_mul(a[k], s);
    put4(v0, a);
}

/* xyz scaled, w = the source's */
void VECMAT(ScaleVectorXYZ)(vec4 v0, vec4 v1, float t)
{
    u32 a[4], s = bits(t);
    int k;
    get4(a, v1);
    for (k = 0; k < 3; k++)
        a[k] = rgm_mul(a[k], s);
    put4(v0, a);
}

/* v0 = v1 * (1 / t): the reciprocal first, then the products (two roundings) */
void VECMAT(DivVector)(vec4 v0, vec4 v1, float t)
{
    u32 a[4], q = rgm_div(ONE, bits(t));
    int k;
    get4(a, v1);
    for (k = 0; k < 4; k++)
        a[k] = rgm_mul(a[k], q);
    put4(v0, a);
}

/* v0 = v1 * t + v2 * (1 - t), each product rounded, then the sum */
void VECMAT(InterVector)(vec4 v0, vec4 v1, vec4 v2, float t)
{
    u32 a[4], b[4], d[4], s = bits(t), u = rgm_sub(ONE, s);
    int k;
    get4(a, v1);
    get4(b, v2);
    for (k = 0; k < 4; k++)
        d[k] = rgm_add(rgm_mul(a[k], s), rgm_mul(b[k], u));
    put4(v0, d);
}

/* The game declares it both void and returning a pointer; returning dst keeps both kinds of
 * caller defined. */
void *VECMAT(CopyVector)(vec4 v0, vec4 v1)
{
    memmove(v0, v1, 16);
    return v0;
}

/* (x*x' + y*y') + z*z' */
float VECMAT(InnerProduct)(vec4 v0, vec4 v1)
{
    u32 a[4], b[4];
    get4(a, v0);
    get4(b, v1);
    return rgm_u2f(rgm_add(rgm_add(rgm_mul(a[0], b[0]), rgm_mul(a[1], b[1])), rgm_mul(a[2], b[2])));
}

/* v0 = v1 x v2, w = 0 */
void VECMAT(OuterProduct)(vec4 v0, vec4 v1, vec4 v2)
{
    u32 a[4], b[4], d[4];
    get4(a, v1);
    get4(b, v2);
    d[0] = rgm_sub(rgm_mul(a[1], b[2]), rgm_mul(b[1], a[2]));
    d[1] = rgm_sub(rgm_mul(a[2], b[0]), rgm_mul(b[2], a[0]));
    d[2] = rgm_sub(rgm_mul(a[0], b[1]), rgm_mul(b[0], a[1]));
    d[3] = 0;
    put4(v0, d);
}

/* ---- matrices ----------------------------------------------------------- */

void VECMAT(CopyMatrix)(mat4 m0, mat4 m1)
{
    memmove(m0, m1, 64);
}

/* out = a[0] * v.x + a[1] * v.y + a[2] * v.z + a[3] * v.w, summed left to right: the row vector v
 * times the matrix whose rows are a[] (the library's convention: a row of the result is that row
 * of the right matrix times the left one). */
static void row_times(u32 out[4], const u32 a[4][4], const u32 v[4])
{
    int k;
    for (k = 0; k < 4; k++) {
        u32 s = rgm_mul(a[0][k], v[0]);
        s = rgm_add(s, rgm_mul(a[1][k], v[1]));
        s = rgm_add(s, rgm_mul(a[2][k], v[2]));
        out[k] = rgm_add(s, rgm_mul(a[3][k], v[3]));
    }
}

/* m0 = m1 * m2: row i of m0 = row i of m2 times m1 */
void VECMAT(MulMatrix)(mat4 m0, mat4 m1, mat4 m2)
{
    u32 a[4][4], v[4], d[4];
    int i;
    memcpy(a, m1, 64);
    for (i = 0; i < 4; i++) {
        get4(v, m2[i]);
        row_times(d, a, v);
        put4(m0[i], d);
    }
}

void VECMAT(TransposeMatrix)(mat4 m0, mat4 m1)
{
    u32 a[4][4], t[4][4];
    int r, c;
    memcpy(a, m1, 64);
    for (r = 0; r < 4; r++)
        for (c = 0; c < 4; c++)
            t[c][r] = a[r][c];
    memcpy(m0, t, 64);
}

/* Inverse of a rotation + translation matrix: the 3x3 part transposed, row 3 = -(t R^T) with w
 * kept from m1[3][3].  The w lanes of rows 0-2 are z = (t.x - t.x, t.y - t.y, t.z - t.z) (0 for a
 * finite t) and row 3 is z - t R^T, the retail routine's form. */
void VECMAT(InversMatrix)(mat4 m0, mat4 m1)
{
    u32 a[4][4], t[4], z[4], r[3][4], d[4];
    int k;
    memcpy(a, m1, 64);
    memcpy(t, a[3], 16);
    for (k = 0; k < 3; k++)
        z[k] = rgm_sub(t[k], t[k]);
    z[3] = t[3];
    for (k = 0; k < 3; k++) {
        r[k][0] = a[0][k];
        r[k][1] = a[1][k];
        r[k][2] = a[2][k];
        r[k][3] = z[k];
    }
    for (k = 0; k < 3; k++) {
        u32 s = rgm_mul(r[0][k], t[0]);
        s = rgm_add(s, rgm_mul(r[1][k], t[1]));
        s = rgm_add(s, rgm_mul(r[2][k], t[2]));
        d[k] = rgm_sub(z[k], s);
    }
    d[3] = z[3];
    put4(m0[0], r[0]);
    put4(m0[1], r[1]);
    put4(m0[2], r[2]);
    put4(m0[3], d);
}

/* ---- rotations ---------------------------------------------------------- */

/* Sony's odd sine polynomial (retail constants at 0x00445F60):
 *   sin a = a + K3 a^3 + K5 a^5 + K7 a^7 + K9 a^9, each term built as (K a) a^2 a^2 ..., summed
 *   from the a^3 term up, then +0 + the sum. */
#define K9 0x362E9C14u  /*  2.6019e-6 */
#define K7 0xB94FB21Fu  /* -1.9807e-4 */
#define K5 0x3C08873Eu  /*  8.3330e-3 */
#define K3 0xBE2AAAA4u  /* -0.16666 */

static u32 sin_poly(u32 a)
{
    u32 a2 = rgm_mul(a, a);
    u32 t3 = rgm_mul(rgm_mul(K3, a), a2);
    u32 t5 = rgm_mul(rgm_mul(rgm_mul(K5, a), a2), a2);
    u32 t7 = rgm_mul(rgm_mul(rgm_mul(rgm_mul(K7, a), a2), a2), a2);
    u32 t9 = rgm_mul(rgm_mul(rgm_mul(rgm_mul(rgm_mul(K9, a), a2), a2), a2), a2);
    u32 s = rgm_add(rgm_add(rgm_add(rgm_add(pz(a), t3), t5), t7), t9);
    return pz(s);
}

/* cos r and sin r of an angle |r| <= pi: cos r = sin(pi/2 - |r|) by the polynomial (the angle
 * arithmetic in single precision as the retail prologue does it), sin r = +-sqrt(1 - cos^2 r) with
 * the sign of r. */
static void cos_sin(float r, u32 *cos_r, u32 *sin_r)
{
    const float half_pi = rgm_u2f(0x3FC90FDBu);
    int neg = r < 0.0f;
    float a = neg ? half_pi + r : half_pi - r;
    u32 c = sin_poly(bits(a));
    u32 s = pz(rgm_sqrt(rgm_sub(ONE, rgm_mul(c, c))));
    *cos_r = c;
    *sin_r = neg ? nz(s) : pz(s);
}

/* m0 = rows of m1 times R (R's rows r[0..3]) */
static void apply_rot(mat4 m0, mat4 m1, const u32 r[4][4])
{
    u32 v[4], d[4];
    int i;
    for (i = 0; i < 4; i++) {
        get4(v, m1[i]);
        row_times(d, r, v);
        put4(m0[i], d);
    }
}

/* Rz(rz) = [c s 0 0; -s c 0 0; 0 0 1 0; 0 0 0 1] applied to the rows of m1 */
void VECMAT(RotMatrixZ)(mat4 m0, mat4 m1, float rz)
{
    u32 R[4][4], c, s;
    cos_sin(rz, &c, &s);
    memset(R, 0, sizeof R);
    R[0][0] = pz(c);
    R[0][1] = pz(s);
    R[1][0] = nz(s);
    R[1][1] = pz(c);
    R[2][2] = ONE;
    R[3][3] = ONE;
    apply_rot(m0, m1, R);
}

/* Rx(rx) = [1 0 0 0; 0 c s 0; 0 -s c 0; 0 0 0 1] */
void VECMAT(RotMatrixX)(mat4 m0, mat4 m1, float rx)
{
    u32 R[4][4], c, s;
    cos_sin(rx, &c, &s);
    memset(R, 0, sizeof R);
    R[0][0] = ONE;
    R[1][1] = pz(c);
    R[1][2] = pz(s);
    R[2][1] = nz(s);
    R[2][2] = pz(c);
    R[3][3] = ONE;
    apply_rot(m0, m1, R);
}

/* Ry(ry) = [c 0 -s 0; 0 1 0 0; s 0 c 0; 0 0 0 1] */
void VECMAT(RotMatrixY)(mat4 m0, mat4 m1, float ry)
{
    u32 R[4][4], c, s;
    cos_sin(ry, &c, &s);
    memset(R, 0, sizeof R);
    R[0][0] = pz(c);
    R[0][2] = nz(s);
    R[1][1] = ONE;
    R[2][0] = pz(s);
    R[2][2] = pz(c);
    R[3][3] = ONE;
    apply_rot(m0, m1, R);
}

/* m0 = m1 rotated by z, then y, then x */
void VECMAT(RotMatrix)(mat4 m0, mat4 m1, vec4 rot)
{
    VECMAT(RotMatrixZ)(m0, m1, rot[2]);
    VECMAT(RotMatrixY)(m0, m0, rot[1]);
    VECMAT(RotMatrixX)(m0, m0, rot[0]);
}
