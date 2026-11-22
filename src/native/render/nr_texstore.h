/* SPDX-License-Identifier: CC0-1.0 */
/* E1 (out/emurt/plan/CONTRACTS.txt): the texture / palette / render-target store of the native device.
 *
 * Textures are named by nr_texref (nr_draw.h): the game allocator's block id, size, row width, format, palette.
 * The game's uploads hand LINEAR texels of the format (packed rows); the store keeps them as device images keyed
 * by the reference.  Palettes are store objects keyed by their source (base, format, offset); a texture state
 * loads one through nr_texstore_palette() at the place the game data's load rule (nr_pal_rule) loaded it.  Render
 * targets are store objects (nr_texstore_target); a target later sampled as a texture of another format or size
 * goes through one named view conversion of the device.
 *
 * Two sides:
 *   producer (the game thread): nr_texstore_upload / _copy / _read / _upload_end.  Each call is queued in stream
 *       order with the draws (the order the transfer it replaces had); _read waits for what is queued before it.
 *   stream (the executor of typed records, i.e. the device worker running the frame list in order):
 *       nr_texstore_run_upload / _run_copy / nr_texstore_palette / nr_texstore_palette_would_load.  These act now.
 *
 * Save states: section "nr_texstore" (magic XTS1, nr_texstore.c), hooked by src/game/rg_game_ss.c.
 */
#ifndef RG_NR_TEXSTORE_H
#define RG_NR_TEXSTORE_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "nr_draw.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- producer side (game thread) ------------------------------------------------------------------------------ */
/* texels: linear rows of area->fmt, `stride` bytes apart (0: packed, w * bpp / 8), the rectangle (x, y, w, h) of the
 * image area->base / area->stride name (area->w / area->h are not used: an upload is a rectangle of the allocator's
 * image).  The texels are copied when queued.  1 = taken; 0 = nothing uploaded (bad rectangle / unreadable source). */
int nr_texstore_upload(const nr_texref *area, int x, int y, int w, int h, const void *texels, int stride);
/* the same with packed texels in game memory at game_addr (checked: a source the game cannot read uploads nothing, as
 * the transfer's bus error did; still 1 = taken) */
int nr_texstore_upload_game(const nr_texref *area, int x, int y, int w, int h, uint32_t game_addr);
/* the end of one game transfer's uploads (its completion event, as the transfer's send had it) */
void nr_texstore_upload_end(void);
/* the rectangle (sx, sy, w, h) of src copied to (dx, dy) of dst (a copy inside the store: the game's VRAM-to-VRAM
 * move); src / dst fmt may differ (the copy is defined on the game's bytes).  1 = taken; 0 = this build has no
 * native store (the GS model's builds: the caller keeps its own path) */
int nr_texstore_copy(const nr_texref *src, int sx, int sy, const nr_texref *dst, int dx, int dy, int w, int h);
/* read back the rectangle (x, y, w, h) of src as linear rows of src->fmt into out (`stride` bytes apart, 0: packed);
 * waits for everything queued before.  0 = read; -1 = nothing to read from (out zeroed). */
int nr_texstore_read(const nr_texref *src, int x, int y, int w, int h, void *out, int stride);
/* (gsm stage C) the read's request to whoever serves it (the device: nr_native_readback_fn; renderless builds: the
 * software GS): rectangle (x, y, w, h) of src, bytes = the packed bytes wanted, fifo_bytes = what the retail read
 * moves (whole quadwords, h padded as the library pads it).  The hook returns 0 with bytes in dst, else nonzero */
typedef struct nr_readback {
    nr_texref src;
    int x, y, w, h;
    int bytes, fifo_bytes;
} nr_readback;
extern int (*nr_readback_hook)(const nr_readback *q, void *dst);

/* ---- stream side (the record executor, in draw order) ---------------------------------------------------------- */
/* the same upload as nr_texstore_upload, executed now (texels must stay valid for the call) */
void nr_texstore_run_upload(const nr_texref *area, int x, int y, int w, int h, const void *texels, int stride);
void nr_texstore_run_copy(const nr_texref *src, int sx, int sy, const nr_texref *dst, int dx, int dy, int w, int h);
/* the texture state of context ctx (tex_fmt: its texel format, nr_tf) names palette *p with p->rule: load / keep it as
 * the rule says (sets A / B remembered here).  Call it where the texture state was applied (after nr_draw_apply of
 * NR_DG_TEX), for every texture state, indexed or not (a non-indexed format loads nothing). */
void nr_texstore_palette(const nr_palref *p, int ctx, uint32_t tex_fmt);
/* 1 when nr_texstore_palette(p, ctx, tex_fmt) would change the palette the next draw reads (a batch of draws open
 * before it must be closed first); nothing is changed */
int nr_texstore_palette_would_load(const nr_palref *p, int ctx, uint32_t tex_fmt);

/* ---- typed upload records in the frame list (E2 NR_CMD_UPLOAD) ----------------------------------------------------
 * The game's two upload-record builders (GsBuildImageUploadPkt / GsBuildImageUploadRefPkt) name an upload at its place
 * in the game's list buffer: nr_texstore_upload_at writes nothing at `place`, records the typed payload with the list
 * entry and returns the 32-bit words the game's cursor advances.  The list's executor runs it in stream order with
 * nr_texstore_run_cmd (the texels are read from game memory then).  in_list = 1: the record belongs to the frame list
 * at `place`; in_list = 0: the game's immediate chain (never built on the gated routes): the upload is queued at once.
 * avail_bytes: the bytes the game's data reference covers; a shorter reference than the rectangle uploads the texels
 * it covers in row order (whole rows, then the start of the next row) and nothing past them.
 * Every call is taken (the return is never 0) in the native build; the oracle twin's build writes the game's own
 * transfer record at `place` instead (its GS model reads it). */
typedef struct nr_tsr_upload {
    nr_texref area;            /* destination image (base, stride, fmt) */
    int16_t x, y, w, h;        /* rectangle */
    uint32_t src;              /* game address of the packed texels */
    uint32_t avail;            /* bytes the game's data reference covers (a shorter one uploads nothing) */
    uint32_t magic;            /* NR_TSR_MAGIC */
} nr_tsr_upload;
#define NR_TSR_MAGIC 0x31525354u   /* "TSR1" */
int nr_texstore_upload_at(void *place, int in_list, const nr_texref *area, int x, int y, int w, int h, uint32_t src,
                          uint32_t avail_bytes);
/* the executor: one recorded upload (payload = the entry's stored nr_tsr_upload, payload_size its nonzero length; the
 * record is recognised by its magic); 1 = it was one (queued), 0 = not an upload */
int nr_texstore_run_cmd(const void *payload, uint32_t payload_size);

/* ---- targets ---------------------------------------------------------------------------------------------------- */
/* the store object of a render target (its identity: base + stride + fmt); 0 = none.  Draws write it; texture reads
 * of its blocks see its pixels (through a named view conversion when the format or size differs). */
uint32_t nr_texstore_target(const nr_targetref *t);

/* ---- lifetime, state, numbers ----------------------------------------------------------------------------------- */
void nr_texstore_reset(void);            /* power-on: no palette sets remembered */
size_t nr_texstore_ss_size(void);
int nr_texstore_ss_save(void *buf, size_t cap);
int nr_texstore_ss_load(const void *buf, size_t n);   /* 0 ok, -1 refused (another layout: message printed) */
void nr_texstore_stats(FILE *f);

#ifdef __cplusplus
}
#endif
#endif
