/* SPDX-License-Identifier: CC0-1.0 */
/* The GS model's VIF1 input adapter (moved out of gs.h, emurt gsin finisher r1): the device's own types stay in gs.h;
 * this is the model's PATH2 input, for the oracle twin's bring-up (runtime.c) and the model's tests. */
#ifndef RG_PS2_GS_SINK_H
#define RG_PS2_GS_SINK_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* vif_gif_sink_fn-compatible adapter (src/ps2/vif/vif.h; user = gs_state*),
 * routes VIF1 DIRECT/DIRECTHL data to PATH2. */
void gs_vif1_gif_sink(void *user, const uint8_t *data, uint32_t bytes);

#ifdef __cplusplus
}
#endif
#endif
