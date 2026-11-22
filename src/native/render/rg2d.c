/* SPDX-License-Identifier: CC0-1.0 */
/* rg2d.c -- the native 2D draw API (include/port/rg2d.h, emufinal contract C1, lane api2d).
 *
 * Every call appends typed items to the nr_api journal of the builder's open segment (src/native/render/nr_api.h),
 * exactly the items the GsPkt builder produced at the shipping level (RG_NR_API 9): the same kinds, payloads and
 * order (docs/NATIVE-RENDER.md "Native 2D API").  No packet memory, no qword cursor, no list header is written:
 * a segment the journal does not take is dropped and counted (exit line "native 2D API": 0 on every route, as
 * the GsPkt path's "refused" / "untyped" counters were).
 *
 * The builder's persistent state (primitive attributes, blend / test / depth / frame groups, the texture node,
 * the origin) stays in the game's builder object (the handle): game code outside the builder reads those fields
 * (tools/native/srcrefs.py census in lane api2d's result), so the state is kept where they read it; the setters
 * below write it as the game's setters did and the journal is opened from it (nr_api_open).
 * Nothing here calls a GsPkt* function: the builder overrides stay only for call sites not yet converted
 * (deleted by lane api2d's p90 when none is left). */
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include "nr_api.h"
#include "nr_imm.h"
#include "../../../include/port/rg2d.h"   /* (rg_native_render has no include/ on its path) */

/* the game's environment helpers (game functions on the builder's state block at +0x10) */
void NameTableNodeReset_15ada0(void *node);
void *NameTableCopyNode_15ad70(void *dst, void *src);
void GsTex1SetFilter_15ac10(void *node, int32_t filter);
void GsEnvInit_1573b0(void *env);
void DrawEnvGetZbufReg_157770(void *view, void *dst);
void GsFrameSet_156e10(void *env, void *frame);
void GsTestSetAlphaTest_157100(void *env, int32_t v);
void GsTestSetAlphaFunc_1570c0(void *env, int32_t f, int32_t ref);
void GsTestSetDate_156ff0(void *env, int32_t v);
void GsTestSetDestAlphaMode_157010(void *env, int32_t v);
void GsTestSetZTest_156f40(void *env, int32_t v);
void GsZbufSetZMask_156ee0(void *env, int32_t v);
void GsFbaSetEnable_156e80(void *env, int32_t v);
void GsFrameSetMaskMode_156cc0(void *env, int32_t v);
void GsEnvSetBlendPreset_157150(void *env, int32_t i);
void *NameTableNodeCtor_15ae50(void *node);
void *MemStackAllocQw_14d950(void *stack, int32_t n);
/* renderer / layout / frame list */
int rg_layout_scans_packets(void);
int rg_layout_items(void *pkt, const void *caller, void *items, int n);
void rg_layout_set_item_append(int (*fn)(void *, const uint64_t *, const uint8_t *, const uint32_t *, int));
float rg_layout_ui_scale(void);

#define B8(h, o) (*((uint8_t *)(h) + (o)))
#define S32(h, o) (*(int32_t *)((uint8_t *)(h) + (o)))
#define U32(h, o) (*(uint32_t *)((uint8_t *)(h) + (o)))
#define ENV(h) ((uint8_t *)(h) + 0x10)
#define SX(v) ((uint64_t)(int64_t)(v))
/* vftoiN of one lane, the rule of port/vmath.h rgv_ftoi (the VU0 setters' conversion): the float's bits as an exact
 * double (exponent 0 = signed zero, 255 = the 2^128 range), scaled by 2^n, truncated, saturated */
static int32_t vu_ftoi(float f, int n)
{
    uint32_t b, e;
    uint64_t s, d;
    double v;
    memcpy(&b, &f, 4);
    e = (b >> 23) & 0xFF;
    s = (uint64_t)(b >> 31) << 63;
    d = e == 0 ? s : (s | ((uint64_t)(e - 127 + 1023) << 52) | ((uint64_t)(b & 0x7FFFFF) << 29));
    memcpy(&v, &d, 8);
    v *= (double)(1u << n);
    if (v >= 2147483647.0) return 0x7FFFFFFF;
    if (v <= -2147483648.0) return (int32_t)0x80000000u;
    return (int32_t)v;
}
/* pointers stored in game memory are 4 bytes in the x64 exe too (include/port/x64.h RG_P32; this file is not derived,
 * as nr_api.c): read zero-extended, stored truncated.  i686: plain pointers */
