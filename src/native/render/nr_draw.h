/* SPDX-License-Identifier: CC0-1.0 */
/* E1 (out/emurt/plan/CONTRACTS.txt): the typed draw state the native device consumes.
 *
 * Every piece of state a draw reads, by meaning: the target it writes (nr_targetref), the depth buffer and its
 * test, the alpha test, the destination-alpha test, the blend equation (A - B) * C + D as named inputs, the
 * texture (nr_texref: the game's own texture identifiers) with its sampler (filters, mip chain, wrap modes,
 * texture function, alpha expansion), the scissor rectangle, the drawing offset, the fog colour, dither, colour
 * clamp, per-pixel alpha blend control, the alpha-correction bit and the primitive (type and attributes).
 * Nothing here is a packed hardware word: a game word is decoded ONCE, where it enters (asset material words,
 * the game's draw-environment structs), by nr_draw_from_game_word() / nr_tf_from_game() / nr_pal_rule_from_game().
 *
 * Producers (scene's frame-list records, gsin's 2D / immediate journal) build nr_draw_state values (or deltas: a
 * group mask of what changed) and the stream's executor applies them with nr_draw_apply() in draw order.  The device
 * reads the applied state with nr_draw_current().
 *
 * Texture identity: a texture is named by the game's VRAM allocator block number (base), its width / height in
 * texels, its row width (stride, texels), its format enum and its palette reference.  Those are the numbers the game
 * itself allocates and stores in its texture nodes; the store (nr_texstore.h) keys its objects by them.
 *
 * Units: base numbers are the game allocator's 256-byte block ids (what it hands out); a target's / depth buffer's
 * base is given in the same block units.  Widths are texels / pixels.  Offsets are 12.4 fixed point as the game's
 * coordinates are.  Colours are 8-bit with 0x80 = 1.0 (the game's scale).
 */
#ifndef RG_NR_DRAW_H
#define RG_NR_DRAW_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------------------------------------ formats */
typedef enum nr_tf {
    NR_TF_NONE = 0,
    NR_TF_RGBA32,   /* 32-bit colour, 8:8:8:8 */
    NR_TF_RGB24,    /* 32-bit colour storage, alpha not stored (texture alpha from the expansion rule) */
    NR_TF_RGBA16,   /* 16-bit colour 5:5:5:1 */
    NR_TF_RGBA16S,  /* 16-bit colour 5:5:5:1, the alternative storage order */
    NR_TF_PAL8,     /* 8-bit palette indices */
    NR_TF_PAL4,     /* 4-bit palette indices */
    NR_TF_PAL8H,    /* 8-bit palette indices kept in the top byte of a 32-bit texel */
    NR_TF_PAL4HL,   /* 4-bit indices in bits 24-27 of a 32-bit texel */
    NR_TF_PAL4HH,   /* 4-bit indices in bits 28-31 of a 32-bit texel */
    NR_TF_Z32,      /* depth, 32 bit */
    NR_TF_Z24,      /* depth, 24 bit in 32-bit storage */
    NR_TF_Z16,      /* depth, 16 bit */
    NR_TF_Z16S,     /* depth, 16 bit, the alternative storage order */
    NR_TF_COUNT
} nr_tf;

/* the game's pixel-format number -> the enum (the data boundary); NR_TF_NONE for a number the game never uses */
static inline uint8_t nr_tf_from_game(uint32_t code)
{
    switch (code & 0x3Fu) {
    case 0x00: return NR_TF_RGBA32;
    case 0x01: return NR_TF_RGB24;
    case 0x02: return NR_TF_RGBA16;
    case 0x0A: return NR_TF_RGBA16S;
    case 0x13: return NR_TF_PAL8;
    case 0x14: return NR_TF_PAL4;
    case 0x1B: return NR_TF_PAL8H;
    case 0x24: return NR_TF_PAL4HL;
    case 0x2C: return NR_TF_PAL4HH;
    case 0x30: return NR_TF_Z32;
    case 0x31: return NR_TF_Z24;
    case 0x32: return NR_TF_Z16;
    case 0x3A: return NR_TF_Z16S;
    default: return NR_TF_NONE;
    }
}
/* the enum -> the game's number (only for code that still hands a game number on: diagnostics, the device's
 * internal keys); 0xFF for NR_TF_NONE */
