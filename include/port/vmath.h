/* Plain vector math for the game's former VU0 code (lane fvu0, RG_VU0_PLAIN;
 * docs/NATIVE-CPU.md section 10).
 *
 * The files tools/vu0/vu0plain.py writes (vu0plain/<relpath>) compute on
 * ordinary local values: every former VU register a function uses is a local
 * rg_u128 (four float lanes), ACC is a local, Q is a local float, an EE GPR
 * the old asm named as a temporary is a local rg_u128.  There is no register
 * file, no register numbers and no instruction helpers: the functions below
 * are value functions (a lane mask picks which lanes of the result come from
 * the operation and which from `d`), the same shape as the mwcc intrinsics the
 * decomp writes (`v5 = rgv_mul(v5, RGV_XYZ, v4, v4)`).
 *
 * Float rules (identical, bit for bit, to RG_VU0_MODE=native's port/vu0.h,
 * which the run hash was recorded with): IEEE single, round per the current
 * MXCSR, with the VU rule kept where the two part ways in a way game code
 * can see -- a non-finite result or an exponent-255 input is recomputed with
 * the VU clamp (+-0x7FFFFFFF, the VU maximum), x / 0 = +-max (sign xor),
 * sqrt takes |x|, an add / subtract with +-1.5*2^23 as an operand rounds
 * toward zero (the round-to-integer idiom of VecWrapAngle_1cbe90,
 * VecSinCos_1cbfb0), float -> int saturates.  madd / msub are a rounded
 * product, then a rounded sum (never fused).  Lanes are handled as bit
 * patterns (u32), so a VU maximum (a NaN in IEEE) passes through unchanged.
 * tools/vu0/optest.c checks every function here against port/vu0.h.
 *
 * Masks and field selectors use the mwcc encoding: x = 8, y = 4, z = 2, w = 1.
 */
#ifndef RG_PORT_VMATH_H
#define RG_PORT_VMATH_H

#include "port/u128.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef unsigned int rgm_u32;
typedef int rgm_s32;
typedef unsigned long long rgm_u64;

typedef union rgv4 {
    float f[4];
    rgm_u32 u[4];
    rgm_s32 i[4];
} __attribute__((aligned(16))) rgv4;

enum {
    RGV_W = 1, RGV_Z = 2, RGV_ZW = 3, RGV_Y = 4, RGV_YW = 5, RGV_YZ = 6, RGV_YZW = 7,
    RGV_X = 8, RGV_XW = 9, RGV_XZ = 10, RGV_XZW = 11, RGV_XY = 12, RGV_XYW = 13,
    RGV_XYZ = 14, RGV_XYZW = 15
};
/* field selectors (one lane) */
enum { RGV_FX = 8, RGV_FY = 4, RGV_FZ = 2, RGV_FW = 1 };

/* (0, 0, 0, 1): what the old code read from vf0 */
#define RGV_VF0 ((rg_u128)0x3F800000u << 96)

/* ------------------------------------------------------------ lane rules */
static inline rgm_u32 rgm_f2u(float f) { rgm_u32 u; __builtin_memcpy(&u, &f, 4); return u; }
static inline float rgm_u2f(rgm_u32 u) { float f; __builtin_memcpy(&f, &u, 4); return f; }
static inline rgm_u64 rgm_d2u(double d) { rgm_u64 u; __builtin_memcpy(&u, &d, 8); return u; }
static inline double rgm_u2d(rgm_u64 u) { double d; __builtin_memcpy(&d, &u, 8); return d; }

