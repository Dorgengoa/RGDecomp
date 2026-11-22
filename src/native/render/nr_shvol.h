/* SPDX-License-Identifier: CC0-1.0 */
/* Shadow volumes (docs/NATIVE-RENDER.md "Shadow volumes"): the plane shadow of an object as closed prisms.
 *
 * For every source triangle (vertices taken three at a time) whose world normal faces the shadow light
 * (dot(light direction row 34, n) > 0.0001), the triangle A (object matrix rows 60-63, then camera) and its
 * projection B on the shadow plane (the plane-projection rows 30-33 x object matrix) make a closed prism, drawn
 * as five 4-vertex fans: the three sides (A0 B0 B1 A1, A1 B1 B2 A2, A2 B2 B0 A0) and both caps (A0 A1 A2 A2,
 * B2 B1 B0 B0); a triangle is skipped when any of the six clip vectors leaves the guard-scaled frustum.  Each
 * fan takes one of the two blend states DrawPktBuildPlaneShadowMtx_147eb0 hands over, by its screen-space
 * winding: state 38 (z of the screen cross product > 0) or state 35 ((Cs-0)*As+Cd at 35, (0-Cs)*As+Cd at 38,
 * colour 1,1,1,0x80).  Fans are PRIM 5 with the material's attributes, positions only.
 *
 * Arithmetic: single precision chopped toward zero in a fixed operation order, so the fixed-point vertices
 * are the same on every machine and match the retail picture bit for bit.
 * (emufinal finisher mesh r3: was nr_vu1sh.c; the VU1-memory position decoder and the program-signature test
 * are deleted) */
#ifndef RG_NR_SHVOL_H
#define RG_NR_SHVOL_H

#include <stdint.h>

#include "nr_vu1.h"

#ifdef __cplusplus
extern "C" {
#endif

/* one fan */
typedef struct nr_shface {
    uint32_t regq;            /* its blend state: 35 or 38 (nr_api3d_shadow_regs alpha35 / alpha38) */
    int32_t x[4], y[4], z[4]; /* ftoi4 of the screen vector (x, y bits 0-15, z >> 4) */
    int32_t w[4];             /* ftoi4 of w (fog bits 4-11, ADC bit 15) */
} nr_shface;

/* positions: decoded object-space vertices; n: vertex count (triangles = n / 3); c: the constant rows.
 * Returns the number of fans written (at most max; 5 per drawn triangle). */
int nr_shvol_faces(const nr_qw *c, const float (*pos)[3], uint32_t n, nr_shface *out, int max);

/* the position decode's arithmetic: lane = (raw / 32768) * scale, weight = byte * (1/255 as 0x3B808081),
 * skinning over nb bones (rows[b][0..3] = the bone matrix rows) */
float nr_shvol_pos(int32_t raw, float scale);
float nr_shvol_weight(uint32_t byte);
void nr_shvol_skin(const float p[3], const float *const rows[4][4], const float w[4], int nb, float out[3]);

#ifdef __cplusplus
}
#endif
#endif