#ifndef RG_P32
#if defined(_WIN64) || defined(__x86_64__)
#define RG_P32 __ptr32 __uptr
#else
#define RG_P32
#endif
#endif
#define GPTR(a) ((void *)*(uint8_t *RG_P32 *)(a))
#define GPTR_SET(a, v) (*(uint8_t *RG_P32 *)(a) = (uint8_t *RG_P32)(v))

static struct { uint64_t segs, raws, outside, refused, raw_refused, notraw, end_untyped, handles; } g_r2;

static int on(void *h) { return h && nr_api_pkt == h; }
static void put(void *h, int reg, uint64_t w)
{
    if (on(h)) nr_api_state(reg, w);
    else g_r2.outside++;
}

/* ---- session ---- */
void *rg2d_construct(void *h)
{
    NameTableNodeCtor_15ae50((uint8_t *)h + 0x78);
    S32(h, 0x00) = 0;
    S32(h, 0xE8) = 1;
    U32(h, 0x110) = 0x3F800000u;
    *(int64_t *)((uint8_t *)h + 0x70) = 0x100;   /* (the PRIM word: s64 store) */
    S32(h, 0xE0) = 1;
    S32(h, 0xE4) = 0;
    S32(h, 0x11C) = 0;
    S32(h, 0x124) = 0;
    S32(h, 0x120) = 0;
    return h;
}
static void origin(void *h, int mode)
{
    S32(h, 0x11C) = mode;
    if (mode == 1) {
        S32(h, 0x124) = 0;
        S32(h, 0x120) = 0;
    } else if (mode == 2) {
        S32(h, 0x120) = S32(h, 0x128);
        S32(h, 0x124) = S32(h, 0x12C);
    } else {
        S32(h, 0x120) = S32(h, 0x128) - S32(h, 0x130) / 2;
        S32(h, 0x124) = S32(h, 0x12C) - S32(h, 0x134) / 2;
    }
}
void rg2d_stats(FILE *f);
extern void (*nr_api_rg2d_stats)(FILE *f);   /* (emufinal fix r1) nr_api_stats calls the exit line through this */
void rg2d_init(void *h, void *stack, void *view)
{
    uint8_t *v = (uint8_t *)view;
    nr_api_rg2d_stats = rg2d_stats;
    nr_api_drop(h);
    nr_imm_abort(h);   /* no run survives a new session */
    GPTR_SET(h, stack);
    S32(h, 0x4) = 0;
    S32(h, 0xE8) = 1;
    NameTableNodeReset_15ada0((uint8_t *)h + 0x78);
    GsEnvInit_1573b0(ENV(h));
    DrawEnvGetZbufReg_157770(view, (uint8_t *)h + 0x40);
    GsFrameSet_156e10(ENV(h), v + 0x80);
    S32(h, 0x128) = (int32_t)((uint32_t)*(int32_t *)(v + 0xC) << 4);    /* origin X (12.4) */
    S32(h, 0x12C) = (int32_t)((uint32_t)*(int32_t *)(v + 0x10) << 4);   /* origin Y */
    S32(h, 0x130) = (int32_t)((uint32_t)*(int32_t *)(v + 0x4) << 4);    /* width */
    S32(h, 0x134) = (int32_t)((uint32_t)*(int32_t *)(v + 0x8) << 4);    /* height */
    origin(h, 0);
    rg2d_default_state(h);
}
void rg2d_begin(void *h)
{
    S32(h, 0x4) = 1;
    S32(h, 0xF0) = 0;
}
int rg2d_end(void *h)
{
    void *r;
    nr_api_drop(h);
    nr_imm_end(h);   /* the builder's open run ends here */
    S32(h, 0x4) = 0;
    r = MemStackAllocQw_14d950(GPTR(h), 1);
    nr_imm_session_end(h, r);   /* the session's list ends here */
    return S32(h, 0xF0);
}
void rg2d_prims(void *h, int type) { rg2d_prims_from(h, type, __builtin_return_address(0)); }
void rg2d_prims_from(void *h, int type, const void *ra)
{
    S32(h, 0xE8) = 1;
    if (GPTR(h) == NULL) return;
    S32(h, 0xE8) = 0;
    B8(h, 0x70) = (uint8_t)((B8(h, 0x70) & ~7) | (type & 7));
    U32(h, 0x110) = 0x3F800000u;
    (void)ra;   /* (finisher r4: the packet census's opener hook is gone with nr_pkc) */
    if (nr_api_open(h, rg_layout_scans_packets())) g_r2.segs++;
    else g_r2.refused++;
}
void rg2d_flush(void *h) { rg2d_flush_from(h, __builtin_return_address(0)); }
void rg2d_flush_from(void *h, const void *ra)
{
    int n, r;
    nr_api_item *items;
    if (S32(h, 0xE8) != 0) return;
    if (nr_api_raw(h)) {   /* a raw journal closed by GsPktClose's form: with its closing NOP */
        int nq = nr_api_raw_commit(h, ra, 1);
        if (nq > 0) MemStackAllocQw_14d950(GPTR(h), nq);
        return;
    }
    if (!on(h)) { g_r2.outside++; return; }
    items = nr_api_journal(h, &n);
    rg_layout_set_item_append(nr_api_append);
    if (items && rg_layout_items(h, ra, items, n)) {
        nr_imm_note_xscaled();
        if (rg_layout_ui_scale() != 1.0f) nr_imm_note_yscaled();
    }
    r = nr_api_close(h, ra, rg_layout_scans_packets());
    if (r == 1) MemStackAllocQw_14d950(GPTR(h), 3);   /* the run's marker slot */
    else if (r < 0) g_r2.refused++;                      /* not taken: dropped (no packet form) */
}
void rg2d_prim_type(void *h, int type)
{
    S32(h, 0x114) = 0;
    B8(h, 0x70) = (uint8_t)((B8(h, 0x70) & ~7) | (type & 7));
    U32(h, 0x110) = 0x3F800000u;
    rg2d_raw_block(h);
}

