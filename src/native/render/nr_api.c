/* SPDX-License-Identifier: CC0-1.0 */
/* The native 2D API's journals (nr_api.h): typed items for the segments of the 2D draw API (port/rg2d.h). */
#include "nr_api.h"
#include "nr_imm.h"
#include "nr_mem.h"
#include "nr.h"

#include <stdlib.h>
#include <string.h>

#define BITS(v, lo, n) ((uint32_t)(((uint64_t)(v) >> (lo)) & ((1ull << (n)) - 1ull)))
static struct { uint64_t forms, nokind; } g_dec;   /* game words kept as a kind's word form / without a kind (dropped) */

static void item_enc(const nr_api_item *it, uint32_t *reg, uint64_t *word)
{
    uint64_t w = 0;
    uint32_t a = it->op;
    if (NRA_IS_WORD(it->op)) { *reg = it->op & 0x7Fu; *word = it->raw; return; }   /* (cut12) a word form */
    switch (it->op) {
    case NRA_PRMODE:   /* (cut12) the attribute bits of PRIM's layout, no type */
    case NRA_PRIM:
        w = (uint64_t)(it->prim.type & 7) | ((uint64_t)(it->prim.gouraud & 1) << 3) | ((uint64_t)(it->prim.textured & 1) << 4) |
            ((uint64_t)(it->prim.fog & 1) << 5) | ((uint64_t)(it->prim.blend & 1) << 6) | ((uint64_t)(it->prim.aa1 & 1) << 7) |
            ((uint64_t)(it->prim.uv & 1) << 8) | ((uint64_t)(it->prim.ctx_fix & 3) << 9);
        break;
    case NRA_COLOR: case NRA_ST: case NRA_SCISSOR: case NRA_SCISSOR + 1:
        w = it->raw;   /* (the same layout as the register: r g b a + q, s + t, four 16-bit fields) */
        break;
    case NRA_XYOFFSET: case NRA_XYOFFSET + 1:   /* (cut12) */
        w = (uint64_t)it->xyoffset.x | ((uint64_t)it->xyoffset.y << 32);
        break;
    case NRA_COPY_AREAS:   /* (cut12) */
        w = (uint64_t)(it->copy_areas.sbp & 0x3FFF) | ((uint64_t)(it->copy_areas.sbw & 0x3F) << 16) | ((uint64_t)(it->copy_areas.spsm & 0x3F) << 24) |
            ((uint64_t)(it->copy_areas.dbp & 0x3FFF) << 32) | ((uint64_t)(it->copy_areas.dbw & 0x3F) << 48) | ((uint64_t)(it->copy_areas.dpsm & 0x3F) << 56);
        break;
    case NRA_COPY_POS:   /* (cut12) */
        w = (uint64_t)(it->copy_pos.sx & 0x7FF) | ((uint64_t)(it->copy_pos.sy & 0x7FF) << 16) | ((uint64_t)(it->copy_pos.dx & 0x7FF) << 32) |
            ((uint64_t)(it->copy_pos.dy & 0x7FF) << 48) | ((uint64_t)(it->ex & 3) << 59);
        break;
    case NRA_COPY_SIZE:   /* (cut12) */
        w = (uint64_t)(it->copy_size.w & 0xFFF) | ((uint64_t)(it->copy_size.h & 0xFFF) << 32);
        break;
    case NRA_DTHE: case NRA_COLCLAMP: case NRA_COPY_DIR:   /* (cut12) */
        w = it->flag & (it->op == NRA_COPY_DIR ? 3 : 1);
        break;
    case NRA_MARK:   /* (cut12) the native marker's value */
        w = it->raw;
        break;
    case NRA_UV:
        w = (uint64_t)((uint32_t)(it->uv.u * 16.0f + 0.5f) & 0x3FFF) | ((uint64_t)((uint32_t)(it->uv.v * 16.0f + 0.5f) & 0x3FFF) << 16);
        break;
    case NRA_VTX:
        w = (uint64_t)((uint32_t)(it->v.x * 16.0f + 0.5f) & 0xFFFF) | ((uint64_t)((uint32_t)(it->v.y * 16.0f + 0.5f) & 0xFFFF) << 16) |
            ((uint64_t)it->ex << 32);
        break;
    case NRA_VTXF:
        w = (uint64_t)((uint32_t)(it->v.x * 16.0f + 0.5f) & 0xFFFF) | ((uint64_t)((uint32_t)(it->v.y * 16.0f + 0.5f) & 0xFFFF) << 16) |
            ((uint64_t)(it->ex & 0xFFFFFF) << 32) | ((uint64_t)it->fog << 56);
        break;
    case NRA_TARGET: case NRA_TARGET + 1:
        w = (uint64_t)(it->target.fbp & 0x1FF) | ((uint64_t)(it->target.fbw & 0x3F) << 16) | ((uint64_t)(it->target.psm & 0x3F) << 24) |
            ((uint64_t)it->target.mask << 32);
        w |= (uint64_t)(it->ex & 0x7F) << 9;   /* (lane tgt5) ex = the target id (nr_target.h; RG_NR_TGT >= 3, else 0) */
        break;
    case NRA_DEPTH: case NRA_DEPTH + 1:
        w = (uint64_t)(it->depth.zbp & 0x1FF) | ((uint64_t)(it->depth.psm & 0xF) << 24) | ((uint64_t)(it->depth.nowrite & 1) << 32);
        break;
    case NRA_TEST: case NRA_TEST + 1:
        w = (uint64_t)(it->test.ate & 1) | ((uint64_t)(it->test.atst & 7) << 1) | ((uint64_t)it->test.aref << 4) |
            ((uint64_t)(it->test.date & 1) << 12) | ((uint64_t)(it->test.datm & 1) << 13) | ((uint64_t)(it->test.afail & 3) << 14) |
            ((uint64_t)(it->test.zte & 1) << 16) | ((uint64_t)(it->test.ztst & 3) << 17);
        break;
    case NRA_BLEND: case NRA_BLEND + 1:
        w = (uint64_t)(it->blend.a & 3) | ((uint64_t)(it->blend.b & 3) << 2) | ((uint64_t)(it->blend.c & 3) << 4) |
            ((uint64_t)(it->blend.d & 3) << 6) | ((uint64_t)it->blend.fix << 32);
        break;
    case NRA_TEX: case NRA_TEX + 1:
        w = (uint64_t)(it->tex.base & 0x3FFF) | ((uint64_t)(it->tex.tbw & 0x3F) << 14) | ((uint64_t)(it->tex.psm & 0x3F) << 20) |
            ((uint64_t)(it->tex.tw & 0xF) << 26) | ((uint64_t)(it->tex.th & 0xF) << 30) | ((uint64_t)(it->tex.tcc & 1) << 34) |
            ((uint64_t)(it->tex.tfx & 3) << 35) | ((uint64_t)BITS(it->ex, 0, 14) << 37) | ((uint64_t)BITS(it->ex, 14, 4) << 51) |
            ((uint64_t)BITS(it->ex, 18, 1) << 55) | ((uint64_t)BITS(it->ex, 19, 5) << 56) | ((uint64_t)BITS(it->ex, 24, 3) << 61);
        break;
    case NRA_SAMPLER: case NRA_SAMPLER + 1:
        w = (uint64_t)(it->sampler.lcm & 1) | ((uint64_t)(it->sampler.mxl & 7) << 2) | ((uint64_t)(it->sampler.mmag & 1) << 5) |
            ((uint64_t)(it->sampler.mmin & 7) << 6) | ((uint64_t)(it->sampler.mtba & 1) << 9) | ((uint64_t)(it->sampler.l & 3) << 19) |
            ((uint64_t)(it->sampler.k & 0xFFF) << 32);
        break;
    case NRA_WRAP: case NRA_WRAP + 1:
        w = (uint64_t)(it->wrap.wms & 3) | ((uint64_t)(it->wrap.wmt & 3) << 2) | ((uint64_t)(it->wrap.minu & 0x3FF) << 4) |
            ((uint64_t)(it->wrap.maxu & 0x3FF) << 14) | ((uint64_t)(it->wrap.minv & 0x3FF) << 24) | ((uint64_t)(it->ex & 0x3FF) << 34);
        break;
    case NRA_TEXA:
        w = (uint64_t)it->texa.ta0 | ((uint64_t)(it->texa.aem & 1) << 15) | ((uint64_t)it->texa.ta1 << 32);
        break;
    case NRA_FBA: case NRA_FBA + 1: case NRA_PRMODECONT:
        w = it->flag & 1;
        break;
    case NRA_NOP:
        break;
    default:   /* (a kind without fields: nothing) */
        a = NRA_NOP;
        break;
    }
    *reg = a;
    *word = w;
}

