/* SPDX-License-Identifier: CC0-1.0 */
/* The native 2D API's journals (lane api2d / emurt gsin; docs/NATIVE-RENDER.md "Native 2D API").
 *
 * A segment of the 2D draw API (port/rg2d.h: rg2d_prims .. rg2d_flush, rg2d_raw_open .. rg2d_raw_commit) writes no
 * memory: its calls append typed items to a journal -- a vertex is a window position in pixels (float x, y), a depth
 * and a kick; a colour is r g b a and q; texture coordinates are floats (texels, or s t); state is one item per group
 * (target, depth, test, blend, texture, sampler, wrap, scissor ...) with named fields.  At rg2d_flush the widescreen /
 * UI layout runs on the journal (rg_layout_items: float coordinates), and the journal goes into an immediate-draw
 * record (nr_imm.h) as it is.  The worker makes each state item current through E1 (nr_draw.h).
 *
 * Kind numbers: the kind of a state group is the game's own number for that state (the word kinds of its draw
 * environments, nr_draw.h NR_GW_*); a per-context kind of the second context is the first context's kind + 1.
 * Exactness: a game word (the builder's state block, a texture node) is decoded once into its item
 * (nr_api_item_from_game); a word with bits outside the kind's fields keeps the word as it is (the kind's word form,
 * 0x80 | kind: decoded at its data boundary by the worker, nr_draw_from_game_word); a word of a kind without fields is
 * dropped (counted). */
#ifndef RG_NR_API_H
#define RG_NR_API_H

#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct nr_api_item {
    union {
        struct { float x, y; } v;                                     /* NRA_VTX / NRA_VTXF: window position, pixels */
        struct { uint8_t r, g, b, a; float q; } c;                    /* NRA_COLOR */
        struct { float s, t; } st;                                    /* NRA_ST */
        struct { float u, v; } uv;                                    /* NRA_UV: texels */
        struct { uint8_t type, gouraud, textured, fog, blend, aa1, uv, ctx_fix; } prim;   /* NRA_PRIM (ctx_fix: bit 0 context 2, bit 1 fixed fragment) */
        struct { uint16_t fbp; uint8_t fbw, psm; uint32_t mask; } target;                 /* NRA_TARGET: block / 32, width / 64, format, write mask */
        struct { uint16_t zbp; uint8_t psm, nowrite; uint32_t pad; } depth;               /* NRA_DEPTH */
        struct { uint8_t ate, atst, aref, afail, date, datm, zte, ztst; } test;           /* NRA_TEST */
        struct { uint8_t a, b, c, d, fix, pad[3]; } blend;                                /* NRA_BLEND */
        struct { uint16_t base; uint8_t tbw, psm, tw, th, tcc, tfx; } tex;                /* NRA_TEX: the image (block, row width in 64s, format,
                                                                                         log2 size, alpha use, function); the palette half in ex */
        struct { uint8_t lcm, mxl, mmag, mmin, mtba, l; uint16_t k; } sampler;            /* NRA_SAMPLER */
        struct { uint8_t wms, wmt; uint16_t minu, maxu, minv; } wrap;                     /* NRA_WRAP (maxv in ex) */
        struct { uint8_t ta0, aem, ta1, pad[5]; } texa;                                   /* NRA_TEXA */
        int16_t scissor[4];                                           /* NRA_SCISSOR: x0, x1, y0, y1 (inclusive) */
        uint8_t flag;                                                 /* NRA_FBA, NRA_PRMODECONT */
        uint8_t b[8];
        uint64_t raw;                                                 /* a word form: the game word as it is */
        struct { uint16_t x, r0, y, r1; } xyoffset;                   /* (cut12) NRA_XYOFFSET: 12.4 offsets (the word's layout) */
        struct { uint16_t sbp; uint8_t sbw, spsm; uint16_t dbp; uint8_t dbw, dpsm; } copy_areas;   /* NRA_COPY_AREAS: source / destination */
        struct { uint16_t sx, sy, dx, dy; } copy_pos;                 /* NRA_COPY_POS (pixel order in ex) */
        struct { uint16_t w, r0, h, r1; } copy_size;                  /* NRA_COPY_SIZE */
    };
    uint8_t op;      /* NRA_* */
    uint8_t fog;     /* NRA_VTXF: the vertex's fog */
    uint16_t reg;    /* (unused) */
    uint32_t ex;     /* NRA_VTX: depth (NRA_VTXF: 24 bits); NRA_TEX: the palette: block | format << 14 | layout << 18 |
                        offset << 19 | load rule << 24;
                        NRA_WRAP: maxv */
} nr_api_item;

