/* SPDX-License-Identifier: CC0-1.0 */
/* (emufinal api2d) the widescreen layout tests on the layout's only input, a 2D segment's journal of typed items
 * (src/native/render/nr_api.h nr_api_item, 16 bytes; rg_layout_items).  The tests keep building their cases as the
 * GIF packets they always wrote and keep checking the packet words: lj_layout() turns the packet (DMA cnt + VIF
 * DIRECT + A+D / single-register PACKED GIF tags, as these tests write them) into the journal the 2D API would have
 * made, runs rg_layout_items, writes the items' laid-out fields back into the packet words, and appends the items the
 * layout adds (menu strips) to the packet as A+D qwords by the old packet rule (single A+D tag at the top of its
 * memory stack, room left).  Test code only: the game has no packet form any more.
 * Needs (host_tests.c): g_lpkt, LPKT_PTR / LPKT_PUT, rg_layout.h. */
#ifndef RG_TEST_LAYOUT_JOURNAL_H
#define RG_TEST_LAYOUT_JOURNAL_H

#include <stdint.h>
#include <string.h>

#define LJ_MAX 512
typedef struct lj_item {
    uint64_t pay;
    uint8_t op, fog;
    uint16_t reg;
    uint32_t ex;
} lj_item;
static lj_item g_lj[LJ_MAX];
static struct { uint8_t *q; uint8_t form; } g_ljref[LJ_MAX];   /* form 0 A+D value at q, 1 PACKED XYZ, 2 tag PRE */
static int g_ljn, g_ljx;

static float lj_f(uint32_t v) { return (float)v / 16.0f; }
static uint32_t lj_u(float f) { return (uint32_t)(f * 16.0f); }
static void lj_putf(lj_item *it, int k, float f) { memcpy((uint8_t *)&it->pay + 4 * k, &f, 4); }
static float lj_getf(const lj_item *it, int k) { float f; memcpy(&f, (const uint8_t *)&it->pay + 4 * k, 4); return f; }

static uint64_t lj_prim_typed(uint64_t w)
{
    uint8_t b[8] = { (uint8_t)(w & 7), (uint8_t)((w >> 3) & 1), (uint8_t)((w >> 4) & 1), (uint8_t)((w >> 5) & 1),
                     (uint8_t)((w >> 6) & 1), (uint8_t)((w >> 7) & 1), (uint8_t)((w >> 8) & 1),
                     (uint8_t)(((w >> 9) & 1) | (((w >> 10) & 1) << 1)) };
    uint64_t p;
    memcpy(&p, b, 8);
    return p;
}
static uint64_t lj_prim_word(uint64_t p)
{
    uint8_t b[8];
    memcpy(b, &p, 8);
    return (uint64_t)(b[0] & 7) | (uint64_t)(b[1] & 1) << 3 | (uint64_t)(b[2] & 1) << 4 | (uint64_t)(b[3] & 1) << 5 |
           (uint64_t)(b[4] & 1) << 6 | (uint64_t)(b[5] & 1) << 7 | (uint64_t)(b[6] & 1) << 8 |
           (uint64_t)(b[7] & 1) << 9 | (uint64_t)((b[7] >> 1) & 1) << 10;
}
static uint64_t lj_tex_typed(uint64_t w)
{
    uint8_t b[8] = { (uint8_t)(w & 0xFF), (uint8_t)((w >> 8) & 0x3F), (uint8_t)((w >> 14) & 0x3F), (uint8_t)((w >> 20) & 0x3F),
                     (uint8_t)((w >> 26) & 0xF), (uint8_t)((w >> 30) & 0xF), (uint8_t)((w >> 34) & 1), (uint8_t)((w >> 35) & 3) };
    uint64_t p;
    memcpy(&p, b, 8);
    return p;
}
static uint64_t lj_tex_word(uint64_t p)
{
    uint8_t b[8];
    memcpy(b, &p, 8);
    return (uint64_t)(b[0] | ((b[1] & 0x3F) << 8)) | (uint64_t)(b[2] & 0x3F) << 14 | (uint64_t)(b[3] & 0x3F) << 20 |
           (uint64_t)(b[4] & 0xF) << 26 | (uint64_t)(b[5] & 0xF) << 30 | (uint64_t)(b[6] & 1) << 34 | (uint64_t)(b[7] & 3) << 35;
}