/* VU-rule fallback: bits -> exact double (exp 0 = signed zero, exp 255 = 2^128 range) */
static inline double rgm_in(rgm_u32 b)
{
    rgm_u32 e = (b >> 23) & 0xFF;
    rgm_u64 s = (rgm_u64)(b >> 31) << 63;
    if (e == 0)
        return rgm_u2d(s);
    return rgm_u2d(s | ((rgm_u64)(e - 127 + 1023) << 52) | ((rgm_u64)(b & 0x7FFFFF) << 29));
}
/* double -> bits: truncate to 24 bits, clamp to +-max, flush tiny */
static inline rgm_u32 rgm_out(double v)
{
    rgm_u64 b = rgm_d2u(v);
    rgm_u32 s = (rgm_u32)(b >> 63) << 31;
    int e = (int)((b >> 52) & 0x7FF);
    int be;
    if (e == 0x7FF)
        return s | 0x7FFFFFFFu;
    be = e - 1023 + 127;
    if (e == 0 || be <= 0)
        return s;
    if (be > 255)
        return s | 0x7FFFFFFFu;
    return s | ((rgm_u32)be << 23) | (rgm_u32)((b >> 29) & 0x7FFFFF);
}
static inline int rgm_magic(rgm_u32 a, rgm_u32 b)
{
    return ((a & 0x7FFFFFFFu) == 0x4B400000u) | ((b & 0x7FFFFFFFu) == 0x4B400000u);
}
static inline int rgm_nonfinite(rgm_u32 r) { return (r & 0x7F800000u) == 0x7F800000u; }
static inline rgm_u32 rgm_add(rgm_u32 a, rgm_u32 b)
{
    rgm_u32 r = rgm_f2u(rgm_u2f(a) + rgm_u2f(b));
    if (__builtin_expect(rgm_nonfinite(r) | rgm_magic(a, b), 0))
        return rgm_out(rgm_in(a) + rgm_in(b));
    return r;
}
static inline rgm_u32 rgm_sub(rgm_u32 a, rgm_u32 b)
{
    rgm_u32 r = rgm_f2u(rgm_u2f(a) - rgm_u2f(b));
    if (__builtin_expect(rgm_nonfinite(r) | rgm_magic(a, b), 0))
        return rgm_out(rgm_in(a) - rgm_in(b));
    return r;
}
static inline rgm_u32 rgm_mul(rgm_u32 a, rgm_u32 b)
{
    rgm_u32 r = rgm_f2u(rgm_u2f(a) * rgm_u2f(b));
    if (__builtin_expect(rgm_nonfinite(r), 0))
        return rgm_out(rgm_in(a) * rgm_in(b));
    return r;
}
static inline rgm_u32 rgm_div(rgm_u32 a, rgm_u32 b)
{
    rgm_u32 r;
    if ((b & 0x7F800000u) == 0)
        return ((a ^ b) & 0x80000000u) | 0x7FFFFFFFu;
    r = rgm_f2u(rgm_u2f(a) / rgm_u2f(b));
    if (__builtin_expect(rgm_nonfinite(r) | rgm_nonfinite(a) | rgm_nonfinite(b), 0))
        return rgm_out(rgm_in(a) / rgm_in(b));
    return r;
}
static inline rgm_u32 rgm_sqrt(rgm_u32 a)
{
    if (__builtin_expect(rgm_nonfinite(a), 0))
        return rgm_out(__builtin_sqrt(__builtin_fabs(rgm_in(a)))) & 0x7FFFFFFFu;
    return rgm_f2u(__builtin_sqrtf(__builtin_fabsf(rgm_u2f(a))));
}
static inline rgm_u32 rgm_max(rgm_u32 a, rgm_u32 b) { return rgm_in(a) >= rgm_in(b) ? a : b; }
static inline rgm_u32 rgm_min(rgm_u32 a, rgm_u32 b) { return rgm_in(a) < rgm_in(b) ? a : b; }

/* Inlining (lane bmath): clang outlined rgv_op (op and mask then run-time values: a switch per lane) and some
   wrappers; with the four-lane path every lane op is forced inline, so op / mask / lane fold to constants, and
   the reference stays one out-of-line copy per object (the rare VU-rule fallback).  No float operation changes. */
#if !defined(RG_VMATH_SCALAR) && (defined(__clang__) || defined(__GNUC__)) &&     (defined(__SSE2__) || defined(__x86_64__) || defined(_M_X64))
#define RGV_INL static inline __attribute__((always_inline))
#define RGV_COLD static inline __attribute__((noinline, cold))
#else
#define RGV_INL static inline
#define RGV_COLD static inline
#endif

