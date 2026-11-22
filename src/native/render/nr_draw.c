/* SPDX-License-Identifier: CC0-1.0 */
/* E1 nr_draw.h: the typed draw state.  The game-word decoder (the data boundary), the current state the device
 * reads, and its application in stream order.
 *
 * The device's current state is kept here (the store below): there is no register file or register-group block
 * behind it (emurt ts: nr_ts.h / nr_tsu.h deleted; the 3D records and the screen effects read and write this state). */
#include "nr_draw.h"

#include <stdio.h>
#include <string.h>

#define NRD_BITS(v, lo, n) ((uint32_t)(((uint64_t)(v) >> (lo)) & ((1ull << (n)) - 1ull)))

/* ------------------------------------------------------------------------------------------------ decoders */
static void dec_target(nr_targetref *t, uint64_t w)
{
    t->base = NRD_BITS(w, 0, 9) << 5;
    t->tag = (uint8_t)NRD_BITS(w, 9, 7);
    t->stride = (uint16_t)(NRD_BITS(w, 16, 6) << 6);
    t->fmt = nr_tf_from_game(NRD_BITS(w, 24, 6));
    t->write_mask = NRD_BITS(w, 32, 32);
}
static void dec_pal(nr_palref *p, uint64_t w)
{
    p->base = NRD_BITS(w, 37, 14);
    p->fmt = nr_tf_from_game(NRD_BITS(w, 51, 4));
    p->layout = (uint8_t)NRD_BITS(w, 55, 1);
    p->offset = (uint8_t)NRD_BITS(w, 56, 5);
    p->rule = (uint8_t)NRD_BITS(w, 61, 3);
}
static void dec_prim(nr_prim_mode *m, uint64_t w)
{
    m->type = (uint8_t)NRD_BITS(w, 0, 3);
    m->gouraud = (uint8_t)NRD_BITS(w, 3, 1);
    m->textured = (uint8_t)NRD_BITS(w, 4, 1);
    m->fog = (uint8_t)NRD_BITS(w, 5, 1);
    m->blend = (uint8_t)NRD_BITS(w, 6, 1);
    m->antialias = (uint8_t)NRD_BITS(w, 7, 1);
    m->uv_texels = (uint8_t)NRD_BITS(w, 8, 1);
    m->ctx = (uint8_t)NRD_BITS(w, 9, 1);
    m->fixed_frag = (uint8_t)NRD_BITS(w, 10, 1);
}
static const uint8_t k_zfunc[4] = { NR_CMP_NEVER, NR_CMP_ALWAYS, NR_CMP_GEQUAL, NR_CMP_GREATER };

