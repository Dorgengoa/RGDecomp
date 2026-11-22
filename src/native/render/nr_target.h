/* SPDX-License-Identifier: CC0-1.0 */
/* Render targets, clears, the display and the vertical-sync events as renderer objects: steps 4
 * and 5 of the "API cut" (out/apicut/PLAN.md; docs/NATIVE-RENDER.md "Targets (2026-11-14, tgt4)").
 *
 * $RG_NR_TGT (default 0 = as before; native-only builds):
 *   1  the game's own buffer set-up creates named targets (the frame / display / depth buffers of
 *      GsDbufPutEnv_144150's draw environment, the work buffers the effect code registers in the
 *      name table and binds with DrawEnvSetFrameFromDesc / DrawEnvSetZbufFromDesc); the display is a
 *      present description (which target, which rectangle, where on the screen) written by the
 *      display set-up instead of PMODE / SMODE2 / DISPFB / DISPLAY / BGCOLOR register words; the
 *      screen clear is a target operation; the field parity the game reads back comes from
 *      nr_vsync_field(), no CSR / IMR register model
 *   2  1 + the screen-effect passes converted so far as target operations (nr_target_op)
 *   3  2 + device targets by target id: a draw names its colour target by id, two named targets whose places
 *      share memory are two device objects (nr_dev.cpp "targets by id"), the image is written from a target
 *      only when something reads that memory
 *   4  (tgt6) 3 + effect passes as explicit operations on a target: the CT16 channel shuffle of the soft-shadow /
 *      focus / character-blur buffers is one operation on the CT32 buffer (NR_TOP_SHUF: no CT16 view, no strips),
 *      a mesh whose texture is a live work buffer samples the buffer (no write-back, no decode)
 *
 * The 4 MB local-memory image stays behind this interface for now: a target has a *place* (block
 * address, width in 64-pixel units, pixel format) where its pixels live when something reads them
 * as memory (a texture at that address, a local->local copy, a dump, a save state).  The device
 * still finds its backend target by the place; the registry gives it its identity (id, name,
 * size, purpose), and the censuses count write-backs / loads per target.
 *
 * Texture handles (lane apicut4): a texture state that names a render target resolves with
 * nr_target_at(tbp, tbw, psm) (EE thread; 0 = not a target) -> NR_TEX_TARGET | id. */
#ifndef RG_NR_TARGET_H
#define RG_NR_TARGET_H

#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef uint32_t nr_target;   /* 0 = none; 1.. = the registry's slot */

enum { NRT_RGBA32 = 0, NRT_RGB24, NRT_RGBA16, NRT_DEPTH24, NRT_DEPTH32, NRT_DEPTH16, NRT_FMT_N };
enum {
    NRT_P_NONE = 0,
    NRT_P_FRAME,     /* the scene's draw buffer (GfxSetVideoMode_1451f0: FBP 0) */
    NRT_P_DISPLAY,   /* the shown buffer (the flip copies the draw buffer into it) */
    NRT_P_DEPTH,     /* the scene's depth buffer */
    NRT_P_SHADOW,    /* shadow map / plane-shadow work buffers (name table groups 0x320 / 0x321) */
    NRT_P_GLARE,     /* 0x323 */
    NRT_P_FOCUS,     /* 0x324 */
    NRT_P_BLUR,      /* 0x325 and the characters' motion blur (0x7FFF) */
    NRT_P_DOF,       /* 0x31B */
    NRT_P_LENS,      /* 0x31D */
    NRT_P_CAPTURE,   /* frame captures: fades (0x322), the menu's screen capture (0x32D), refraction */
    NRT_P_WORK,      /* any other name-table buffer without an image */
    NRT_P_N
};
#define NR_TEX_TARGET 0x80000000u   /* a texture handle that names a render target: NR_TEX_TARGET | id */

typedef struct nr_target_info {
    char name[40];
    uint16_t w, h;
    uint8_t fmt, purpose, placed, pad;
    uint32_t bp;       /* place: block address (FBP * 32) */
    uint16_t bw;
    uint16_t psm;
    uint32_t group;    /* the name table's group (0: the draw environment's own buffers) */
} nr_target_info;

int nr_tgt_level(void);   /* $RG_NR_TGT (0 when not a native-only build with the device) */
#define NR_TGT_LEVEL_MAX 4
/* (tgt6) level >= 4: target operations.  The game's effect code names the operation in the unused bits 16-23 of the
 * TEXA word it sets for the operation's one sprite (a typed TEXA item with those bits becomes NRA_REG, the word as
 * it is); the sprite itself is the operation's rectangle on the bound colour target, textured with that target.
 *   NR_TOP_SHUF  the classic CT16 channel shuffle of a CT32 buffer (DrawListEndPlaneShadowPass_146cc0,
 *                FocusFilterDrawMaybe_17c000, CBlurTexBlurMaybe_1789e0: the buffer viewed as CT16, its low halves
 *                drawn over its high halves with the frame mask 0000FFFF): per pixel alpha bits 2-7 = green bits 2-7,
 *                everything else kept.  The sprite: 1:1 over the buffer, colour mask = alpha only. */
