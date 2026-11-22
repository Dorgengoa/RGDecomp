/* SPDX-License-Identifier: CC0-1.0 */
/* rg2d.h -- the native 2D draw API (emufinal contract C1, owner lane api2d).
 *
 * It replaces the GS packet builder (the game's GsPkt* functions) at the game's call sites.  A call site keeps
 * the builder object it already has (the pointer it got from DrawListBeginPrim_141b00, GsPktInit_13f7f0 or its own
 * builder struct): that pointer is the HANDLE `h` of every call below.  The API keeps whatever it needs about a
 * builder keyed by that handle; a call site never sees a packet, a qword cursor, a GIF tag, a GS register number or
 * a register word.
 *
 * Semantics rule (identity): every rg2d call produces EXACTLY the typed journal items (src/native/render/nr_api.h
 * nr_api_item) that the GsPkt call it replaces produced at the shipping level (RG_NR_API 9): same kinds, payloads
 * (12.4 positions, 10.4 texels, the 16 / 14-bit wraps, the builder's origin) and order.  Display and run hash do not
 * change when a call site is converted.
 *
 * Names map 1:1 (the rewriter tools/native/rg2d_rewrite.py does the mechanical part):
 *
 *   GsPktCtorMaybe_13fb80(b)                 rg2d_construct(h)            (returns h)
 *   GsPktInit_13f7f0(b, stack, view)         rg2d_init(h, stack, view)
 *   GsPktBegin_13f7e0(b)                     rg2d_begin(h)
 *   GsPktEnd_13f790(b)                       rg2d_end(h)                  (returns what GsPktEnd returned)
 *   GsPktOpenPrim_13f730(b, type)            rg2d_prims(h, type)          (type: RG2D_POINT .. RG2D_SPRITE)
 *   GsPktClose_13f5b0(b)                     rg2d_flush(h)
 *   GsPktSetPrimType_13f470(b, type)         rg2d_prim_type(h, type)
 *   GsPktOpen_13f4a0(b) / GsPktCommit_13f190 rg2d_raw_open(h) / rg2d_raw_commit(h)   (raw sessions, see below)
 *   GsPktSetTextured_13e400                  rg2d_textured(h, on)
 *   GsPktSetGouraud_13e3b0                   rg2d_gouraud(h, on)
 *   GsPktSetUseUV_13e3e0                     rg2d_use_uv(h, on)
 *   GsPktSetFog_13e370                       rg2d_fog(h, on)
 *   GsPktSetAntialias_13e390                 rg2d_antialias(h, on)
 *   GsPktSetAlphaBlend_13e500                rg2d_blend_on(h, on)
 *   GsPktSetBlendMode_13e4f0                 rg2d_blend_mode(h, preset)   (the game's 12 presets, 0..11)
 *   GsPktSetAlphaReg_13e4e0(b, &word)        rg2d_blend(h, &bl)  with bl = rg2d_blend_from_word(word) (game data)
 *                                            or rg2d_blend_data(h, &word) (the same, decoded at the call)
 *   GsPktEnableZTest_13e460                  rg2d_ztest_on(h, on)
 *   GsPktSetZTest_13e450                     rg2d_ztest(h, func)
 *   GsPktSetZWriteMask_13e430                rg2d_zwrite_mask(h, mask)
 *   GsPktEnableAlphaTest_13e4d0              rg2d_atest_on(h, on)
 *   GsPktSetAlphaTestFunc_13e4c0             rg2d_atest(h, func, ref)
 *   GsPktSetDestAlphaTest_13e4a0             rg2d_datest_on(h, on)
 *   GsPktSetDestAlphaMode_13e4b0             rg2d_datest_mode(h, mode)
 *   GsPktSetFrameMask_13e420                 rg2d_frame_mask(h, mask)
 *   GsPktSetTexFilter_13e3d0                 rg2d_filter(h, mode)
 *   GsPktSetOriginMode_13e2f0                rg2d_origin_mode(h, mode)
 *   GsPktSetDefaultState_13fa80              rg2d_default_state(h)
 *   GsPktDisableTests_13f9e0                 rg2d_disable_tests(h)
 *   GsPktSetTexture_13ec00(b, node)          rg2d_texture_node(h, node)   (the game's texture node: game data)
 *                                            rg2d_texture(h, &tex)        (typed: rg2d_tex)
 *                                            rg2d_texture_handle(h, th)   (a native texture, contract C4)
 *   GsPktSetTexa_13eca0(b, word)             rg2d_texa(h, ta0, aem, ta1)  (literal words are decoded by the rewriter)
 *   GsPktSetRGBAQ_13ee40                     rg2d_rgbaq(h, r, g, b, a)
 *   GsPktSetRGBAQVec_13edd0                  rg2d_rgbaq_v(h, const float rgba[4])
 *   GsPktSetUV_13ed60                        rg2d_uv(h, u, v)             (texels)
 *   GsPktSetUVFixed_13ed90                   rg2d_uv16(h, u16, v16)       (10.4)
 *   GsPktSetST_13ed10                        rg2d_st(h, s, t, q)
 *   GsPktSetSTVec_13ecc0                     rg2d_st_v(h, const float stq[3])
 *   GsPktSetXYZPixel_13f110                  rg2d_xy(h, x, y, z)          (pixels; builder origin applied)
 *   GsPktSetXYZ_13ef10                       rg2d_xy16(h, x16, y16, z)    (12.4; builder origin applied)
 *   GsPktSetXYZf_13f060                      rg2d_xyf(h, x, y, z)         (float pixels; builder origin applied)
 *   GsPktSetXYZfVec_13efe0                   rg2d_xyf_v(h, const float xyz[3])
 *   GsPktSetXYZVecI_13eeb0                   rg2d_xy_vi(h, const int32_t xyz[3])        (12.4)
 *   GsPktSetXYZPixelVec_13ef70               rg2d_xy_pixel_v(h, const int32_t xyz[3])   (pixels)
 *   GsPktDrawSprite_13ea30(b, rect)          rg2d_sprite(h, rect)
 *   GsPktAddTexSprite_13e520(b, spr)         rg2d_tex_sprite(h, spr)
 *   GsPktRawWriteBeginStubMaybe_13f250 / GsPktRawWriteEndStubMaybe_13f1e0   (empty game stubs: the call is deleted)
 *
 * Game helpers built on the builder (GsPktSetup2DState_26fdc0 / _3892a0, GsPktSetupUiDrawState_2932b0,
 * GsPktSetScissor_28c2e0, GsPktSetScissorDefault_28c2d0, GsPktSetScissorFull_26fe60, GsPktSetScissorRows_26ff00,
 * GsPktSpriteUVRect_26eb30, GsPktSpriteSplitU_17adf0, GsPktTileScreenSprites_177cf0, GsPktDrawLine3D_1cca80,
 * GsDrawSpriteClipped_3839d0, GsDrawTexQuadGradient_26e8a0) keep their GAME names: they are game functions, lane
 * api2d rewrites their bodies on rg2d.  Callers keep calling them.
 *
 * FORBIDDEN in converted code: GsPktWriteAD_13ec80 / GsPktPushQword_13f170 / GsPktReserveQwords_13f230 /
 * GsPktOpenGifTag_13f3b0 / GsPktFinalizeTags_13f260 / GsPktBeginPrimAD_13f6b0 / GsPktAddDmaCallTag_13f1f0 /
 * sceGifPk* / any GS register number or A+D word.  What those wrote is said with the typed calls of the "state
 * groups" and "raw sessions" sections below.  A word that comes from GAME DATA (an ALPHA / TEX0 / TEXA word stored in
 * an asset or a table) is decoded once at that data boundary with a named decoder (rg2d_*_from_word): the census
 * counts those as data-format decodes, not as GS API sites.
 *
 * Handle type: `void *` (i686 and the x64 derive both compile).  A call site whose builder is an integer (some
 * decoded game functions keep pointers in s32) passes RG2D_H(x).  Return values: none, except rg2d_end and
 * rg2d_construct; the game's setters returned a constant 0 (a call site that used it keeps `0`). */