uint32_t nr_draw_from_game_word(nr_draw_state *s, uint32_t kind, uint64_t w)
{
    uint32_t k = kind & 0x7Fu;
    int x = 0;
    switch (k) {
    case NR_GW_TEX + 1: case NR_GW_WRAP + 1: case NR_GW_SAMPLER + 1: case NR_GW_TEXPAL + 1: case NR_GW_OFFSET + 1:
    case NR_GW_MIP1 + 1: case NR_GW_MIP2 + 1: case NR_GW_SCISSOR + 1: case NR_GW_BLEND + 1: case NR_GW_TEST + 1:
    case NR_GW_ALPHA_FIX + 1: case NR_GW_TARGET + 1: case NR_GW_DEPTH + 1:
        x = 1;
        k--;
        break;
    default:
        break;
    }
    nr_draw_ctx *c = &s->c[x];
    switch (k) {
    case NR_GW_PRIM: dec_prim(&s->prim, w); return NR_DG_PRIM;
    case NR_GW_PRIM_ATTR: dec_prim(&s->prim_attr, w); return NR_DG_PRIM_ATTR;
    case NR_GW_PRIM_ATTR_SEL: s->prim_attr_from_prim = (uint8_t)NRD_BITS(w, 0, 1); return NR_DG_PRIM_ATTR;
    case NR_GW_TEX: {
        uint32_t lw = NRD_BITS(w, 26, 4), lh = NRD_BITS(w, 30, 4);
        c->tex.base = NRD_BITS(w, 0, 14);
        c->tex.stride = (uint16_t)(NRD_BITS(w, 14, 6) << 6);
        c->tex.fmt = nr_tf_from_game(NRD_BITS(w, 20, 6));
        c->tex.w = (uint16_t)(1u << (lw > 15 ? 15 : lw));
        c->tex.h = (uint16_t)(1u << (lh > 15 ? 15 : lh));
        c->smp.use_alpha = (uint8_t)NRD_BITS(w, 34, 1);
        c->smp.fn = (uint8_t)NRD_BITS(w, 35, 2);
        dec_pal(&c->tex.pal, w);
        c->tex.pal.line_w = s->pal_line.w;
        c->tex.pal.line_x = s->pal_line.x;
        c->tex.pal.line_y = s->pal_line.y;
        return NR_DG_TEX;
    }
    case NR_GW_TEXPAL:   /* the texture's format and palette only */
        c->tex.fmt = nr_tf_from_game(NRD_BITS(w, 20, 6));
        dec_pal(&c->tex.pal, w);
        c->tex.pal.line_w = s->pal_line.w;
        c->tex.pal.line_x = s->pal_line.x;
        c->tex.pal.line_y = s->pal_line.y;
        return NR_DG_TEX;
    case NR_GW_WRAP:
        c->smp.wrap_u = (uint8_t)NRD_BITS(w, 0, 2);
        c->smp.wrap_v = (uint8_t)NRD_BITS(w, 2, 2);
        c->smp.u_min = (uint16_t)NRD_BITS(w, 4, 10);
        c->smp.u_max = (uint16_t)NRD_BITS(w, 14, 10);
        c->smp.v_min = (uint16_t)NRD_BITS(w, 24, 10);
        c->smp.v_max = (uint16_t)NRD_BITS(w, 34, 10);
        return NR_DG_WRAP;
    case NR_GW_SAMPLER: {
        uint32_t kk = NRD_BITS(w, 32, 12);
        c->smp.lod_fixed = (uint8_t)NRD_BITS(w, 0, 1);
        c->smp.mip_max = (uint8_t)NRD_BITS(w, 2, 3);
        c->smp.mag = (uint8_t)NRD_BITS(w, 5, 1);
        c->smp.min = (uint8_t)NRD_BITS(w, 6, 3);
        c->smp.mip_auto = (uint8_t)NRD_BITS(w, 9, 1);
        c->smp.lod_shift = (uint8_t)NRD_BITS(w, 19, 2);
        c->smp.lod_bias = (int16_t)((kk & 0x800u) ? (int32_t)kk - 0x1000 : (int32_t)kk);
        return NR_DG_SAMPLER;
    }
    case NR_GW_OFFSET:
        c->offset.x = (uint16_t)NRD_BITS(w, 0, 16);
        c->offset.y = (uint16_t)NRD_BITS(w, 32, 16);
        return NR_DG_OFFSET;
    case NR_GW_MIP1: case NR_GW_MIP2: {
        int b = k == NR_GW_MIP1 ? 0 : 3, i;
        for (i = 0; i < 3; i++) {
            c->smp.mip_base[b + i] = NRD_BITS(w, 20 * i, 14);
            c->smp.mip_stride[b + i] = (uint16_t)(NRD_BITS(w, 20 * i + 14, 6) << 6);
        }
        return NR_DG_MIP;
    }
    case NR_GW_SCISSOR:
        c->scissor.x0 = (uint16_t)NRD_BITS(w, 0, 11);
        c->scissor.x1 = (uint16_t)NRD_BITS(w, 16, 11);
        c->scissor.y0 = (uint16_t)NRD_BITS(w, 32, 11);
        c->scissor.y1 = (uint16_t)NRD_BITS(w, 48, 11);
        return NR_DG_SCISSOR;
    case NR_GW_BLEND:
        c->blend.a = (uint8_t)NRD_BITS(w, 0, 2);
        c->blend.b = (uint8_t)NRD_BITS(w, 2, 2);
        c->blend.c = (uint8_t)NRD_BITS(w, 4, 2);
        c->blend.d = (uint8_t)NRD_BITS(w, 6, 2);
        c->blend.fixed = (uint8_t)NRD_BITS(w, 32, 8);
        return NR_DG_BLEND;
    case NR_GW_TEST:
        c->atest.on = (uint8_t)NRD_BITS(w, 0, 1);
        c->atest.func = (uint8_t)NRD_BITS(w, 1, 3);
        c->atest.ref = (uint8_t)NRD_BITS(w, 4, 8);
        c->atest.fail = (uint8_t)NRD_BITS(w, 12, 2);
        c->atest.dst_on = (uint8_t)NRD_BITS(w, 14, 1);
        c->atest.dst_pass_set = (uint8_t)NRD_BITS(w, 15, 1);
        c->depth.test = (uint8_t)NRD_BITS(w, 16, 1);
        c->depth.func = k_zfunc[NRD_BITS(w, 17, 2)];
        return NR_DG_ATEST | NR_DG_DEPTH;
    case NR_GW_ALPHA_FIX: c->blend.alpha_fix = (uint8_t)NRD_BITS(w, 0, 1); return NR_DG_ALPHA_FIX;
    case NR_GW_TARGET: dec_target(&c->color, w); return NR_DG_TARGET;
    case NR_GW_DEPTH:
        c->depth.base = NRD_BITS(w, 0, 9) << 5;
        c->depth.fmt = nr_tf_from_game(0x30u | NRD_BITS(w, 24, 4));
        c->depth.write = (uint8_t)!NRD_BITS(w, 32, 1);
        return NR_DG_DEPTH;
    case NR_GW_PAL_LINE:
        s->pal_line.w = (uint16_t)(NRD_BITS(w, 0, 6) << 6);
        s->pal_line.x = (uint16_t)(NRD_BITS(w, 6, 6) << 4);
        s->pal_line.y = (uint16_t)NRD_BITS(w, 12, 10);
        return NR_DG_PAL_LINE;
    case NR_GW_SCANMASK: s->scan_mask = (uint8_t)NRD_BITS(w, 0, 2); return NR_DG_SCANMASK;
    case NR_GW_TEXALPHA:
        s->texalpha.alpha0 = (uint8_t)NRD_BITS(w, 0, 8);
        s->texalpha.black_clear = (uint8_t)NRD_BITS(w, 15, 1);
        s->texalpha.target_op = (uint8_t)NRD_BITS(w, 16, 8);
        s->texalpha.alpha1 = (uint8_t)NRD_BITS(w, 32, 8);
        return NR_DG_TEXALPHA;
    case NR_GW_FOG_COLOR:
        s->fog_color.r = (uint8_t)NRD_BITS(w, 0, 8);
        s->fog_color.g = (uint8_t)NRD_BITS(w, 8, 8);
        s->fog_color.b = (uint8_t)NRD_BITS(w, 16, 8);
        return NR_DG_FOG;
    case NR_GW_DITHER_MATRIX: {
        int i;
        for (i = 0; i < 16; i++) {
            uint32_t v = NRD_BITS(w, 4 * i, 3);
            s->dither_matrix[i] = (int8_t)(v & 4u ? (int)v - 8 : (int)v);
        }
        return NR_DG_DITHER;
    }
    case NR_GW_DITHER: s->dither = (uint8_t)NRD_BITS(w, 0, 1); return NR_DG_DITHER;
    case NR_GW_COLOR_CLAMP: s->color_clamp = (uint8_t)NRD_BITS(w, 0, 1); return NR_DG_CLAMP;
    case NR_GW_PABE: s->pixel_alpha_blend = (uint8_t)NRD_BITS(w, 0, 1); return NR_DG_PABE;
    default: return 0;
    }
}