void nr_api_item_from_game(uint32_t reg, uint64_t w, nr_api_item *it)
{
    uint32_t a2 = 0;
    uint64_t w2;
    float f;
    int nokind = 0;
    memset(it, 0, sizeof *it);
    it->op = (uint8_t)reg;
    switch (reg) {
    case NRA_PRMODE:   /* (cut12) */
    case NRA_PRIM:
        it->prim.type = (uint8_t)BITS(w, 0, 3); it->prim.gouraud = (uint8_t)BITS(w, 3, 1); it->prim.textured = (uint8_t)BITS(w, 4, 1);
        it->prim.fog = (uint8_t)BITS(w, 5, 1); it->prim.blend = (uint8_t)BITS(w, 6, 1); it->prim.aa1 = (uint8_t)BITS(w, 7, 1);
        it->prim.uv = (uint8_t)BITS(w, 8, 1); it->prim.ctx_fix = (uint8_t)BITS(w, 9, 2);
        break;
    case NRA_COLOR: case NRA_ST: case NRA_SCISSOR: case NRA_SCISSOR + 1:
        it->raw = w;
        break;
    case NRA_XYOFFSET: case NRA_XYOFFSET + 1:   /* (cut12) */
        it->xyoffset.x = (uint16_t)BITS(w, 0, 16); it->xyoffset.y = (uint16_t)BITS(w, 32, 16);
        break;
    case NRA_COPY_AREAS:   /* (cut12) */
        it->copy_areas.sbp = (uint16_t)BITS(w, 0, 14); it->copy_areas.sbw = (uint8_t)BITS(w, 16, 6); it->copy_areas.spsm = (uint8_t)BITS(w, 24, 6);
        it->copy_areas.dbp = (uint16_t)BITS(w, 32, 14); it->copy_areas.dbw = (uint8_t)BITS(w, 48, 6); it->copy_areas.dpsm = (uint8_t)BITS(w, 56, 6);
        break;
    case NRA_COPY_POS:   /* (cut12) */
        it->copy_pos.sx = (uint16_t)BITS(w, 0, 11); it->copy_pos.sy = (uint16_t)BITS(w, 16, 11);
        it->copy_pos.dx = (uint16_t)BITS(w, 32, 11); it->copy_pos.dy = (uint16_t)BITS(w, 48, 11); it->ex = BITS(w, 59, 2);
        break;
    case NRA_COPY_SIZE:   /* (cut12) */
        it->copy_size.w = (uint16_t)BITS(w, 0, 12); it->copy_size.h = (uint16_t)BITS(w, 32, 12);
        break;
    case NRA_DTHE: case NRA_COLCLAMP: case NRA_COPY_DIR:   /* (cut12) */
        it->flag = (uint8_t)(w & (reg == NRA_COPY_DIR ? 3 : 1));
        break;
    case NRA_MARK:   /* (cut12) */
        it->raw = w;
        break;
    case NRA_UV:
        it->uv.u = (float)BITS(w, 0, 14) / 16.0f; it->uv.v = (float)BITS(w, 16, 14) / 16.0f;
        break;
    case NRA_VTX:
        it->v.x = (float)BITS(w, 0, 16) / 16.0f; it->v.y = (float)BITS(w, 16, 16) / 16.0f;
        it->ex = (uint32_t)(w >> 32);
        break;
    case NRA_VTXF:
        it->v.x = (float)BITS(w, 0, 16) / 16.0f; it->v.y = (float)BITS(w, 16, 16) / 16.0f;
        it->ex = BITS(w, 32, 24); it->fog = (uint8_t)BITS(w, 56, 8);
        break;
    case NRA_TARGET: case NRA_TARGET + 1:
        it->target.fbp = (uint16_t)BITS(w, 0, 9); it->target.fbw = (uint8_t)BITS(w, 16, 6); it->target.psm = (uint8_t)BITS(w, 24, 6);
        it->target.mask = (uint32_t)(w >> 32);
        it->ex = BITS(w, 9, 7);   /* (lane tgt5) the target id */
        break;
    case NRA_DEPTH: case NRA_DEPTH + 1:
        it->depth.zbp = (uint16_t)BITS(w, 0, 9); it->depth.psm = (uint8_t)BITS(w, 24, 4); it->depth.nowrite = (uint8_t)BITS(w, 32, 1);
        break;
    case NRA_TEST: case NRA_TEST + 1:
        it->test.ate = (uint8_t)BITS(w, 0, 1); it->test.atst = (uint8_t)BITS(w, 1, 3); it->test.aref = (uint8_t)BITS(w, 4, 8);
        it->test.date = (uint8_t)BITS(w, 12, 1); it->test.datm = (uint8_t)BITS(w, 13, 1); it->test.afail = (uint8_t)BITS(w, 14, 2);
        it->test.zte = (uint8_t)BITS(w, 16, 1); it->test.ztst = (uint8_t)BITS(w, 17, 2);
        break;
    case NRA_BLEND: case NRA_BLEND + 1:
        it->blend.a = (uint8_t)BITS(w, 0, 2); it->blend.b = (uint8_t)BITS(w, 2, 2); it->blend.c = (uint8_t)BITS(w, 4, 2);
        it->blend.d = (uint8_t)BITS(w, 6, 2); it->blend.fix = (uint8_t)BITS(w, 32, 8);
        break;
    case NRA_TEX: case NRA_TEX + 1:
        it->tex.base = (uint16_t)BITS(w, 0, 14); it->tex.tbw = (uint8_t)BITS(w, 14, 6); it->tex.psm = (uint8_t)BITS(w, 20, 6);
        it->tex.tw = (uint8_t)BITS(w, 26, 4); it->tex.th = (uint8_t)BITS(w, 30, 4); it->tex.tcc = (uint8_t)BITS(w, 34, 1);
        it->tex.tfx = (uint8_t)BITS(w, 35, 2);
        it->ex = BITS(w, 37, 14) | (BITS(w, 51, 4) << 14) | (BITS(w, 55, 1) << 18) | (BITS(w, 56, 5) << 19) | (BITS(w, 61, 3) << 24);
        break;
    case NRA_SAMPLER: case NRA_SAMPLER + 1:
        it->sampler.lcm = (uint8_t)BITS(w, 0, 1); it->sampler.mxl = (uint8_t)BITS(w, 2, 3); it->sampler.mmag = (uint8_t)BITS(w, 5, 1);
        it->sampler.mmin = (uint8_t)BITS(w, 6, 3); it->sampler.mtba = (uint8_t)BITS(w, 9, 1); it->sampler.l = (uint8_t)BITS(w, 19, 2);
        it->sampler.k = (uint16_t)BITS(w, 32, 12);
        break;
    case NRA_WRAP: case NRA_WRAP + 1:
        it->wrap.wms = (uint8_t)BITS(w, 0, 2); it->wrap.wmt = (uint8_t)BITS(w, 2, 2); it->wrap.minu = (uint16_t)BITS(w, 4, 10);
        it->wrap.maxu = (uint16_t)BITS(w, 14, 10); it->wrap.minv = (uint16_t)BITS(w, 24, 10); it->ex = BITS(w, 34, 10);
        break;
    case NRA_TEXA:
        it->texa.ta0 = (uint8_t)BITS(w, 0, 8); it->texa.aem = (uint8_t)BITS(w, 15, 1); it->texa.ta1 = (uint8_t)BITS(w, 32, 8);
        break;
    case NRA_FBA: case NRA_FBA + 1: case NRA_PRMODECONT:
        it->flag = (uint8_t)(w & 1);
        break;
    case NRA_NOP:
        break;
    default:
        a2 = 0xFFFFFFFFu;
        nokind = 1;
        break;
    }
    (void)f;
    /* lossless or the word as it is */
    if (reg <= 0xFE) {
        item_enc(it, &a2, &w2);
        if (a2 == reg && w2 == w) return;
    }
    memset(it, 0, sizeof *it);
    if (!nokind && reg < 0x80) {   /* the kind's word form: the word as it is */
        g_dec.forms++;
        it->op = (uint8_t)(NRA_WORD | reg);
        it->raw = w;
        return;
    }
    /* (cut12) the switch exe has no register-word item: an address without a kind is counted and dropped (0 on every
     * gated route: exit line "native item census (cut12)") */
    g_dec.nokind++;
    it->op = NRA_NOP;
}