static inline uint32_t nr_tf_to_game(uint32_t tf)
{
    static const uint8_t g[NR_TF_COUNT] = { 0xFF, 0x00, 0x01, 0x02, 0x0A, 0x13, 0x14, 0x1B, 0x24, 0x2C, 0x30, 0x31, 0x32, 0x3A };
    return tf < NR_TF_COUNT ? g[tf] : 0xFFu;
}
/* bits per texel of the format's packed linear rows (what an upload / read-back moves): 32 / 24 / 16 / 8 / 4, 0 for
 * NR_TF_NONE.  RGB24 / Z24 move 3 bytes per texel; the 8H / 4HL / 4HH planes move 8 / 4 bits. */
static inline int nr_tf_bpp(uint32_t tf)
{
    switch (tf) {
    case NR_TF_RGBA32: case NR_TF_Z32: return 32;
    case NR_TF_RGB24: case NR_TF_Z24: return 24;
    case NR_TF_RGBA16: case NR_TF_RGBA16S: case NR_TF_Z16: case NR_TF_Z16S: return 16;
    case NR_TF_PAL8: case NR_TF_PAL8H: return 8;
    case NR_TF_PAL4: case NR_TF_PAL4HL: case NR_TF_PAL4HH: return 4;
    default: return 0;
    }
}
static inline int nr_tf_indexed(uint32_t tf) { return tf >= NR_TF_PAL8 && tf <= NR_TF_PAL4HH; }
static inline int nr_tf_depth(uint32_t tf) { return tf >= NR_TF_Z32 && tf <= NR_TF_Z16S; }
/* entries of a palette for an indexed format (16 or 256), 0 otherwise */
static inline int nr_tf_pal_entries(uint32_t tf)
{
    return (tf == NR_TF_PAL4 || tf == NR_TF_PAL4HL || tf == NR_TF_PAL4HH) ? 16 : nr_tf_indexed(tf) ? 256 : 0;
}

/* ------------------------------------------------------------------------------------------------ palettes */
/* when a texture state's palette is (re)loaded: the game data's load rule, decoded once into this enum */
typedef enum nr_pal_rule {
    NR_PAL_KEEP = 0,           /* the palette loaded last stays */
    NR_PAL_LOAD = 1,           /* load now */
    NR_PAL_LOAD_SET_A = 2,     /* load now, remember the source as set A */
    NR_PAL_LOAD_SET_B = 3,     /* load now, remember the source as set B */
    NR_PAL_LOAD_IF_A = 4,      /* load if the source is not set A's, then remember it as set A */
    NR_PAL_LOAD_IF_B = 5,      /* load if the source is not set B's, then remember it as set B */
    NR_PAL_RULE_6 = 6,         /* the two numbers the game data can carry but the rule does not use (no load) */
    NR_PAL_RULE_7 = 7
} nr_pal_rule;
typedef enum nr_pal_layout {
    NR_PAL_GRID = 0,           /* the palette's entries as a 16 x 16 (8 x 2) grid of its colour format */
    NR_PAL_LINE = 1            /* the entries as one row of a wider image (line_w, line_x, line_y) */
} nr_pal_layout;
typedef struct nr_palref {
    uint32_t base;             /* allocator block of the palette's colours */
    uint8_t fmt;               /* colour format of the entries: NR_TF_RGBA32 / RGB24 / RGBA16 / RGBA16S */
    uint8_t layout;            /* nr_pal_layout */
    uint8_t offset;            /* first entry (in 16-entry units) a 4-bit texture uses */
    uint8_t rule;              /* nr_pal_rule */
    uint16_t line_w;           /* NR_PAL_LINE: row width of the image the row lies in (texels) */
    uint16_t line_x;           /* NR_PAL_LINE: first texel (x) */
    uint16_t line_y;           /* NR_PAL_LINE: row */
    uint16_t pad_;
} nr_palref;

