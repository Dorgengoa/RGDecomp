/* SPDX-License-Identifier: CC0-1.0 */
/* Texel conversions of the native device's store (nr_texconv.h).  The block arithmetic (formerly nr_gsmem.c): block
 * number from interleaved block-x / y bits, word in a column from x / y bits, as src/ps2/gs/gs_mem.c. */
#include "nr_texconv.h"

#include <string.h>

#include "gs.h"

static inline uint32_t blk32(uint32_t bx, uint32_t by)
{
    return (bx & 1) | ((by & 1) << 1) | ((bx & 2) << 1) | ((by & 2) << 2) | ((bx & 4) << 2);
}
static inline uint32_t blk16(uint32_t bx, uint32_t by)
{
    return (by & 1) | ((bx & 1) << 1) | ((by & 2) << 1) | ((bx & 2) << 2) | ((by & 4) << 2);
}
static inline uint32_t blk16s(uint32_t bx, uint32_t by)
{
    return (by & 1) | ((bx & 1) << 1) | ((by & 4) << 0) | ((by & 2) << 2) | ((bx & 2) << 3);
}
static inline uint32_t colword32(uint32_t x, uint32_t y) { return (x & 1) | ((y & 1) << 1) | ((x & 6) << 1); }
static inline uint32_t blkaddr(uint32_t bp, uint32_t page, uint32_t blk) { return ((bp + page * 32u + blk) & 0x3FFFu) << 8; }

static uint32_t addr32(uint32_t bp, uint32_t bw, uint32_t x, uint32_t y, int z)
{
    uint32_t page = (x >> 6) + (y >> 5) * bw;
    uint32_t blk = blk32((x >> 3) & 7, (y >> 3) & 3);
    if (z) blk ^= 24;
    return blkaddr(bp, page, blk) | (((y >> 1) & 3) << 6) | (colword32(x & 7, y & 1) << 2);
}
static uint32_t addr16(uint32_t bp, uint32_t bw, uint32_t x, uint32_t y, int s, int z)
{
    uint32_t page = (x >> 6) + (y >> 6) * bw;
    uint32_t bx = (x >> 4) & 3, by = (y >> 3) & 7;
    uint32_t blk = s ? blk16s(bx, by) : blk16(bx, by);
    if (z) blk ^= 24;
    return blkaddr(bp, page, blk) | (((y >> 1) & 3) << 6) | (colword32(x & 7, y & 1) << 2) | (((x >> 3) & 1) << 1);
}
static uint32_t addr8(uint32_t bp, uint32_t bw, uint32_t x, uint32_t y)
{
    uint32_t page = (x >> 7) + (y >> 6) * (bw >> 1);
    uint32_t blk = blk32((x >> 4) & 7, (y >> 4) & 3);
    uint32_t col = (y >> 2) & 3, cy = y & 3, hi = cy >> 1, xx = x & 7;
    if (hi ^ (col & 1)) xx ^= 4;
    return blkaddr(bp, page, blk) | (col << 6) | (colword32(xx, cy & 1) << 2) | ((((x >> 3) & 1) << 1) | hi);
}
static uint32_t addr4n(uint32_t bp, uint32_t bw, uint32_t x, uint32_t y)
{
    uint32_t page = (x >> 7) + (y >> 7) * (bw >> 1);
    uint32_t blk = blk16((x >> 5) & 3, (y >> 4) & 7);
    uint32_t col = (y >> 2) & 3, cy = y & 3, hi = cy >> 1, xx = x & 7;
    if (hi ^ (col & 1)) xx ^= 4;
    return ((blkaddr(bp, page, blk) | (col << 6) | (colword32(xx, cy & 1) << 2)) << 1) + ((((x >> 3) & 3) << 1) | hi);
}

uint32_t nr_tc_addr(int psm, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y, int *nib)
{
    uint32_t a;
    x &= 2047;
    y &= 2047;
    if (nib) *nib = 0;
    switch (psm) {
    case GS_PSMCT32: case GS_PSMCT24: case GS_PSMT8H: case GS_PSMT4HL: case GS_PSMT4HH: return addr32(bp, bw, x, y, 0);
    case GS_PSMZ32: case GS_PSMZ24: return addr32(bp, bw, x, y, 1);
    case GS_PSMCT16: return addr16(bp, bw, x, y, 0, 0);
    case GS_PSMCT16S: return addr16(bp, bw, x, y, 1, 0);
    case GS_PSMZ16: return addr16(bp, bw, x, y, 0, 1);
    case GS_PSMZ16S: return addr16(bp, bw, x, y, 1, 1);
    case GS_PSMT8: return addr8(bp, bw, x, y);
    case GS_PSMT4:
        a = addr4n(bp, bw, x, y);
        if (nib) *nib = (int)(a & 1);
        return a >> 1;
    default: return addr32(bp, bw, x, y, 0);
    }
}