#if !(defined(RG_NATIVE_ONLY) && RG_NATIVE_ONLY)
/* (lane orc) the oracle's adapter: an item as the register write it decodes from */
void nr_api_item_enc(const nr_api_item *it, uint32_t *reg, uint64_t *word) { item_enc(it, reg, word); }
#endif

/* ---- the journal (EE) --------------------------------------------------------- */
#define NRA_MAX 40000          /* items of one segment (a list holds at most 32,767) */
static nr_api_item J[NRA_MAX];
static int Jn;                 /* items */
static int Jover;              /* the journal overflowed: written out as a packet */
void *nr_api_pkt;
static struct {
    uint64_t segs, taken, items, raw_state, raw_uv, untyped_close, dropped, appended, not_opened, over;
} g_as;

#define PK_S32(p, o) (*(int32_t *)((uint8_t *)(p) + (o)))
/* (integ9 2026-11-15) pointers stored in game memory are 4 bytes in the x64 exe too (include/port/x64.h RG_P32;
 * this file is not derived): read them zero-extended, store them truncated.  i686: plain pointers, same code. */
#ifndef RG_P32
#if defined(_WIN64) || defined(__x86_64__)
#define RG_P32 __ptr32 __uptr
#else
#define RG_P32
#endif
#endif
#define GAME_PTR(a) ((uint8_t *)*(uint8_t *RG_P32 *)(a))
#define PK_PTR(p, o) GAME_PTR((uint8_t *)(p) + (o))
#define PK_PTR_SET(p, o, v) (*(uint8_t *RG_P32 *)((uint8_t *)(p) + (o)) = (uint8_t *RG_P32)(v))
/* the packet the journal stands for: GsPktOpen's block (10 qwords), GsPktBeginPrimAD's tags (2)
 * and one qword per item (the PRIM item is J[7]) */
