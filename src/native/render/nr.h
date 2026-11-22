/* SPDX-License-Identifier: CC0-1.0 */
/* Native renderer, scene side (docs/NATIVE-RENDER.md).
 *
 * Three callers:
 *   - the game (overrides of ModelEmitDrawPacketsMaybe_14ec20 and
 *     ModelQueueSortedPackets_14f0d0): nr_model_record() per mesh;
 *   - the runtime: nr_runtime_* wiring (mode, VIF1 tap, renderer);
 *   - the GS worker (through gpu_core's marker hook): the native draw.
 */
#ifndef RG_NR_H
#define RG_NR_H

#include <stdint.h>
#include <stdio.h>

#include "nr_cmd.h"   /* (emufinal) NR_API_TOP / NR_API3D_TOP (nr_cut.h deleted) */
#include "nr_draw.h"  /* (emurt ts) the frame list's typed draw state */

#ifdef __cplusplus
extern "C" {
#endif

/* RG_RENDER = native (default since 2026-10-18) | emu (the oracle twin's emulated path) */
enum { NR_EMU = 0, NR_NATIVE = 1 };
int nr_mode(void);

/* ---- game side -------------------------------------------------------- */
/* A mesh about to be drawn by the dominant VU1 program: mesh_pkt is the
 * mesh's static DMA packet (the CALL target after MSCAL 0x320); variant the
 * NRV_* features (nr_vu1.h) of the microcode pieces ModelEmitDrawPackets
 * uploads for it (D_00491280 row: head, kind, tail, decode, colour, output),
 * or -1 when one of them is not covered.  Returns a record id (nonzero) when
 * the mesh is drawn natively: the caller then names the draw in the frame
 * list (port/rg_fl.h rg_fl_draw); 0: not drawn (counted, no VU1 fallback). */
uint32_t nr_model_record(uint32_t mesh_pkt, int variant);
/* nr_model_record with the record's constant block filled from the game's
 * packet builders (nr_const.h; RG_NR_CONST): src[0] draw context, [1] camera
 * view packet, [2] light packet, [3] object matrix packet, [4] model info
 * packet, [5] skin packet, [6] the mesh's texture/material packet.  0 also
 * when the builders' packets are not in the covered layout. */
uint32_t nr_model_record2(uint32_t mesh_pkt, int variant, const uint32_t *src);
/* DrawPktBuildCameraMatrix_1486c0 (override): the camera matrix packet the
 * draw context ctx most recently built */
void nr_note_cammtx(uint32_t ctx, uint32_t pkt);
/* LightStateWritePacket_1484a0 (override): the light packet ctx wrote last */
void nr_note_light(uint32_t ctx, uint32_t pkt);
/* DrawPktBuildPlaneShadowMtx_147eb0 (override): the plane-shadow packet ctx built last */
void nr_note_plane(uint32_t ctx, uint32_t pkt);
/* CameraWriteViewPacket_148740 (override): a camera view packet (qw 0-19) ctx wrote at pkt */
void nr_note_view(uint32_t ctx, uint32_t pkt);
/* ModelQueueSortedPackets_14f0d0 (override): the view (kind 0) / light (kind 1) packet a sorted
 * node header names, resolved at build time (docs/NATIVE-RENDER.md "Remembered packets"):
 * returns pkt when its memory is live (what the builder wrote; normal play), else the address
 * of a copy written at dst (the frame's packet stack; *qw = qwords written, the caller advances
 * its cursor) */
uint32_t nr_chain_packet(uint32_t ctx, int kind, uint32_t pkt, uint32_t dst, uint32_t *qw);
/* Offscreen composite (nr_comp.h, docs/NATIVE-RENDER.md "Offscreen composite"):
 * DrawListResetClipRangeMaybe_148040 (override) resets the screen bbox the
 * Z-scale meshes accumulate (VU qw98/99); ScreenTexOverlayWriteSpriteMaybe_16a890
 * (override) adds the sprite's strips to the raw session its caller opened
 * (nr_comp_sprite_raw: r = the floats the program read at qw140-143; n >= 0 strips,
 * -1 = not drawn, counted).  The program's flag in that session: nr_comp_program_raw
 * (nr_comp.h). */
void nr_clip_reset(uint32_t ctx);
int nr_comp_sprite_raw(uint32_t ctx, const float *r, void *pkt);   /* (cut8) into the raw journal: nr_scene.c */

/* ---- frame list: the retained boundary (docs/NATIVE-RENDER.md "Frame list") --
 * Per game frame, the native draws in the order the GS executed them (= the
 * game's DMA order), each with everything needed to draw it again without the
 * game: the mesh (immutable decoded arrays), the program variant, the record's
 * constant block (the builders' source matrices and what nr_const_prog0
 * derived from them), the bone rows, the builders' packets it came from, the
 * typed draw state the draw used and its screen box ($RG_NR_FRAMEDUMP prints a frame
 * of it; the RG_NR_REPLAY re-draw is gone, emurt ts).  Built on the GS thread;
 * nr_frame_last() is the last completed frame (valid until the record ring
 * wraps: NR_RECS records, about ten frames). */
struct nr_mesh;
typedef struct nr_frame_item {
    uint32_t id;                 /* record id */
    const struct nr_mesh *mesh;
    int variant;                 /* NRV_* (nr_vu1.h) */
    const void *c;               /* nr_qw[112]: VU qwords 0..111 */
    const void *bones;           /* nr_qw[132]: VU qwords 768..899 */
    uint32_t src[8];             /* nr_model_record2 src: ctx, view, light, object, info, skin, material */
    nr_draw_ctx st;              /* the draw state of the draw's context (nr_draw.h) */
    nr_prim_mode attr;           /* the attribute mode in force (prim_attr) */
    int has_box;
    float box[4];                /* GS window rectangle (pixels) */
    uint32_t texkey[8];          /* the decoded texture the draw sampled (renderer cache key, content-based) */
} nr_frame_item;
typedef struct nr_frame {
    uint32_t number;             /* nr_frame_begin count */
    uint32_t count;
    const nr_frame_item *items;
} nr_frame;
/* GS thread: the last completed frame (count 0 before the first) */
const nr_frame *nr_frame_last(void);
/* DrawListFrameBegin_1425d0 (override): a draw context starts a frame */
void nr_frame_begin(uint32_t ctx);
/* EE, between fields (rg_game_main.c aspect_apply): the horizontal squeeze of the 3D frame
 * (rg_hud_xscale_world() while the game draws the anamorphic WIDE frame, else 1).  Records
 * keep it; at an internal scale > 1 the line strands' x offsets and x thickness are narrowed
 * by it so the outlines are as thick across as down once the frame is stretched to the canvas
 * (docs/NATIVE-RENDER.md "Line strands", "Outlines on a wide canvas") */
void nr_set_frame_xscale(float xs);

/* ---- runtime wiring --------------------------------------------------- */
struct vu_state;
struct gpu_renderer;
struct gpu_config;
/* before gpu_create: native mode needs hardware depth buffers */
void nr_runtime_gpu_config(struct gpu_config *gc);
/* after gpu_attach (and after every re-attach): the marker handler */
void nr_runtime_attach_gpu(struct gpu_renderer *r);
/* the native local->host read for nr_texstore_read's nr_readback_hook (NULL: keep the DMA path: emu mode,
 * RG_NR_STORE=0); (gsm stage C) a typed request, nr_texstore.h nr_readback */
struct nr_readback;
int (*nr_native_readback_fn(void))(const struct nr_readback *, void *);
#if !RG_NATIVE_ONLY
/* the oracle twin's libgraph rg_gs_store_hook: its transfer words onto the same read */
int (*nr_native_store_fn(void))(uint64_t, uint64_t, uint64_t, void *, int, int);
#endif
/* counters (meshes recorded / drawn / fallbacks) */
void nr_runtime_stats(FILE *f);
/* the frame list (nr_fx.c, port/rg_fl.h contract E2): on in native mode ($RG_NR_FX=0 off); its exit lines */
int nr_fx_on(void);
void nr_fx_stats(FILE *f);
uint32_t nr_frame_no(void);   /* frames begun (DrawListFrameBegin) */
/* 1: the offscreen composite's sprites are built natively (always; RG_NR_COMP is deleted) */
int nr_comp_native(void);

#ifdef __cplusplus
}
#endif
#endif