/* ------------------------------------------------------------------------------------------------ textures */
typedef struct nr_texref {
    uint32_t base;             /* allocator block of texel (0, 0) */
    uint16_t w, h;             /* size in texels (a power of two as the game sets it) */
    uint16_t stride;           /* row width of the image the texture lies in, texels (a multiple of 64) */
    uint8_t fmt;               /* nr_tf */
    uint8_t pad_;
    nr_palref pal;             /* indexed formats only (fmt PAL*): the palette */
} nr_texref;

/* ------------------------------------------------------------------------------------------------ targets */
typedef struct nr_targetref {
    uint32_t base;             /* allocator block of pixel (0, 0) (block units; a target starts on a 32-block boundary) */
    uint16_t stride;           /* row width, pixels (a multiple of 64) */
    uint8_t fmt;               /* NR_TF_RGBA32 / RGB24 / RGBA16 / RGBA16S, or a depth format */
    uint8_t tag;               /* the target registry's id the game's draw carried (0: none) */
    uint32_t write_mask;       /* colour bits NOT written (1 = keep), in the target format's 32-bit layout */
} nr_targetref;

/* ------------------------------------------------------------------------------------------------ enums */
typedef enum nr_cmp {          /* a test's comparison (the draw's value against the stored / reference one) */
    NR_CMP_NEVER = 0, NR_CMP_ALWAYS, NR_CMP_LESS, NR_CMP_LEQUAL, NR_CMP_EQUAL, NR_CMP_GEQUAL, NR_CMP_GREATER,
    NR_CMP_NOTEQUAL
} nr_cmp;
typedef enum nr_afail {        /* what a pixel failing the alpha test still writes */
    NR_AFAIL_KEEP = 0,         /* nothing */
    NR_AFAIL_COLOR_ONLY,       /* colour (and alpha), not depth */
    NR_AFAIL_DEPTH_ONLY,       /* depth, not colour */
    NR_AFAIL_RGB_ONLY          /* colour without alpha, not depth */
} nr_afail;
typedef enum nr_blend_in {     /* blend inputs A, B, D: the source colour, the destination colour, zero */
    NR_BLEND_SRC = 0, NR_BLEND_DST = 1, NR_BLEND_ZERO = 2, NR_BLEND_IN_RESERVED = 3
} nr_blend_in;
typedef enum nr_blend_factor { /* blend factor C */
    NR_BLEND_SRC_ALPHA = 0, NR_BLEND_DST_ALPHA = 1, NR_BLEND_FIXED = 2, NR_BLEND_FACTOR_RESERVED = 3
} nr_blend_factor;
typedef enum nr_texfn {        /* texture function: how the texel combines with the vertex colour */
    NR_TEXFN_MODULATE = 0, NR_TEXFN_DECAL, NR_TEXFN_HIGHLIGHT, NR_TEXFN_HIGHLIGHT2
} nr_texfn;
typedef enum nr_filter {       /* magnification uses NEAREST / LINEAR only */
    NR_FILTER_NEAREST = 0, NR_FILTER_LINEAR, NR_FILTER_NEAREST_MIP_NEAREST, NR_FILTER_NEAREST_MIP_LINEAR,
    NR_FILTER_LINEAR_MIP_NEAREST, NR_FILTER_LINEAR_MIP_LINEAR, NR_FILTER_RESERVED_6, NR_FILTER_RESERVED_7
} nr_filter;
typedef enum nr_wrap {
    NR_WRAP_REPEAT = 0, NR_WRAP_CLAMP, NR_WRAP_REGION_CLAMP, NR_WRAP_REGION_REPEAT
} nr_wrap;
typedef enum nr_prim_type {
    NR_PRIM_POINT = 0, NR_PRIM_LINE, NR_PRIM_LINE_STRIP, NR_PRIM_TRIANGLE, NR_PRIM_TRIANGLE_STRIP, NR_PRIM_TRIANGLE_FAN,
    NR_PRIM_SPRITE, NR_PRIM_INVALID
} nr_prim_type;

