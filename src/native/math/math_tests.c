/* SPDX-License-Identifier: CC0-1.0 */
/* rg-native-math-tests (docs/NATIVE-CPU.md section 9):
 *   native_math.vecmat  src/native/math/vecmat.c (compiled here with RG_MATH_TEST: rg_math_* names)
 *                       against src/sce/vu0/libvu0.c (the oracle's transcription of Sony's routines,
 *                       rg_sce_vu0 in the same RG_VU0_MODE): every output word bit-identical, on
 *                       random vectors / matrices / angles and on edge values (signed zeros,
 *                       denormals, exponent-255 words, huge, tiny), and in every aliasing form the
 *                       game uses (dst == src);
 *   native_math.srt     src/native/math/mat_srt.c (rg_math_srt) against src/sce/vu0/vu0_srt.c (the
 *                       oracle's transcription of the game's VU0 program, rg_vu0_srt in the same
 *                       mode): bit-identical on random scale / angle / translation, the zero and
 *                       zero-x-and-y angle cases, -0 and denormal angles, large angles, any bits.
 * `--wrong` flips one output bit of the native side (the control must fail). */
#include "port/vmath.h"   /* not sce_vu0.h: its VU0 model header declares rg_vu0_srt on the model's lane type */

typedef float sceVu0FVECTOR[4] __attribute__((aligned(16)));
typedef float sceVu0FMATRIX[4][4] __attribute__((aligned(16)));

#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* the reference: src/sce/vu0/libvu0.c (rg_sce_vu0) */
#define R(n) sceVu0##n
void R(AddVector)(sceVu0FVECTOR, sceVu0FVECTOR, sceVu0FVECTOR);
void R(SubVector)(sceVu0FVECTOR, sceVu0FVECTOR, sceVu0FVECTOR);
void R(ScaleVector)(sceVu0FVECTOR, sceVu0FVECTOR, float);
void R(ScaleVectorXYZ)(sceVu0FVECTOR, sceVu0FVECTOR, float);
void R(DivVector)(sceVu0FVECTOR, sceVu0FVECTOR, float);
void R(InterVector)(sceVu0FVECTOR, sceVu0FVECTOR, sceVu0FVECTOR, float);
void R(OuterProduct)(sceVu0FVECTOR, sceVu0FVECTOR, sceVu0FVECTOR);
void R(CopyMatrix)(sceVu0FMATRIX, sceVu0FMATRIX);
void R(MulMatrix)(sceVu0FMATRIX, sceVu0FMATRIX, sceVu0FMATRIX);
void R(TransposeMatrix)(sceVu0FMATRIX, sceVu0FMATRIX);
void R(InversMatrix)(sceVu0FMATRIX, sceVu0FMATRIX);
void R(RotMatrixX)(sceVu0FMATRIX, sceVu0FMATRIX, float);
void R(RotMatrixY)(sceVu0FMATRIX, sceVu0FMATRIX, float);
void R(RotMatrixZ)(sceVu0FMATRIX, sceVu0FMATRIX, float);
void R(RotMatrix)(sceVu0FMATRIX, sceVu0FMATRIX, sceVu0FVECTOR);
void *R(CopyVector)(sceVu0FVECTOR, sceVu0FVECTOR);
float R(InnerProduct)(sceVu0FVECTOR, sceVu0FVECTOR);

#define N(n) rg_math_##n
void N(AddVector)(sceVu0FVECTOR, sceVu0FVECTOR, sceVu0FVECTOR);
void N(SubVector)(sceVu0FVECTOR, sceVu0FVECTOR, sceVu0FVECTOR);
void N(ScaleVector)(sceVu0FVECTOR, sceVu0FVECTOR, float);
void N(ScaleVectorXYZ)(sceVu0FVECTOR, sceVu0FVECTOR, float);
void N(DivVector)(sceVu0FVECTOR, sceVu0FVECTOR, float);
void N(InterVector)(sceVu0FVECTOR, sceVu0FVECTOR, sceVu0FVECTOR, float);
void *N(CopyVector)(sceVu0FVECTOR, sceVu0FVECTOR);
float N(InnerProduct)(sceVu0FVECTOR, sceVu0FVECTOR);
void N(OuterProduct)(sceVu0FVECTOR, sceVu0FVECTOR, sceVu0FVECTOR);
void N(CopyMatrix)(sceVu0FMATRIX, sceVu0FMATRIX);
void N(MulMatrix)(sceVu0FMATRIX, sceVu0FMATRIX, sceVu0FMATRIX);
void N(TransposeMatrix)(sceVu0FMATRIX, sceVu0FMATRIX);
void N(InversMatrix)(sceVu0FMATRIX, sceVu0FMATRIX);
void N(RotMatrixX)(sceVu0FMATRIX, sceVu0FMATRIX, float);
void N(RotMatrixY)(sceVu0FMATRIX, sceVu0FMATRIX, float);
void N(RotMatrixZ)(sceVu0FMATRIX, sceVu0FMATRIX, float);
void N(RotMatrix)(sceVu0FMATRIX, sceVu0FMATRIX, sceVu0FVECTOR);
void N(srt)(rgv4 out[4], const rgv4 *s, const rgv4 *r, const rgv4 *t);
void rg_vu0_srt(rgv4 out[4], const rgv4 *s, const rgv4 *r, const rgv4 *t);   /* src/sce/vu0/vu0_srt.c */