#ifndef RG_PORT_RG2D_H
#define RG_PORT_RG2D_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RG2D_H(x) ((void *)(uintptr_t)(x))

/* primitive types (the numbers the game passes to GsPktOpenPrim) */
enum { RG2D_POINT = 0, RG2D_LINE = 1, RG2D_LINESTRIP = 2, RG2D_TRI = 3, RG2D_TRISTRIP = 4, RG2D_TRIFAN = 5, RG2D_SPRITE = 6 };

/* ---- session ---------------------------------------------------------------------------------------------- */
void *rg2d_construct(void *h);
void rg2d_init(void *h, void *stack, void *view);
void rg2d_begin(void *h);
int rg2d_end(void *h);
void rg2d_prims(void *h, int type);
void rg2d_flush(void *h);
void rg2d_prim_type(void *h, int type);

/* ---- builder state (persistent per builder, same defaults as the game's setters) ----------------------------- */
void rg2d_textured(void *h, int on);
void rg2d_gouraud(void *h, int on);
void rg2d_use_uv(void *h, int on);
void rg2d_fog(void *h, int on);
void rg2d_antialias(void *h, int on);
void rg2d_blend_on(void *h, int on);
void rg2d_blend_mode(void *h, int preset);
void rg2d_ztest_on(void *h, int on);
void rg2d_ztest(void *h, int func);
void rg2d_zwrite_mask(void *h, int mask);
void rg2d_atest_on(void *h, int on);
void rg2d_atest(void *h, int func, int ref);
void rg2d_datest_on(void *h, int on);
void rg2d_datest_mode(void *h, int mode);
void rg2d_frame_mask(void *h, int mask);
void rg2d_filter(void *h, int mode);
void rg2d_origin_mode(void *h, int mode);
void rg2d_default_state(void *h);
void rg2d_disable_tests(void *h);
void rg2d_texa(void *h, int ta0, int aem, int ta1);

