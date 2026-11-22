/* SPDX-License-Identifier: CC0-1.0 */
/* The object program's derived rows (nr_const.h; docs/NATIVE-RENDER.md "Constants from the game"): math only, on the
 * named rows of a draw's constant block (nr_vu1.h NRQ_*).  emurt (lane scene): the packet-size read and the game-memory
 * reads of the remembered constant packets are gone; constants are the rows the builders hand (nr_api3d_rows). */
#include "nr_const.h"

#include <math.h>
#include <string.h>

/* The arithmetic of the program the game wrote for these rows (pixel identity): every product and sum is computed in
 * double and chopped toward zero to a single; results below 2^-126 flush to zero (a multiply-add is
 * chop(acc + chop(a * b))).  The exponent-255 range does not occur in these matrices. */
static inline float vchop(double v)
{
    float f = (float)v;
    uint32_t u;
    memcpy(&u, &f, 4);
    if ((double)fabsf(f) > fabs(v)) u -= 1;          /* one ulp toward zero (f is not 0 here) */
    if ((u & 0x7F800000u) == 0) u &= 0x80000000u;    /* below 2^-126: flush to (signed) zero */
    memcpy(&f, &u, 4);
    return f;
}
static float vmul(float a, float b) { return vchop((double)a * (double)b); }
static float vadd(float a, float b) { return vchop((double)a + (double)b); }

/* o = M x, M given by its four columns (rows of the block), accumulated x, y, z, w */
static void mulv(float o[4], const nr_qw *cols, const float x[4])
{
    int k;
    for (k = 0; k < 4; k++) {
        float a = vmul(cols[0].f[k], x[0]);
        a = vadd(a, vmul(cols[1].f[k], x[1]));
        a = vadd(a, vmul(cols[2].f[k], x[2]));
        o[k] = vadd(a, vmul(cols[3].f[k], x[3]));
    }
}

/* the derived rows of an object matrix R (rows R0..R3 at NRQ_OBJMTX), with the view V (columns at NRQ_VIEW), the
 * projection P (columns at NRQ_PROJ), the clip projection Q (columns at NRQ_CLIPPROJ) and the light directions L
 * (columns at NRQ_LIGHTMTX):
 *   NRQ_SCREEN + i = P V Ri,  NRQ_CLIP + i = Q V Ri          (i = 0..3)
 *   NRQ_NRMMTX + i = Ri.xyz / |Ri.xyz|, w kept               (i = 0..2; the reciprocal length in double, chopped)
 *   NRQ_LIGHTDIR + i = L (NRQ_NRMMTX + i).xyz                (i = 0..2)
 *   NRQ_HAND.z = sign of (R0 x R1) . R2 (+1 / -1) */
void nr_const_prog0(nr_cblock *b)
{
    nr_qw *c = b->c;
    float vr[4][4], t[4];
    int i, k;
    for (i = 0; i < 4; i++) {
        mulv(vr[i], &c[NRQ_VIEW], c[NRQ_OBJMTX + i].f);       /* V Ri */
        mulv(t, &c[NRQ_PROJ], vr[i]);                         /* P V Ri */
        memcpy(c[NRQ_SCREEN + i].f, t, 16);
        mulv(t, &c[NRQ_CLIPPROJ], vr[i]);                     /* Q V Ri */
        memcpy(c[NRQ_CLIP + i].f, t, 16);
    }
    for (i = 0; i < 3; i++) {
        const float *r = c[NRQ_OBJMTX + i].f;
        double s = (double)r[0] * r[0] + (double)r[1] * r[1] + (double)r[2] * r[2];
        float rl = s > 0.0 ? vchop(1.0 / sqrt(s)) : 0.0f;
        c[NRQ_NRMMTX + i].f[0] = vmul(r[0], rl);
        c[NRQ_NRMMTX + i].f[1] = vmul(r[1], rl);
        c[NRQ_NRMMTX + i].f[2] = vmul(r[2], rl);
        c[NRQ_NRMMTX + i].f[3] = r[3];
    }
    for (i = 0; i < 3; i++) {
        const float *n = c[NRQ_NRMMTX + i].f;
        for (k = 0; k < 4; k++) {
            float a = vmul(c[NRQ_LIGHTMTX].f[k], n[0]);
            a = vadd(a, vmul(c[NRQ_LIGHTMTX + 1].f[k], n[1]));
            c[NRQ_LIGHTDIR + i].f[k] = vadd(a, vmul(c[NRQ_LIGHTMTX + 2].f[k], n[2]));
        }
    }
    {
        /* sign of (R0 x R1) . R2, the x products first, then y, then z */
        const float *r0 = c[NRQ_OBJMTX].f, *r1 = c[NRQ_OBJMTX + 1].f, *r2 = c[NRQ_OBJMTX + 2].f;
        float x = vmul(vadd(vmul(r0[1], r1[2]), -vmul(r0[2], r1[1])), r2[0]);
        float y = vmul(vadd(vmul(r0[2], r1[0]), -vmul(r0[0], r1[2])), r2[1]);
        float z = vmul(vadd(vmul(r0[0], r1[1]), -vmul(r0[1], r1[0])), r2[2]);
        float d = vadd(vadd(x, y), z);
        c[NRQ_HAND].f[2] = d < 0.0f ? -1.0f : 1.0f;
    }
    for (i = NRQ_NRMMTX; i < NRQ_BATCH; i++) b->wr[i] = 1;   /* the normalised rows, screen and clip matrices */
    b->wr[NRQ_NRMMTX + 3] = 0;
    for (i = 0; i < 3; i++) b->wr[NRQ_LIGHTDIR + i] = 1;
    b->wr[NRQ_HAND] = 1;
}