/* ------------------------------------------------------------------------------------------------ the state */
typedef struct nr_prim_mode {
    uint8_t type;              /* nr_prim_type (only meaningful for the primitive group; the mode group ignores it) */
    uint8_t gouraud;           /* colours interpolated (0: flat, the last vertex's) */
    uint8_t textured;
    uint8_t fog;
    uint8_t blend;             /* the blend equation applies */
    uint8_t antialias;
    uint8_t uv_texels;         /* 1: texel coordinates (integer u, v); 0: s, t, q (perspective) */
    uint8_t ctx;               /* which of the two state contexts the primitive draws with */
    uint8_t fixed_frag;        /* fragment value control (the game's per-primitive bit) */
    uint8_t pad_[3];
} nr_prim_mode;

typedef struct nr_sampler {
    uint8_t mag;               /* nr_filter (NEAREST / LINEAR) */
    uint8_t min;               /* nr_filter */
    uint8_t mip_max;           /* highest mip level (0: none) */
    uint8_t mip_auto;          /* mip bases computed from level 0 (1) or given (0) */
    uint8_t lod_fixed;         /* 1: LOD = k; 0: LOD = (log2(1/q) << l) + k */
    uint8_t lod_shift;         /* l */
    int16_t lod_bias;          /* k, signed 7.4 fixed point (the game's 12-bit field, sign-extended) */
    uint8_t wrap_u, wrap_v;    /* nr_wrap */
    uint16_t u_min, u_max;     /* region bounds (REGION_CLAMP: clamp range; REGION_REPEAT: mask / fix) */
    uint16_t v_min, v_max;
    uint8_t fn;                /* nr_texfn */
    uint8_t use_alpha;         /* 1: the texel's alpha is used (RGBA); 0: RGB only */
    uint32_t mip_base[6];      /* mip levels 1..6: allocator block of each level (stride below) */
    uint16_t mip_stride[6];    /* row widths of levels 1..6, texels */
} nr_sampler;

typedef struct nr_depth {
    uint32_t base;             /* allocator block */
    uint8_t fmt;               /* NR_TF_Z32 / Z24 / Z16 / Z16S */
    uint8_t test;              /* depth test enabled */
    uint8_t func;              /* nr_cmp: NEVER / ALWAYS / GEQUAL / GREATER */
    uint8_t write;             /* depth written */
} nr_depth;
typedef struct nr_atest {
    uint8_t on;                /* alpha test enabled */
    uint8_t func;              /* nr_cmp */
    uint8_t ref;               /* reference alpha */
    uint8_t fail;              /* nr_afail */
    uint8_t dst_on;            /* destination alpha test enabled */
    uint8_t dst_pass_set;      /* 1: pixels whose stored alpha bit is set pass; 0: those whose bit is clear */
    uint8_t pad_[2];
} nr_atest;
typedef struct nr_blend {
    uint8_t a, b;              /* nr_blend_in */
    uint8_t c;                 /* nr_blend_factor */
    uint8_t d;                 /* nr_blend_in */
    uint8_t fixed;             /* the fixed factor (NR_BLEND_FIXED), 0x80 = 1.0 */
    uint8_t alpha_fix;         /* 1: the written alpha gets its top bit set (alpha correction) */
    uint8_t pad_[2];
} nr_blend;
typedef struct nr_rect16 { uint16_t x0, y0, x1, y1; } nr_rect16;   /* inclusive pixel bounds */
typedef struct nr_offset { uint16_t x, y; } nr_offset;             /* drawing offset, 12.4 fixed point */

typedef struct nr_draw_ctx {   /* the per-context groups */
    nr_targetref color;
    nr_depth depth;
    nr_atest atest;
    nr_blend blend;
    nr_texref tex;
    nr_sampler smp;
    nr_rect16 scissor;
    nr_offset offset;
} nr_draw_ctx;