/* blend equation: Cv = (A - B) * C / 128 + D; a, b, d: 0 source, 1 destination, 2 zero; c: 0 source alpha,
 * 1 destination alpha, 2 fix.  junk: what a game-data word carried outside the fields (kept: lossless) */
typedef struct rg2d_blend_t {
    uint8_t a, b, c, d, fix, pad_[3];
    uint64_t junk;
} rg2d_blend_t;
void rg2d_blend(void *h, const rg2d_blend_t *bl);

/* a texture: the image (addr = block address, width_blocks = row width in 64-texel units, fmt = pixel format,
 * log2w / log2h, tcc = use texture alpha, tfx = 0 modulate 1 decal 2 highlight 3 highlight2), the palette
 * (clut_addr / clut_fmt / clut_mode / clut_off / clut_load), its sampler and wrap */
typedef struct rg2d_sampler_t {
    uint8_t lcm, mxl, mmag, mmin, mtba, l, pad_[2];
    uint16_t k, pad2_[3];
    uint64_t junk;
} rg2d_sampler_t;
typedef struct rg2d_wrap_t {
    uint8_t wms, wmt, pad_[2];
    uint16_t minu, maxu, minv, maxv, pad2_[2];
    uint64_t junk;
} rg2d_wrap_t;
typedef struct rg2d_tex {
    uint16_t addr;
    uint8_t width_blocks, fmt, log2w, log2h, tcc, tfx;
    uint16_t clut_addr;
    uint8_t clut_fmt, clut_mode, clut_off, clut_load, pad_[2];
    rg2d_sampler_t sampler;
    rg2d_wrap_t wrap;
} rg2d_tex;
/* the texture group as GsPktSetTexture set it (the builder's filter applied to the sampler, as the setter did) */
void rg2d_texture(void *h, const rg2d_tex *t);
void rg2d_texture_node(void *h, void *node);         /* the game's texture node (NameTable node, game data) */
void rg2d_texture_handle(void *h, uint32_t th);       /* a native texture (C4 nr_tex handle) */