/* ----------------------------------------------------------- value plumbing */
RGV_INL rgv4 rgv_in(rg_u128 v) { rgv4 r; __builtin_memcpy(&r, &v, 16); return r; }
RGV_INL rg_u128 rgv_out(rgv4 v) { rg_u128 r; __builtin_memcpy(&r, &v, 16); return r; }
static inline int rgv_on(int mask, int k) { return (mask >> (3 - k)) & 1; }
static inline int rgv_k(int f) { return f == 8 ? 0 : f == 4 ? 1 : f == 2 ? 2 : 3; }
RGV_INL rgv4 rgv_bcv(rg_u128 b, int f)
{
    rgv4 t = rgv_in(b);
    rgm_u32 c = t.u[rgv_k(f)];
    t.u[0] = t.u[1] = t.u[2] = t.u[3] = c;
    return t;
}
RGV_INL rgv4 rgv_scv(float q)
{
    rgv4 t;
    t.u[0] = t.u[1] = t.u[2] = t.u[3] = rgm_f2u(q);
    return t;
}

static inline rg_u128 rgv_ld(const void *p) { rg_u128 v; __builtin_memcpy(&v, p, 16); return v; }
static inline void rgv_st(void *p, rg_u128 v) { __builtin_memcpy(p, &v, 16); }
static inline float rgv_f(rg_u128 v, int k) { return rgv_in(v).f[k]; }

enum { RGV_OADD, RGV_OSUB, RGV_OMUL, RGV_OMAX, RGV_OMIN, RGV_OMADD, RGV_OMSUB };
/* The reference: one lane at a time with the rules above.  rgv_op below runs all four lanes at once
   (RGV_SIMD) and falls back to this whole function when any selected lane needs a VU rule. */
RGV_COLD rg_u128 rgv_op_s(int op, rg_u128 d_, int mask, rg_u128 acc_, rg_u128 a_, rgv4 t)
{
    rgv4 d = rgv_in(d_), s = rgv_in(a_), c = rgv_in(acc_);
    int k;
    for (k = 0; k < 4; k++) {
        if (!rgv_on(mask, k))
            continue;
        switch (op) {
        case RGV_OADD: d.u[k] = rgm_add(s.u[k], t.u[k]); break;
        case RGV_OSUB: d.u[k] = rgm_sub(s.u[k], t.u[k]); break;
        case RGV_OMUL: d.u[k] = rgm_mul(s.u[k], t.u[k]); break;
        case RGV_OMAX: d.u[k] = rgm_max(s.u[k], t.u[k]); break;
        case RGV_OMIN: d.u[k] = rgm_min(s.u[k], t.u[k]); break;
        case RGV_OMADD: d.u[k] = rgm_add(c.u[k], rgm_mul(s.u[k], t.u[k])); break;
        case RGV_OMSUB: d.u[k] = rgm_sub(c.u[k], rgm_mul(s.u[k], t.u[k])); break;
        }
    }
    return rgv_out(d);
}

/* Four lanes at once (lane bmath, 2026-11-25).  The SSE packed instructions do, per lane, exactly the
   IEEE single operation the scalar code does (same MXCSR rounding / FTZ / DAZ; a product and a sum stay
   two rounded instructions, never fused: there is no FMA in the target and the operations are separate
   statements).  A lane whose scalar rule would take the VU path (non-finite result, a +-1.5*2^23
   operand, a max / min operand with exponent 0 or 255) sends the WHOLE operation to rgv_op_s, so the
   result is bit-identical to the reference in every case (tools/vu0/vmath_difftest.c).  Lanes outside
   the mask are computed and dropped (only MXCSR status flags see them; nothing reads those).
   -DRG_VMATH_SCALAR = the reference only. */
#if !defined(RG_VMATH_SCALAR) && (defined(__clang__) || defined(__GNUC__)) && \
    (defined(__SSE2__) || defined(__x86_64__) || defined(_M_X64))
