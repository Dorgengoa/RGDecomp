/* SPDX-License-Identifier: CC0-1.0 */
/* Float lanes of the oracle's VU0 program transcription (vu0_srt.c, vmath_srt.c; rg_sce_vu0 /
 * rg_sce_vu0_oracle and the vu0native tests only -- rg-game links src/native/math instead,
 * emurt fold): four float lanes as bit patterns and the per-lane float rules.
 *
 * RG_VU0_MODE=native (RG_VU0_LOCAL + RG_VU0_IEEE): port/vmath.h's rgm_* rules, the ones the
 * game's math uses (docs/NATIVE-CPU.md sections 2 and 10).  RG_VU0_ORACLE, or RG_VU0_LOCAL
 * without RG_VU0_IEEE: the VU's own float rounding from the VU0 model header
 * (src/sce/vu0/model/port/vu0.h). */
#ifndef RG_NATIVE_VU0_LANES_H
#define RG_NATIVE_VU0_LANES_H

#if defined(RG_VU0_ORACLE) || !defined(RG_VU0_IEEE)
#include "port/vu0.h"
typedef rg_vu_u32 vl_u32;
typedef rg_vf vl_vec;
#define VL_ADD rg_vu_addf
#define VL_SUB rg_vu_subf
#define VL_MUL rg_vu_mulf
#define VL_DIV rg_vu_divf
#define VL_SQRT rg_vu_sqrtf
#define VL_MAX rg_vu_maxf
#define VL_F2U rg_f2u
#define VL_U2F rg_u2f
#else
#include "port/vmath.h"
typedef rgm_u32 vl_u32;
typedef rgv4 vl_vec;
#define VL_ADD rgm_add
#define VL_SUB rgm_sub
#define VL_MUL rgm_mul
#define VL_DIV rgm_div
#define VL_SQRT rgm_sqrt
#define VL_MAX rgm_max
#define VL_F2U rgm_f2u
#define VL_U2F rgm_u2f
#endif

#endif