enum { NR_TOP_NONE = 0, NR_TOP_SHUF = 1 };
#define NR_TOP_TEXA(op) ((uint64_t)((op) & 0xFFu) << 16)
#define NR_TOP_OF_TEXA(w) ((int)(((uint64_t)(w) >> 16) & 0xFFu))
/* (tgt5) level >= 3: the draw state names its colour target by id: the game's buffer binding writes the id into
 * bits 9-15 of the frame word of its draw environment (unused by the GS; NRA_TARGET's `ex`), 0 = no name */
#define NR_TGT_FRAME_ID(id) (((uint64_t)(id) & 0x7Fu) << 9)

/* ---- registry (EE thread; mirrored to the worker in stream order) ---- */
nr_target nr_target_create(const char *name, int w, int h, int fmt, int purpose, uint32_t group);
void nr_target_place(nr_target t, uint32_t bp, uint32_t bw, int psm);
nr_target nr_target_named(const char *name);
nr_target nr_target_at(uint32_t bp, uint32_t bw, int psm);         /* by place (psm: any format of the same depth class) */
const nr_target_info *nr_target_get(nr_target t);
/* the game's buffer objects.  node: a name-table entry (id @0, w @2, h @4, bpp @6, name @8, TEX0 @0x38,
 * image pointers @0x50); bound as a colour (depth 0) or depth (1) buffer of a draw environment.
 * Creates the target on first use and (re)places it. */
nr_target nr_target_from_node(const void *node, int depth);
/* the draw environment's own buffers (GsDbufPutEnv_144150): the scene's frame / depth / display set */
void nr_target_scene_set(uint32_t fbp, uint32_t fbw, int fpsm, int w, int h, uint32_t zbp, int zpsm, uint32_t dbp,
                         uint32_t dbw, int dpsm, int dw, int dh);

/* ---- the display (EE thread).  The description lives in the first 16 words of the native state
 * block's privileged area (so every carrier of a display snapshot, the interpolated presentation
 * and the save states hold it unchanged); nr_present_valid() tells a description from register
 * words (a state saved at level 0). ---- */
typedef struct nr_present_layer {
    uint32_t target;            /* id (0: only the place is known) */
    uint16_t bp_blk;            /* place: FBP (block address / 32) */
    uint8_t bw, psm;
    int16_t sx, sy;             /* source corner in the target, pixels */
    int16_t w, h;               /* size, pixels */
    int16_t ox, oy;             /* position on the screen (display units after the magnification) */
    /* the game's display window as it gave it (kept to recompute w / h / oy when the scan mode changes) */
    uint16_t dx, dy, dw, dh;
    uint8_t magh, magv, en, pad;
} nr_present_layer;             /* 28 bytes */
typedef struct nr_present_desc {
    uint32_t magic;             /* NR_PRESENT_MAGIC */
    uint8_t interlace, frame_mode, blend_mode, blend_bg;   /* scan mode; MMOD / SLBG of the two-layer merge */
    uint8_t alpha, pad[3];
    uint32_t bg;                /* background colour, 24 bits */
    nr_present_layer layer[2];  /* [1] is the base layer, [0] the layer merged over it */
    uint8_t rest[128 - 16 - 2 * 28];
} nr_present_desc;              /* 128 bytes (nr_display.c holds it: nr_display_block) */
#define NR_PRESENT_MAGIC 0x5250524Eu   /* "NRPR" */

static inline int nr_present_valid(const uint64_t *blk) { return blk && (uint32_t)blk[0] == NR_PRESENT_MAGIC; }
/* display set-up of the game (libgraph sceGsPutDispEnv / sceGsResetGraph, GsDbufPutEnv_144150), from the
 * game's display environment (its mode word, buffer word and window word as data):
 * 1 = taken (level >= 1), 0 = the caller writes the registers as before */
int nr_present_scan(int interlace, int frame_mode);                 /* (was SMODE2 through SetGsCrt) */
int nr_present_env(uint64_t mode, uint64_t scan, uint64_t buffer, uint64_t window, uint64_t bg);   /* base layer */
int nr_present_antiflicker(uint64_t buffer, uint64_t window);       /* + a layer over it (the same buffer one row lower), half blended */
int nr_present_single(void);                                        /* the base layer alone, opaque */
int nr_present_reset(void);                                         /* (was CSR.RESET) */

/* ---- vertical sync (what the game reads back: the field parity) ---- */
int nr_vsync_field(void);     /* the field being scanned out: 0 / 1 (was CSR bit 13) */

/* ---- clear as a target operation (EE thread): 1 = taken, the caller builds no sprites ---- */
int nr_target_clear_ok(void);

/* ---- census ($RG_NR_TGTCENSUS=1; tools/native/tgt_census.py reads the exit lines) ---- */
void nr_target_stats(FILE *f);
/* worker side (nr_dev.cpp): the registry's mirror */
const nr_target_info *nr_target_w_at(uint32_t bp, uint32_t bw, int psm, int depth, nr_target *id);
uint64_t *nr_target_counters(void);   /* [0] register-model writes left at level >= 1, [1] reads, [2] presents described */

#ifdef __cplusplus
}
#endif
#endif