#define RGV_SIMD 1
typedef float rgvx_f __attribute__((vector_size(16), aligned(16)));
typedef rgm_u32 rgvx_u __attribute__((vector_size(16), aligned(16)));
RGV_INL rgvx_u rgvx_in(rg_u128 v) { rgvx_u r; __builtin_memcpy(&r, &v, 16); return r; }
RGV_INL rgvx_u rgvx_in4(rgv4 v) { rgvx_u r; __builtin_memcpy(&r, &v, 16); return r; }
RGV_INL rg_u128 rgvx_out(rgvx_u v) { rg_u128 r; __builtin_memcpy(&r, &v, 16); return r; }
RGV_INL rgvx_u rgvx_lanes(int m)
{
    rgvx_u r = { 0u - (rgm_u32)((m >> 3) & 1), 0u - (rgm_u32)((m >> 2) & 1),
                 0u - (rgm_u32)((m >> 1) & 1), 0u - (rgm_u32)(m & 1) };
    return r;
}
RGV_INL int rgvx_any(rgvx_u b) { return (b[0] | b[1] | b[2] | b[3]) != 0u; }
RGV_INL rgvx_u rgvx_nonfinite(rgvx_u r) { return (rgvx_u)((r & 0x7F800000u) == 0x7F800000u); }
RGV_INL rgvx_u rgvx_magic(rgvx_u a) { return (rgvx_u)((a & 0x7FFFFFFFu) == 0x4B400000u); }
/* exponent 0 or 255: the max / min compare reads those through rgm_in (signed zero / 2^128 range) */
RGV_INL rgvx_u rgvx_odd(rgvx_u a)
{
    rgvx_u e = a & 0x7F800000u;
    return (rgvx_u)(e == 0u) | (rgvx_u)(e == 0x7F800000u);
}
RGV_INL rgvx_u rgvx_fadd(rgvx_u a, rgvx_u b) { return (rgvx_u)((rgvx_f)a + (rgvx_f)b); }
RGV_INL rgvx_u rgvx_fsub(rgvx_u a, rgvx_u b) { return (rgvx_u)((rgvx_f)a - (rgvx_f)b); }
RGV_INL rgvx_u rgvx_fmul(rgvx_u a, rgvx_u b) { return (rgvx_u)((rgvx_f)a * (rgvx_f)b); }
RGV_INL rgvx_u rgvx_sel(rgvx_u m, rgvx_u a, rgvx_u b) { return (a & m) | (b & ~m); }
#endif

RGV_INL rg_u128 rgv_op(int op, rg_u128 d_, int mask, rg_u128 acc_, rg_u128 a_, rgv4 t_)
{
#ifdef RGV_SIMD
    rgvx_u m = rgvx_lanes(mask), s = rgvx_in(a_), t = rgvx_in4(t_), r, p, bad;
    switch (op) {
    case RGV_OADD: r = rgvx_fadd(s, t); bad = rgvx_nonfinite(r) | rgvx_magic(s) | rgvx_magic(t); break;
    case RGV_OSUB: r = rgvx_fsub(s, t); bad = rgvx_nonfinite(r) | rgvx_magic(s) | rgvx_magic(t); break;
    case RGV_OMUL: r = rgvx_fmul(s, t); bad = rgvx_nonfinite(r); break;
    case RGV_OMAX:
        r = rgvx_sel((rgvx_u)((rgvx_f)s >= (rgvx_f)t), s, t); bad = rgvx_odd(s) | rgvx_odd(t); break;
    case RGV_OMIN:
        r = rgvx_sel((rgvx_u)((rgvx_f)s < (rgvx_f)t), s, t); bad = rgvx_odd(s) | rgvx_odd(t); break;
    case RGV_OMADD:
        p = rgvx_fmul(s, t);
        bad = rgvx_nonfinite(p);
        r = rgvx_fadd(rgvx_in(acc_), p);
        bad |= rgvx_nonfinite(r) | rgvx_magic(rgvx_in(acc_)) | rgvx_magic(p);
        break;
    case RGV_OMSUB:
        p = rgvx_fmul(s, t);
        bad = rgvx_nonfinite(p);
        r = rgvx_fsub(rgvx_in(acc_), p);
        bad |= rgvx_nonfinite(r) | rgvx_magic(rgvx_in(acc_)) | rgvx_magic(p);
        break;
    default:
        return rgv_op_s(op, d_, mask, acc_, a_, t_);
    }
    if (__builtin_expect(!rgvx_any(bad & m), 1))
        return rgvx_out(rgvx_sel(m, r, rgvx_in(d_)));
#endif
    return rgv_op_s(op, d_, mask, acc_, a_, t_);
}