static uint32_t g_rng = 0x12345678u;
static int g_wrong, g_fail, g_checks;

static uint32_t rnd(void)
{
    g_rng ^= g_rng << 13;
    g_rng ^= g_rng >> 17;
    g_rng ^= g_rng << 5;
    return g_rng;
}

static const uint32_t k_edge[] = {
    0x00000000u, 0x80000000u, 0x3F800000u, 0xBF800000u, 0x00000001u, 0x807FFFFFu,
    0x7F7FFFFFu, 0xFF7FFFFFu, 0x7F800000u, 0x7FFFFFFFu, 0xFFFFFFFFu, 0x4B400000u,
    0xCB400000u, 0x00800000u, 0x3FC90FDBu, 0xC0490FDBu, 0x5F000000u, 0x20000000u,
};

static float rf(int edge)
{
    uint32_t u;
    float f;
    if (edge && (rnd() & 3) == 0)
        u = k_edge[rnd() % (sizeof k_edge / sizeof k_edge[0])];
    else {
        f = (float)((int32_t)rnd() % 200000) / 1000.0f;   /* -200..200 */
        return f;
    }
    memcpy(&f, &u, 4);
    return f;
}

static float rangle(int edge)
{
    if (edge && (rnd() & 7) == 0)
        return rf(1);
    return (float)((int32_t)rnd() % 31416) / 10000.0f;     /* |a| < pi */
}

static void fill(float *p, int n, int edge)
{
    int i;
    for (i = 0; i < n; i++)
        p[i] = rf(edge);
}

static void cmp(const char *what, int iter, const void *a, const void *b, int nwords)
{
    uint32_t x[16], y[16];
    int i;
    memcpy(x, a, (size_t)nwords * 4);
    memcpy(y, b, (size_t)nwords * 4);
    if (g_wrong && iter == 7)
        x[0] ^= 1;
    g_checks++;
    for (i = 0; i < nwords; i++)
        if (x[i] != y[i]) {
            if (g_fail < 20)
                fprintf(stderr, "%s iter %d word %d: native 0x%08X reference 0x%08X\n", what, iter, i,
                        x[i], y[i]);
            g_fail++;
            return;
        }
}

