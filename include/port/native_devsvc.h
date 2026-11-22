/* SPDX-License-Identifier: CC0-1.0 */
/* Game-side view of the native device services (PLAN.md D9; docs/NATIVE-IOP.md section 6) for the
 * overrides that call them.  Plain C types only, so it can be included next to the game's types.h.
 * The game pad is include/port/rg_pad.h (lane emurt dev); the save calls' callers declare rg_save_*
 * themselves with the game's own parameter types. */
#ifndef RG_PORT_NATIVE_DEVSVC_H
#define RG_PORT_NATIVE_DEVSVC_H

#ifdef __cplusplus
extern "C" {
#endif

/* sound-bank budget handles in place of IOP heap addresses (src/native/iop/rg_iop.h): 256-byte
 * aligned, never 0; freeing is a no-op */
unsigned rg_iop_native_heap_handle(unsigned size);

#ifdef __cplusplus
}
#endif
#endif