/* ---- builder state ---- */
static void bit70(void *h, int bit, int v) { B8(h, 0x70) = (uint8_t)((B8(h, 0x70) & ~(1u << bit)) | ((unsigned)(v & 1) << bit)); }
void rg2d_textured(void *h, int v) { bit70(h, 4, v); }
void rg2d_gouraud(void *h, int v) { bit70(h, 3, v); }
void rg2d_use_uv(void *h, int v) { B8(h, 0x71) = (uint8_t)((B8(h, 0x71) & ~1u) | (unsigned)(v & 1)); }
void rg2d_fog(void *h, int v) { bit70(h, 5, v); }
void rg2d_antialias(void *h, int v) { bit70(h, 7, v); }
void rg2d_blend_on(void *h, int v) { bit70(h, 6, v); }
void rg2d_blend_mode(void *h, int preset) { GsEnvSetBlendPreset_157150(ENV(h), preset); }
void rg2d_ztest_on(void *h, int v) { GsTestSetZTest_156f40(ENV(h), v == 0 ? 0 : 2); }
void rg2d_ztest(void *h, int func) { GsTestSetZTest_156f40(ENV(h), func); }
void rg2d_zwrite_mask(void *h, int mask)
{
    S32(h, 0xE4) = mask;
    GsZbufSetZMask_156ee0(ENV(h), S32(h, 0xE4));
}
void rg2d_atest_on(void *h, int v) { GsTestSetAlphaTest_157100(ENV(h), v); }
void rg2d_atest(void *h, int func, int ref) { GsTestSetAlphaFunc_1570c0(ENV(h), func, ref); }
void rg2d_datest_on(void *h, int v) { GsTestSetDate_156ff0(ENV(h), v); }
void rg2d_datest_mode(void *h, int mode) { GsTestSetDestAlphaMode_157010(ENV(h), mode); }
void rg2d_frame_mask(void *h, int mask) { GsFrameSetMaskMode_156cc0(ENV(h), mask); }
void rg2d_filter(void *h, int mode) { S32(h, 0xE0) = mode; }
void rg2d_origin_mode(void *h, int mode) { origin(h, mode); }
void rg2d_default_state(void *h)
{
    B8(h, 0x70) = (uint8_t)(B8(h, 0x70) & ~0x40);
    GsTestSetAlphaTest_157100(ENV(h), 1);
    GsTestSetDate_156ff0(ENV(h), 0);
    GsTestSetZTest_156f40(ENV(h), 2);
    S32(h, 0xE4) = 1;
    GsZbufSetZMask_156ee0(ENV(h), 1);
    GsFbaSetEnable_156e80(ENV(h), 0);
    B8(h, 0x70) = (uint8_t)(B8(h, 0x70) & ~0x10);
    B8(h, 0x71) = (uint8_t)((B8(h, 0x71) & ~1) | 1);
    S32(h, 0xE0) = 1;
    B8(h, 0x70) = (uint8_t)(B8(h, 0x70) & ~0x08);
    B8(h, 0x70) = (uint8_t)(B8(h, 0x70) & ~0x80);
    B8(h, 0x70) = (uint8_t)(B8(h, 0x70) & ~0x20);
}
void rg2d_disable_tests(void *h)
{
    GsTestSetZTest_156f40(ENV(h), 0);
    S32(h, 0xE4) = 1;
    GsZbufSetZMask_156ee0(ENV(h), 1);
    GsTestSetZTest_156f40(ENV(h), 0);
    B8(h, 0x70) = (uint8_t)(B8(h, 0x70) & ~0x40);
    GsTestSetAlphaTest_157100(ENV(h), 0);
    GsTestSetDate_156ff0(ENV(h), 0);
    B8(h, 0x70) = (uint8_t)(B8(h, 0x70) & ~0x10);
}
void rg2d_texa(void *h, int ta0, int aem, int ta1) { put(h, NRA_TEXA, SX(ta0) | (SX(aem) << 15) | (SX(ta1) << 32)); }

