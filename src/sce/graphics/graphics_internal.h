/* SPDX-License-Identifier: CC0-1.0 */
/* Shared state of src/sce/graphics (not an SDK header). */
#ifndef RG_SCE_GRAPHICS_INTERNAL_H
#define RG_SCE_GRAPHICS_INTERNAL_H

#include "libdma.h"
#include "libgraph.h"

extern gs_state *g_rg_gs;
extern dmac_state *g_rg_dmac;

/* DmaWaitChannelIdle: never spins.  Runs held work; a channel that is still
 * held is reported and stopped, as retail does after its 16M-poll timeout.
 * Returns 0 if idle, -1 if it had to be stopped. */
int rg_dma_wait_idle(int ch);
/* libdma's DmaAddrFromSpr for a host pointer / address argument */
uint32_t rg_dma_addr(const void *p);
/* a polled status that reads "busy" lets virtual time pass (docs/SPIN.md) */
void rg_poll_charge(void);
/* (emufinal finish flist r4) natively: no DMA channel helpers (libdma_native.c is gone); the GS input is libgraph.c's
 * own call (gs_input), the frame list's send nr_fx.c rg_fl_send */

#endif