enum {
    NRA_PRIM = 0x00, NRA_COLOR = 0x01, NRA_ST = 0x02, NRA_UV = 0x03, NRA_VTXF = 0x04, NRA_VTX = 0x05,
    NRA_TEX = 0x06, NRA_WRAP = 0x08, NRA_SAMPLER = 0x14, NRA_PRMODECONT = 0x1A, NRA_TEXA = 0x3B, NRA_NOP = 0x3F,
    NRA_SCISSOR = 0x40, NRA_BLEND = 0x42, NRA_TEST = 0x47, NRA_FBA = 0x4A, NRA_TARGET = 0x4C, NRA_DEPTH = 0x4E,
    /* (cut12) kinds for the rest of the state block (docs/NATIVE-RENDER.md "API cut 12"): a per-context kind of context 2 is
     * the context-1 kind + 1 (same payload: NRA_TEX + 1, NRA_WRAP + 1, NRA_SAMPLER + 1, NRA_XYOFFSET + 1, NRA_SCISSOR + 1,
     * NRA_BLEND + 1, NRA_TEST + 1, NRA_FBA + 1, NRA_TARGET + 1, NRA_DEPTH + 1); PRMODE has the PRIM payload (type 0); DTHE,
     * COLCLAMP, the copy direction a flag; NRA_MARK the native marker's value. */
    NRA_XYOFFSET = 0x18, NRA_PRMODE = 0x1B, NRA_DTHE = 0x45, NRA_COLCLAMP = 0x46,
    NRA_COPY_AREAS = 0x50, NRA_COPY_POS = 0x51, NRA_COPY_SIZE = 0x52, NRA_COPY_DIR = 0x53, NRA_MARK = 0x7E,
    /* (cut12) the word form of kind k (0x80 | k): a group whose word has bits outside its typed fields (the game writes
     * junk into ZBUF / FBA / TEXA's unused bits, the draw key carries them; UV words with bits past 14) keeps the word
     * as it is (raw); the kind still names the group, never a GS address */
    NRA_WORD = 0x80
};
#define NRA_IS_WORD(op) ((op) != 0xFF && ((op) & NRA_WORD))

/* a game word of kind reg (its data boundary: the builder's state block, texture nodes, the game's state lists) as an
 * item: the kind's typed fields, the kind's word form when the word has bits outside them, NRA_NOP for a kind
 * without fields */
void nr_api_item_from_game(uint32_t reg, uint64_t word, nr_api_item *it);

/* ---- game side (rg2d.c; game thread) ---- */
extern void *nr_api_pkt;                    /* the builder with a typed segment open, NULL */
int nr_api_typed(void);                     /* RG_NR_API >= 2 */
int nr_api_fp2(void);                       /* $RG_NR_FP2 (default 1): the device's palette load source (nr_dev.cpp) */
/* GsPktOpenPrim: a typed segment begins (the builder's state and PRIM as items).  0: not typed
 * (level, another builder's run open): the caller builds the packet as before */
int nr_api_open(void *pkt, int layout_scans);
/* the builder's setters.  Arguments are what the packet code had computed: positions in 12.4 with
 * the builder's origin added, texels in 10.4, colour components as given (the packet word's wrap
 * of out-of-range values is reproduced), a register word for the state setters */
void nr_api_color(void *pkt, int32_t r, int32_t g, int32_t b, int32_t a);
void nr_api_st(float s, float t);
void nr_api_uv(int32_t u, int32_t v);
void nr_api_xyz(int32_t x, int32_t y, uint32_t z);
void nr_api_state(int32_t reg, uint64_t word);
/* GsPktClose, in this order: nr_api_journal ends the segment and hands out its items (NULL: none to
 * lay out) for the layout (rg_layout_items; it may add items through nr_api_append); nr_api_close:
 * 0 / 1 taken (1: allocate 3 qwords at the builder's base: the run's marker), -1 the segment was
 * written out as a (closed) packet: allocate it as before */
nr_api_item *nr_api_journal(void *pkt, int *n);
int nr_api_close(void *pkt, const void *caller, int layout_scans);
/* GsPktInit, GsPktEnd, GsPktOpen: a typed segment left open is dropped (as its unallocated packet was) */
void nr_api_drop(void *pkt);

/* the layout's emitters (rg_layout.c): k more items after the segment's end: payload, kind, ex.
 * 0: no room (the packet path's append_ad rule on the equivalent packet) */
int nr_api_append(void *pkt, const uint64_t *payload, const uint8_t *op, const uint32_t *ex, int k);

/* ---- raw sessions (rg2d_raw_open .. rg2d_raw_commit: the offscreen composite and its sprites, the plane-shadow passes,
 * the screen fade, the shadow-map passes): a journal too, without a primitive item at its head or a layout pass.  A
 * block starts with the builder's primitive (rg2d_raw_block) or is a list of vertex records drawn with the builder's
 * primitive of the block's type (rg2d_raw_strip_block, rg2d_sprite, rg2d_tex_sprite): each record (four 32-bit
 * lanes: a colour, texel coordinates or a position, in the order the block's record list names) becomes its typed
 * items.  rg2d_raw_commit hands the journal to the session (nr_imm.h nr_imm_raw_seg); the session's record is made at
 * DrawListEndPrim.  A journal that cannot stay one (full, refused) is dropped (counted, 0 on every gated route). */
int nr_api_raw_open(void *pkt);                    /* GsPktOpen: 1 opened as a raw journal (nothing written) */
int nr_api_raw(void *pkt);                         /* the builder's open journal is a raw one */
void nr_api_raw_prim_ad(void *pkt);                /* a block that starts with the builder's primitive */
void nr_api_raw_tag(void *pkt, int32_t regs_lo, int32_t regs_hi, int32_t nreg);   /* a block of vertex records: its record list
                                                                                  (4 bits per record kind), records per loop */
void nr_api_raw_packed(void *pkt, const void *qword);   /* one vertex record of the open block */
void nr_api_raw_finalize(void *pkt);               /* the block is complete */
void nr_api_raw_strips(void *pkt, const int32_t *q, int n);   /* the composite's n strips (4 qwords each) */
int nr_api_raw_microcode(void *pkt);               /* the session carries the offscreen composite's program (a flag) */
int nr_api_raw_commit(void *pkt, const void *caller, int close);   /* qwords to allocate; -1 not raw */

void nr_api_stats(FILE *f);

#ifdef __cplusplus
}
#endif
#endif