#define NRA_HEAD 8             /* J[0] NOP, J[1] PRMODECONT, J[2..6] the builder's state, J[7] PRIM */
static int j_qwords(void) { return 10 + 2 + (Jn - (NRA_HEAD - 1)); }

/* $RG_NR_FP2=0: the device's palettes come from their uploads only (nr_dev.cpp tx_pal_loadsrc: a palette load without a
 * palette-sized upload as its source reads its entries where the load reads them; on by default) */
int nr_api_fp2(void)
{
    static int on = -1;
    if (on < 0) { const char *e = getenv("RG_NR_FP2"); on = !(e && e[0] == '0'); }
    return on;
}

int nr_api_typed(void)
{
    static int on = -1;
    if (on < 0) {
        on = nr_imm_on();
    }
    return on;
}

static int Jqw_;   /* (cut8) writes journalled since the journal was opened (nr_api_raw_*: Jqw) */
static void j_put_word(uint32_t reg, uint64_t w)
{
    if (Jn >= NRA_MAX) { Jover = 1; return; }
    Jqw_++;   /* (cut8) a raw journal's packet: one qword per write */
    nr_api_item_from_game(reg, w, &J[Jn]);
    if (NRA_IS_WORD(J[Jn].op)) {   /* (a word form) */
        if (reg == NRA_UV) g_as.raw_uv++;
        else g_as.raw_state++;
    }
    Jn++;
}