static int test_vecmat(void)
{
    int it;
    for (it = 0; it < 20000; it++) {
        int edge = it >= 10000;
        sceVu0FVECTOR a, b, ra, rb, rot;
        sceVu0FMATRIX m1, m2, ma, mb;
        float t = rf(edge), ang = rangle(edge);
        fill(a, 4, edge);
        fill(b, 4, edge);
        fill(&m1[0][0], 16, edge);
        fill(&m2[0][0], 16, edge);
        rot[0] = rangle(edge);
        rot[1] = rangle(edge);
        rot[2] = rangle(edge);
        rot[3] = 0;

#define V2(f) N(f)(ra, a, b); sceVu0##f(rb, a, b); cmp(#f, it, ra, rb, 4)
#define VT(f) N(f)(ra, a, t); sceVu0##f(rb, a, t); cmp(#f, it, ra, rb, 4)
        V2(AddVector);
        V2(SubVector);
        V2(OuterProduct);
        VT(ScaleVector);
        VT(DivVector);
        memcpy(ra, b, 16);
        memcpy(rb, b, 16);
        VT(ScaleVectorXYZ);
        N(InterVector)(ra, a, b, t);
        sceVu0InterVector(rb, a, b, t);
        cmp("InterVector", it, ra, rb, 4);
        {
            float x = N(InnerProduct)(a, b), y = sceVu0InnerProduct(a, b);
            cmp("InnerProduct", it, &x, &y, 1);
        }
        /* in place */
        memcpy(ra, a, 16);
        memcpy(rb, a, 16);
        N(AddVector)(ra, ra, ra);
        sceVu0AddVector(rb, rb, rb);
        cmp("AddVector(a,a,a)", it, ra, rb, 4);
        memcpy(ra, a, 16);
        memcpy(rb, a, 16);
        N(OuterProduct)(ra, ra, b);
        sceVu0OuterProduct(rb, rb, b);
        cmp("OuterProduct(a,a,b)", it, ra, rb, 4);

#define M2(f) N(f)(ma, m1, m2); sceVu0##f(mb, m1, m2); cmp(#f, it, ma, mb, 16)
        M2(MulMatrix);
        memcpy(ma, m1, 64);
        memcpy(mb, m1, 64);
        N(MulMatrix)(ma, ma, ma);
        sceVu0MulMatrix(mb, mb, mb);
        cmp("MulMatrix(m,m,m)", it, ma, mb, 16);
        memcpy(ma, m2, 64);
        memcpy(mb, m2, 64);
        N(MulMatrix)(ma, m1, ma);
        sceVu0MulMatrix(mb, m1, mb);
        cmp("MulMatrix(b,a,b)", it, ma, mb, 16);
        N(TransposeMatrix)(ma, m1);
        sceVu0TransposeMatrix(mb, m1);
        cmp("TransposeMatrix", it, ma, mb, 16);
        memcpy(ma, m1, 64);
        memcpy(mb, m1, 64);
        N(TransposeMatrix)(ma, ma);
        sceVu0TransposeMatrix(mb, mb);
        cmp("TransposeMatrix(m,m)", it, ma, mb, 16);
        N(InversMatrix)(ma, m1);
        sceVu0InversMatrix(mb, m1);
        cmp("InversMatrix", it, ma, mb, 16);
        memcpy(ma, m1, 64);
        memcpy(mb, m1, 64);
        N(InversMatrix)(ma, ma);
        sceVu0InversMatrix(mb, mb);
        cmp("InversMatrix(m,m)", it, ma, mb, 16);
        N(CopyMatrix)(ma, m1);
        sceVu0CopyMatrix(mb, m1);
        cmp("CopyMatrix", it, ma, mb, 16);
        N(CopyVector)(ra, a);
        sceVu0CopyVector(rb, a);
        cmp("CopyVector", it, ra, rb, 4);

#define MR(f) N(f)(ma, m1, ang); sceVu0##f(mb, m1, ang); cmp(#f, it, ma, mb, 16)
        MR(RotMatrixX);
        MR(RotMatrixY);
        MR(RotMatrixZ);
        N(RotMatrix)(ma, m1, rot);
        sceVu0RotMatrix(mb, m1, rot);
        cmp("RotMatrix", it, ma, mb, 16);
        memcpy(ma, m1, 64);
        memcpy(mb, m1, 64);
        N(RotMatrix)(ma, ma, rot);
        sceVu0RotMatrix(mb, mb, rot);
        cmp("RotMatrix(m,m)", it, ma, mb, 16);
    }
    printf("native_math.vecmat: %d comparisons, %d mismatches\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}

static float frand(float lo, float hi)
{
    return lo + (hi - lo) * (float)(rnd() & 0xFFFFFF) / 16777216.0f;
}

static int test_srt(void)
{
    int n, ncases = 0;
    g_fail = g_checks = 0;
    for (n = 0; n < 400000; n++) {
        rgv4 s, r, t, a[4], b[4];
        int k;
        for (k = 0; k < 4; k++) {
            s.f[k] = frand(-4.0f, 4.0f);
            t.f[k] = frand(-1000.0f, 1000.0f);
            r.f[k] = frand(-3.5f, 3.5f);
        }
        switch (n % 20) {           /* the shortcut cases and edge inputs */
        case 0: r.f[0] = r.f[1] = r.f[2] = 0.0f; break;                  /* no rotation */
        case 1: r.f[0] = r.f[1] = 0.0f; break;                           /* z only */
        case 2: r.f[2] = 0.0f; break;                                    /* x, y only */
        case 3: r.u[0] = 0x00012345u; r.u[1] = 0x80000000u; break;       /* denormal / -0 = zero */
        case 4: r.f[rnd() % 3] = frand(-100.0f, 100.0f); break;          /* large angle */
        case 5: r.f[rnd() % 3] = (rnd() & 1) ? 3.14159265f : -1.57079633f; break;
        case 6: r.u[rnd() % 3] = rnd(); break;                           /* any bits */
        case 7: s.u[rnd() % 3] = 0x00000001u; break;                     /* denormal scale */
        case 8: r.u[0] = r.u[1] = r.u[2] = 0x80000000u; break;           /* all -0 */
        case 9: r.u[2] = 0x80000000u; s.f[rnd() % 3] = -0.0f; break;     /* -0 z, -0 scale */
        case 10: s.u[rnd() % 4] = k_edge[rnd() % (sizeof k_edge / sizeof k_edge[0])];
                 r.u[rnd() % 3] = k_edge[rnd() % (sizeof k_edge / sizeof k_edge[0])]; break;
        case 11: t.u[rnd() % 4] = k_edge[rnd() % (sizeof k_edge / sizeof k_edge[0])]; break;
        case 12: r.f[0] = 0.0f; break;                                   /* x zero, y not */
        case 13: r.f[1] = 0.0f; break;                                   /* y zero, x not */
        case 14: r.f[rnd() % 3] = frand(-1e6f, 1e6f); break;             /* huge angle */
        default: break;
        }
        ncases++;
        N(srt)(a, &s, &r, &t);
        rg_vu0_srt(b, &s, &r, &t);
        cmp("srt", n, a, b, 16);
    }
    printf("native_math.srt: %d cases, %d mismatches\n", ncases, g_fail);
    return g_fail ? 1 : 0;
}

int main(int argc, char **argv)
{
    int i, srt = 0, vecmat = 0;
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--wrong"))
            g_wrong = 1;
        else if (!strcmp(argv[i], "srt"))
            srt = 1;
        else if (!strcmp(argv[i], "vecmat"))
            vecmat = 1;
    }
    if (!srt && !vecmat)
        srt = vecmat = 1;
    if (vecmat && test_vecmat())
        return 1;
    if (srt && test_srt())
        return 1;
    return 0;
}