/* one A+D register write -> an item */
static void lj_ad(uint8_t *q, unsigned reg)
{
    lj_item *it;
    uint64_t w;
    if (g_ljn >= LJ_MAX) return;
    it = &g_lj[g_ljn];
    memset(it, 0, sizeof *it);
    memcpy(&w, q, 8);
    g_ljref[g_ljn].q = q;
    g_ljref[g_ljn].form = 0;
    it->op = (uint8_t)reg;
    switch (reg) {
    case 0x04: case 0x0C:                                   /* XYZF2 / XYZF3 */
        lj_putf(it, 0, lj_f((uint32_t)(w & 0xFFFF)));
        lj_putf(it, 1, lj_f((uint32_t)((w >> 16) & 0xFFFF)));
        it->ex = (uint32_t)((w >> 32) & 0xFFFFFF);
        it->fog = (uint8_t)(w >> 56);
        g_ljx++;
        break;
    case 0x05: case 0x0D:                                   /* XYZ2 / XYZ3 */
        lj_putf(it, 0, lj_f((uint32_t)(w & 0xFFFF)));
        lj_putf(it, 1, lj_f((uint32_t)((w >> 16) & 0xFFFF)));
        it->ex = (uint32_t)(w >> 32);
        g_ljx++;
        break;
    case 0x03:                                              /* UV: texels */
        lj_putf(it, 0, lj_f((uint32_t)(w & 0x3FFF)));
        lj_putf(it, 1, lj_f((uint32_t)((w >> 16) & 0x3FFF)));
        break;
    case 0x00:
        it->pay = lj_prim_typed(w);
        break;
    case 0x06: case 0x07:
        it->pay = lj_tex_typed(w);
        break;
    case 0x40: case 0x41:
        g_ljx++;
        it->pay = w;
        break;
    default:                                                /* RGBAQ, ST, FRAME, NOP ...: the payload has the word's layout */
        it->pay = w;
        break;
    }
    g_ljn++;
}

/* the test's packet -> g_lj; returns the item count */
static int lj_build(uint8_t *base, uint8_t *cur)
{
    uint8_t *p = base;
    g_ljn = g_ljx = 0;
    while (p + 16 <= cur) {
        uint32_t tag, v3;
        memcpy(&tag, p, 4);
        memcpy(&v3, p + 12, 4);
        unsigned qwc = tag & 0xFFFF;
        uint8_t *d = p + 16, *e = d + 16 * qwc;
        if (((tag >> 28) & 7) != 1 || ((v3 >> 24) & 0x7E) != 0x50) break;   /* cnt + DIRECT / DIRECTHL */
        if (e > cur) e = cur;
        while (d + 16 <= e) {
            uint64_t lo, hi;
            memcpy(&lo, d, 8);
            memcpy(&hi, d + 8, 8);
            unsigned nloop = (unsigned)(lo & 0x7FFF), flg = (unsigned)((lo >> 58) & 3), nreg = (unsigned)((lo >> 60) & 0xF);
            d += 16;
            if ((lo >> 46) & 1 && g_ljn < LJ_MAX) {                           /* PRE: PRIM from the tag */
                memset(&g_lj[g_ljn], 0, sizeof g_lj[0]);
                g_lj[g_ljn].op = 0x00;
                g_lj[g_ljn].pay = lj_prim_typed((lo >> 47) & 0x7FF);
                g_ljref[g_ljn].q = NULL;
                g_ljref[g_ljn].form = 2;
                g_ljn++;
            }
            if (flg != 0 || nreg != 1) break;                                 /* (only the forms these tests write) */
            for (unsigned l = 0; l < nloop && d + 16 <= e; l++, d += 16) {
                unsigned rd = (unsigned)(hi & 0xF);
                if (rd == 0xE) {
                    lj_ad(d, d[8]);
                } else if (rd == 0x5 && g_ljn < LJ_MAX) {                     /* PACKED XYZ2: X 0-15, Y 32-47, Z 64-95 */
                    lj_item *it = &g_lj[g_ljn];
                    uint32_t x, y, z;
                    memset(it, 0, sizeof *it);
                    memcpy(&x, d, 4);
                    memcpy(&y, d + 4, 4);
                    memcpy(&z, d + 8, 4);
                    it->op = 0x05;
                    lj_putf(it, 0, lj_f(x & 0xFFFF));
                    lj_putf(it, 1, lj_f(y & 0xFFFF));
                    it->ex = z;
                    g_ljref[g_ljn].q = d;
                    g_ljref[g_ljn].form = 1;
                    g_ljn++;
                    g_ljx++;
                }
            }
        }
        p = p + 16 + 16 * qwc;
    }
    return g_ljn;
}

/* the laid-out fields back into the packet words */
static void lj_writeback(void)
{
    for (int i = 0; i < g_ljn; i++) {
        lj_item *it = &g_lj[i];
        uint8_t *q = g_ljref[i].q;
        uint64_t w;
        if (!q) continue;
        if (g_ljref[i].form == 1) {
            uint16_t x = (uint16_t)lj_u(lj_getf(it, 0)), y = (uint16_t)lj_u(lj_getf(it, 1));
            memcpy(q, &x, 2);
            memcpy(q + 4, &y, 2);
            continue;
        }
        memcpy(&w, q, 8);
        switch (it->op) {
        case 0x04: case 0x05: case 0x0C: case 0x0D:
            w = (w & ~(uint64_t)0xFFFFFFFF) | lj_u(lj_getf(it, 0)) | (uint64_t)lj_u(lj_getf(it, 1)) << 16;
            break;
        case 0x03:
            w = (w & ~(uint64_t)0x3FFF3FFF) | (lj_u(lj_getf(it, 0)) & 0x3FFF) | (uint64_t)(lj_u(lj_getf(it, 1)) & 0x3FFF) << 16;
            break;
        case 0x00: case 0x06: case 0x07:
            break;
        default:
            w = it->pay;
            break;
        }
        memcpy(q, &w, 8);
    }
}