int nr_tc_bpp(int psm)
{
    switch (psm) {
    case GS_PSMCT32: case GS_PSMZ32: return 32;
    case GS_PSMCT24: case GS_PSMZ24: return 24;
    case GS_PSMCT16: case GS_PSMCT16S: case GS_PSMZ16: case GS_PSMZ16S: return 16;
    case GS_PSMT8: case GS_PSMT8H: return 8;
    case GS_PSMT4: case GS_PSMT4HL: case GS_PSMT4HH: return 4;
    default: return 0;
    }
}

void nr_tc_word(int psm, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y, uint32_t *word, uint32_t *mask, uint32_t *shift)
{
    int nib;
    uint32_t a = nr_tc_addr(psm, bp, bw, x, y, &nib), sh, m;
    switch (psm) {
    case GS_PSMCT32: case GS_PSMZ32: sh = 0; m = 0xFFFFFFFFu; break;
    case GS_PSMCT24: case GS_PSMZ24: sh = 0; m = 0x00FFFFFFu; break;
    case GS_PSMCT16: case GS_PSMCT16S: case GS_PSMZ16: case GS_PSMZ16S: sh = (a & 2) * 8; m = 0xFFFFu << sh; break;
    case GS_PSMT8: sh = (a & 3) * 8; m = 0xFFu << sh; break;
    case GS_PSMT4: sh = (a & 3) * 8 + (nib ? 4 : 0); m = 0xFu << sh; break;
    case GS_PSMT8H: sh = 24; m = 0xFF000000u; break;
    case GS_PSMT4HL: sh = 24; m = 0x0F000000u; break;
    case GS_PSMT4HH: sh = 28; m = 0xF0000000u; break;
    default: sh = 0; m = 0xFFFFFFFFu; break;
    }
    *word = (a >> 2) & 0xFFFFFu;
    *mask = m;
    *shift = sh;
}

int nr_tc_blk_dims(int psm, int *bwk, int *bhk)
{
    switch (psm) {
    case GS_PSMCT32: case GS_PSMCT24: case GS_PSMZ32: case GS_PSMZ24:
    case GS_PSMT8H: case GS_PSMT4HL: case GS_PSMT4HH: *bwk = 8; *bhk = 8; return 1;
    case GS_PSMCT16: case GS_PSMCT16S: case GS_PSMZ16: case GS_PSMZ16S: *bwk = 16; *bhk = 8; return 1;
    case GS_PSMT8: *bwk = 16; *bhk = 16; return 1;
    case GS_PSMT4: *bwk = 32; *bhk = 16; return 1;
    default: *bwk = 8; *bhk = 8; return 0;
    }
}

int nr_tc_planes(int psm)
{
    switch (psm) {
    case GS_PSMCT24: case GS_PSMZ24: return 1;
    case GS_PSMT8H: return 6;
    case GS_PSMT4HL: return 2;
    case GS_PSMT4HH: return 4;
    default: return 7;
    }
}

uint32_t nr_tc_plane_mask(int planes)
{
    return ((planes & 1) ? 0x00FFFFFFu : 0u) | ((planes & 2) ? 0x0F000000u : 0u) | ((planes & 4) ? 0xF0000000u : 0u);
}

const nr_tc_blk *nr_tc_blk_of(int psm)
{
    static nr_tc_blk tab[64];
    static uint8_t have[64];
    psm &= 63;
    if (!have[psm]) {
        nr_tc_blk *t = &tab[psm];
        int bwk, bhk;
        (void)nr_tc_blk_dims(psm, &bwk, &bhk);
        t->bwk = (uint32_t)bwk;
        t->bhk = (uint32_t)bhk;
        for (int y = 0; y < bhk; y++)
            for (int x = 0; x < bwk; x++) {
                uint32_t w, m, sh;
                nr_tc_word(psm, 0, 4, (uint32_t)x, (uint32_t)y, &w, &m, &sh);
                t->word[y * bwk + x] = (uint8_t)(w & 63u);
                t->shift[y * bwk + x] = (uint8_t)sh;
                t->mask = m >> sh;
            }
        have[psm] = 1;
    }
    return &tab[psm];
}