/* ---- vertices ------------------------------------------------------------------------------------------------ */
void rg2d_rgbaq(void *h, int r, int g, int b, int a);
void rg2d_rgbaq_v(void *h, const float *rgba);
void rg2d_uv(void *h, int u, int v);
void rg2d_uv16(void *h, int u16, int v16);
void rg2d_st(void *h, float s, float t, float q);
void rg2d_st_v(void *h, const float *stq);
void rg2d_xy(void *h, int x, int y, int z);
void rg2d_xy16(void *h, int x16, int y16, int z);
void rg2d_xyf(void *h, float x, float y, float z);
void rg2d_xyf_v(void *h, const float *xyz);         /* 4 floats readable (w ignored), as the VU0 load */
void rg2d_xy_vi(void *h, const int32_t *xyz);
void rg2d_xy_pixel_v(void *h, const int32_t *xyz);

/* ---- helpers ------------------------------------------------------------------------------------------------- */
void rg2d_sprite(void *h, void *rect);        /* rect: +0 RGBA (4 ints), +0x10 vertex 0, +0x20 vertex 1 (12.4) */
void rg2d_tex_sprite(void *h, void *spr);     /* the game's textured-sprite record (GsPktAddTexSprite) */

/* ---- state groups (what GsPktWriteAD / sceGifPkAddGsAD wrote; typed) ----------------------------------------
 * Every call adds the one state item the A+D write of that group added, in order.  The integer arguments are
 * composed into the group exactly as the game composed its word: each field value sign-extended to 64 bits and
 * shifted to its place (x0 | x1 << 16 | y0 << 32 | y1 << 48 for the scissor; ta0 | aem << 15 | ta1 << 32 for TEXA),
 * so a call made with the values the game computed is the same item even when a value is out of range. */
void rg2d_scissor(void *h, int x0, int y0, int x1, int y1);   /* inclusive pixel rectangle (window space) */
void rg2d_nop(void *h);                                     /* the NOP write some sessions carry (identity) */
typedef struct rg2d_test_t {
    uint8_t ate, atst, aref, afail, date, datm, zte, ztst;
    uint64_t junk;
} rg2d_test_t;
void rg2d_test(void *h, const rg2d_test_t *t);
void rg2d_tex_image(void *h, const rg2d_tex *t);     /* the image + palette half alone (a TEX0 write) */
void rg2d_sampler(void *h, const rg2d_sampler_t *s);
void rg2d_wrap(void *h, const rg2d_wrap_t *w);
typedef struct rg2d_target_t {                       /* a colour target: addr (2048-word pages), width (64 px), fmt, mask */
    uint16_t addr;
    uint8_t width, fmt;
    uint32_t mask;
    uint64_t junk;
} rg2d_target_t;
void rg2d_target(void *h, const rg2d_target_t *t);
typedef struct rg2d_depth_t {
    uint16_t addr;
    uint8_t fmt, nowrite;
    uint32_t pad_;
    uint64_t junk;
} rg2d_depth_t;
void rg2d_depth(void *h, const rg2d_depth_t *d);
void rg2d_xyoffset(void *h, int x16, int y16);              /* window offset, 12.4 */
void rg2d_fba(void *h, int on);
void rg2d_dither(void *h, int on);
void rg2d_colclamp(void *h, int on);
/* an explicit primitive (the PRIM write of a raw block): type + attribute flags as the game's PRIM byte had them */
typedef struct rg2d_prim_t {
    uint8_t type, gouraud, textured, fog, blend, aa, uv, ctx2, fix, pad_[7];
} rg2d_prim_t;
void rg2d_prim(void *h, const rg2d_prim_t *p);
void rg2d_prim_attr(void *h, const rg2d_prim_t *p);         /* PRMODE: the attribute half alone */
/* a colour with its own q (an RGBAQ write that does not use the builder's q, or a PACKED colour qword: each
 * component masked to 8 bits) */
void rg2d_color_q(void *h, int r, int g, int b, int a, float q);
/* a vertex in window space, 12.4, WITHOUT the builder's origin (what an XYZ2 / XYZF2 write or a PACKED qword
 * carried); kick = 0 is the no-kick form (XYZ3 / XYZF3); f = fog (rg2d_xyzf_abs only).  x16 / y16 masked to 16
 * bits, z24 to 24, f to 8 (the PACKED form) */
void rg2d_xyz_abs(void *h, int x16, int y16, uint32_t z, int kick);
void rg2d_xyzf_abs(void *h, int x16, int y16, uint32_t z24, int f, int kick);
/* texel coordinates of a raw block, 10.4, each masked to 14 bits (what a PACKED UV qword carried) */
void rg2d_uv_abs(void *h, int u16, int v16);