typedef struct nr_texalpha {
    uint8_t alpha0;            /* alpha of a 16-bit texel with its alpha bit 0, and of a 24-bit texel */
    uint8_t alpha1;            /* alpha of a 16-bit texel with its alpha bit 1 */
    uint8_t black_clear;       /* 1: a black 16-bit / 24-bit texel gets alpha 0 */
    uint8_t target_op;         /* the target operation the game's effect code names with this state (nr_target.h NR_TOP_*;
                                  0: a plain draw); carried with the alpha expansion, where the effect code sets it */
} nr_texalpha;
typedef struct nr_pal_line { uint16_t w, x, y, pad_; } nr_pal_line;

typedef struct nr_rgb { uint8_t r, g, b, pad_; } nr_rgb;

typedef struct nr_draw_state {
    nr_draw_ctx c[2];
    nr_prim_mode prim;         /* the primitive the next vertices draw (type + attributes) */
    nr_prim_mode prim_attr;    /* the attribute set used when the primitive's own attributes are not (the game's
                                  "attributes from the mode word" switch: prim_attr_from_prim = 0) */
    uint8_t prim_attr_from_prim; /* 1: attributes from prim (the usual case); 0: from prim_attr */
    uint8_t dither;            /* dither enabled */
    uint8_t color_clamp;       /* 1: colours clamp at 255; 0: wrap */
    uint8_t pixel_alpha_blend; /* 1: blend only pixels whose source alpha top bit is set */
    uint8_t scan_mask;         /* 0 none, 2 even rows not drawn, 3 odd rows not drawn */
    uint8_t pad_[3];
    int8_t dither_matrix[16];  /* 4 x 4, -4..3 */
    nr_rgb fog_color;
    nr_texalpha texalpha;      /* alpha expansion of 16-bit / 24-bit texels (shared by both contexts) */
    nr_pal_line pal_line;      /* where NR_PAL_LINE palettes' rows lie (shared) */
} nr_draw_state;

#ifdef __cplusplus
#define NR_DRAW_SIZE(T, n) static_assert(sizeof(T) == (n), #T " has implicit padding")
#else
#define NR_DRAW_SIZE(T, n) _Static_assert(sizeof(T) == (n), #T " has implicit padding")
#endif
/* (no implicit padding anywhere: the device compares these structs bytewise) */
NR_DRAW_SIZE(nr_palref, 16);
NR_DRAW_SIZE(nr_texref, 28);
NR_DRAW_SIZE(nr_targetref, 12);
NR_DRAW_SIZE(nr_prim_mode, 12);
NR_DRAW_SIZE(nr_sampler, 56);
NR_DRAW_SIZE(nr_draw_ctx, 132);
NR_DRAW_SIZE(nr_draw_state, 328);

/* group mask of a delta (which parts nr_draw_apply writes) */
enum {
    NR_DG_TARGET    = 1u << 0,    /* c[ctx].color */
    NR_DG_DEPTH     = 1u << 1,    /* c[ctx].depth (buffer + test) */
    NR_DG_ATEST     = 1u << 2,    /* c[ctx].atest */
    NR_DG_BLEND     = 1u << 3,    /* c[ctx].blend (equation + fixed), without alpha_fix */
    NR_DG_TEX       = 1u << 4,    /* c[ctx].tex + smp.fn / use_alpha (the texture and its function) */
    NR_DG_SAMPLER   = 1u << 5,    /* c[ctx].smp filters / LOD */
    NR_DG_WRAP      = 1u << 6,    /* c[ctx].smp wrap + region */
    NR_DG_MIP       = 1u << 7,    /* c[ctx].smp.mip_base / mip_stride */
    NR_DG_SCISSOR   = 1u << 8,
    NR_DG_OFFSET    = 1u << 9,
    NR_DG_ALPHA_FIX = 1u << 10,   /* c[ctx].blend.alpha_fix */
    NR_DG_PRIM      = 1u << 11,   /* prim */
    NR_DG_PRIM_ATTR = 1u << 12,   /* prim_attr + prim_attr_from_prim */
    NR_DG_TEXALPHA  = 1u << 13,   /* texalpha */
    NR_DG_FOG       = 1u << 14,   /* fog_color */
    NR_DG_DITHER    = 1u << 15,   /* dither + dither_matrix */
    NR_DG_CLAMP     = 1u << 16,   /* color_clamp */
    NR_DG_PABE      = 1u << 17,   /* pixel_alpha_blend */
    NR_DG_SCANMASK  = 1u << 18,
    NR_DG_PAL_LINE  = 1u << 19,   /* pal_line */
    NR_DG_ALL       = (1u << 20) - 1u
};
/* groups that belong to one context (applied to state->c[ctx]) */
#define NR_DG_CTX_MASK (NR_DG_TARGET | NR_DG_DEPTH | NR_DG_ATEST | NR_DG_BLEND | NR_DG_TEX | NR_DG_SAMPLER | NR_DG_WRAP | \
                        NR_DG_MIP | NR_DG_SCISSOR | NR_DG_OFFSET | NR_DG_ALPHA_FIX)