int nr_api_open(void *pkt, int layout_scans)
{
    uint8_t *b = (uint8_t *)pkt, *ms;
    int i;
    uint64_t w;
    if (!nr_api_typed()) return 0;
    if (nr_api_pkt == pkt) { nr_api_pkt = NULL; g_as.dropped++; }   /* (opened again without a close: the first is lost, as its packet was) */
    (void)layout_scans;   /* (finisher r4) $RG_NR_API_LAYOUT=0 is gone: a segment the layout looks at is taken too */
    if (nr_api_pkt || !nr_imm_can_take(pkt)) { g_as.not_opened++; return 0; }
    /* GsPktOpen's bookkeeping, nothing written: the segment's base is the memory stack's top */
    ms = GAME_PTR(pkt);
    PK_PTR_SET(pkt, 0xEC, GAME_PTR(ms + 0x28) + ((uint32_t)*(int32_t *)(ms + 0x2C) << 4));
    if (PK_S32(pkt, 0xF0) == 0) PK_S32(pkt, 0xF0) = (int32_t)(uint32_t)(uintptr_t)PK_PTR(pkt, 0xEC);
    PK_PTR_SET(pkt, 0xF4, PK_PTR(pkt, 0xEC));
    Jn = 0;
    Jover = 0;
    j_put_word(NRA_NOP, 0);
    j_put_word(NRA_PRMODECONT, 1);
    for (i = 1; i <= 5; i++) {
        /* the builder's state block (+0x10: blend, test, depth, fba, target; value + group number) */
        uint64_t r;
        memcpy(&w, b + 0x10 + 16 * i, 8);
        memcpy(&r, b + 0x18 + 16 * i, 8);
        j_put_word((uint32_t)(r & 0xFF), w);
    }
    memcpy(&w, b + 0x70, 8);
    j_put_word(NRA_PRIM, w);
    nr_api_pkt = pkt;
    g_as.segs++;
    return 1;
}

void nr_api_color(void *pkt, int32_t r, int32_t g, int32_t b, int32_t a)
{
    /* (components outside 0..255 spill into their neighbours as they did in the packet word) */
    uint64_t v = (uint64_t)(int64_t)r | ((uint64_t)(int64_t)g << 8) | ((uint64_t)(int64_t)b << 16) | ((uint64_t)(int64_t)a << 24);
    v |= (uint64_t)*(uint32_t *)((uint8_t *)pkt + 0x110) << 32;   /* q: the builder's */
    j_put_word(NRA_COLOR, v);
}
void nr_api_st(float s, float t)
{
    nr_api_item *it;
    if (Jn >= NRA_MAX) { Jover = 1; return; }
    it = &J[Jn++];
    Jqw_++;   /* (cut8) */
    memset(it, 0, sizeof *it);
    it->op = NRA_ST;
    it->st.s = s;
    it->st.t = t;
}
void nr_api_uv(int32_t u, int32_t v)
{
    j_put_word(NRA_UV, (uint64_t)(int64_t)u | ((uint64_t)(int64_t)v << 16));
}
void nr_api_xyz(int32_t x, int32_t y, uint32_t z)
{
    j_put_word(NRA_VTX, ((uint64_t)z << 32) | (uint64_t)(int64_t)x | ((uint64_t)(int64_t)y << 16));
}
void nr_api_state(int32_t reg, uint64_t word)
{
    if ((uint32_t)reg > 0xFE) reg = 0xFE;   /* (never a register) */
    j_put_word((uint32_t)reg, word);
}