static uint64_t enc_blend(const rg2d_blend_t *b)
{
    return b->junk | (uint64_t)(b->a & 3) | ((uint64_t)(b->b & 3) << 2) | ((uint64_t)(b->c & 3) << 4) |
           ((uint64_t)(b->d & 3) << 6) | ((uint64_t)b->fix << 32);
}
void rg2d_blend(void *h, const rg2d_blend_t *bl)
{
    uint64_t w = enc_blend(bl);
    memcpy(ENV(h) + 0x10, &w, 8);   /* the state block's blend group (GsEnvSetAlpha) */
}
static uint64_t enc_tex(const rg2d_tex *t)
{
    return ((uint64_t)t->addr & 0x3FFF) | (((uint64_t)t->width_blocks & 0x3F) << 14) | (((uint64_t)t->fmt & 0x3F) << 20) |
           (((uint64_t)t->log2w & 0xF) << 26) | (((uint64_t)t->log2h & 0xF) << 30) | (((uint64_t)t->tcc & 1) << 34) |
           (((uint64_t)t->tfx & 3) << 35) | (((uint64_t)t->clut_addr & 0x3FFF) << 37) | (((uint64_t)t->clut_fmt & 0xF) << 51) |
           (((uint64_t)t->clut_mode & 1) << 55) | (((uint64_t)t->clut_off & 0x1F) << 56) | (((uint64_t)t->clut_load & 7) << 61);
}
static uint64_t enc_tex1(const rg2d_sampler_t *s)
{
    return s->junk | ((uint64_t)s->lcm & 1) | (((uint64_t)s->mxl & 7) << 2) | (((uint64_t)s->mmag & 1) << 5) |
           (((uint64_t)s->mmin & 7) << 6) | (((uint64_t)s->mtba & 1) << 9) | (((uint64_t)s->l & 3) << 19) |
           (((uint64_t)s->k & 0xFFF) << 32);
}
static uint64_t enc_clamp(const rg2d_wrap_t *w)
{
    return w->junk | ((uint64_t)w->wms & 3) | (((uint64_t)w->wmt & 3) << 2) | (((uint64_t)w->minu & 0x3FF) << 4) |
           (((uint64_t)w->maxu & 0x3FF) << 14) | (((uint64_t)w->minv & 0x3FF) << 24) | (((uint64_t)w->maxv & 0x3FF) << 34);
}
/* GsPktSetTexture: the node copied into the builder (+0x78), the builder's filter applied, then the sampler,
 * texture and wrap groups (after the NOP the packet form carried) */