/* lane-wise: lanes of `m` = a op b, the others = d */
RGV_INL rg_u128 rgv_add(rg_u128 d, int m, rg_u128 a, rg_u128 b) { return rgv_op(RGV_OADD, d, m, 0, a, rgv_in(b)); }
RGV_INL rg_u128 rgv_sub(rg_u128 d, int m, rg_u128 a, rg_u128 b) { return rgv_op(RGV_OSUB, d, m, 0, a, rgv_in(b)); }
RGV_INL rg_u128 rgv_mul(rg_u128 d, int m, rg_u128 a, rg_u128 b) { return rgv_op(RGV_OMUL, d, m, 0, a, rgv_in(b)); }
RGV_INL rg_u128 rgv_max(rg_u128 d, int m, rg_u128 a, rg_u128 b) { return rgv_op(RGV_OMAX, d, m, 0, a, rgv_in(b)); }
RGV_INL rg_u128 rgv_min(rg_u128 d, int m, rg_u128 a, rg_u128 b) { return rgv_op(RGV_OMIN, d, m, 0, a, rgv_in(b)); }
/* b's lane f broadcast */
RGV_INL rg_u128 rgv_addbc(rg_u128 d, int m, rg_u128 a, rg_u128 b, int f) { return rgv_op(RGV_OADD, d, m, 0, a, rgv_bcv(b, f)); }
RGV_INL rg_u128 rgv_subbc(rg_u128 d, int m, rg_u128 a, rg_u128 b, int f) { return rgv_op(RGV_OSUB, d, m, 0, a, rgv_bcv(b, f)); }
RGV_INL rg_u128 rgv_mulbc(rg_u128 d, int m, rg_u128 a, rg_u128 b, int f) { return rgv_op(RGV_OMUL, d, m, 0, a, rgv_bcv(b, f)); }
RGV_INL rg_u128 rgv_maxbc(rg_u128 d, int m, rg_u128 a, rg_u128 b, int f) { return rgv_op(RGV_OMAX, d, m, 0, a, rgv_bcv(b, f)); }
RGV_INL rg_u128 rgv_minbc(rg_u128 d, int m, rg_u128 a, rg_u128 b, int f) { return rgv_op(RGV_OMIN, d, m, 0, a, rgv_bcv(b, f)); }
/* a scalar (the old Q / I) in every lane */
RGV_INL rg_u128 rgv_adds(rg_u128 d, int m, rg_u128 a, float s) { return rgv_op(RGV_OADD, d, m, 0, a, rgv_scv(s)); }
RGV_INL rg_u128 rgv_subs(rg_u128 d, int m, rg_u128 a, float s) { return rgv_op(RGV_OSUB, d, m, 0, a, rgv_scv(s)); }
RGV_INL rg_u128 rgv_muls(rg_u128 d, int m, rg_u128 a, float s) { return rgv_op(RGV_OMUL, d, m, 0, a, rgv_scv(s)); }
RGV_INL rg_u128 rgv_maxs(rg_u128 d, int m, rg_u128 a, float s) { return rgv_op(RGV_OMAX, d, m, 0, a, rgv_scv(s)); }
RGV_INL rg_u128 rgv_mins(rg_u128 d, int m, rg_u128 a, float s) { return rgv_op(RGV_OMIN, d, m, 0, a, rgv_scv(s)); }
/* c + a*b, c - a*b (product rounded, then the sum) */
RGV_INL rg_u128 rgv_madd(rg_u128 d, int m, rg_u128 c, rg_u128 a, rg_u128 b) { return rgv_op(RGV_OMADD, d, m, c, a, rgv_in(b)); }
RGV_INL rg_u128 rgv_msub(rg_u128 d, int m, rg_u128 c, rg_u128 a, rg_u128 b) { return rgv_op(RGV_OMSUB, d, m, c, a, rgv_in(b)); }
RGV_INL rg_u128 rgv_maddbc(rg_u128 d, int m, rg_u128 c, rg_u128 a, rg_u128 b, int f) { return rgv_op(RGV_OMADD, d, m, c, a, rgv_bcv(b, f)); }
RGV_INL rg_u128 rgv_msubbc(rg_u128 d, int m, rg_u128 c, rg_u128 a, rg_u128 b, int f) { return rgv_op(RGV_OMSUB, d, m, c, a, rgv_bcv(b, f)); }
RGV_INL rg_u128 rgv_madds(rg_u128 d, int m, rg_u128 c, rg_u128 a, float s) { return rgv_op(RGV_OMADD, d, m, c, a, rgv_scv(s)); }
RGV_INL rg_u128 rgv_msubs(rg_u128 d, int m, rg_u128 c, rg_u128 a, float s) { return rgv_op(RGV_OMSUB, d, m, c, a, rgv_scv(s)); }

