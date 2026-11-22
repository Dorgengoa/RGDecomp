/* SPDX-License-Identifier: CC0-1.0 */
/* The mesh vertex stage on the CPU (docs/NATIVE-RENDER.md "The model program"): the same per-vertex math as
 * the shader's VS_nr (src/gpu/shaders/nr_mesh.hlsli), for the draws that need their vertices on the CPU
 * (the composite's bounding box, the verify mode).  c = the draw's constant rows (nr_vu1.h NRQ_*), bones =
 * the bone block (nr_const.h NR_BONE_ROW0..), bone[] = row - NR_BONE_ROW0.
 * (emufinal finisher mesh r3: was nr_vu1.c nr_vu1_vertex; the VU1-memory batch decoder is deleted) */
#ifndef RG_NR_MESHVS_H
#define RG_NR_MESHVS_H

#include <stdint.h>

#include "nr_vu1.h"

#ifdef __cplusplus
extern "C" {
#endif

/* one output vertex */
typedef struct nr_vout {
    float sx, sy, sz;     /* window coordinates (x, y in pixels incl. the 2048 offset; z before ftoi4) */
    float fog;            /* 0..255 */
    float clip[4];        /* object -> screen matrix result (x, y, z, w) */
    float r, g, b, a;     /* 0..255 (after the clamp, before ftoi0) */
    float s, t, q;
    int adc;              /* not drawn (outside the guard band / back face) */
} nr_vout;

int nr_meshvs_vertex(const nr_qw *c, const nr_qw *bones, int variant, const int16_t pos[3], const int8_t nrm[3],
                     const int16_t uv[2], const uint8_t col[4], const uint8_t bone[4], const uint8_t wgt[4],
                     nr_vout *o);

#ifdef __cplusplus
}
#endif
#endif
