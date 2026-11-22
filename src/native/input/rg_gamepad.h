/* SPDX-License-Identifier: CC0-1.0 */
/* Game pad (lane emurt dev; PLAN.md D9; docs/PADMC.md "Game pad", docs/NATIVE-IOP.md section 6).
 * The game-facing record and calls are include/port/rg_pad.h; this header adds the host side:
 * configuration, the field latch and the trace hook.
 *
 * No SDK pad library, no controller protocol, no link-state machine, no device timing: the
 * input is latched once per field (rg_gamepad_latch, the game loop's field-start callback,
 * E4 rg_loop_on_field) from the host input source (rg_pad_io.h), so a deterministic replay keeps
 * one sample per field; a port opened since the last latch reports from the next latch on; a
 * request applies inside the call.  The answers equal the previous service's at native device
 * timing on every call the game makes: tests/padmc gamepad_equiv. */
#ifndef RG_NATIVE_GAMEPAD_H
#define RG_NATIVE_GAMEPAD_H
#include <stdint.h>

#include "../../../include/port/rg_pad.h"
#include "rg_pad_io.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct rg_gamepad_config {
    int start_analog;     /* 0 (default): powers up digital */
    int keep_analog_lock; /* 1: once locked analog, stays analog across unplug / digital requests */
    int default_connected[RG_PAD_PORTS]; /* latched report before any push: {1, 0} */
} rg_gamepad_config;

void rg_gamepad_default_config(rg_gamepad_config *c);
void rg_gamepad_reset(const rg_gamepad_config *c); /* ports closed; NULL = defaults */

/* The field latch: once per field start, with the game loop's field number (the input
 * source's key).  Samples every open port; a port opened since the last latch reports its
 * controller from this latch on; an unplug powers the controller down (digital, motors off).
 * A second latch of the same field is ignored. */
void rg_gamepad_latch(uint64_t field);

/* Trace hook (src/trace/timing.c): every read of an open port, encoded as the 32-byte
 * controller record the timing log has always stored (built only while a hook is set; a
 * trace format, not a device protocol). */
typedef void (*rg_gamepad_read_hook)(void *user, int port, int slot, const uint8_t *frame, int len);
void rg_gamepad_set_read_hook(rg_gamepad_read_hook fn, void *user);

/* introspection (tests, tools) */
uint32_t rg_gamepad_rumble_calls(void);

#ifdef __cplusplus
}
#endif
#endif