/* ---- raw sessions (GsPktOpen .. GsPktCommit: shadow passes, screen fade, composite) -----------------------------
 * rg2d_raw_open opens a raw session on the builder (its state block first, as GsPktOpen); then blocks:
 *   rg2d_raw_block(h)                 a block that starts with the builder's PRIM (GsPktBeginPrimAD)
 *   rg2d_raw_strip_block(h, type, n)  a block of vertices without its own PRIM write; the block's primitive is
 *                                     the builder's PRIM with this type (GsPktOpenGifTag's PRE)
 *   rg2d_raw_end_block(h)             the block is complete (GsPktFinalizeTags)
 * typed state / vertices go between (rg2d_* above); rg2d_raw_commit(h) closes the session (GsPktCommit).
 * A block left without rg2d_raw_end_block is dropped at the next block / commit, as its unfinished packet was. */
void rg2d_raw_open(void *h);
void rg2d_raw_block(void *h);
void rg2d_raw_strip_block(void *h, int type);
void rg2d_raw_end_block(void *h);
void rg2d_raw_commit(void *h);

/* ---- for the GsPkt builder overrides only (wrappers kept until no call site is left: lane api2d p90): the same
 * calls with the game caller's return address handed through (the layout pass keys its packets by drawing function) */
void rg2d_prims_from(void *h, int type, const void *ra);
void rg2d_flush_from(void *h, const void *ra);
void rg2d_raw_open_from(void *h, const void *ra);
void rg2d_raw_commit_from(void *h, const void *ra);

