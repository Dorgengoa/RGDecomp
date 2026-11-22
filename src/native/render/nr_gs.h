/* SPDX-License-Identifier: CC0-1.0 */
/* The native device's state block (lane emurt gsin 2026-11-20): the palette cells the device draws with and its
 * counters.  Plain data, no pointers: the runtime allocates it in the state heap, a save state carries it.
 * (The register file, the display description, the event model, the vertex queue and the input paths that used to
 * live here are gone: the draw state is E1's (nr_draw.h), the display is nr_display.h's, the immediate draws are
 * nr_imm.h's records, the worker queue is nr_q.h.)  The type is the device's gpu_gs in a native-only build. */
#ifndef RG_NR_GS_H
#define RG_NR_GS_H

#include <stdint.h>
#include <stdio.h>

#include "nr_q.h"
#include "nr_display.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct nr_gs_stats {
    uint64_t clut_loads;        /* palette loads made (the device re-reads its cells when the count moves) */
    uint64_t xfers, xfer_bytes; /* uploads completed, their bytes */
    uint64_t l2l, l2h;          /* copies inside the store, read-backs */
    uint64_t image_qw, hwreg;   /* (retired: 0) */
    uint64_t resets;            /* the graphics system's resets */
    uint64_t unknown_reg_writes;
} nr_gs_stats;

typedef struct nr_gs {
    uint16_t clut[512];         /* palette cells (32-bit entries: low halves 0-255, high 256-511); the device owns the
                                   cells a GPU-side load wrote (gpu_clut_own) */
    uint32_t cbp0, cbp1;        /* (the palette sets: kept by the texture store, nr_texstore.c) */
    nr_gs_stats stats;
} nr_gs;

/* a movie is playing (in stream order: rg_runtime_movie_playing queues the change behind the uploads sent before it);
 * texture dumps skip movie frames (nr_texrep.cpp, docs/TEXTURES.md) */
extern int nr_gs_movie;
/* fields so far in stream order (the runtime queues one tick per field): texture uploads are budgeted per field */
extern uint32_t nr_gs_fields;

#ifdef __cplusplus
}
#endif
#endif