uint32_t nr_tc_upload_texel(const nr_tc_upload *u, uint32_t i)
{
    const uint8_t *d = u->texels;
    switch (nr_tc_bpp(u->psm)) {
    case 32: return (uint32_t)d[4u * i] | ((uint32_t)d[4u * i + 1] << 8) | ((uint32_t)d[4u * i + 2] << 16) | ((uint32_t)d[4u * i + 3] << 24);
    case 24: return (uint32_t)d[3u * i] | ((uint32_t)d[3u * i + 1] << 8) | ((uint32_t)d[3u * i + 2] << 16);
    case 16: return (uint32_t)d[2u * i] | ((uint32_t)d[2u * i + 1] << 8);
    case 8: return d[i];
    case 4: return (d[i >> 1] >> ((i & 1u) * 4u)) & 15u;
    default: return 0;
    }
}

uint32_t nr_tc_upload_to_block(const nr_tc_upload *u, uint32_t ox, uint32_t oy, uint32_t *data, uint32_t *mask)
{
    const nr_tc_blk *t = nr_tc_blk_of(u->psm);
    const uint32_t msk = t->mask;
    uint32_t n = 0;
    for (uint32_t py = 0; py < t->bhk; py++) {
        const uint32_t y = oy + py;
        if (y < u->y) continue;
        const uint64_t row = (uint64_t)(y - u->y) * u->w;
        if (row >= u->npx) break;
        for (uint32_t px = 0; px < t->bwk; px++) {
            const uint32_t x = ox + px;
            if (x < u->x || x >= u->x + u->w) continue;
            const uint64_t i = row + (x - u->x);
            if (i >= u->npx) break;
            const uint32_t k = py * t->bwk + px, sh = t->shift[k], m = msk << sh, w = t->word[k];
            const uint32_t v = nr_tc_upload_texel(u, (uint32_t)i);
            data[w] = (data[w] & ~m) | ((v << sh) & m);
            mask[w] |= m;
            n++;
        }
    }
    return n;
}

uint32_t nr_tc_target_rows_to_block(int psm, const uint32_t *vals, int x0, int y0, int w, int h, uint32_t ox, uint32_t oy,
                                    uint32_t *data, uint32_t *mask)
{
    const nr_tc_blk *t = nr_tc_blk_of(psm);
    const uint32_t msk = t->mask;
    uint32_t n = 0;
    for (uint32_t py = 0; py < t->bhk; py++) {
        const int y = (int)(oy + py);
        if (y < y0 || y >= y0 + h) continue;
        for (uint32_t px = 0; px < t->bwk; px++) {
            const int x = (int)(ox + px);
            if (x < x0 || x >= x0 + w) continue;
            const uint32_t k = py * t->bwk + px, sh = t->shift[k], m = msk << sh, wd = t->word[k];
            const uint32_t v = vals[(size_t)(y - y0) * (size_t)w + (size_t)(x - x0)];
            data[wd] = (data[wd] & ~m) | ((v << sh) & m);
            mask[wd] |= m;
            n++;
        }
    }
    return n;
}

void nr_tc_view(int psm, uint32_t bp, uint32_t bw, int x0, int y0, int w, int h, nr_tc_fetch fetch, void *user, uint32_t *out)
{
    static const uint32_t zero[64];
    const nr_tc_blk *t = nr_tc_blk_of(psm);
    const int bwk = (int)t->bwk, bhk = (int)t->bhk;
    if (bw == 0) bw = 1;
    if (w <= 0 || h <= 0) return;
    for (int by = y0 & ~(bhk - 1); by < y0 + h; by += bhk)
        for (int bx = x0 & ~(bwk - 1); bx < x0 + w; bx += bwk) {
            const uint32_t b = (nr_tc_addr(psm, bp, bw, (uint32_t)bx & 2047u, (uint32_t)by & 2047u, NULL) >> 8) & 16383u;
            const uint32_t *d = fetch(user, b);
            if (!d) d = zero;
            for (int py = 0; py < bhk; py++) {
                const int y = by + py;
                if (y < y0 || y >= y0 + h) continue;
                for (int px = 0; px < bwk; px++) {
                    const int x = bx + px;
                    if (x < x0 || x >= x0 + w) continue;
                    out[(size_t)(y - y0) * (size_t)w + (size_t)(x - x0)] = nr_tc_block_texel(t, d, (uint32_t)px, (uint32_t)py);
                }
            }
        }
}

