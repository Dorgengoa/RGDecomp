/* SPDX-License-Identifier: CC0-1.0 */
/* Texel conversions of the native device's texture / target store (gsm lane, stage A).
 *
 * The game names its textures, palettes and targets by a base block, a row width and a format (nr_texref /
 * nr_targetref).  Where one resource is read as another (a target read as a texture of another format, an upload read
 * as target rows, a palette taken from a target), the texels move through the arrangement those three numbers give
 * the 256-byte blocks of the resource.  This object is that arrangement as conversions between resources, named by
 * what each converts; nothing here holds memory.  The block arithmetic is the one src/ps2/gs/gs_mem.c and
 * src/gpu/shaders/gs_common.hlsli use (checked against the manual's figures by tests/gs); it moved here from
 * nr_gsmem.c.
 *
 * Words: a block is 64 32-bit words; a texel of a format occupies `mask` bits at `shift` of one word.
 * Planes (nr_tc_planes): bits 0-23 (1), 24-27 (2), 28-31 (4): what CT24 / Z24 / T4HL / T4HH / T8H write leave alone. */
#ifndef RG_NR_TEXCONV_H
#define RG_NR_TEXCONV_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- the arrangement ------------------------------------------------------------------------------------------- */
/* byte address of texel (x, y) of the resource (psm, bp, bw); 4-bit formats: the byte and *nib (may be NULL) 0 low /
 * 1 high nibble.  T8H / T4HL / T4HH: the address of the 32-bit word */
uint32_t nr_tc_addr(int psm, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y, int *nib);
/* bits per texel in uploads (4 / 8 / 16 / 24 / 32), 0 if not a format */
int nr_tc_bpp(int psm);
/* the word (addr >> 2, 0 .. 1M-1) and the bits of it texel (x, y) occupies */
void nr_tc_word(int psm, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y, uint32_t *word, uint32_t *mask, uint32_t *shift);
/* a block's size in texels (1; 0 = not a format, 8 x 8 given) */
int nr_tc_blk_dims(int psm, int *bwk, int *bhk);
/* the bit planes a texel write of the format changes (7 = the whole word) */
int nr_tc_planes(int psm);
/* the word mask of planes */
uint32_t nr_tc_plane_mask(int planes);

/* one block's arrangement for a format: texel (px, py) of the block (px < bwk, py < bhk) is word word[py * bwk + px]
 * bits (mask << shift[...]) */
typedef struct nr_tc_blk {
    uint32_t bwk, bhk, mask;
    uint8_t word[512], shift[512];
} nr_tc_blk;
const nr_tc_blk *nr_tc_blk_of(int psm);

/* ---- resources -------------------------------------------------------------------------------------------------- */
/* an upload: linear texels of the format (packed rows of w, npx texels in all; 4-bit: low nibble first) into the
 * rectangle (x, y, w, .) of (psm, bp, bw) */
typedef struct nr_tc_upload {
    int psm;
    uint32_t bp, bw, x, y, w, npx;
    const uint8_t *texels;
} nr_tc_upload;
/* raw texel i of the upload */
uint32_t nr_tc_upload_texel(const nr_tc_upload *u, uint32_t i);
/* the upload's texels that land in one block, given that block's texel origin (ox, oy) in the upload's own
 * coordinates (block-aligned, not wrapped at 2048): merged into data[64] (the block's words), mask[64] |= bits set.
 * Returns the texels written */
uint32_t nr_tc_upload_to_block(const nr_tc_upload *u, uint32_t ox, uint32_t oy, uint32_t *data, uint32_t *mask);
/* stored values of rows of a target (rect x0, y0, w, h of (psm, bp, bw), vals[(y - y0) * w + (x - x0)]) that land in
 * the block of texel origin (ox, oy), as uploads land (a write-back) */
uint32_t nr_tc_target_rows_to_block(int psm, const uint32_t *vals, int x0, int y0, int w, int h, uint32_t ox, uint32_t oy,
                                    uint32_t *data, uint32_t *mask);
/* a block's words as a resource view's texels: the stored value of texel (px, py) of the block */
static inline uint32_t nr_tc_block_texel(const nr_tc_blk *t, const uint32_t *data, uint32_t px, uint32_t py)
{
    const uint32_t i = py * t->bwk + px;
    return (data[t->word[i]] >> t->shift[i]) & t->mask;
}

/* the stored values of rectangle (x0, y0, w, h) of view (psm, bp, bw), the words of each block it reads from
 * fetch(user, block) (64 words; NULL = zeros).  out: w * h values */
typedef const uint32_t *(*nr_tc_fetch)(void *user, uint32_t block);
void nr_tc_view(int psm, uint32_t bp, uint32_t bw, int x0, int y0, int w, int h, nr_tc_fetch fetch, void *user, uint32_t *out);

/* ---- named conversions (each is one GPU shader stage of the device without the image; stage B) ------------------
 * All take the reader's view (psm, bp, bw, rect) and the writer's words per block (fetch: the store's resolver puts
 * the writer resources' texels there with nr_tc_upload_to_block / nr_tc_target_rows_to_block).  Each checks its
 * format pair and returns 0 when the reader is not of it (nothing written). */
/* writer_psm: the format of the resource that wrote the blocks; reader_psm: the view read.  1 done, 0 not this pair */
/* T4 / T8 upload read as CT32 target rows (a target created over an indexed texture's blocks) */
int nr_tc_t4t8_upload_to_ct32_rows(int writer_psm, int reader_psm, uint32_t bp, uint32_t bw, int x0, int y0, int w, int h,
                                   nr_tc_fetch fetch, void *user, uint32_t *out);
/* CT32 upload read as a T8 / T4 index texture */
int nr_tc_ct32_upload_to_index(int writer_psm, int reader_psm, uint32_t bp, uint32_t bw, int x0, int y0, int w, int h,
                               nr_tc_fetch fetch, void *user, uint32_t *out);
/* CT32 / CT24 target (written-back rows) read as a T8 / T4 index texture */
int nr_tc_ct32_target_to_index(int writer_psm, int reader_psm, uint32_t bp, uint32_t bw, int x0, int y0, int w, int h,
                               nr_tc_fetch fetch, void *user, uint32_t *out);
/* T4HH upload (bits 28-31) read as CT24 / Z24 (bits 0-23 of the same words: what the other writers left) */
int nr_tc_t4hh_upload_to_24(int writer_psm, int reader_psm, uint32_t bp, uint32_t bw, int x0, int y0, int w, int h,
                            nr_tc_fetch fetch, void *user, uint32_t *out);
/* target -> palette: the CLUT cells a load of n entries (16 / 256) at (rect of cpsm view at cbp, CSM csm, offset csa)
 * writes, from the words fetch gives (a target's written-back rows or an upload).  cells[512] as gs_tex.c lays them:
 * CT32 / CT24 entry e -> cells[e] low 16, cells[e + 256] high 16; CT16: cells[csa * 16 + i].  written[512]: 1 where
 * set.  rect: CSM1 (x, y, bw); CSM0 the 16 x 16 / 8 x 2 block at (0, 0), bw 1 */
void nr_tc_target_to_palette(int cpsm, uint32_t cbp, uint32_t cbw, uint32_t cx, uint32_t cy, int csm, uint32_t csa,
                             uint32_t n, nr_tc_fetch fetch, void *user, uint16_t *cells, uint8_t *written);
/* PS_load_color's from_stored: a stored colour value of format psm as the target's RGBA8 (r | g << 8 | b << 16 |
 * a << 24) */
uint32_t nr_tc_stored_to_rgba(int psm, uint32_t v);

#ifdef __cplusplus
}
#endif
#endif
