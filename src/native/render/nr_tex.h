/* SPDX-License-Identifier: CC0-1.0 */
/* C4: native texture handles (lane emufinal tex; out/emufinal/plan/CONTRACTS.txt "C4"; store objects of contract E1 since
 * lane emurt tex, implemented in nr_texstore.c).
 *
 * A texture the game (or a native service such as the movie decoder) owns is a handle: created once with
 * its size and format, updated when its texels change (stream-ordered with the draws: a draw issued after
 * nr_tex_update sees the new texels, one issued before sees the old ones), drawn through
 * rg2d_texture_handle (C1), released when the owner is done.  No hardware address or pixel-storage mode
 * appears in this API.
 *
 *   uint32_t nr_tex_create(int w, int h, int fmt, const char *name);   0 = failed
 *   void     nr_tex_update(uint32_t h, const void *pixels, int stride, int x, int y, int w, int hgt);
 *   void     nr_tex_release(uint32_t h);
 *
 * pixels: linear rows of the handle's format, `stride` bytes apart (0 = tightly packed), the
 * rectangle (x, y, w, hgt) of the texture.  Formats:
 *   NR_TEX_RGBA8   32 bit R, G, B, A bytes in memory order (alpha 0x80 = opaque, the game's scale)
 *   NR_TEX_RGBX8   32 bit, alpha ignored (drawn as 0x80 through the texture-alpha rule of the draw)
 *   NR_TEX_RGBA5551 16 bit, 5:5:5 + 1 bit alpha (low bits red)
 *
 * A handle is a store object (nr_texstore.h): nr_tex_ref gives its texture reference for a typed draw state (E1
 * nr_texref).  The M1 shim's placement functions (nr_tex_shim_bind / _where / _refused) and nr_tex_shim.c are gone
 * (lane emurt tex, drop/CHANGES.txt).
 */
#ifndef RG_NR_TEX_H
#define RG_NR_TEX_H

#include <stdint.h>

#include "nr_draw.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    NR_TEX_RGBA8 = 1,
    NR_TEX_RGBX8 = 2,
    NR_TEX_RGBA5551 = 3,
};

uint32_t nr_tex_create(int w, int h, int fmt, const char *name);
void nr_tex_update(uint32_t h, const void *pixels, int stride, int x, int y, int w, int hgt);
void nr_tex_release(uint32_t h);

/* size / format of a live handle (1), 0 for an unknown handle */
int nr_tex_info(uint32_t h, int *w, int *hgt, int *fmt);
/* the handle's texture reference for a draw (E1; w / h the powers of two covering it); 0 for an unknown handle */
int nr_tex_ref(uint32_t h, nr_texref *out);

/* the store area handles live in: the movie frame's area the game reserves (allocator block of its page) */
enum { NR_TEX_AREA_BASE = 0x2A00 };

#ifdef __cplusplus
}
#endif
#endif
