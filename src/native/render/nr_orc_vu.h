/* SPDX-License-Identifier: CC0-1.0 */
/* The oracle twin adapter's model-side entry points (lane orc): only its own files include this (the native list
 * files include nr_oracle_gs.h, which names no PS2 model). */
#ifndef RG_NR_ORC_VU_H
#define RG_NR_ORC_VU_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
void nr_orc_bind(void *gs, void *vif1);   /* runtime.c: the oracle's GS and VIF1 models (gs_state *, vif_state *) */
void nr_orc_vif(const uint32_t *words, uint32_t n);   /* VIF1 words */
#ifdef __cplusplus
}
#endif
#endif