/* kinds of game words nr_draw_from_game_word decodes: the game's own state-word identifiers (the numbers its draw
 * environments and asset materials store next to each word).  Context-1 kinds are the context-0 kind + 1. */
enum {
    NR_GW_PRIM = 0x00, NR_GW_TEX = 0x06, NR_GW_WRAP = 0x08, NR_GW_SAMPLER = 0x14, NR_GW_TEXPAL = 0x16,
    NR_GW_OFFSET = 0x18, NR_GW_PRIM_ATTR_SEL = 0x1A, NR_GW_PRIM_ATTR = 0x1B, NR_GW_PAL_LINE = 0x1C, NR_GW_SCANMASK = 0x22,
    NR_GW_MIP1 = 0x34, NR_GW_MIP2 = 0x36, NR_GW_TEXALPHA = 0x3B, NR_GW_FOG_COLOR = 0x3D, NR_GW_SCISSOR = 0x40,
    NR_GW_BLEND = 0x42, NR_GW_DITHER_MATRIX = 0x44, NR_GW_DITHER = 0x45, NR_GW_COLOR_CLAMP = 0x46, NR_GW_TEST = 0x47,
    NR_GW_PABE = 0x49, NR_GW_ALPHA_FIX = 0x4A, NR_GW_TARGET = 0x4C, NR_GW_DEPTH = 0x4E
};

/* ------------------------------------------------------------------------------------------------ functions
 * (nr_texstore.c) */
/* decode one game state word of `kind` into *s (the state the word changes; the rest of *s untouched): the data
 * boundary.  Returns the group mask it wrote (0: a kind without draw state, e.g. vertex data).  A texture word
 * (NR_GW_TEX / NR_GW_TEXPAL) also writes c[ctx].tex.pal (with its load rule). */
uint32_t nr_draw_from_game_word(nr_draw_state *s, uint32_t kind, uint64_t word);
/* the stream's executor: make `groups` of *s current for the device (context groups for context ctx; ctx < 0 = both).
 * Stream-ordered: call it where the draw state's write stood in the draw stream. */
void nr_draw_apply(const nr_draw_state *s, uint32_t groups, int ctx);
/* the device's current state (a copy) */
void nr_draw_current(nr_draw_state *out);
/* the device's current state, read-only, valid until the next nr_draw_apply (the device's own reader) */
const nr_draw_state *nr_draw_cur(void);
/* power-on / reset state (every group zero, attributes from the primitive) */
void nr_draw_reset(nr_draw_state *out);
/* the device's current state back to power-on (the reset the display / kernel side makes) */
void nr_draw_power_on(void);
/* the current vertex q of the 3D records' generated primitives (shadow volumes, line strands, particles): the
 * perspective divisor a vertex carries when its producer gives none; the bit pattern of the float, 0 at power-on */
uint32_t nr_draw_vertex_q(void);
void nr_draw_set_vertex_q(uint32_t bits);
/* save-state section "nr_draw" (magic NDS1; a state with an empty section, from the builds that kept the draw state in
 * a register-group block, loads with the state in force kept) */
size_t nr_draw_ss_size(void);
int nr_draw_ss_save(void *buf, size_t cap);
int nr_draw_ss_load(const void *buf, size_t n);   /* 0 ok, -1 refused (message printed) */

#ifdef __cplusplus
}
#endif
#endif