/* the named conversions: one shared arrangement step (the writer's words, read in the reader's view); each the format
 * pair it stands for */
static int is_index(int psm) { return psm == GS_PSMT8 || psm == GS_PSMT4; }
int nr_tc_t4t8_upload_to_ct32_rows(int writer_psm, int reader_psm, uint32_t bp, uint32_t bw, int x0, int y0, int w, int h,
                                   nr_tc_fetch fetch, void *user, uint32_t *out)
{
    if (!is_index(writer_psm) || !(reader_psm == GS_PSMCT32 || reader_psm == GS_PSMCT24)) return 0;
    nr_tc_view(reader_psm, bp, bw, x0, y0, w, h, fetch, user, out);
    return 1;
}
int nr_tc_ct32_upload_to_index(int writer_psm, int reader_psm, uint32_t bp, uint32_t bw, int x0, int y0, int w, int h,
                               nr_tc_fetch fetch, void *user, uint32_t *out)
{
    if (writer_psm != GS_PSMCT32 || !is_index(reader_psm)) return 0;
    nr_tc_view(reader_psm, bp, bw, x0, y0, w, h, fetch, user, out);
    return 1;
}
int nr_tc_ct32_target_to_index(int writer_psm, int reader_psm, uint32_t bp, uint32_t bw, int x0, int y0, int w, int h,
                               nr_tc_fetch fetch, void *user, uint32_t *out)
{
    if (!(writer_psm == GS_PSMCT32 || writer_psm == GS_PSMCT24) || !is_index(reader_psm)) return 0;
    nr_tc_view(reader_psm, bp, bw, x0, y0, w, h, fetch, user, out);
    return 1;
}
int nr_tc_t4hh_upload_to_24(int writer_psm, int reader_psm, uint32_t bp, uint32_t bw, int x0, int y0, int w, int h,
                            nr_tc_fetch fetch, void *user, uint32_t *out)
{
    if (writer_psm != GS_PSMT4HH || !(reader_psm == GS_PSMCT24 || reader_psm == GS_PSMZ24)) return 0;
    nr_tc_view(reader_psm, bp, bw, x0, y0, w, h, fetch, user, out);
    return 1;
}

void nr_tc_target_to_palette(int cpsm, uint32_t cbp, uint32_t cbw, uint32_t cx, uint32_t cy, int csm, uint32_t csa,
                             uint32_t n, nr_tc_fetch fetch, void *user, uint16_t *cells, uint8_t *written)
{
    static const uint32_t zero[64];
    const int is32 = cpsm == GS_PSMCT32 || cpsm == GS_PSMCT24;
    const int spsm = is32 ? GS_PSMCT32 : cpsm;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t x, y, bw;
        if (csm == 0) {
            bw = 1;
            if (n == 256) { uint32_t q = (i & 0xE7u) | ((i & 8u) << 1) | ((i & 0x10u) >> 1); x = q & 15u; y = q >> 4; }
            else { x = i & 7u; y = i >> 3; }
        } else {
            bw = cbw ? cbw : 1; x = cx + i; y = cy;
        }
        uint32_t wd, m, sh;
        nr_tc_word(spsm, cbp, bw, x, y, &wd, &m, &sh);
        const uint32_t *d = fetch(user, wd >> 6);
        if (!d) d = zero;
        const uint32_t c = (d[wd & 63u] & m) >> sh;
        if (is32 && csm == 0) {
            const uint32_t e = ((csa & 15u) * 16u + i) & 255u;
            cells[e] = (uint16_t)c;
            cells[e + 256] = (uint16_t)(c >> 16);
            if (written) written[e] = written[e + 256] = 1;
        } else {
            const uint32_t e = (csa * 16u + i) & 511u;
            cells[e] = (uint16_t)c;
            if (written) written[e] = 1;
        }
    }
}

uint32_t nr_tc_stored_to_rgba(int psm, uint32_t v)
{
    switch (psm) {
    case GS_PSMCT24: case GS_PSMZ24: return v & 0xFFFFFFu;
    case GS_PSMCT16: case GS_PSMCT16S: case GS_PSMZ16: case GS_PSMZ16S:
        return ((v & 31u) << 3) | (((v >> 5) & 31u) << 11) | (((v >> 10) & 31u) << 19) | ((v & 0x8000u) ? 0x80000000u : 0u);
    default: return v;
    }
}