void rg2d_texture_node(void *h, void *node)
{
    uint8_t *b = (uint8_t *)h;
    if (node == NULL) return;
    NameTableCopyNode_15ad70(b + 0x78, node);
    GsTex1SetFilter_15ac10(b + 0x78, S32(h, 0xE0));
    if (!on(h)) { g_r2.outside++; return; }
    nr_api_state(NRA_NOP, 0);
    nr_api_state(NRA_SAMPLER, *(uint64_t *)(b + 0xB8));
    nr_api_state(NRA_TEX, *(uint64_t *)(b + 0xB0));
    nr_api_state(NRA_WRAP, *(uint64_t *)(b + 0xC0));
}
static void tex_words(void *h, uint64_t tex0, uint64_t tex1, uint64_t clamp)
{
    uint64_t node[13];
    memcpy(node, (uint8_t *)h + 0x78, sizeof node);
    node[7] = tex0;
    node[8] = tex1;
    node[9] = clamp;
    rg2d_texture_node(h, node);
}
void rg2d_texture(void *h, const rg2d_tex *t) { tex_words(h, enc_tex(t), enc_tex1(&t->sampler), enc_clamp(&t->wrap)); }
/* C4 (emurt tex finisher r1): a handle's texture state from its typed reference (nr_tex_ref, E1): the movie node's
 * own words (D_004817A8 +0x38 / +0x40 / +0x48, the node the game drew the movie with) with the handle's area, row
 * width and format put in (was lane tex's transitional resolver nr_tex_words.c) */
#include "nr_tex.h"
#ifndef RG_P32
#if defined(_WIN64) || defined(__x86_64__)
#define RG_P32 __ptr32 __uptr
#else
#define RG_P32
#endif
#endif
extern uint8_t *RG_P32 D_004817A8;
uint8_t *RG_P32 rg2d_null_node;   /* (test executables without the game: D_004817A8 falls back to this NULL) */
#if defined(_M_IX86)
#pragma comment(linker, "/alternatename:_D_004817A8=_rg2d_null_node")
#else
#pragma comment(linker, "/alternatename:D_004817A8=rg2d_null_node")
#endif
void rg2d_texture_handle(void *h, uint32_t th)
{
    nr_texref r;
    int w, hh, fmt;
    uint64_t t0, t1, cl;
    if (!nr_tex_ref(th, &r) || !nr_tex_info(th, &w, &hh, &fmt) || !D_004817A8) { g_r2.handles++; return; }
    memcpy(&t0, (uint8_t *)D_004817A8 + 0x38, 8);
    memcpy(&t1, (uint8_t *)D_004817A8 + 0x40, 8);
    memcpy(&cl, (uint8_t *)D_004817A8 + 0x48, 8);
    t0 = (t0 & ~0x3FFFFFFull) | ((uint64_t)r.base & 0x3FFF) | (((uint64_t)(r.stride >> 6) & 0x3F) << 14) |
         (((uint64_t)nr_tf_to_game(r.fmt) & 0x3F) << 20);
    tex_words(h, t0, t1, cl);
}

/* ---- vertices (the journal's forms of the builder's setters: 12.4 positions with the origin, 10.4 texels) ---- */
void rg2d_rgbaq(void *h, int r, int g, int b, int a)
{
    if (on(h)) nr_api_color(h, r, g, b, a);
    else g_r2.outside++;
}
void rg2d_rgbaq_v(void *h, const float *rgba)
{
    /* vftoi0.xyzw */
    rg2d_rgbaq(h, vu_ftoi(rgba[0], 0), vu_ftoi(rgba[1], 0), vu_ftoi(rgba[2], 0), vu_ftoi(rgba[3], 0));
}
void rg2d_uv(void *h, int u, int v)
{
    if (on(h)) nr_api_uv((int32_t)((uint32_t)u << 4), (int32_t)((uint32_t)v << 4));
    else g_r2.outside++;
}
void rg2d_uv16(void *h, int u16, int v16)
{
    if (on(h)) nr_api_uv(u16, v16);
    else g_r2.outside++;
}
void rg2d_st(void *h, float s, float t, float q)
{
    memcpy((uint8_t *)h + 0x110, &q, 4);
    if (on(h)) nr_api_st(s, t);
    else g_r2.outside++;
}
void rg2d_st_v(void *h, const float *stq) { rg2d_st(h, stq[0], stq[1], stq[2]); }
static void xyz(void *h, int32_t x16, int32_t y16, int32_t z)
{
    int32_t xf = (int32_t)((uint32_t)x16 + U32(h, 0x120));
    int32_t yf = (int32_t)((uint32_t)y16 + U32(h, 0x124));
    if (on(h)) nr_api_xyz(xf, yf, (uint32_t)z);
    else g_r2.outside++;
}
void rg2d_xy(void *h, int x, int y, int z) { xyz(h, (int32_t)((uint32_t)x << 4), (int32_t)((uint32_t)y << 4), z); }
void rg2d_xy16(void *h, int x16, int y16, int z) { xyz(h, x16, y16, z); }
static void xyzf(void *h, const float *in4)
{
    /* vftoi4.xy, vftoi0.z */
    xyz(h, vu_ftoi(in4[0], 4), vu_ftoi(in4[1], 4), vu_ftoi(in4[2], 0));
}
void rg2d_xyf(void *h, float x, float y, float z)
{
    float in[4] = { x, y, z, 0.0f };
    xyzf(h, in);
}
void rg2d_xyf_v(void *h, const float *v) { xyzf(h, v); }   /* (the w lane is not used, as lqc2 + vftoi left it) */
void rg2d_xy_vi(void *h, const int32_t *v) { xyz(h, v[0], v[1], v[2]); }
void rg2d_xy_pixel_v(void *h, const int32_t *v) { rg2d_xy(h, v[0], v[1], v[2]); }

