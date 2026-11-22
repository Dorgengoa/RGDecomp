// SPDX-License-Identifier: CC0-1.0
// The native device's texture / target store on the GPU (gsm lane, stage B; src/native/render/nr_texreg.h).
//
// There is no image of local memory.  The store is the registry's tables plus the resources' own data, in one raw
// buffer the device keeps in step with nr_texreg.cpp:
//   [0, 128 KB)      per 256-byte block: (0, 0) never written; (record | 1, origin) one writer; (list, n) more
//                    writers, the list n x (record, origin) oldest first      -- the address -> resource map
//   [128 KB, +4 KB)  the block arrangement inverted: texel of word w, sub-texel s     -- nr_texconv.c's tables
//   [132 KB, ...)    writer lists, writer records (32 bytes) and the writers' data: an upload's texels as the game
//                    sent them (one copy for the uploads of the same texels, stage B2), a target's (or a store
//                    copy's) rows of stored values, a merged block's words
// st_word(w) is the 32-bit word w as the block's writers make it, in order: every reader of the old image (target
// loads, texture decodes, palettes, copies, host reads) reads through it.  A writer record:
//   x: kind (1 upload, 2 rows, 3 block words) | psm << 8   y: -   z, w: the writer's x0, y0
//   next: row width, texels (upload) / rows (rows), data offset
// and a block's entry gives the record and the block's origin: its texel origin in the writer's coordinates (block
// words: the block's slot in the writer's data, 256 bytes each)
#ifndef GS_STORE_HLSLI
#define GS_STORE_HLSLI

#ifdef GS_STORE_RW
RWByteAddressBuffer g_store : register(u6);
#else
ByteAddressBuffer g_store : register(t12);
#endif

#define ST_INV (16384u * 8u)

// a format's place in its block: inverse-table base and sub-texels per word, the bits of sub-texel 0 and the step
void st_fmt(uint psm, out uint ibase, out uint nsub, out uint msk, out uint sh0, out uint step, out uint bpp)
{
    step = 0; sh0 = 0;
    switch (psm) {
    case PSMCT32: case PSMZ32: ibase = 0; nsub = 1; msk = 0xFFFFFFFFu; bpp = 32; break;
    case PSMCT24: case PSMZ24: ibase = 0; nsub = 1; msk = 0xFFFFFFu; bpp = 24; break;
    case PSMT8H: ibase = 0; nsub = 1; msk = 0xFFu; sh0 = 24; bpp = 8; break;
    case PSMT4HL: ibase = 0; nsub = 1; msk = 0xFu; sh0 = 24; bpp = 4; break;
    case PSMT4HH: ibase = 0; nsub = 1; msk = 0xFu; sh0 = 28; bpp = 4; break;
    case PSMT8: ibase = 192; nsub = 4; msk = 0xFFu; step = 8; bpp = 8; break;
    case PSMT4: ibase = 448; nsub = 8; msk = 0xFu; step = 4; bpp = 4; break;
    default: ibase = 64; nsub = 2; msk = 0xFFFFu; step = 16; bpp = 16; break;   // CT16 / CT16S / Z16 / Z16S
    }
}

// texel j of an upload's data (nr_tc_upload_texel)
uint st_packed(uint off, uint bpp, uint j)
{
    uint bo;
    switch (bpp) {
    case 32: return g_store.Load(off + j * 4);
    case 24: {
        bo = off + j * 3;
        uint a = bo & ~3u, s = (bo & 3) * 8, v = g_store.Load(a) >> s;
        if (s > 8) v |= g_store.Load(a + 4) << (32 - s);
        return v & 0xFFFFFFu;
    }
    case 16: bo = off + j * 2; return (g_store.Load(bo & ~3u) >> ((bo & 2) * 8)) & 0xFFFFu;
    case 8: bo = off + j; return (g_store.Load(bo & ~3u) >> ((bo & 3) * 8)) & 0xFFu;
    default: bo = off + (j >> 1); return (g_store.Load(bo & ~3u) >> ((bo & 3) * 8 + (j & 1) * 4)) & 0xFu;
    }
}

// word wa (0 .. 1M - 1) of the store, from its block's writers in order (bits no writer set: 0)
uint st_word(uint wa)
{
    wa &= 0xFFFFFu;
    uint2 be = g_store.Load2((wa >> 6) * 8);
    uint wi = wa & 63, v = 0;
    uint one = be.x & 1, cnt = one ? 1 : be.y;
    for (uint i = 0; i < cnt; i++) {
        uint2 e = one ? uint2(be.x & ~1u, be.y) : g_store.Load2(be.x + i * 8);
        uint4 a = g_store.Load4(e.x), b = g_store.Load4(e.x + 16);
        uint kind = a.x & 255, psm = (a.x >> 8) & 255;
        if (kind == 3) { v = g_store.Load(b.z + e.y * 256 + wi * 4); continue; }
        uint ibase, nsub, msk, sh0, step, bpp;
        st_fmt(psm, ibase, nsub, msk, sh0, step, bpp);
        uint ox = e.y & 0xFFFF, oy = e.y >> 16;
        for (uint s = 0; s < nsub; s++) {
            uint k = g_store.Load(ST_INV + (ibase + wi * nsub + s) * 4);
            uint x = ox + (k & 255), y = oy + (k >> 8);
            if (x < a.z || y < a.w) continue;
            uint dx = x - a.z, dy = y - a.w;
            if (dx >= b.x) continue;
            uint val;
            if (kind == 2) {
                if (dy >= b.y) continue;
                val = g_store.Load(b.z + (dy * b.x + dx) * 4);
            } else {
                uint j = dy * b.x + dx;
                if (j >= b.y) continue;
                val = st_packed(b.z, bpp, j);
            }
            uint sh = sh0 + s * step, m = msk << sh;
            v = (v & ~m) | ((val << sh) & m);
        }
    }
    return v;
}

uint mem_rd32(uint a) { return st_word(a >> 2); }

#endif
