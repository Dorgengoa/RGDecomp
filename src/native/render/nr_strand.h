/* SPDX-License-Identifier: CC0-1.0 */
/* Line strands (docs/NATIVE-RENDER.md "Line strands"): hair / fur strands as short screen-space segments.
 *
 * Every record is a segment a -> b in screen space drawn as four lines offset by +-hw in x and in y (PRIM 1,
 * the material's attributes, one colour (16, 16, 16, alpha) and eight positions).  Two layouts, chosen by the
 * mesh's batch layout:
 *   four: four vertices per record, segment P1 -> P2; drawn only when P1 and P2 are inside the guard band
 *         (rows 109/110) and the strand does not fold ((s1-s0) x (s2-s0)).z * ((s2-s1) x (s3-s1)).z >= 0;
 *   else: two vertices per record, segment P0 -> P1, guard band only.
 * fade = clamp(1.11111 - 0.00277778 * w, 0, 1) (w of the segment's first vertex's clip vector),
 * alpha = int(64 fade), hw = 0.5 fade.  A record that fails is not drawn (adc).
 *
 * Arithmetic: single precision chopped toward zero in a fixed operation order (bit-exact with retail).
 * (emufinal finisher mesh r3: was nr_vu1ln.c; the program-signature test is deleted) */
#ifndef RG_NR_STRAND_H
#define RG_NR_STRAND_H

#include <stdint.h>

#include "nr_vu1.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct nr_lnrec {
    uint32_t alpha;            /* colour A (R = G = B = 16) */
    int32_t x[8], y[8], z[8];  /* ftoi4 of the screen vector */
    int adc;                   /* 0xFFFF8000 = not drawn, else 0 */
} nr_lnrec;

/* pos: decoded vertices of one batch (n of them), four or two per record; c: the constant rows (68-71 the
 * screen matrix, 109/110 the guard band).  Returns the record count written (at most max). */
int nr_strand_records(const nr_qw *c, const float (*pos)[3], uint32_t n, int four, nr_lnrec *out, int max);

#ifdef __cplusplus
}
#endif
#endif