/* ---- helpers: the sprite records (raw sessions only, as on every route) ---- */
static void xform(void *h, int32_t *dst, const int32_t *src)
{
    int32_t mode = S32(h, 0x11C);
    if (mode == 1) {
        memcpy(dst, src, 16);
    } else if (mode == 2) {
        dst[0] = src[0] + S32(h, 0x128);
        dst[1] = src[1] + S32(h, 0x12C);
        dst[2] = src[2];
        dst[3] = src[3];
    } else {
        dst[0] = src[0] + S32(h, 0x128) - S32(h, 0x130) / 2;
        dst[1] = src[1] + S32(h, 0x12C) - S32(h, 0x134) / 2;
        dst[2] = src[2];
        dst[3] = src[3];
    }
}
/* a block of vertices with its register list (the journal's unpacker of PACKED colour / UV / position values) */
static void tag(void *h, int type, int32_t regs, int32_t nreg)
{
    S32(h, 0x114) = 1;
    B8(h, 0x70) = (uint8_t)((B8(h, 0x70) & ~7) | (type & 7));
    U32(h, 0x110) = 0x3F800000u;
    S32(h, 0x118) = nreg;
    nr_api_raw_tag(h, regs, 0, nreg);
}
void rg2d_sprite(void *h, void *rect)
{
    int32_t v[4];
    uint8_t *r = (uint8_t *)rect;
    if (!nr_api_raw(h)) { g_r2.notraw++; return; }
    tag(h, 6, 0x441, 3);
    nr_api_raw_packed(h, r);
    xform(h, v, (const int32_t *)(r + 0x10));
    nr_api_raw_packed(h, v);
    xform(h, v, (const int32_t *)(r + 0x20));
    nr_api_raw_packed(h, v);
    nr_api_raw_finalize(h);
}
void rg2d_tex_sprite(void *h, void *spr)
{
    uint8_t *b = (uint8_t *)h, *s = (uint8_t *)spr;
    int32_t v[4];
    if (!nr_api_raw(h)) { g_r2.notraw++; return; }
    if (*(int32_t *)(s + 0x30) != 0 && *(int32_t *)(s + 0x10) - *(int32_t *)(s + 0x20) == *(int32_t *)(s + 0x50) - *(int32_t *)(s + 0x60)) {
        /* cut into 32-pixel strips (0x200 in 12.4) */
        int32_t v0[4], v1[4], uv0[4], uv1[4], x, x1, u, u1;
        uint64_t rgbaq;
        S32(h, 0x114) = 0;
        b[0x70] = (uint8_t)((b[0x70] & ~7) | 6);
        U32(h, 0x110) = 0x3F800000u;
        nr_api_raw_prim_ad(h);
        rg2d_texture_node(h, GPTR(s + 0x40));
        rgbaq = SX(*(int32_t *)(s + 0x0)) | (SX(*(int32_t *)(s + 0x4)) << 8) | (SX(*(int32_t *)(s + 0x8)) << 16) |
                (SX(*(int32_t *)(s + 0xC)) << 24);
        rgbaq |= (uint64_t)U32(h, 0x110) << 32;
        nr_api_state(NRA_COLOR, rgbaq);
        nr_api_raw_finalize(h);
        tag(h, 6, 0x4343, 4);
        xform(h, v0, (const int32_t *)(s + 0x10));
        xform(h, v1, (const int32_t *)(s + 0x20));
        memcpy(uv1, s + 0x60, 16);
        memcpy(uv0, s + 0x50, 16);
        u = *(int32_t *)(s + 0x50);
        x1 = v1[0];
        u1 = uv1[0];
        x = v0[0];
        while (x < x1) {
            int32_t nx = x + 0x200;
            v0[0] = x;
            v1[0] = nx;
            uv1[0] = u + 0x200;
            uv0[0] = u;
            if (x1 < nx) v1[0] = x1;
            if (u1 < uv1[0]) uv1[0] = u1;
            x += 0x200;
            u += 0x200;
            nr_api_raw_packed(h, uv0);
            nr_api_raw_packed(h, v0);
            nr_api_raw_packed(h, uv1);
            nr_api_raw_packed(h, v1);
        }
        nr_api_raw_finalize(h);
        return;
    }
    S32(h, 0x114) = 0;
    b[0x70] = (uint8_t)((b[0x70] & ~7) | 6);
    U32(h, 0x110) = 0x3F800000u;
    nr_api_raw_prim_ad(h);
    rg2d_texture_node(h, GPTR(s + 0x40));
    nr_api_raw_finalize(h);
    tag(h, 6, 0x43431, 5);
    nr_api_raw_packed(h, s + 0x00);
    nr_api_raw_packed(h, s + 0x50);
    xform(h, v, (const int32_t *)(s + 0x10));
    nr_api_raw_packed(h, v);
    nr_api_raw_packed(h, s + 0x60);
    xform(h, v, (const int32_t *)(s + 0x20));
    nr_api_raw_packed(h, v);
    nr_api_raw_finalize(h);
}