/* the layout's added items (rg_layout_set_item_append) -> A+D qwords at the cursor, by the packet rule */
static int lj_append(void *pkt, const uint64_t *payload, const uint8_t *op, const uint32_t *ex, int k)
{
    uint8_t *ms = LPKT_PTR(0x00), *base = LPKT_PTR(0xEC), *cur = LPKT_PTR(0xF4), *tag = LPKT_PTR(0x100);
    uint32_t *dma = (uint32_t *)LPKT_PTR(0x104), *vif = (uint32_t *)LPKT_PTR(0x108);
    int32_t used, cap;
    uint32_t msb;
    uint64_t lo, hi;
    (void)pkt;
    if (!ms || !base || !cur || !tag || !dma || !vif || k <= 0) return 0;
    memcpy(&used, ms + 0x2C, 4);
    memcpy(&cap, ms + 0x34, 4);
    memcpy(&msb, ms + 0x28, 4);
    if (*(int32_t *)(ms + 0x20) != 0 || (uint8_t *)(uintptr_t)msb + 16 * (intptr_t)used != base) return 0;
    if ((cur - base) / 16 + k + 1 > cap - used) return 0;
    memcpy(&lo, tag, 8);
    memcpy(&hi, tag + 8, 8);
    if (((lo >> 58) & 3) != 0 || ((lo >> 60) & 0xF) != 1 || (hi & 0xF) != 0xE) return 0;
    if ((lo & 0x7FFF) + (uint64_t)k > 0x7FFF || (dma[0] & 0xFFFF) + (uint32_t)k > 0xFFFF || (vif[0] & 0xFFFF) + (uint32_t)k > 0xFFFF)
        return 0;
    for (int i = 0; i < k; i++) {
        lj_item it;
        uint64_t w, r = op[i];
        memset(&it, 0, sizeof it);
        it.pay = payload[i];
        switch (op[i]) {
        case 0x04: case 0x0C:
            w = lj_u(lj_getf(&it, 0)) | (uint64_t)lj_u(lj_getf(&it, 1)) << 16 | (uint64_t)(ex[i] & 0xFFFFFF) << 32;
            break;
        case 0x05: case 0x0D:
            w = lj_u(lj_getf(&it, 0)) | (uint64_t)lj_u(lj_getf(&it, 1)) << 16 | (uint64_t)ex[i] << 32;
            break;
        case 0x03:
            w = (lj_u(lj_getf(&it, 0)) & 0x3FFF) | (uint64_t)(lj_u(lj_getf(&it, 1)) & 0x3FFF) << 16;
            break;
        case 0x00: w = lj_prim_word(it.pay); break;
        case 0x06: case 0x07: w = lj_tex_word(it.pay); break;
        case 0xFF: w = it.pay; r = ex[i]; break;                  /* a word kept as it is: its register in ex */
        default: w = it.pay; break;
        }
        memcpy(cur + 16 * i, &w, 8);
        memcpy(cur + 16 * i + 8, &r, 8);
    }
    *(uint32_t *)tag = (uint32_t)(((lo & 0x7FFF) + (uint64_t)k) | 0x8000u);
    dma[0] = (dma[0] & 0xFFFF0000u) | ((dma[0] & 0xFFFF) + (uint32_t)k);
    vif[0] = (vif[0] & 0xFFFF0000u) | ((vif[0] & 0xFFFF) + (uint32_t)k);
    cur += 16 * k;
    LPKT_PUT(0xF4, cur);
    return 1;
}

/* rg_layout on the packet the test built (pkt: a builder struct laid out like g_lpkt) */
static int lj_layout_pkt(uint8_t *pkt, const void *caller)
{
    uint8_t *base, *cur;
    int r;
    if (pkt != g_lpkt) {                        /* (a second builder: borrow g_lpkt's slots for the pointers) */
        static uint8_t keep[0x140];
        memcpy(keep, g_lpkt, sizeof keep);
        memcpy(g_lpkt, pkt, sizeof keep);
        r = lj_layout_pkt(g_lpkt, caller);
        memcpy(pkt, g_lpkt, sizeof keep);
        memcpy(g_lpkt, keep, sizeof keep);
        return r;
    }
    base = LPKT_PTR(0xEC);
    cur = LPKT_PTR(0xF4);
    if (!base || cur <= base) return 0;
    lj_build(base, cur);
    rg_layout_set_item_append(lj_append);
    r = rg_layout_items(pkt, caller, g_lj, g_ljn);
    lj_writeback();
    return r;
}
#define lj_layout(pkt, caller) lj_layout_pkt((uint8_t *)(pkt), (caller))
/* the vertex position and scissor references the layout finds in the packet (rg_layout_scan_gif's count before) */
static int lj_xrefs(uint8_t *base, uint8_t *cur) { lj_build(base, cur); return g_ljx; }

#endif