/* ---- level 6 (lane cut8, 2026-11-15; nr_api.h "raw sessions"): GsPktOpen .. GsPktCommit as a journal ---- */
static int Jraw;             /* the open journal is a raw segment */
#define Jqw Jqw_              /* qwords of the packet it stands for (its memory-stack check) */
static int Jblk;             /* 0 no block open, 1 a block of state items (rg2d_raw_block), 2 a block of vertex records (rg2d_raw_strip_block) */
static int Jblk_at;          /* ... the items where it began */
static int Jdead;            /* an unfinalised block: the packet's chain would have ended at its zero tag (REFE) */
static int Jmpg;             /* the composite's microcode CALL */
static struct { uint64_t regs; int nreg, ri, nq; uint32_t iq; } Jtag;
static struct {
    uint64_t segs, taken, items, mpg, unfinal, odd, dropped, closed, not_opened, refused, strips, strip_segs, nofit;
} g_rs;
int nr_api_raw(void *pkt) { return Jraw && pkt && nr_api_pkt == pkt; }
static void raw_cut(void)
{
    /* a block left without GsPktFinalizeTags: its DMA tag stayed zero, the chain's walk ended there */
    if (!Jblk || Jdead) return;
    Jn = Jblk_at;
    Jdead = 1;
    Jblk = 0;
    g_rs.unfinal++;
}
int nr_api_raw_open(void *pkt)
{
    uint8_t *b = (uint8_t *)pkt, *ms;
    uint32_t tag[4];
    int i, ns;
    if (!nr_imm_raw_on()) return 0;
    if (nr_api_pkt || !nr_imm_raw_can_take(pkt)) { g_rs.not_opened++; return 0; }
    memcpy(tag, b + 0x10, 16);
    ns = (int)(tag[0] & 0x7FFFu);
    /* (the builder's state block in game memory: its header and five (word, kind) entries, 6 qwords) */
    if (ns != 5 || tag[1] != 0x10000000u || tag[2] != 0xEu || tag[3] != 0) { g_rs.not_opened++; return 0; }
    ms = GAME_PTR(pkt);
    PK_PTR_SET(pkt, 0xEC, GAME_PTR(ms + 0x28) + ((uint32_t)*(int32_t *)(ms + 0x2C) << 4));
    if (PK_S32(pkt, 0xF0) == 0) PK_S32(pkt, 0xF0) = (int32_t)(uint32_t)(uintptr_t)PK_PTR(pkt, 0xEC);
    PK_PTR_SET(pkt, 0xF4, PK_PTR(pkt, 0xEC));
    Jn = 0; Jover = 0; Jraw = 1; Jblk = 0; Jdead = 0; Jmpg = 0;
    Jqw = 3;                                  /* (the list memory the segment stands for: 3 header qwords) */
    j_put_word(NRA_NOP, 0);
    j_put_word(NRA_PRMODECONT, 1);
    for (i = 1; i <= ns; i++) {
        uint64_t w, r;
        memcpy(&w, b + 0x10 + 16 * i, 8);
        memcpy(&r, b + 0x18 + 16 * i, 8);
        j_put_word((uint32_t)(r & 0xFF), w);
    }
    nr_api_pkt = pkt;
    g_rs.segs++;
    return 1;
}
/* rg2d_raw_block: a block that starts with the builder's primitive (2 header qwords in the list memory) */
void nr_api_raw_prim_ad(void *pkt)
{
    uint64_t w;
    raw_cut();
    if (Jdead) return;
    Jblk = 1;
    Jblk_at = Jn;
    Jqw += 2;
    memcpy(&w, (uint8_t *)pkt + 0x70, 8);
    j_put_word(NRA_PRIM, w);
}
/* rg2d_raw_strip_block (after its bookkeeping): a block of vertex records whose primitive is the builder's */
void nr_api_raw_tag(void *pkt, int32_t regs_lo, int32_t regs_hi, int32_t nreg)
{
    raw_cut();
    if (Jdead) return;
    Jblk = 2;
    Jblk_at = Jn;
    Jqw += 1;
    Jtag.regs = (uint64_t)(uint32_t)regs_lo | ((uint64_t)(uint32_t)regs_hi << 32);
    Jtag.nreg = (nreg & 15) ? (nreg & 15) : 16;
    Jtag.ri = 0;
    Jtag.nq = 0;
    Jtag.iq = 0x3F800000u;
    j_put_word(NRA_PRIM, (uint64_t)(*(uint32_t *)((uint8_t *)pkt + 0x70) & 0x7FFu));
}
/* one vertex record of the open block (four 32-bit lanes: colour, texel coordinates or a position, per the block's
 * record list) as typed items */
static void raw_packed(const void *qword)
{
    uint64_t lo, hi;
    uint32_t desc = (uint32_t)((Jtag.regs >> (4 * Jtag.ri)) & 15u);
    memcpy(&lo, qword, 8);
    memcpy(&hi, (const uint8_t *)qword + 8, 8);
    if (++Jtag.ri == Jtag.nreg) Jtag.ri = 0;
    Jtag.nq++;
    switch (desc) {
    case 0x0: j_put_word(NRA_PRIM, lo & 0x7FF); break;
    case 0x1:
        j_put_word(NRA_COLOR, BITS(lo, 0, 8) | ((uint64_t)BITS(lo, 32, 8) << 8) | ((uint64_t)BITS(hi, 0, 8) << 16) |
                              ((uint64_t)BITS(hi, 32, 8) << 24) | ((uint64_t)Jtag.iq << 32));
        break;
    case 0x2: j_put_word(NRA_ST, lo); Jtag.iq = (uint32_t)hi; break;
    case 0x3: j_put_word(NRA_UV, BITS(lo, 0, 14) | ((uint64_t)BITS(lo, 32, 14) << 16)); break;
    case 0x4:
        j_put_word(BITS(hi, 47, 1) ? 0x0Cu : (uint32_t)NRA_VTXF,
                   BITS(lo, 0, 16) | ((uint64_t)BITS(lo, 32, 16) << 16) | ((uint64_t)BITS(hi, 4, 24) << 32) |
                   ((uint64_t)BITS(hi, 36, 8) << 56));
        break;
    case 0x5:
        j_put_word(BITS(hi, 47, 1) ? 0x0Du : (uint32_t)NRA_VTX,
                   BITS(lo, 0, 16) | ((uint64_t)BITS(lo, 32, 16) << 16) | ((uint64_t)BITS(hi, 0, 32) << 32));
        break;
    case 0x6: case 0x7: case 0x8: case 0x9: case 0xC: case 0xD: j_put_word(desc, lo); break;
    case 0xA: j_put_word(0x0Au, (uint64_t)BITS(hi, 36, 8) << 56); break;
    case 0xE: j_put_word((uint32_t)(hi & 0xFF) > 0xFEu ? 0xFEu : (uint32_t)(hi & 0xFF), lo); break;
    default: Jqw++; break;   /* 0xB reserved, 0xF NOP: the qword is in the packet, no write */
    }
}
void nr_api_raw_packed(void *pkt, const void *qword)
{
    (void)pkt;
    if (Jdead) return;
    if (Jblk != 2) { g_rs.odd++; return; }   /* (a raw qword outside a PACKED tag: never in the game's sessions) */
    raw_packed(qword);
}
void nr_api_raw_finalize(void *pkt)
{
    (void)pkt;
    if (Jblk == 2 && Jtag.nq % Jtag.nreg) g_rs.odd++;   /* (qwords past the tag's last whole loop) */
    Jblk = 0;
}
/* the composite's sprites (nr_scene.c nr_comp_sprite_raw): n strips of UV, XYZF2, UV, XYZF2 -- the packet
 * nr_comp_sprite wrote (a DMA tag, a PACKED tag without PRE, NREG 4, NLOOP n; 4 n qwords), typed */