/* ---- state groups ---- */
void rg2d_scissor(void *h, int x0, int y0, int x1, int y1) { put(h, NRA_SCISSOR, SX(x0) | (SX(x1) << 16) | (SX(y0) << 32) | (SX(y1) << 48)); }
void rg2d_nop(void *h) { put(h, NRA_NOP, 0); }
void rg2d_test(void *h, const rg2d_test_t *t)
{
    put(h, NRA_TEST, t->junk | ((uint64_t)t->ate & 1) | (((uint64_t)t->atst & 7) << 1) | ((uint64_t)t->aref << 4) |
                     (((uint64_t)t->afail & 3) << 12) | (((uint64_t)t->date & 1) << 14) | (((uint64_t)t->datm & 1) << 15) |
                     (((uint64_t)t->zte & 1) << 16) | (((uint64_t)t->ztst & 3) << 17));
}
void rg2d_tex_image(void *h, const rg2d_tex *t) { put(h, NRA_TEX, enc_tex(t)); }
void rg2d_sampler(void *h, const rg2d_sampler_t *s) { put(h, NRA_SAMPLER, enc_tex1(s)); }
void rg2d_wrap(void *h, const rg2d_wrap_t *w) { put(h, NRA_WRAP, enc_clamp(w)); }
void rg2d_target(void *h, const rg2d_target_t *t)
{
    put(h, NRA_TARGET, t->junk | ((uint64_t)t->addr & 0x1FF) | (((uint64_t)t->width & 0x3F) << 16) |
                       (((uint64_t)t->fmt & 0x3F) << 24) | ((uint64_t)t->mask << 32));
}
void rg2d_depth(void *h, const rg2d_depth_t *d)
{
    put(h, NRA_DEPTH, d->junk | ((uint64_t)d->addr & 0x1FF) | (((uint64_t)d->fmt & 0xF) << 24) | (((uint64_t)d->nowrite & 1) << 32));
}
void rg2d_xyoffset(void *h, int x16, int y16) { put(h, NRA_XYOFFSET, SX(x16) | (SX(y16) << 32)); }
void rg2d_fba(void *h, int v) { put(h, NRA_FBA, SX(v)); }
void rg2d_dither(void *h, int v) { put(h, NRA_DTHE, SX(v)); }
void rg2d_colclamp(void *h, int v) { put(h, NRA_COLCLAMP, SX(v)); }
static uint64_t enc_prim(const rg2d_prim_t *p)
{
    return ((uint64_t)p->type & 7) | (((uint64_t)p->gouraud & 1) << 3) | (((uint64_t)p->textured & 1) << 4) |
           (((uint64_t)p->fog & 1) << 5) | (((uint64_t)p->blend & 1) << 6) | (((uint64_t)p->aa & 1) << 7) |
           (((uint64_t)p->uv & 1) << 8) | (((uint64_t)p->ctx2 & 1) << 9) | (((uint64_t)p->fix & 1) << 10);
}
void rg2d_prim(void *h, const rg2d_prim_t *p) { put(h, NRA_PRIM, enc_prim(p)); }
void rg2d_prim_attr(void *h, const rg2d_prim_t *p) { put(h, NRA_PRMODE, enc_prim(p) & ~7ull); }
void rg2d_color_q(void *h, int r, int g, int b, int a, float q)
{
    uint32_t qb;
    memcpy(&qb, &q, 4);
    put(h, NRA_COLOR, ((uint64_t)(r & 0xFF)) | ((uint64_t)(g & 0xFF) << 8) | ((uint64_t)(b & 0xFF) << 16) |
                      ((uint64_t)(a & 0xFF) << 24) | ((uint64_t)qb << 32));
}
void rg2d_xyz_abs(void *h, int x16, int y16, uint32_t z, int kick)
{
    put(h, kick ? NRA_VTX : 0x0D, ((uint64_t)x16 & 0xFFFF) | (((uint64_t)y16 & 0xFFFF) << 16) | ((uint64_t)z << 32));
}
void rg2d_xyzf_abs(void *h, int x16, int y16, uint32_t z24, int f, int kick)
{
    put(h, kick ? NRA_VTXF : 0x0C, ((uint64_t)x16 & 0xFFFF) | (((uint64_t)y16 & 0xFFFF) << 16) |
                                   (((uint64_t)z24 & 0xFFFFFF) << 32) | (((uint64_t)f & 0xFF) << 56));
}
void rg2d_uv_abs(void *h, int u16, int v16) { put(h, NRA_UV, ((uint64_t)u16 & 0x3FFF) | (((uint64_t)v16 & 0x3FFF) << 16)); }