void nr_draw_reset(nr_draw_state *out)
{
    memset(out, 0, sizeof *out);
    out->prim_attr_from_prim = 1;
}

/* ------------------------------------------------------------------------------------------------ the store
 * The device's current state.  nr_draw_apply writes the groups of a delta with the value rules the device has always
 * seen (the identity test out/emurt/lanes/ts/tools/draw_store_ab.c holds them against the register-group block this
 * store replaced):
 *   - a format NR_TF_NONE in a delta keeps the format in force;
 *   - target / depth bases are kept in 32-block units, row widths in 64-texel units, texture / palette / mip bases in
 *     16 bits, a texture size as the next power of two (at most 32768), the LOD bias as 12-bit signed, dither entries
 *     as 3-bit signed, the depth comparison as NEVER / ALWAYS / GEQUAL / GREATER (any other value: GREATER), depth
 *     write as 0 / 1, a palette's colour format and a depth format by their low four format bits;
 *   - the palette row position (pal_line) in force is the one both contexts' textures carry.
 * Before the first power-on the state is the power-on state with the attributes from the mode group
 * (prim_attr_from_prim 0). */
static nr_draw_state g_nrd;
static int g_nrd_ok;
static uint32_t g_vq;   /* nr_draw_vertex_q: the bits of the float */