void nr_api_raw_strips(void *pkt, const int32_t *q, int n)
{
    int k;
    (void)pkt;
    raw_cut();
    if (Jdead || n <= 0) return;
    Jqw += 2;
    Jtag.regs = 0x4343u; Jtag.nreg = 4; Jtag.ri = 0; Jtag.nq = 0; Jtag.iq = 0x3F800000u;
    for (k = 0; k < 4 * n; k++) raw_packed(q + 4 * k);
    g_rs.strips += (uint64_t)n;
    g_rs.strip_segs++;
}
/* GsPktAddDmaCallTag to the composite's microcode packet (0x445C60: MPG uploads only, which nothing runs
 * natively: the session record's microcode flag, as the decoded packet's MPG code set it) */
int nr_api_raw_microcode(void *pkt)
{
    (void)pkt;
    raw_cut();
    if (Jdead) return 1;
    Jmpg = 1;
    Jqw += 1;
    g_rs.mpg++;
    return 1;
}
/* (cut8) no packet form: the journal is dropped (counted by the callers).  The builder's block pointers are left
 * closed at the base.  (finisher r4) the packet writers and their typed / untyped switch are gone: no build has a
 * packet half to run */
static uint64_t g_fc_none;   /* (fcmd) journals not taken */
static uint8_t *j_none(void *pkt)
{
    uint8_t *p = PK_PTR(pkt, 0xEC);
    PK_PTR_SET(pkt, 0xF4, p);
    PK_PTR_SET(pkt, 0xF8, p);
    PK_PTR_SET(pkt, 0xFC, p);
    PK_PTR_SET(pkt, 0x100, p);
    PK_S32(pkt, 0x114) = 0;
    return p;
}
static uint8_t *j_drop_fc(void *pkt)
{
    g_fc_none++;
    return j_none(pkt);
}
/* GsPktCommit (close: GsPktClose on a raw journal, with its closing NOP): >0 qwords to allocate at the
 * builder's base (3: the segment's slot; more: the fall-back packet), -1 not a raw journal */
int nr_api_raw_commit(void *pkt, const void *caller, int close)
{
    uint8_t *ms, *p;
    int ok, r = 0;
    if (!nr_api_raw(pkt)) return -1;
    (void)caller;
    ms = GAME_PTR(pkt);
    raw_cut();
    if (close) { j_put_word(NRA_NOP, 0); g_rs.closed++; }
    ok = !Jover && Jn > 0 && Jn < 0x7FFF && *(int32_t *)(ms + 0x20) == 0 &&
         GAME_PTR(ms + 0x28) + ((uint32_t)*(int32_t *)(ms + 0x2C) << 4) == PK_PTR(pkt, 0xEC);
    if (ok && *(int32_t *)(ms + 0x2C) + Jqw > *(int32_t *)(ms + 0x34)) {
        /* the packet would not have fitted: the allocation the caller makes now fails as it did */
        nr_api_pkt = NULL; Jraw = 0;
        g_rs.nofit++;
        return Jqw;
    }
    if (ok) r = nr_imm_raw_seg(pkt, PK_PTR(pkt, 0xEC), J, Jn, Jmpg, Jdead);
    if (r) {
        nr_api_pkt = NULL; Jraw = 0;
        g_rs.taken++;
        g_rs.items += (uint64_t)Jn;
        return 3;
    }
    g_rs.refused++;
    p = j_drop_fc(pkt);
    if (Jmpg) g_rs.odd++;   /* (the CALL is not written again: no microcode flag for this packet) */
    nr_api_pkt = NULL; Jraw = 0;
    return (int)((p - PK_PTR(pkt, 0xEC)) / 16);
}

/* (emufinal api2d p92) nr_api_untype, the journal -> packet fall-back, deleted with the GsPkt builder (p90) */

void nr_api_drop(void *pkt)
{
    if (nr_api_pkt != pkt || !pkt) return;
    nr_api_pkt = NULL;
    if (Jraw) { Jraw = 0; g_rs.dropped++; return; }   /* (cut8) */
    g_as.dropped++;
}

int nr_api_append(void *pkt, const uint64_t *payload, const uint8_t *op, const uint32_t *ex, int k)
{
    /* the packet path's rule (rg_layout.c append_ad) on the packet the journal stands for */
    uint8_t *ms, *base;
    int32_t used, cap, qw, nloop;
    int i;
    if (nr_api_pkt != pkt || !pkt || k <= 0 || Jraw) return 0;   /* (cut8) */
    ms = GAME_PTR(pkt);
    base = PK_PTR(pkt, 0xEC);
    if (!ms || !base) return 0;
    used = *(int32_t *)(ms + 0x2C);
    cap = *(int32_t *)(ms + 0x34);
    if (*(int32_t *)(ms + 0x20) != 0 || GAME_PTR(ms + 0x28) + 16 * (intptr_t)used != base) return 0;
    qw = j_qwords();
    if (qw + k + 1 > cap - used) return 0;
    nloop = Jn - (NRA_HEAD - 1);
    if (nloop + k > 0x7FFF || nloop + 1 + k > 0xFFFF || Jn + k > NRA_MAX) return 0;
    for (i = 0; i < k; i++) {
        nr_api_item *it = &J[Jn++];
        memset(it, 0, sizeof *it);
        memcpy(it, &payload[i], 8);
        it->op = op[i];
        if (!NRA_IS_WORD(it->op)) it->ex = ex ? ex[i] : 0;   /* ((cut12) a word form: the word, nothing else) */
    }
    g_as.appended += (uint64_t)k;
    return 1;
}

