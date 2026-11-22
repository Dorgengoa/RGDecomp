/* SPDX-License-Identifier: CC0-1.0 */
/* The display (lane emurt gsin 2026-11-20; docs/NATIVE-RENDER.md "The display"): what is shown, as a typed
 * description, and the game boundary of port/rg_disp.h (rg_disp_*, rg_draw_env*, rg_gs_drain, rg_gs_read_rect).
 *
 *   description   nr_present_desc (nr_target.h): enabled layers, interlace and field / frame scan, each layer's
 *                 framebuffer (the target registry's id and its place), the window it shows, its position and
 *                 magnification, the merge of the two layers and the background colour.  The presenter reads it
 *                 (nr_display_block: the description's 16 words, which every presentation snapshot copies).
 *   field parity  the field being scanned out (nr_vsync_field); nr_display_field_tick at each field start (port/
 *                 rg_loop.h rg_loop_on_field, order 10) toggles it on an interlaced scan.
 *   game boundary the game's display / double-buffer / draw-environment structs are GAME DATA (their layout and word
 *                 values are the retail library's): the *_defaults calls fill them as retail did; rg_disp_show reads a
 *                 display struct into the description; rg_draw_env / rg_disp_copy read a draw environment / the flip
 *                 copy's (word, kind) list into an immediate-draw record (nr_imm.h) run in stream order;
 *                 rg_gs_read_rect reads a rectangle back through the texture store (nr_texstore.h).
 *   device        nr_display_bind: the device and its state block (nr_gs.h) the worker draws with; nr_gs_device /
 *                 nr_gs_state are plain accessors. */
#ifndef RG_NR_DISPLAY_H
#define RG_NR_DISPLAY_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

struct gpu_renderer;
struct nr_gs;

/* ---- device binding ---- */
void nr_display_bind(struct nr_gs *state, struct gpu_renderer *gr);   /* (runtime bring-up; NULL, NULL at shutdown) */
struct gpu_renderer *nr_gs_device(void);
struct nr_gs *nr_gs_state(void);
/* power-on: the device state block, the draw state, the texture store's palette sets, the immediate draws' current
 * vertex attributes, the description (no layer), field parity 0 */
void nr_display_power_on(struct nr_gs *state);

/* ---- the description (game thread) ---- */
const uint64_t *nr_display_block(void);        /* the description's 16 words (nr_present_desc) for a presentation snapshot */
uint64_t *nr_display_block_w(void);            /* (nr_target.c: the description's writer) */
uint32_t nr_display_field(void);               /* the field being scanned out, 0 / 1 */
void nr_display_field_tick(void *unused);      /* a field starts (rg_loop_on_field order 10) */
void nr_display_off(void);                     /* both layers off (SysInitHardware_15e670) */
void nr_display_reset(void);                   /* the graphics system's reset: description, parity, draw state (in
                                                  stream order on the worker) */
int nr_vsync_field(void);                      /* = nr_display_field (the game's VBlank handler) */

/* ---- save state: section "nr_display" (magic NDP1): description, parity, current vertex attributes (the draw state: E1 "nr_draw") ---- */
size_t nr_display_ss_size(void);
int nr_display_ss_save(void *buf, size_t cap);
void nr_display_ss_pre_load(void);
int nr_display_ss_load(const void *buf, size_t n);   /* 0 ok, -1 refused (message printed) */
void nr_display_ss_post_load(void);

void nr_display_stats(FILE *f);

#ifdef __cplusplus
}
#endif
#endif