static void power_state(nr_draw_state *s, uint8_t from_prim)
{
    uint32_t k;
    nr_draw_reset(s);
    for (k = 0; k < 0x80u; k++)   /* (every state group as its all-zero game word decodes) */
        if (k != NR_GW_TEXPAL && k != NR_GW_TEXPAL + 1) (void)nr_draw_from_game_word(s, k, 0);
    s->prim_attr_from_prim = from_prim;
}
static nr_draw_state *cur(void)
{
    if (!g_nrd_ok) { power_state(&g_nrd, 0); g_nrd_ok = 1; }
    return &g_nrd;
}

static uint8_t fmt_keep(uint32_t f, uint8_t old) { return f == NR_TF_NONE ? old : nr_tf_from_game((uint8_t)nr_tf_to_game(f)); }
static uint8_t fmt4_keep(uint32_t f, uint8_t old, uint32_t hi)
{
    return f == NR_TF_NONE ? old : nr_tf_from_game(hi | (nr_tf_to_game(f) & 0xFu));
}
static uint32_t base32(uint32_t b) { return (uint32_t)(uint16_t)(b >> 5) << 5; }
static uint16_t stride64(uint32_t s) { return (uint16_t)((uint32_t)(uint8_t)(s >> 6) << 6); }
static uint8_t cmp_depth(uint32_t f)
{
    return (uint8_t)(f == NR_CMP_NEVER || f == NR_CMP_ALWAYS || f == NR_CMP_GEQUAL ? f : NR_CMP_GREATER);
}
static void put_prim(nr_prim_mode *o, const nr_prim_mode *m)
{
    o->type = m->type; o->gouraud = m->gouraud; o->textured = m->textured; o->fog = m->fog; o->blend = m->blend;
    o->antialias = m->antialias; o->uv_texels = m->uv_texels; o->ctx = m->ctx; o->fixed_frag = m->fixed_frag;
    memset(o->pad_, 0, sizeof o->pad_);
}

