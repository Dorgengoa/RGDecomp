/* SPDX-License-Identifier: CC0-1.0 */
/* The mesh vertex stage on the CPU (nr_meshvs.h, docs/NATIVE-RENDER.md "The model program"). */
#include "nr_meshvs.h"

#include <math.h>
#include <string.h>

 /* 0x43F100 */

/* kind 0x43F100 (NRV_REFLECT): the reflection map (listing out/nrender/dis/vu1_43F100_*):
 * world = qw60..63 x p, V = normalise(world - qw28), N = qw64..66 x n, d = V.N,
 * u = (V.x - 2 d N.x + 1) / 2, v = (V.z - 2 d N.z + 1) / 2 */
static void reflect_uv(const nr_qw *c, const float p[3], const float n[3], float uv[2])
{
    float w[3], nn[3], l, d;
    int k;
    for (k = 0; k < 3; k++) {
        w[k] = c[60].f[k] * p[0] + c[61].f[k] * p[1] + c[62].f[k] * p[2] + c[63].f[k] - c[NRQ_CAMPOS].f[k];
        nn[k] = c[NRQ_NRMMTX].f[k] * n[0] + c[NRQ_NRMMTX + 1].f[k] * n[1] + c[NRQ_NRMMTX + 2].f[k] * n[2];
    }
    l = sqrtf(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
    l = l > 0.0f ? 1.0f / l : 0.0f;
    for (k = 0; k < 3; k++) w[k] *= l;
    d = w[0] * nn[0] + w[1] * nn[1] + w[2] * nn[2];
    d += d;
    uv[0] = (w[0] - d * nn[0] + 1.0f) * 0.5f;
    uv[1] = (w[2] - d * nn[2] + 1.0f) * 0.5f;
}

/* the decode pieces' skin weight scale: LOI 0x3B808081 (0.00392157f would be 0x3B808083) */
#define NR_W255 (nr_w255.f)
static const union { uint32_t u; float f; } nr_w255 = { 0x3B808081u };


/* The shader's per-vertex math (nr_mesh.hlsli VS_nr) for one decoded vertex. */
int nr_meshvs_vertex(const nr_qw *c, const nr_qw *bones768, int variant, const int16_t pos[3], const int8_t nrm[3],
                     const int16_t uvb[2], const uint8_t col[4], const uint8_t bone[4], const uint8_t wgt[4],
                     nr_vout *o)
{
    float p[3], n[3], uv[2], cc[4], mat[4], clip[4], q;
    int k;
    for (k = 0; k < 3; k++) {
        p[k] = (float)pos[k] * (1.0f / 32768.0f) * c[NRQ_POSSCALE].f[k];
        n[k] = (float)nrm[k] * (1.0f / 32768.0f) * c[NRQ_NRMSCALE].f[k];
    }
    if (variant & NRV_SKIN) {
        float ap[3] = { 0, 0, 0 }, an[3] = { 0, 0, 0 };
        int b;
        for (b = 0; b < 4; b++) {
            float w = (float)wgt[b] * NR_W255;
            const float *r0, *r1, *r2, *r3;
            if (w == 0.0f) continue;
            r0 = bones768[bone[b]].f; r1 = bones768[bone[b] + 1].f; r2 = bones768[bone[b] + 2].f; r3 = bones768[bone[b] + 3].f;
            for (k = 0; k < 3; k++) {
                ap[k] += r0[k] * p[0] * w + r1[k] * p[1] * w + r2[k] * p[2] * w + r3[k] * w;
                an[k] += r0[k] * n[0] * w + r1[k] * n[1] * w + r2[k] * n[2] * w;
            }
        }
        for (k = 0; k < 3; k++) { p[k] = ap[k]; n[k] = an[k]; }
    }
    {
        float wb = (variant & NRV_UVWIDE) ? 32768.0f : 0.0f;   /* (cut3d3) nr_mesh.h uvwide */
        uv[0] = ((float)uvb[0] + wb) * (1.0f / 32768.0f) * c[NRQ_UVSCALE].f[0];
        uv[1] = ((float)uvb[1] + wb) * (1.0f / 32768.0f) * c[NRQ_UVSCALE].f[1];
    }
    if (variant & NRV_UVSCROLL) { uv[0] += c[NRQ_UVOFS].f[0]; uv[1] += c[NRQ_UVOFS].f[1]; }
    {
        float m82[4];
        memcpy(m82, c[NRQ_COLMUL].f, 16);
        m82[3] *= c[NRQ_FLAGS].f[3];
        for (k = 0; k < 4; k++) {
            if (c[NRQ_MAT].u[1] & 0x200) mat[k] = m82[k] * c[NRQ_MATCOL2].f[k];
            else mat[k] = m82[k] * c[NRQ_MATCOL].f[k] + (k < 3 ? c[NRQ_COLADD].f[k] : 0.0f) * 128.0f;
        }
    }
    if (variant & NRV_ENVMAP) {
        float e[3][2];
        for (k = 0; k < 3; k++) {
            const float *rr = c[NRQ_NRMMTX + k].f;
            e[k][0] = c[NRQ_VIEW].f[0] * rr[0] + c[NRQ_VIEW + 1].f[0] * rr[1] + c[NRQ_VIEW + 2].f[0] * rr[2];
            e[k][1] = c[NRQ_VIEW].f[1] * rr[0] + c[NRQ_VIEW + 1].f[1] * rr[1] + c[NRQ_VIEW + 2].f[1] * rr[2];
        }
        uv[0] = (e[0][0] * n[0] + e[1][0] * n[1] + e[2][0] * n[2] + 1.0f) * 0.5f;
        uv[1] = (e[0][1] * n[0] + e[1][1] * n[1] + e[2][1] * n[2] + 1.0f) * 0.5f;
    }
    if (variant & NRV_REFLECT) reflect_uv(c, p, n, uv);
    if (variant & NRV_LIGHT) {
        float d[4];
        for (k = 0; k < 4; k++) {
            d[k] = c[NRQ_LIGHTDIR].f[k] * n[0] + c[NRQ_LIGHTDIR + 1].f[k] * n[1] + c[NRQ_LIGHTDIR + 2].f[k] * n[2];
            if (d[k] < 0.0f) d[k] = 0.0f;
        }
        for (k = 0; k < 3; k++) {
            float m = c[NRQ_COLMUL].f[k];
            cc[k] = c[NRQ_LIGHTCOL + 4].f[k] * m + c[NRQ_LIGHTCOL].f[k] * m * d[0] + c[NRQ_LIGHTCOL + 1].f[k] * m * d[1] +
                    c[NRQ_LIGHTCOL + 2].f[k] * m * d[2] + c[NRQ_LIGHTCOL + 3].f[k] * m * d[3];
        }
        cc[3] = c[NRQ_LIGHTCOL + 4].f[3] * c[NRQ_COLMUL].f[3] * c[NRQ_FLAGS].f[3];
        if (variant & NRV_VCOL) {   /* 0x43B120 */
            float vc[4];
            for (k = 0; k < 4; k++) vc[k] = (float)col[k] * (256.0f / 32768.0f);
            for (k = 0; k < 3; k++) cc[k] = (c[NRQ_MAT].u[1] & 0x100) ? cc[k] + vc[k] * 128.0f : cc[k] * vc[k];
            cc[3] *= vc[3];
        }
    } else if (variant & NRV_VCOL) {
        for (k = 0; k < 4; k++) cc[k] = mat[k] * ((float)col[k] * (256.0f / 32768.0f));
    } else {
        for (k = 0; k < 4; k++) cc[k] = mat[k];
    }
    if (variant & NRV_REFRACT) {
        /* kind 0x43ECD0: the vertex through the clip matrix (xyw), around the
         * object origin (qw75 / qw75.w), y flipped, scaled by 82.z, offset by
         * (82.xy - 1) * 0.05, to 0..1; output 0x43E380: RGB 128 */
        float cx = c[NRQ_CLIP].f[0] * p[0] + c[NRQ_CLIP + 1].f[0] * p[1] + c[NRQ_CLIP + 2].f[0] * p[2] + c[NRQ_CLIP + 3].f[0];
        float cy = c[NRQ_CLIP].f[1] * p[0] + c[NRQ_CLIP + 1].f[1] * p[1] + c[NRQ_CLIP + 2].f[1] * p[2] + c[NRQ_CLIP + 3].f[1];
        float cw = c[NRQ_CLIP].f[3] * p[0] + c[NRQ_CLIP + 1].f[3] * p[1] + c[NRQ_CLIP + 2].f[3] * p[2] + c[NRQ_CLIP + 3].f[3];
        float qc = 1.0f / cw, qo = 1.0f / c[NRQ_CLIP + 3].f[3];
        float ox = c[NRQ_CLIP + 3].f[0] * qo, oy = -(c[NRQ_CLIP + 3].f[1] * qo);
        float kz = c[NRQ_COLMUL].f[2];
        float fx = (c[NRQ_COLMUL].f[0] - 1.0f) * 0.05f + ox, fy = (c[NRQ_COLMUL].f[1] - 1.0f) * 0.05f + oy;
        uv[0] = ((cx * qc - ox) * kz + fx + 1.0f) * 0.5f;
        uv[1] = ((-(cy * qc) - oy) * kz + fy + 1.0f) * 0.5f;
        cc[0] = cc[1] = cc[2] = 128.0f;
    }
    for (k = 0; k < 4; k++) if (cc[k] > c[NRQ_COLCLAMP].f[k]) cc[k] = c[NRQ_COLCLAMP].f[k];
    for (k = 0; k < 4; k++)
        clip[k] = c[NRQ_SCREEN].f[k] * p[0] + c[NRQ_SCREEN + 1].f[k] * p[1] + c[NRQ_SCREEN + 2].f[k] * p[2] + c[NRQ_SCREEN + 3].f[k];
    q = 1.0f / clip[3];
    o->sx = clip[0] * q; o->sy = clip[1] * q; o->sz = clip[2] * q;
    if (variant & (NRV_ZSCALE | NRV_REFRACT)) {
        o->sz *= c[NRQ_MAT].f[2];
        if (o->sz > c[NRQ_ZMAX].f[1]) o->sz = c[NRQ_ZMAX].f[1];
    }
    {
        const float *fg = c[NRQ_FOG].f;
        float f = fg[0] + fg[3] * clip[3];
        if (f > fg[1]) f = fg[1];
        if (f < fg[2]) f = fg[2];
        o->fog = f;
    }
    memcpy(o->clip, clip, sizeof clip);
    o->r = cc[0]; o->g = cc[1]; o->b = cc[2]; o->a = cc[3];
    o->s = uv[0] * q; o->t = uv[1] * q; o->q = q;
    if (variant & NRV_REFRACT) { o->s = uv[0]; o->t = uv[1]; o->q = 1.0f; }   /* STQ (u, v, 1) */
    o->adc = 0;
    return 0;
}