/* cross-product halves: xyz of c - a.yzx * b.zxy (w = d.w); a.yzx * b.zxy (w = d.w) */
static inline rg_u128 rgv_opmsub(rg_u128 d_, rg_u128 c_, rg_u128 a_, rg_u128 b_)
{
    rgv4 d = rgv_in(d_), c = rgv_in(c_), s = rgv_in(a_), t = rgv_in(b_);
    d.u[0] = rgm_sub(c.u[0], rgm_mul(s.u[1], t.u[2]));
    d.u[1] = rgm_sub(c.u[1], rgm_mul(s.u[2], t.u[0]));
    d.u[2] = rgm_sub(c.u[2], rgm_mul(s.u[0], t.u[1]));
    return rgv_out(d);
}
static inline rg_u128 rgv_opmula(rg_u128 d_, rg_u128 a_, rg_u128 b_)
{
    rgv4 d = rgv_in(d_), s = rgv_in(a_), t = rgv_in(b_);
    d.u[0] = rgm_mul(s.u[1], t.u[2]);
    d.u[1] = rgm_mul(s.u[2], t.u[0]);
    d.u[2] = rgm_mul(s.u[0], t.u[1]);
    return rgv_out(d);
}

/* moves, rotation, abs */
static inline rg_u128 rgv_blend(rg_u128 d_, int m, rgv4 s)
{
    rgv4 d = rgv_in(d_);
    int k;
    for (k = 0; k < 4; k++)
        if (rgv_on(m, k))
            d.u[k] = s.u[k];
    return rgv_out(d);
}
static inline rg_u128 rgv_move(rg_u128 d, int m, rg_u128 a) { return rgv_blend(d, m, rgv_in(a)); }
/* (a.y, a.z, a.w, a.x) */
static inline rg_u128 rgv_rot(rg_u128 d, int m, rg_u128 a)
{
    rgv4 s = rgv_in(a), r;
    r.u[0] = s.u[1]; r.u[1] = s.u[2]; r.u[2] = s.u[3]; r.u[3] = s.u[0];
    return rgv_blend(d, m, r);
}
static inline rg_u128 rgv_abs(rg_u128 d, int m, rg_u128 a)
{
    rgv4 s = rgv_in(a);
    int k;
    for (k = 0; k < 4; k++)
        s.u[k] &= 0x7FFFFFFFu;
    return rgv_blend(d, m, s);
}