nr_api_item *nr_api_journal(void *pkt, int *n)
{
    *n = 0;
    if (nr_api_pkt != pkt || Jraw) return NULL;   /* ((cut8) a raw journal has no layout pass) */
    j_put_word(NRA_NOP, 0);                       /* GsPktClose's closing item */
    if (Jover) return NULL;
    *n = Jn;
    return J;
}

int nr_api_close(void *pkt, const void *caller, int layout_scans)
{
    uint8_t *ms = GAME_PTR(pkt), *p;
    int qw, r = 0, ok;
    if (nr_api_pkt != pkt || Jraw) return -1;   /* (cut8: a raw journal is closed by nr_api_raw_commit) */
    qw = j_qwords();
    /* only what the memory stack would have taken (a refused allocation drops the draw as before) */
    ok = !Jover && *(int32_t *)(ms + 0x20) == 0 && *(int32_t *)(ms + 0x2C) + qw <= *(int32_t *)(ms + 0x34) &&
         GAME_PTR(ms + 0x28) + ((uint32_t)*(int32_t *)(ms + 0x2C) << 4) == PK_PTR(pkt, 0xEC);
    if (ok) {
        nr_imm_caller(caller, layout_scans);
        r = nr_imm_close_items(pkt, PK_PTR(pkt, 0xEC), J, Jn, (uint32_t)qw);
    }
    nr_api_pkt = NULL;
    if (r) {
        g_as.taken++;
        g_as.items += (uint64_t)Jn;
        return r == 2 ? 1 : 0;
    }
    /* not taken: the closed packet (the layout has been applied to the items) */
    if (Jover) g_as.over++;
    p = j_drop_fc(pkt);
    (void)p;   /* (cut8) nothing written: the close allocates 0 qwords */
    g_as.untyped_close++;
    return -1;
}

/* rg2d.c: the native 2D API's exit line.  (emufinal fix r1) a hook rg2d_init sets, not a call: rg2d.c needs game
 * functions, and a direct reference pulled it into every link of rg_native_render (rg-runtime-tests) */
void (*nr_api_rg2d_stats)(FILE *f);
void nr_api_stats(FILE *f)
{
    if (f && nr_api_rg2d_stats) nr_api_rg2d_stats(f);
    if (f && (g_dec.forms || g_dec.nokind || g_fc_none))
        fprintf(f, "native 2D journals: game words kept as a kind's word form %llu, words without a kind dropped %llu, "
                   "journals not taken (dropped) %llu\n",
                (unsigned long long)g_dec.forms, (unsigned long long)g_dec.nokind, (unsigned long long)g_fc_none);
    if (f && g_rs.segs + g_rs.not_opened)   /* (cut8) */
        fprintf(f, "native render API raw sessions (cut8, RG_NR_API >= 6): GsPktOpen segments opened as journals %llu, taken %llu "
                   "(%llu items), microcode CALLs as a flag %llu, composite sprites %llu (%llu strips); not typed: not opened %llu, "
                   "refused at commit %llu, dropped %llu, would not have fitted %llu, closed by GsPktClose %llu; "
                   "unfinalised blocks %llu, odd qwords %llu\n",
                (unsigned long long)g_rs.segs, (unsigned long long)g_rs.taken, (unsigned long long)g_rs.items,
                (unsigned long long)g_rs.mpg, (unsigned long long)g_rs.strip_segs, (unsigned long long)g_rs.strips,
                (unsigned long long)g_rs.not_opened, (unsigned long long)g_rs.refused,
                (unsigned long long)g_rs.dropped, (unsigned long long)g_rs.nofit, (unsigned long long)g_rs.closed,
                (unsigned long long)g_rs.unfinal, (unsigned long long)g_rs.odd);
    if (!f || !g_as.segs) return;
    fprintf(f, "native render API typed (RG_NR_API >= 2): segments %llu, taken %llu (%llu items), not taken "
               "(at close %llu, journal full %llu), dropped %llu, not opened typed %llu; items appended by the layout %llu; "
               "state groups kept as register words %llu, UV kept as words %llu\n",
            (unsigned long long)g_as.segs, (unsigned long long)g_as.taken, (unsigned long long)g_as.items,
            (unsigned long long)g_as.untyped_close, (unsigned long long)g_as.over,
            (unsigned long long)g_as.dropped, (unsigned long long)g_as.not_opened, (unsigned long long)g_as.appended,
            (unsigned long long)g_as.raw_state, (unsigned long long)g_as.raw_uv);
}