/* ---- data-boundary decoders (game data words -> typed groups; lossless: junk keeps the rest) --------------- */
static inline rg2d_blend_t rg2d_blend_from_word(uint64_t w)
{
    rg2d_blend_t s;
    s.a = (uint8_t)(w & 3); s.b = (uint8_t)((w >> 2) & 3); s.c = (uint8_t)((w >> 4) & 3); s.d = (uint8_t)((w >> 6) & 3);
    s.fix = (uint8_t)((w >> 32) & 0xFF);
    s.pad_[0] = s.pad_[1] = s.pad_[2] = 0;
    s.junk = w & ~0x000000FF000000FFULL;
    return s;
}
static inline void rg2d_blend_data(void *h, const void *word)
{
    uint64_t w;
    rg2d_blend_t s;
    __builtin_memcpy(&w, word, 8);
    s = rg2d_blend_from_word(w);
    rg2d_blend(h, &s);
}
static inline rg2d_tex rg2d_tex_from_word(uint64_t w)   /* the image + palette half (TEX0 layout); sampler / wrap 0 */
{
    rg2d_tex t;
    __builtin_memset(&t, 0, sizeof t);
    t.addr = (uint16_t)(w & 0x3FFF);
    t.width_blocks = (uint8_t)((w >> 14) & 0x3F);
    t.fmt = (uint8_t)((w >> 20) & 0x3F);
    t.log2w = (uint8_t)((w >> 26) & 0xF);
    t.log2h = (uint8_t)((w >> 30) & 0xF);
    t.tcc = (uint8_t)((w >> 34) & 1);
    t.tfx = (uint8_t)((w >> 35) & 3);
    t.clut_addr = (uint16_t)((w >> 37) & 0x3FFF);
    t.clut_fmt = (uint8_t)((w >> 51) & 0xF);
    t.clut_mode = (uint8_t)((w >> 55) & 1);
    t.clut_off = (uint8_t)((w >> 56) & 0x1F);
    t.clut_load = (uint8_t)((w >> 61) & 7);
    return t;
}
static inline rg2d_sampler_t rg2d_sampler_from_word(uint64_t w)
{
    rg2d_sampler_t s;
    __builtin_memset(&s, 0, sizeof s);
    s.lcm = (uint8_t)(w & 1); s.mxl = (uint8_t)((w >> 2) & 7); s.mmag = (uint8_t)((w >> 5) & 1);
    s.mmin = (uint8_t)((w >> 6) & 7); s.mtba = (uint8_t)((w >> 9) & 1); s.l = (uint8_t)((w >> 19) & 3);
    s.k = (uint16_t)((w >> 32) & 0xFFF);
    s.junk = w & ~0x00000FFF000C03EDULL;
    return s;
}
static inline rg2d_wrap_t rg2d_wrap_from_word(uint64_t w)
{
    rg2d_wrap_t s;
    __builtin_memset(&s, 0, sizeof s);
    s.wms = (uint8_t)(w & 3); s.wmt = (uint8_t)((w >> 2) & 3);
    s.minu = (uint16_t)((w >> 4) & 0x3FF); s.maxu = (uint16_t)((w >> 14) & 0x3FF);
    s.minv = (uint16_t)((w >> 24) & 0x3FF); s.maxv = (uint16_t)((w >> 34) & 0x3FF);
    s.junk = w & ~0x00000FFFFFFFFFFFULL;
    return s;
}
static inline rg2d_tex rg2d_tex_from_words(uint64_t tex0, uint64_t tex1, uint64_t clamp)
{
    rg2d_tex t = rg2d_tex_from_word(tex0);
    t.sampler = rg2d_sampler_from_word(tex1);
    t.wrap = rg2d_wrap_from_word(clamp);
    return t;
}
static inline rg2d_test_t rg2d_test_from_word(uint64_t w)
{
    rg2d_test_t s;
    s.ate = (uint8_t)(w & 1); s.atst = (uint8_t)((w >> 1) & 7); s.aref = (uint8_t)((w >> 4) & 0xFF);
    s.afail = (uint8_t)((w >> 12) & 3); s.date = (uint8_t)((w >> 14) & 1); s.datm = (uint8_t)((w >> 15) & 1);
    s.zte = (uint8_t)((w >> 16) & 1); s.ztst = (uint8_t)((w >> 17) & 3);
    s.junk = w & ~0x7FFFFULL;
    return s;
}
static inline rg2d_target_t rg2d_target_from_word(uint64_t w)
{
    rg2d_target_t s;
    s.addr = (uint16_t)(w & 0x1FF); s.width = (uint8_t)((w >> 16) & 0x3F); s.fmt = (uint8_t)((w >> 24) & 0x3F);
    s.mask = (uint32_t)(w >> 32);
    s.junk = w & 0x00000000C0C0FE00ULL;
    return s;
}
static inline rg2d_depth_t rg2d_depth_from_word(uint64_t w)
{
    rg2d_depth_t s;
    s.addr = (uint16_t)(w & 0x1FF); s.fmt = (uint8_t)((w >> 24) & 0xF); s.nowrite = (uint8_t)((w >> 32) & 1);
    s.pad_ = 0;
    s.junk = w & 0xFFFFFFFEF0FFFE00ULL;
    return s;
}
static inline rg2d_prim_t rg2d_prim_from_word(uint64_t w)
{
    rg2d_prim_t p;
    __builtin_memset(&p, 0, sizeof p);
    p.type = (uint8_t)(w & 7); p.gouraud = (uint8_t)((w >> 3) & 1); p.textured = (uint8_t)((w >> 4) & 1);
    p.fog = (uint8_t)((w >> 5) & 1); p.blend = (uint8_t)((w >> 6) & 1); p.aa = (uint8_t)((w >> 7) & 1);
    p.uv = (uint8_t)((w >> 8) & 1); p.ctx2 = (uint8_t)((w >> 9) & 1); p.fix = (uint8_t)((w >> 10) & 1);
    return p;
}
/* TEXA from a game word: rg2d_texa(h, RG2D_TEXA_TA0(w), RG2D_TEXA_AEM(w), RG2D_TEXA_TA1(w)) is the same item as the
 * word when the word has no bits outside the fields (the rewriter checks literal words) */
#define RG2D_TEXA_TA0(w) ((int)((uint64_t)(w) & 0xFF))
#define RG2D_TEXA_AEM(w) ((int)(((uint64_t)(w) >> 15) & 1))
#define RG2D_TEXA_TA1(w) ((int)(((uint64_t)(w) >> 32) & 0xFF))

#ifdef __cplusplus
}
#endif
#endif
