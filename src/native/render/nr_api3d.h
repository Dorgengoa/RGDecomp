/* SPDX-License-Identifier: CC0-1.0 */
/* The 3D half of the API cut (lane cut3d, 2026-11-14; out/apicut/PLAN.md step 6,
 * docs/NATIVE-RENDER.md "API cut 3D").
 *
 * What the renderer takes from the game for 3D, as typed calls (no level switch; nr_api3d_level() is
 * NR_API3D_TOP in a native-only build's native mode, 0 elsewhere = no typed 3D draws):
 *   - model meshes, shadow volumes and line strands are typed draws queued to the worker at an ORDER
 *     TOKEN in the frame list (nr_api3d_token / nr_api3d_draw);
 *   - particle quads (EffQuadDrawNodes_1a7890) are typed draws (nr_api3d_part_*): no VU memory image;
 *   - every constant builder hands its rows to the renderer (nr_api3d_rows, the object matrix
 *     nr_api3d_obj_matrix, the material nr_api3d_mat + nr_api3d_mat_state / _regs, the shadow
 *     volumes' blend states nr_api3d_shadow_regs); a record's constant block is assembled from them
 *     (nr_tc_apply) and a key no builder registered is a refused draw (counted), never interpreted;
 *   - mesh identity comes from the builder (nr_api3d_mesh_group): a mesh is decoded when the game builds it;
 *   - a builder's packet is emptied once its rows are handed over (nr_api3d_pkt_done).
 * The marker packets, the constant-packet interpreter, the VU1 consumer and every emitter's VU1
 * fallback are deleted: a mesh, node or particle run the renderer refuses is not drawn (counted).
 *
 * RG_NR_C3DPROF=1: the census counters below (TSC accumulators, one writer thread per slot),
 * printed by nr_runtime_stats as "cut3d prof:" / "cut3d cnt:" lines (tools/native/cut3d_census.py).
 * Off: one predictable branch per site. */