static void apply_ctx(const nr_draw_state *d, nr_draw_ctx *o, const nr_draw_ctx *c, uint32_t g)
{
    if (g & NR_DG_TARGET) {
        o->color.base = base32(c->color.base); o->color.tag = c->color.tag; o->color.stride = stride64(c->color.stride);
        o->color.fmt = fmt_keep(c->color.fmt, o->color.fmt); o->color.write_mask = c->color.write_mask;
    }
    if (g & NR_DG_DEPTH) {
        o->depth.base = base32(c->depth.base); o->depth.fmt = fmt4_keep(c->depth.fmt, o->depth.fmt, 0x30u);
        o->depth.write = (uint8_t)(c->depth.write != 0); o->depth.test = c->depth.test; o->depth.func = cmp_depth(c->depth.func);
    }
    if (g & NR_DG_ATEST) { o->atest = c->atest; memset(o->atest.pad_, 0, sizeof o->atest.pad_); }
    if (g & NR_DG_BLEND) {
        o->blend.a = c->blend.a; o->blend.b = c->blend.b; o->blend.c = c->blend.c; o->blend.d = c->blend.d;
        o->blend.fixed = c->blend.fixed; memset(o->blend.pad_, 0, sizeof o->blend.pad_);
    }
    if (g & NR_DG_ALPHA_FIX) o->blend.alpha_fix = c->blend.alpha_fix;
    if (g & NR_DG_TEX) {
        uint32_t lw = 0, lh = 0;
        while ((1u << lw) < c->tex.w && lw < 15) lw++;
        while ((1u << lh) < c->tex.h && lh < 15) lh++;
        o->tex.base = (uint16_t)c->tex.base; o->tex.stride = stride64(c->tex.stride); o->tex.fmt = fmt_keep(c->tex.fmt, o->tex.fmt);
        o->tex.w = (uint16_t)(1u << lw); o->tex.h = (uint16_t)(1u << lh); o->tex.pad_ = 0;
        o->smp.use_alpha = c->smp.use_alpha; o->smp.fn = c->smp.fn;
        o->tex.pal.base = (uint16_t)c->tex.pal.base; o->tex.pal.fmt = fmt4_keep(c->tex.pal.fmt, o->tex.pal.fmt, 0u);
        o->tex.pal.layout = c->tex.pal.layout; o->tex.pal.offset = c->tex.pal.offset; o->tex.pal.rule = c->tex.pal.rule;
        o->tex.pal.line_w = d->pal_line.w; o->tex.pal.line_x = d->pal_line.x; o->tex.pal.line_y = d->pal_line.y;
        o->tex.pal.pad_ = 0;
    }
    if (g & NR_DG_SAMPLER) {
        uint32_t k = (uint32_t)(int32_t)c->smp.lod_bias & 0xFFFu;
        o->smp.lod_fixed = c->smp.lod_fixed; o->smp.mip_max = c->smp.mip_max; o->smp.mag = c->smp.mag; o->smp.min = c->smp.min;
        o->smp.mip_auto = c->smp.mip_auto; o->smp.lod_shift = c->smp.lod_shift;
        o->smp.lod_bias = (int16_t)((k & 0x800u) ? (int32_t)k - 0x1000 : (int32_t)k);
    }
    if (g & NR_DG_WRAP) {
        o->smp.wrap_u = c->smp.wrap_u; o->smp.wrap_v = c->smp.wrap_v; o->smp.u_min = c->smp.u_min; o->smp.u_max = c->smp.u_max;
        o->smp.v_min = c->smp.v_min; o->smp.v_max = c->smp.v_max;
    }
    if (g & NR_DG_MIP) {
        int i;
        for (i = 0; i < 6; i++) { o->smp.mip_base[i] = (uint16_t)c->smp.mip_base[i]; o->smp.mip_stride[i] = stride64(c->smp.mip_stride[i]); }
    }
    if (g & NR_DG_SCISSOR) o->scissor = c->scissor;
    if (g & NR_DG_OFFSET) o->offset = c->offset;
}