/* float -> fixed point with n fraction bits (toward zero, saturating) */
static inline rg_u128 rgv_ftoi(rg_u128 d, int m, int n, rg_u128 a)
{
    rgv4 s = rgv_in(a), r;
    int k;
    for (k = 0; k < 4; k++) {
        double v = rgm_in(s.u[k]) * (double)(1u << n);
        if (v >= 2147483647.0) r.i[k] = 0x7FFFFFFF;
        else if (v <= -2147483648.0) r.i[k] = (rgm_s32)0x80000000u;
        else r.i[k] = (rgm_s32)v;
    }
    return rgv_blend(d, m, r);
}
/* fixed point -> float: the decomp's intrinsic form (C conversion of the quotient) */
static inline rg_u128 rgv_itof(rg_u128 d, int m, int n, rg_u128 a)
{
    rgv4 s = rgv_in(a), r;
    int k;
    for (k = 0; k < 4; k++)
        r.f[k] = (float)((double)s.i[k] / (double)(1u << n));
    return rgv_blend(d, m, r);
}
/* fixed point -> float: the asm-port form (quotient truncated to 24 bits) */
static inline rg_u128 rgv_itof_t(rg_u128 d, int m, int n, rg_u128 a)
{
    rgv4 s = rgv_in(a), r;
    int k;
    for (k = 0; k < 4; k++)
        r.u[k] = rgm_out((double)s.i[k] / (double)(1u << n));
    return rgv_blend(d, m, r);
}

/* scalar results (the old Q): a.f / b.g, sqrt|b.g|, a.f / sqrt|b.g| */
static inline float rgv_div(rg_u128 a, int fa, rg_u128 b, int fb)
{
    return rgm_u2f(rgm_div(rgv_in(a).u[rgv_k(fa)], rgv_in(b).u[rgv_k(fb)]));
}
static inline float rgv_sqrt(rg_u128 b, int fb)
{
    return rgm_u2f(rgm_sqrt(rgv_in(b).u[rgv_k(fb)]));
}
static inline float rgv_rsqrt(rg_u128 a, int fa, rg_u128 b, int fb)
{
    return rgm_u2f(rgm_div(rgv_in(a).u[rgv_k(fa)], rgm_sqrt(rgv_in(b).u[rgv_k(fb)])));
}

/* clip test of a.xyz against +-|b.w|; returns the 24-bit judgement history
   (previous history shifted by 6, the new six bits below) */
static inline rgm_u32 rgv_clip(rgm_u32 hist, rg_u128 a_, rg_u128 b_)
{
    rgv4 a = rgv_in(a_), b = rgv_in(b_);
    double w = __builtin_fabs(rgm_in(b.u[3]));
    double x = rgm_in(a.u[0]), y = rgm_in(a.u[1]), z = rgm_in(a.u[2]);
    rgm_u32 f = 0;
    if (x > w) f |= 0x01;
    if (x < -w) f |= 0x02;
    if (y > w) f |= 0x04;
    if (y < -w) f |= 0x08;
    if (z > w) f |= 0x10;
    if (z < -w) f |= 0x20;
    return ((hist << 6) | f) & 0xFFFFFFu;
}

/* A 32-bit value widened into the low 64 bits of a 128-bit temporary, sign
   extended, the high 64 bits kept (what the old asm's `mfc1` / `cfc2` into a
   GPR temporary left there; a later full-width copy carries all four lanes). */
static inline rg_u128 rgv_w32(rg_u128 g, rgm_u32 v)
{
    rgv4 r = rgv_in(g);
    r.u[0] = v;
    r.u[1] = (rgm_u32)((rgm_s32)v >> 31);
    return rgv_out(r);
}
static inline rg_u128 rgv_wf(rg_u128 g, float f) { return rgv_w32(g, rgm_f2u(f)); }

/* The scale-rotate-translate matrix (src/native/math/mat_srt.c; the oracle's: src/sce/vu0/vu0_srt.c):
   the rows of diag(s) * Rx(r.x) * Ry(r.y) * Rz(r.z), row 3 = (t.xyz, 1). */
void rgv_srt(rgv4 out[4], const rgv4 *s, const rgv4 *r, const rgv4 *t);

#ifdef __cplusplus
}
#endif

#endif /* RG_PORT_VMATH_H */