#ifndef RG_NR_API3D_H
#define RG_NR_API3D_H
#include <stdint.h>
#include <stdio.h>
#if defined(__i386__) || defined(__x86_64__) || defined(_M_IX86) || defined(_M_X64)
#include <x86intrin.h>
#define NR_C3_TSC() __rdtsc()
#else
#define NR_C3_TSC() 0ull
#endif
#ifdef __cplusplus
extern "C" {
#endif

enum {
    /* EE thread */
    C3_EE_REC,        /* nr_model_record2, whole (per mesh draw request) */
    C3_EE_CONST,      /* ... game_constants: the builders' rows applied + block copies */
    C3_EE_CONSTBASE,  /* ...... of which the item part rebuilt (camera, view, lights, object, info, skin packets) */
    C3_EE_CONSTMAT,   /* ...... of which the material packet (per mesh) */
    C3_EE_MESHGET,    /* ... nr_mesh_get (cache lookup + revalidation hash, decode on a miss) */
    C3_EE_RECCOPY,    /* ... the record fill (constant block + bone rows copies, rigid box) */
    C3_EE_CLIP,       /* ... clip_note (Z-scale screen bbox: CPU transform of the mesh) */
    C3_EE_NOTE,       /* nr_note_* / nr_chain_packet (builder packet copies) */
    C3_EE_FXWALK,     /* the frame list run (rg_fl_send), inclusive */
    C3_EE_FXSINK,     /* ... of which the GS input sink (flush_direct: not 3D work) */
    C3_EE_TOKEN,      /* ... of which typed draws queued at order tokens */
    /* worker thread */
    C3_W_MESH,        /* gs_marker, a mesh record, whole */
    C3_W_CB,          /* ... build_cb (constant block -> shader constants) + bone copy */
    C3_W_SUBMIT,      /* ... gpu_nr_submit (device) */
    C3_W_FADD,        /* ... frame_add (frame list item) */
    C3_W_IP,          /* ... ip_note (interpolated presentation) */
    C3_W_SHADOW,      /* gs_marker, a shadow-volume record, whole */
    C3_W_SHFACES,     /* ... shadow_faces (CPU skinning + face generation) */
    C3_W_LINES,       /* gs_marker, a line-strand record, whole */
    C3_W_PREPOSE,     /* rt_prepose_scan */
    C3_W_PART,        /* typed particle draws (transform + submit) */
    C3_N
};
enum {
    C3X_REQ,          /* mesh draw requests (nr_model_record2 calls) */
    C3X_REC_MESH, C3X_REC_SHADOW, C3X_REC_LINES, C3X_REC_ZSCALE, C3X_REC_SKIN,   /* records by kind (ZSCALE / SKIN: subsets of MESH) */
    C3X_CONST_BASE,   /* item parts rebuilt */
    C3X_CONST_BYTES,  /* bytes copied for constant blocks + bone rows at record time */
    C3X_W_MESH, C3X_W_SHADOW, C3X_W_LINES,   /* records drawn by the worker */
    C3X_SH_FACES, C3X_LN_RECS,               /* shadow faces, line records generated */
    C3X_TOKENS,       /* order tokens the walker met */
    C3X_PART_RECS, C3X_PART_QUADS,   /* typed particle draws, quads in them */
    C3X_N
};
extern int nr_c3_on_;                      /* -1 unknown */
extern uint64_t nr_c3_t[C3_N], nr_c3_c[C3_N], nr_c3_x[C3X_N];
int nr_c3_init(void);
static inline uint64_t c3_begin(void)
{
    int on = nr_c3_on_;
    if (on < 0) on = nr_c3_init();
    return on ? NR_C3_TSC() : 0;
}
static inline void c3_end(int k, uint64_t t0)
{
    if (t0) { nr_c3_t[k] += NR_C3_TSC() - t0; nr_c3_c[k]++; }
}
static inline void c3_cnt(int k, uint64_t n)
{
    if (nr_c3_on_ > 0) nr_c3_x[k] += n;
}
void nr_c3_stats(FILE *f, uint32_t frames);
/* EE, once per frame (nr_frame_begin): RG_NR_C3DPROF_TAIL=N keeps a snapshot per frame so the
 * report covers the run's last N frames only (the route's scene, not the boot before it) */
void nr_c3_frame(uint32_t frame);
/* EE, once per frame (nr_frame_begin): RG_NR_C3DPROF_TAIL=N keeps a snapshot per frame so the
 * report covers the run's last N frames only (the route's scene, not the boot before it) */
void nr_c3_frame(uint32_t frame);

/* (cut3d2) RG_NR_C3DSAMPLE=HZ: a sampling profile of the device call for mesh records (the
 * worker brackets gpu_nr_submit with enter / leave; samples to $RG_NR_C3DSAMPLE_OUT at exit;
 * tools/native/c3sample.py) */
void nr_c3_sample_enter(void);
void nr_c3_sample_leave(void);
void nr_c3_sample_dump(void);

/* NR_API3D_TOP (see above); 0 in anything but a native-only build's native mode */
int nr_api3d_level(void);
/* game side (the model overrides): the one-qword order token for record id, in place of
 * nr_marker_qwords' three */
void nr_api3d_token(uint32_t id, uint32_t q[4]);
/* the walker (nr_fx.c): 1 when the two VIF codes a, b are an order token; *id = the record */
/* (emurt scene) a pushed qword that is an order token (DmaPktPushQword's qword): 1 and its id */
int nr_api3d_token_of(const void *qw, uint32_t *id);
static inline int nr_api3d_is_token(uint32_t a, uint32_t b, uint32_t *id)
{
    if ((a & 0xFFFF0000u) != 0x07C30000u || (b & 0xFFFF0000u) != 0x07D30000u) return 0;
    *id = (a & 0xFFFFu) | (b << 16);
    return 1;
}
/* the walker, run pass, after the GS input before the token has been handed over: queue the
 * typed draw of record id to the worker (nr_scene.c) */
void nr_api3d_draw(uint32_t id);

/* ---- typed constants (lane cut3d2) -------------------------------------
 * Builder side.  nr_api3d_rows: the builder that wrote a constant packet at key (the address a
 * draw request names: src[1..5] of nr_model_record2, a note's packet) hands n rows of 16 bytes
 * for VU rows row.. (0..111 the constant block, NR_BONE_ROW0.. the bone rows, nr_const.h).  NR_ROWS_FIRST starts
 * the key's description (a later call without it adds a block: the model info builder has
 * three), NR_ROWS_OBJPROG = the object-constant program runs after the rows (the object matrix),
 * NR_ROWS_STATIC = the rows live as long as the key (the per-mesh material rows 82-88, built at
 * load); others are kept for the frames that can still draw them (a ring).  n = 0 with
 * NR_ROWS_FIRST: a packet without rows (a skin packet of a rigid model).
 * nr_api3d_mat: the material of a draw request (src[6], the packet DrawListWriteTexEnvPacket
 * wrote at key): static_key = the mesh material's static rows (0 = none), row82 = the colour
 * row the request overrides (NULL = none). */
enum { NR_ROWS_FIRST = 1, NR_ROWS_OBJPROG = 2, NR_ROWS_STATIC = 4 };
void nr_api3d_rows(uint32_t key, int row, int n, const void *rows, int flags);
/* (emufinal finisher mesh r2) the object matrix of a draw (R3: a named value; VifPktUploadMatrix_148440's VIF
 * packet is gone): the four object-to-world rows m (constant rows 60-63; the object program nr_const_prog0
 * derives the rest), keyed by key = the place the draw request names (src[3]).  Returns NR_OBJ_MATRIX_QW, the
 * qwords the place keeps in the game's draw memory (the game's memory-stack arithmetic is unchanged). */
enum { NR_OBJ_MATRIX_QW = 6 };
int nr_api3d_obj_matrix(uint32_t key, const void *m);
/* (emufinal finisher mesh r4) R3: the model info of a draw item as a named value, keyed by the place the draw
 * request names (src[4]); ModelMeshWriteVuHeaderMaybe_15b1d0 / ModelMeshMode1WriteVuHeaderMaybe_1646a0 write no
 * packet there any more.  vbase / voffset: filled by the game-side callers from the model data and not read by the
 * renderer since the leftover-normals model went (emurt lnrm).  The four rows from batch on are contiguous (one block). */
typedef struct nr_api3d_minfo {
    uint32_t vbase, voffset;
    uint32_t batch[4];        /* .x output offset, .z skinned */
    uint32_t pos_scale[4];    /* .xyz position scale (float), .w 1 = the material is not the plain kind */
    uint32_t nrm_scale[4];    /* normal scale (float) */
    uint32_t uv_scale[4];     /* UV scale (float) */
    uint32_t flags[4];        /* .x bit 1 clipper on, .w alpha multiplier (float) */
    uint32_t mat_colour[4];   /* the material colour (float) */
} nr_api3d_minfo;
void nr_api3d_model_info(uint32_t key, const nr_api3d_minfo *mi);
/* (emufinal finisher mesh r4) R3: the skin matrices of a draw item, keyed by src[5]
 * (ModelBuildSkinMtxPacketMaybe_150390 writes no packet): nbones matrices (4 rows each, rows = 16-byte rows) for
 * the model's bone palette, whose first row the model data names in pal_addr (bits 0-9; bit 15: counted from the
 * top of the double-buffered input area, as the model's data has it).  nbones = 0: a rigid item (no bones). */
void nr_api3d_skin(uint32_t key, uint32_t pal_addr, int nbones, const void *rows);
void nr_api3d_mat(uint32_t key, uint32_t static_key, const void *row82);
/* the material's GS state, as the register writes its packet makes, in the
 * packet's order.  nr_api3d_mat_state, right after nr_api3d_mat for the same key: npairs writes of
 * the material's GS state block (16 bytes each: the value, then the register), and the texture
 * register write the packet ends with (tex0: the 8-byte value, NULL = none).  nr_api3d_mat_regs:
 * the writes the material's static packet carries (TEX1, CLAMP of the texture found at load), after
 * the static rows of the same key.  nr_tc_mat_state: the writes of a request's material in order
 * (out[i][0] value, [1] register); -1 = no typed state for key (the packet is drawn with). */
void nr_api3d_mat_state(uint32_t key, int npairs, const void *pairs, const void *tex0);
void nr_api3d_mat_regs(uint32_t static_key, int npairs, const void *pairs);
int nr_tc_mat_state(uint32_t key, uint64_t out[][2], int cap);
/* (cut3d3) game side (EffModelDrawNodes_1a7b80): a constant row the next nr_model_record2 request
 * overrides in its record (after the builders' rows; the effect model writes rows 82 and 88 per node
 * in two small packets after its material packet); up to 4, dropped by the next request either way */
void nr_api3d_row_next(int row, const void *q);
/* (cut3d3) builder side, after nr_api3d_rows and the packet's note: the packet at pkt
 * carries nothing anybody reads any more; kind 0: one RET block (tag, STCYCL, UNPACK, rows): emptied to
 * a RET tag without data; kind 1: the material's static packet (no tag; 0x80 bytes of STCYCL / UNPACK /
 * rows before its register part): those bytes become VIF NOPs.  Below level 9: nothing */
void nr_api3d_pkt_done(uint32_t pkt, int kind);
/* (cut3d3) ShadowMapWriteTexMtxPktMaybe_147e30 (override): the four rows (VU qw30-33) of the shadow map's
 * texture matrix that context ctx just built: the projected-texture draws (NRV_PROJ) of ctx read them in
 * place of the light rows until ctx writes its light packet again (the order VU memory sees) */
void nr_api3d_proj_rows(uint32_t ctx, const void *rows);
/* (cut3d3) census of the two emitters that had no native version: which = 0 an effect-model node
 * (EffModelDrawNodes_1a7b80), 1 a shadow-caster mesh (ModelEmitShadowCasterPacketsMaybe_14e780);
 * native = it became a record (else its VU1 program start stays in the chain: a missing draw) */
void nr_api3d_emit_note(int which, int native);
/* game side (the mesh emitters): 1 when record id carries typed material state (its packet is
 * then not CALLed) */
int nr_api3d_mat_typed(uint32_t id);

/* Renderer side (nr_scene.c).  nr_tc_apply: the rows registered for key into b (struct
 * nr_cblock, as nr_const_apply would have left it: rows, wr[], bones_hi, the program);
 * 0 = done, 1 = no builder registered key (or its rows are gone), -7 a row outside the
 * block and the bone rows.  nr_tc_shape: the first block of key as (row, n, byte offset of the
 * rows from key) for a note's copy of the packet; 0 when key is not one block.
 * nr_tc_put: n rows into b. */
struct nr_cblock;
int nr_tc_on(void);   /* 1: builders register their rows */
int nr_tc_apply(struct nr_cblock *b, uint32_t key);
int nr_tc_shape(uint32_t key, uint32_t *row, uint32_t *n, uint32_t *off);
int nr_tc_rows(uint32_t key, uint32_t *row, uint32_t *n, void *out, uint32_t cap);   /* (emurt) a key's registered rows */
int nr_tc_put(struct nr_cblock *b, uint32_t row, uint32_t n, const void *rows);
void nr_tc_stats(FILE *f);

/* ---- mesh identity from the builder (lane cut3d2) -------------------------
 * ModelMeshBuildUnpackPktMaybe_15b2a0 (override), per group packet it has written: pkt = the group's
 * packet (what ModelMesh*GetGroupPkts hands a draw), bones = the mesh carries bone references */
/* (emurt finisher scene r1) the mesh builder has prepared group grp of model resource obj (game addresses) for
 * drawing at game place `place` (bones: the resource has a skin table): the asset is parsed now (nr_mesh_built) */
void nr_api3d_mesh_group(uint32_t obj, uint32_t grp, uint32_t place, int bones);
/* (cut3d5) census only: every archive member lookup's name (overrides/src/main/file/ArchiveFindEntryByName_181e20.c) */
void nr_api3d_member(const char *name);

/* ---- typed shadow state (lane cut3d2) ------------------------------------
 * DrawPktBuildPlaneShadowMtx_147eb0 hands the two register packets of the shadow program as
 * state: ALPHA for the fans drawn with VU qw35 and with qw38 and the fans' colour (r g b a);
 * with = 0: the packet has none (a per-object plane packet: the pass's stay). */
void nr_api3d_shadow_regs(uint32_t ctx, int with, uint64_t alpha35, uint64_t alpha38, const uint32_t *rgba35, const uint32_t *rgba38);

/* ---- typed particles --------------------------------------------------
 * Game side (EffQuadDrawNodes_1a7890 override): begin, one add per particle with what the game
 * hands PrimBatchAddVertex_164130 (position, (scale x, scale y, angle), the two corners, the
 * two UV pairs (uA.x, uA.y, uB.x, uB.y), colour: 16 / 16 / 32 / 16 / 16 bytes), end with the
 * builders' packets (src as nr_model_record2: [0] draw context, [1] view packet, [2] light
 * packet, [3] object matrix packet, [4] the batch's info packet, [5] 0, [6] the material
 * packet).  Returns the record id for the order token, 0 = draw through the packets. */
void nr_api3d_part_begin(void);
void nr_api3d_part_add(const void *pos, const void *scl, const void *corners, const void *uv, const void *col);
uint32_t nr_api3d_part_end(const uint32_t *src);
/* the particle program's math (VuMicrocodeTableInit row 5: head 0x43F820, piece 0x43F9C0), the
 * same operations in the same order as nr_vux.c's translation: c = the constant block
 * (nr_qw[112]: qw8-15, 16, 24-28, 60-63), in = one particle (nr_qw[6]: position, scale / angle,
 * corner 0, corner 1, UVs, colour); out per corner: STQ, the XYZ words (12.4 x, y; z), the
 * colour (0..128), adc = the quad is not drawn (a corner outside the clip volume) */
typedef struct nr_api3d_pmtx { float scr[4][4], clp[4][4]; } nr_api3d_pmtx;
typedef struct nr_api3d_pquad { float st[4][3]; int32_t xyz[4][3]; int32_t rgba[4]; int adc; } nr_api3d_pquad;
void nr_api3d_part_mtx(const void *c, nr_api3d_pmtx *m);
void nr_api3d_part_quad(const void *c, const nr_api3d_pmtx *m, const void *in, nr_api3d_pquad *o);

#ifdef __cplusplus
}
#endif
#endif