void nr_draw_apply(const nr_draw_state *s, uint32_t groups, int ctx)
{
    nr_draw_state *d = cur();
    int x;
    for (x = 0; x < 2; x++)
        if ((ctx < 0 || ctx == x) && (groups & NR_DG_CTX_MASK)) apply_ctx(d, &d->c[x], &s->c[x], groups);
    if (groups & NR_DG_PRIM) put_prim(&d->prim, &s->prim);
    if (groups & NR_DG_PRIM_ATTR) { put_prim(&d->prim_attr, &s->prim_attr); d->prim_attr_from_prim = s->prim_attr_from_prim; }
    if (groups & NR_DG_TEXALPHA) d->texalpha = s->texalpha;
    if (groups & NR_DG_FOG) { d->fog_color.r = s->fog_color.r; d->fog_color.g = s->fog_color.g; d->fog_color.b = s->fog_color.b; }
    if (groups & NR_DG_DITHER) {
        int i;
        d->dither = s->dither;
        for (i = 0; i < 16; i++) {
            uint32_t v = (uint32_t)(int32_t)s->dither_matrix[i] & 7u;
            d->dither_matrix[i] = (int8_t)((v & 4u) ? (int)v - 8 : (int)v);
        }
    }
    if (groups & NR_DG_CLAMP) d->color_clamp = s->color_clamp;
    if (groups & NR_DG_PABE) d->pixel_alpha_blend = s->pixel_alpha_blend;
    if (groups & NR_DG_SCANMASK) d->scan_mask = s->scan_mask;
    if (groups & NR_DG_PAL_LINE) {
        d->pal_line.w = stride64(s->pal_line.w);
        d->pal_line.x = (uint16_t)((uint32_t)(uint8_t)(s->pal_line.x >> 4) << 4);
        d->pal_line.y = s->pal_line.y;
        for (x = 0; x < 2; x++) {   /* (the row both contexts' palettes use) */
            d->c[x].tex.pal.line_w = d->pal_line.w; d->c[x].tex.pal.line_x = d->pal_line.x; d->c[x].tex.pal.line_y = d->pal_line.y;
        }
    }
}
void nr_draw_current(nr_draw_state *out) { *out = *cur(); }
const nr_draw_state *nr_draw_cur(void) { return cur(); }
void nr_draw_power_on(void)
{
    power_state(&g_nrd, 1);
    g_nrd_ok = 1;
    g_vq = 0;
}
uint32_t nr_draw_vertex_q(void) { return g_vq; }
void nr_draw_set_vertex_q(uint32_t bits) { g_vq = bits; }

#define NRD_MAGIC 0x3153444Eu   /* "NDS1": section nr_draw, layout 1 (sizeof nr_draw_state 328) */
size_t nr_draw_ss_size(void) { return 8u + sizeof g_nrd; }
int nr_draw_ss_save(void *buf, size_t cap)
{
    uint32_t h[2] = { NRD_MAGIC, (uint32_t)sizeof g_nrd };
    if (cap < nr_draw_ss_size()) return -1;
    memcpy(buf, h, 8);
    memcpy((uint8_t *)buf + 8, cur(), sizeof g_nrd);
    return (int)nr_draw_ss_size();
}
int nr_draw_ss_load(const void *buf, size_t n)
{
    uint32_t h[2] = { 0, 0 };
    /* an empty section: a state saved by the builds that kept this state in the register-group block (their states
     * did not carry it): the state in force stays, as it did when those builds loaded such a state */
    if (n == 0) return 0;
    if (n >= 8) memcpy(h, buf, 8);
    if (n != nr_draw_ss_size() || h[0] != NRD_MAGIC || h[1] != (uint32_t)sizeof g_nrd) {
        fprintf(stderr, "savestate: the draw-state section is from another build (layout %08x, this build writes %08x): refused\n",
                (unsigned)h[0], (unsigned)NRD_MAGIC);
        return -1;
    }
    memcpy(&g_nrd, (const uint8_t *)buf + 8, sizeof g_nrd);
    g_nrd_ok = 1;
    return 0;
}
