/* SPDX-License-Identifier: CC0-1.0 */
/* rg_texstore.h -- the native texture store for game overrides (contract E1, lane emurt tex): the game's uploads,
 * read-backs and texture-group upload records by the typed texture reference (src/native/render/nr_texstore.h,
 * nr_draw.h).  Overrides include this instead of declaring the functions themselves. */
#ifndef RG_PORT_TEXSTORE_H
#define RG_PORT_TEXSTORE_H
#include "../../src/native/render/nr_texstore.h"

/* the texture reference of an image area the game names by its allocator block, row width in 64-texel units and its
 * pixel-format number (the values its texture nodes carry): the data boundary */
static inline nr_texref rg_texstore_area(uint32_t base, uint32_t width64, uint32_t fmt_code)
{
    nr_texref a;
    memset(&a, 0, sizeof a);
    a.base = base & 0x3FFFu;
    a.stride = (uint16_t)((width64 & 0x3Fu) << 6);
    a.fmt = nr_tf_from_game(fmt_code);
    return a;
}
#endif
