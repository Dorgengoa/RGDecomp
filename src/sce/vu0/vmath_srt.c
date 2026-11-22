/* SPDX-License-Identifier: CC0-1.0 */
/* port/vmath.h `rgv_srt` for the ORACLE's libraries (rg_sce_vu0 / rg_sce_vu0_oracle): the
 * transcription rg_vu0_srt (vu0_srt.c), rgv4 is vl_vec.  rg-game's rgv_srt is
 * src/native/math/mat_srt.c (emurt fold; this file moved here from src/native/vu0).  A file of
 * its own because test targets compile vu0_srt.c under other names. */
#include "vu0_lanes.h"

void rg_vu0_srt(vl_vec out[4], const vl_vec *s, const vl_vec *r, const vl_vec *t);   /* vu0_srt.c */

void rgv_srt(vl_vec out[4], const vl_vec *s, const vl_vec *r, const vl_vec *t)
{
    rg_vu0_srt(out, s, r, t);
}
