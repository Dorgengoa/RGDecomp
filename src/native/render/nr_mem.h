/* SPDX-License-Identifier: CC0-1.0 */
/* Game memory the native renderer reads in place (docs/NATIVE-RENDER.md "Remembered packets"): asset data the game
 * hands over by address (model batches, texture nodes, builder state, the game's state lists).
 *
 * nr_game_ptr is the readers' host(): NULL for null / scratchpad addresses and, on Windows, for addresses that are not
 * committed readable memory (one VirtualQuery per region, cached until the next frame): a read through a pointer that
 * outlived its memory (the 1025b shop-close crash) then fails like any other unknown layout instead of faulting.  In
 * normal play every address passes, so output and run hashes are unchanged.  The game heap is registered as stable
 * (no query). */
#ifndef RG_NR_MEM_H
#define RG_NR_MEM_H

#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* host pointer for [a, a + bytes) when it is game memory the renderer may read, else NULL */
const uint8_t *nr_game_ptr(uint32_t a, uint32_t bytes);
/* forget the cached readable regions (nr_frame_begin: memory may have been freed) */
void nr_game_mem_frame(void);
/* [lo, hi) stays committed and readable for the whole run (the game heap): no region query */
void nr_game_mem_stable(uintptr_t lo, uintptr_t hi);
void nr_mem_stats(FILE *f);

#ifdef __cplusplus
}
#endif
#endif