/* ---- raw sessions ---- */
void rg2d_raw_open(void *h) { rg2d_raw_open_from(h, __builtin_return_address(0)); }
void rg2d_raw_open_from(void *h, const void *ra)
{
    nr_api_drop(h);   /* (a segment never closed: dropped, as its unallocated packet was) */
    (void)ra;   /* (finisher r4: nr_pkc opener hook gone) */
    S32(h, 0xE8) = 1;
    if (GPTR(h) == NULL) return;
    S32(h, 0xE8) = 0;
    if (nr_api_raw_open(h)) g_r2.raws++;
    else g_r2.raw_refused++;
}
void rg2d_raw_block(void *h)
{
    if (nr_api_raw(h)) nr_api_raw_prim_ad(h);
    else g_r2.notraw++;
}
void rg2d_raw_strip_block(void *h, int type)
{
    if (!nr_api_raw(h)) { g_r2.notraw++; return; }
    tag(h, type, 0xE, 1);   /* (no vertex records: the typed calls add their items directly) */
}
void rg2d_raw_end_block(void *h)
{
    if (nr_api_raw(h)) nr_api_raw_finalize(h);
    else g_r2.notraw++;
}
void rg2d_raw_commit(void *h) { rg2d_raw_commit_from(h, __builtin_return_address(0)); }
void rg2d_raw_commit_from(void *h, const void *ra)
{
    int nq;
    if (!nr_api_raw(h)) { if (S32(h, 0xE8) == 0) g_r2.notraw++; return; }
    nq = nr_api_raw_commit(h, ra, 0);
    if (nq > 0) MemStackAllocQw_14d950(GPTR(h), nq);
}

void rg2d_stats(FILE *f)
{
    fprintf(f, "native 2D API (rg2d): segments %llu, raw sessions %llu; calls outside a journal %llu, segments refused %llu, raw sessions refused %llu, "
               "raw calls without a raw session %llu, session ends not taken by the list %llu, texture handles unresolved %llu\n",
            (unsigned long long)g_r2.segs, (unsigned long long)g_r2.raws, (unsigned long long)g_r2.outside, (unsigned long long)g_r2.refused, (unsigned long long)g_r2.raw_refused,
            (unsigned long long)g_r2.notraw, (unsigned long long)g_r2.end_untyped, (unsigned long long)g_r2.handles);
}
