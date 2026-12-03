/* SPDX-License-Identifier: CC0-1.0 */
/* Native renderer, scene side (nr.h, docs/NATIVE-RENDER.md "Architecture").
 *
 * Records: one per natively drawn mesh, in a ring indexed by the record id the typed draw carries.  Written
 * on the EE thread (nr_model_record at draw-list time), read on the worker when the frame list reaches the
 * typed draw (nr_api3d_draw queues it): everything the EE writes before the draw is queued is visible to the
 * worker that executes it. */
#include "nr.h"
#include "nr_mesh.h"
#include "nr_vu1.h"
#include "nr_const.h"
#include "nr_meshvs.h"  /* the mesh vertex stage on the CPU */
#include "nr_shvol.h"   /* shadow volumes */
#include "nr_strand.h"  /* line strands */
#include "nr_comp.h"
#include "nr_interp.h"   /* interpolated presentation (docs/NATIVE-RENDER.md) */
#include "nr_imm.h"   /* (emurt gsin) immediate draws */
#include "nr_mem.h"     /* walkers' readable memory, poison mode */
#include "../../../include/port/rg_fl.h"   /* (emurt) rg_fl_sub_end; rg_native_render has no include/ on its path */
#include "nr_api3d.h"   /* (cut3d) the 3D half of the API cut: census counters, typed draws */
#include "nr_api.h"     /* (cut3d2) nr_api_item: the typed GS state of a material (lane apicut3's nr_state) */
#include "nr_cmd.h"     /* the frame list's record kinds (E2) */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "gs.h"
#ifdef RG_HAVE_GPU
#include "gpu.h"
#if defined(RG_NATIVE_ONLY) && RG_NATIVE_ONLY
/* native-only (docs/NATIVE-RENDER.md "Checkpoint 10"): the native worker, no GS draw path: generated primitives
 * go to gpu_nr_im_submit */
#include "nr_gs.h"
#define gs_draw_kick(gs, v, nv, type) ((void)(gs), (void)(v), (void)(nv), (void)(type))
#define NR_ONLY 1
#else
#define NR_ONLY 0
#endif
#endif
#ifndef NR_ONLY
#define NR_ONLY 0
#endif
#include "nr_texstore.h"   /* nr_readback (gsm stage C) */
#include "nr_draw.h"   /* (emurt ts) E1: the typed draw state the records read and write (no register block) */

/* ---- mode ----------------------------------------------------------------- */
static int g_mode = -1;
int nr_mode(void)
{
    if (g_mode < 0) {
        const char *e = getenv("RG_RENDER");
        /* native is the default since 2026-10-18 (docs/NATIVE-RENDER.md "RG_RENDER=native
         * as the default"); emu = the emulated VIF/VU1 path, the verification oracle */
        g_mode = (e && !strcmp(e, "emu")) ? NR_EMU : NR_NATIVE;   /* (emurt) "verify" is gone (it ran as native) */
    }
    return g_mode;
}
#if NR_ONLY
static int active(void) { return nr_mode() == NR_NATIVE; }
#else
#include "nr_oracle_gs.h"
/* (lane orc) the oracle twin's records feed its GS-model adapter in both modes */
static int active(void) { return nr_mode() == NR_NATIVE || nr_orc_on(); }
#endif
#ifdef RG_HAVE_GPU
/* mesh pre-warm (nr_model_record, docs/NATIVE-RENDER.md "Pre-warm"); RG_NR_PREWARM=0: off */
static gpu_renderer *g_store_gr;
static uint32_t g_prewarm_hi;
static int prewarm_on(void)
{
    static int on = -1;
    if (on < 0) { const char *e = getenv("RG_NR_PREWARM"); on = !(e && e[0] == '0'); }
    return on && nr_mode() == NR_NATIVE;
}
#endif

/* ---- records ---------------------------------------------------------------- */
#define NR_RECS 4096u
typedef struct nr_rec {
    uint32_t id;
    int variant;
    const nr_mesh *mesh;
    int filled;              /* constants present (from the game's builders) */
    nr_qw c[NRQ_CONST_N];    /* the constant block as drawn with (nr_vu1.h row layout) */
    nr_qw bones[NR_BONE_ROWS];   /* VU1 qwords NR_BONE_ROW0.. (688..943, nr_const.h) */
    uint32_t bones_hi;       /* bone rows the game's skin packet wrote */
    uint32_t src[8];         /* the builders' packets the constants came from (diagnostics; [7] material key) */
    uint32_t cam;            /* the camera matrix packet used */
    uint32_t frame;          /* nr_frame_begin count at record time */
    int has_box;             /* box: GS window rectangle (pixels) the mesh can touch (coherence) */
    float box[4];
    /* Z-scale meshes: the screen-vector min / max the output piece would merge
     * into VU qw98/99 (computed at record time, bbox_compute) */
    int has_bb;
    nr_qw bb_lo, bb_hi;
    float lxs;               /* nr_set_frame_xscale at record time (line strands on a wide frame) */
    /* (cut3d) a typed particle draw: no mesh; pin = the particles (6 qwords
     * each, owned by the slot), read by the EE only (the worker gets a copy in its queue) */
    int part;
    nr_qw *pin;
    uint32_t pin_n, pin_cap;
    /* (cut3d2) a shadow volume's two state packets as typed state: the vertex colour and the blend of each */
    struct { uint8_t valid, rgba[2][4]; nr_blend blend[2]; } sh;
    /* (cut3d2) the material's GS state as typed items, in the order its packet
     * wrote them (nr_api.h; the worker sets it before the draw; 0 = the packet was sent) */
    uint32_t mst_n;
    nr_api_item mst[10];
    int xrows;               /* (cut3d4) per-node rows applied (nr_api3d_row_next: an effect-model node) */
} nr_rec;
static nr_rec *g_rec;
static float g_frame_xs = 1.0f;   /* EE: nr_set_frame_xscale */
void nr_set_frame_xscale(float xs) { g_frame_xs = xs > 0.0f && xs < 1.0f ? xs : 1.0f; }
static uint32_t g_next = 1;
static int g_attached;       /* the GS handler is in place (nr_runtime_attach_gpu) */

static struct {
    uint64_t meshes, recorded, fallback_variant, fallback_mesh, fallback_off, fallback_const;
    uint64_t drawn, not_filled, stale_gs, gpu_fail;
} g_st;

static nr_rec *rec_of(uint32_t id) { return &g_rec[id % NR_RECS]; }
static struct { uint64_t recs, same_mesh, same_mat, same_const, clip; } g_runs;   /* (cut3d2 census, worker) */
static struct {
    uint64_t queued, fallback;
    uint64_t part_recs, part_refused, part_in, part_stale, part_quads, part_adc, part_regs;   /* typed particles */
} g_a3;   /* (cut3d) typed draws, nr_api3d.h */

/* ---- constants from the game's builders (nr_const.h) ---------------------
 * The record's constant block is filled at record time from what the game's builders handed over (camera view,
 * camera matrix, lights, object matrix + the object program, model info, skin matrices, material).  (emufinal
 * finisher mesh r4) RG_NR_CONST (check: compare with VU memory at the marker; tap: VU memory as the constants)
 * and the VIF1 tap are deleted. */
/* typed 3D draws (nr_api3d.h): NR_API3D_TOP in a native-only build's native mode with the
 * frame walker, else 0 (no typed 3D draws).  (emufinal mesh) there is no level switch. */
int nr_api3d_level(void)
{
    static int lv = -1;
    if (lv < 0) lv = (NR_ONLY && nr_mode() == NR_NATIVE && nr_fx_on()) ? NR_API3D_TOP : 0;
    return lv;
}

/* Constants the renderer keeps across draws and frames (emurt lane scene, docs/NATIVE-RENDER.md "Constants from
 * the game"): every constant builder (camera matrix DrawPktBuildCameraMatrix_1486c0, view CameraWriteViewPacket_148740,
 * lights LightStateWritePacket_1484a0, plane shadow DrawPktBuildPlaneShadowMtx_147eb0) hands its rows to the registry
 * (nr_api3d_rows) and then names them for its draw context (nr_note_*).  A note keeps a COPY OF THOSE ROWS (row number,
 * count, values); nothing is read back from the game's memory, so a key whose memory the game reuses later cannot
 * reach a draw (the 1025b shop-close crash was a re-read of reused memory).
 * 1. The camera / light / plane rows a draw context named last (draws whose request does not carry their own).
 * 2. A draw REQUEST's light / view key (the light record's "emitted" mark LightStateGetPacket_1428f0, the context's
 *    +0x36B0 "view built this frame" mark) is looked up among the rows noted for that context under that key; a key
 *    the table does not know uses the rows registered under it if any ("in place"), else (lights) the context's
 *    last light rows.
 * 3. lstate (the shadow volumes' light region) is applied when built. */
#define NR_NOTE_MAX 1024   /* bytes: camera 80, light / plane rows a few hundred */
typedef struct {
    uint32_t ctx, pkt, bytes, frame;
    uint32_t typed, trow, tn;   /* the builder's rows: tn rows for constant row trow, values in copy */
    uint8_t copy[NR_NOTE_MAX];
} nr_note;
static nr_note g_cam[16], g_light[16], g_plane[16];
#define NR_LPK 256   /* light / view packets by address: a frame writes a few per context */
typedef struct { nr_note e[NR_LPK]; uint32_t next; } nr_ptab;
static nr_ptab g_lpk, g_vpk;
static struct {
    uint64_t notes, uncopyable, used_cam, used_light, req_light, req_unknown, req_inplace;
    uint64_t used_view, req_view, view_unknown, view_inplace, view_bad;
} g_nst;
static uint32_t g_frame_no;   /* EE: frames begun (DrawListFrameBegin_1425d0) */
/* (cut3d2) typed constants (nr_api3d.h).  g_tcu: the pass in progress applies
 * the builders' rows (nr_tc_apply / a note's typed copy); the interpreter (nr_const_apply) is the
 * fallback for a key no builder registered, counted by kind (0 camera, 1 view, 2 light, 3 object
 * matrix, 4 model info, 5 skin, 6 material, 7 the shadow light region).  RG_NR_C3DCHECK=1: every
 * block is also built by the interpreter and compared. */
static int g_tcu;
static struct {
    uint64_t typed[8], interp[8], chk, chk_diff, chk_lst, chk_lst_diff;
    uint64_t sh_typed, sh_parsed;
    uint64_t mst_rec, mst_none, mst_applied, mst_writes;   /* typed material state: records with / without, worker applies */
} g_tcn;
static int tc_level(void);
/* (cut3d3) level 9: the builders' packets are emptied once their rows are registered (nr_api3d_pkt_done);
 * nothing may interpret a packet then */
static struct { uint64_t done[2], not_ret, refused; } g_l9;
static int l9(void) { return nr_api3d_level(); }
void nr_api3d_pkt_done(uint32_t pkt, int kind)
{
    /* kind 1: the material packet its builder has just written (through the checked translation, nr_mem.h): emptied in
     * game memory as before; kind 0: a constant packet whose rows are registered: an empty list at its place, so a
     * nested list naming it runs nothing (port/rg_fl.h) */
    uint8_t *w;
    if (!pkt || !l9() || !active()) return;
    if (kind == 1) {
        w = (uint8_t *)nr_game_ptr(pkt, 0x80u);
        if (!w) { g_l9.not_ret++; return; }
        memset(w, 0, 0x80);
        g_l9.done[1]++;
        return;
    }
    rg_fl_sub_end((void *)(uintptr_t)pkt, 0);
    g_l9.done[0]++;
}
static int const_pkt(nr_cblock *b, uint32_t pkt, int kind)
{
    if (g_tcu) {
        int e = nr_tc_apply(b, pkt);
        if (e <= 0) { g_tcn.typed[kind]++; return e; }
        g_tcn.interp[kind]++;
        if (g_tcn.interp[kind] <= 4 && getenv("RG_NR_DEBUG"))
            fprintf(stderr, "nr: typed constants: kind %d packet %08X not registered by a builder (interpreted)\n", kind, pkt);
    }
    g_l9.refused++;
    return -1;
}
/* the rows the builder registered under key pkt, into a note (0 rows: not a builder's key: dropped) */
static void note_rows(nr_note *n, uint32_t pkt)
{
    n->typed = nr_tc_rows(pkt, &n->trow, &n->tn, n->copy, NR_NOTE_MAX);
    n->bytes = n->typed ? n->tn * 16u : 0;
    n->pkt = n->typed ? pkt : 0;
}
static void note_put(nr_note *t, uint32_t ctx, uint32_t pkt)
{
    int i, free_i = -1;
    for (i = 0; i < 16; i++) {
        if (t[i].ctx == ctx) break;
        if (!t[i].ctx && free_i < 0) free_i = i;
    }
    if (i == 16) i = free_i >= 0 ? free_i : (int)(ctx >> 4) & 15;
    t[i].ctx = ctx;
    t[i].frame = g_frame_no;
    g_nst.notes++;
    note_rows(&t[i], pkt);
    if (!t[i].typed) g_nst.uncopyable++;   /* no rows registered: dropped (its draws count as no camera / light) */
}
/* a light / view key named for ctx (the newest at a key wins) */
static void ptab_put(nr_ptab *t, uint32_t ctx, uint32_t pkt)
{
    uint32_t i, k = NR_LPK;
    nr_note *n;
    for (i = 0; i < NR_LPK; i++) if (t->e[i].pkt == pkt) { k = i; break; }
    if (k == NR_LPK) { k = t->next; t->next = (t->next + 1) % NR_LPK; }
    n = &t->e[k];
    n->ctx = ctx;
    n->frame = g_frame_no;
    note_rows(n, pkt);
}
static const nr_note *ptab_of(const nr_ptab *t, uint32_t ctx, uint32_t pkt)
{
    uint32_t i;
    for (i = 0; i < NR_LPK; i++)
        if (t->e[i].pkt == pkt) return t->e[i].ctx == ctx ? &t->e[i] : NULL;
    return NULL;
}
static void lpk_put(uint32_t ctx, uint32_t pkt) { ptab_put(&g_lpk, ctx, pkt); }
static const nr_note *lpk_of(uint32_t ctx, uint32_t pkt) { return ptab_of(&g_lpk, ctx, pkt); }
static const nr_note *note_of(const nr_note *t, uint32_t ctx)
{
    int i;
    for (i = 0; i < 16; i++) if (t[i].ctx == ctx && t[i].pkt) return &t[i];
    return NULL;
}
/* apply a note's rows to b */
static int note_apply(nr_cblock *b, const nr_note *n, uint64_t *used, int kind)
{
    (*used)++;
    if (!g_tcu || !n->typed) {
        if (g_tcu) g_tcn.interp[kind]++;
        g_l9.refused++;
        return -1;
    }
    g_tcn.typed[kind]++;
    return nr_tc_put(b, n->trow, n->tn, n->copy);
}

/* camera matrix packet (qw 24-28): DrawPktBuildCameraMatrix_1486c0 override */
void nr_note_cammtx(uint32_t ctx, uint32_t pkt)
{
    uint64_t t0;
    if (!active()) return;
    t0 = c3_begin();
    note_put(g_cam, ctx, pkt);
    c3_end(C3_EE_NOTE, t0);
}
static uint32_t cam_of(uint32_t ctx)
{
    const nr_note *n = note_of(g_cam, ctx);
    return n ? n->pkt : 0;
}
/* The light region (qw 30-51) as uploads accumulate in VU memory: every
 * light and plane-shadow packet a context builds, applied in build order (the
 * order DrawListBeginPlaneShadowPass / DrawListAddPlaneShadowMtxPkt_147ae0
 * emit them).  The shadow volumes read qw30-40 from it: the per-object plane
 * packets rewrite 30-34 only and leave the pass's register packets at 35-40.
 * Applied when built, so it never re-reads game memory either. */
static struct { uint32_t ctx; nr_cblock *b; } g_lst[8];
static void lstate_apply(uint32_t ctx, uint32_t pkt)
{
    int i, free_i = -1;
    for (i = 0; i < 8; i++) {
        if (g_lst[i].ctx == ctx) break;
        if (!g_lst[i].ctx && free_i < 0) free_i = i;
    }
    if (i == 8) {
        i = free_i >= 0 ? free_i : (int)(ctx >> 4) & 7;
        g_lst[i].ctx = ctx;
        if (!g_lst[i].b) g_lst[i].b = (nr_cblock *)calloc(1, sizeof(nr_cblock));
        else memset(g_lst[i].b, 0, sizeof(nr_cblock));
    }
    if (g_lst[i].b) {
        int save = g_tcu;
        g_tcu = tc_level();
        const_pkt(g_lst[i].b, pkt, 7);
        g_tcu = save;
    }
}
/* (cut3d2) the shadow program's register packets as state, per draw context:
 * what the plane-shadow builder last handed over (nr_api3d_shadow_regs); a packet without them
 * leaves the pass's (as VU rows 35-40 stay) */
static struct { uint32_t ctx; uint8_t valid, rgba[2][4]; nr_blend blend[2]; } g_shst[8];
/* a blend word of the game's shadow packet, decoded (the data boundary) */
static nr_blend shadow_blend_of(uint64_t w)
{
    nr_draw_state t;
    nr_draw_reset(&t);
    (void)nr_draw_from_game_word(&t, NR_GW_BLEND, w);
    return t.c[0].blend;
}
void nr_api3d_shadow_regs(uint32_t ctx, int with, uint64_t alpha35, uint64_t alpha38, const uint32_t *rgba35, const uint32_t *rgba38)
{
    int i, k, free_i = -1;
    if (!nr_tc_on() || !with) return;
    for (i = 0; i < 8; i++) {
        if (g_shst[i].ctx == ctx) break;
        if (!g_shst[i].ctx && free_i < 0) free_i = i;
    }
    if (i == 8) i = free_i >= 0 ? free_i : (int)(ctx >> 4) & 7;
    g_shst[i].ctx = ctx;
    g_shst[i].valid = 1;
    g_shst[i].blend[0] = shadow_blend_of(alpha35);
    g_shst[i].blend[1] = shadow_blend_of(alpha38);
    for (k = 0; k < 4; k++) {
        g_shst[i].rgba[0][k] = (uint8_t)rgba35[k];
        g_shst[i].rgba[1][k] = (uint8_t)rgba38[k];
    }
}
static const nr_cblock *lstate_of(uint32_t ctx)
{
    int i;
    for (i = 0; i < 8; i++) if (g_lst[i].ctx == ctx) return g_lst[i].b;
    return NULL;
}

/* the light packet (qw 30-51) most recently written per draw context
 * (LightStateWritePacket_1484a0 override): for draws whose request carries
 * no light packet (the lights then stay what was uploaded last) */
static void proj_clear(uint32_t ctx);
void nr_note_light(uint32_t ctx, uint32_t pkt)
{
    uint64_t t0;
    if (!active()) return;
    t0 = c3_begin();
    proj_clear(ctx);   /* (cut3d3) rows 30-33 are the lights' again */
    lstate_apply(ctx, pkt);
    note_put(g_light, ctx, pkt);
    lpk_put(ctx, pkt);
    c3_end(C3_EE_NOTE, t0);
}
static const nr_note *light_of(uint32_t ctx) { return note_of(g_light, ctx); }
/* the plane-shadow packet (qw 30-40) most recently built per draw context
 * (DrawPktBuildPlaneShadowMtx_147eb0 override): the "lights" of the shadow
 * volumes (DrawListBeginPlaneShadowPass emits it before the pass's models);
 * only a cache key here (the region itself comes from lstate_of) */
void nr_note_plane(uint32_t ctx, uint32_t pkt)
{
    uint64_t t0;
    if (!active()) return;
    t0 = c3_begin();
    lstate_apply(ctx, pkt);
    note_put(g_plane, ctx, pkt);
    c3_end(C3_EE_NOTE, t0);
}
static uint32_t plane_of(uint32_t ctx)
{
    const nr_note *n = note_of(g_plane, ctx);
    return n ? n->pkt : 0;
}
/* the camera view packet (qw 0-19) ctx wrote at pkt (CameraWriteViewPacket_148740 override):
 * the copy a request naming pkt applies (item 4 above) */
void nr_note_view(uint32_t ctx, uint32_t pkt)
{
    uint64_t t0;
    if (!active()) return;
    t0 = c3_begin();
    ptab_put(&g_vpk, ctx, pkt);
    c3_end(C3_EE_NOTE, t0);
}

/* How a draw request's view (kind 0) / light (kind 1) key is applied: the rows noted under that key for ctx (*n);
 * else, when the builder registered rows under the key, in place (returns 1, *n NULL); else a light falls back to
 * the context's last light rows (*n) and a view to nothing (*n NULL, returns 0). */
static int req_resolve(int kind, uint32_t ctx, uint32_t pkt, const nr_note **n)
{
    uint32_t row, cnt, off;
    *n = ptab_of(kind ? &g_lpk : &g_vpk, ctx, pkt);
    if (*n) return 0;
    if (nr_tc_shape(pkt, &row, &cnt, &off)) return 1;
    *n = kind ? light_of(ctx) : NULL;
    return 0;
}

static struct {
    uint64_t models, model_fail[12], mat_fail[12], no_cam, no_view, no_light, light_noted;
} g_cst;
static nr_cblock g_base;          /* the last model item's block (meshes of one item share it) */
static uint32_t g_base_key[6];
static int g_base_err = 1;
static nr_cblock g_blk;
static int g_base_shi = -1;      /* (cut3d2) g_shst slot the base block's shadow state came from, -1 none */
#if NR_ONLY
static int tc_level(void) { return nr_api3d_level(); }
#else
/* (lane orc) the oracle twin: the builders' typed rows make the record's constant block (its adapter writes them into
 * VU1 memory); no packet is interpreted (there are none) */
static int tc_level(void) { return nr_orc_on() ? NR_API3D_TOP : nr_api3d_level(); }
#endif
static int g_rec_tme = -1;
static void mgc_frame(void);   /* (cut3d3) deferred free of replaced meshes */
void nr_frame_begin(uint32_t ctx)
{
    (void)ctx;
    g_frame_no++;
    mgc_frame();
    nr_c3_frame(g_frame_no);   /* (cut3d census: the per-frame snapshot of RG_NR_C3DPROF_TAIL) */
    nr_game_mem_frame();   /* walkers' readable-region cache (nr_mem.h) */
    {
        /* the game heap never moves or shrinks: readable without region queries */
        extern void *rg_crt0_end_of_heap(void);
        extern uint32_t rg_crt0_heap_size(void);
        static int heap_noted;
        uint8_t *e = (uint8_t *)rg_crt0_end_of_heap();
        if (!heap_noted && e) {
            heap_noted = 1;
            nr_game_mem_stable((uintptr_t)e - rg_crt0_heap_size(), (uintptr_t)e);
        }
    }
    nr_ip_frame_begin(g_frame_no);   /* interpolated presentation: a log boundary (when on) */
#ifdef RG_HAVE_GPU   /* no GPU backend (Linux, docs/LINUX.md): no filter log */
    gpu_nr_filtlog_frame(g_frame_no);
#endif
}
uint32_t nr_frame_no(void) { return g_frame_no; }
/* ray tracing (docs/RAYTRACING.md "Light model", RT2): the key light of the drawn map areas'
 * light sets, handed over by MapAreasDrawLit_1e1830 (override) for each area it draws, before
 * the area's draws.  set = the light set (+0x30 four direction rows, +0x70 four colours, +0x180
 * the ambient; LightStateWritePacket_1484a0 transposes the directions into VU qw30-32).  The
 * first area of a frame wins (the area the frame starts with); light 0 is the sun
 * (TimeOfDayBlendLightSet_18cb10 writes it), unless it is much weaker than another light (an
 * interior's lamps): then the strongest.  Read only; nothing goes back to game memory. */
static float g_rt_area[3][4];
static uint32_t g_rt_area_frame;
void nr_rt_area_light(int32_t area, const float *set)
{
    int i, k, best = 0;
    float lum[4], lmax = 0.0f;
    if (!set || (area != 0 && g_rt_area_frame == g_frame_no)) return;
    for (i = 0; i < 4; i++) {
        const float *c = set + 28 + 4 * i, *d = set + 12 + 4 * i;
        float dl = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
        lum[i] = dl > 1e-6f ? 0.299f * c[0] + 0.587f * c[1] + 0.114f * c[2] : 0.0f;
        if (lum[i] > lmax) { lmax = lum[i]; best = i; }
    }
    if (lum[0] >= 0.5f * lmax) best = 0;
    for (k = 0; k < 3; k++) {
        g_rt_area[0][k] = set[12 + 4 * best + k];
        g_rt_area[1][k] = set[28 + 4 * best + k];
        g_rt_area[2][k] = set[96 + k];
    }
    g_rt_area[0][3] = (float)best;
    g_rt_area[1][3] = lmax;
    g_rt_area[2][3] = 0.0f;
    g_rt_area_frame = g_frame_no;
}
   /* record2: the material's PRMODE TME bit (qw87.x bit 4), -1 unknown */
static int g_dbg_info;

static int err_slot(int e) { return e < 0 && e > -11 ? -e : 11; }
/* (emufinal finisher mesh r3) the two failures typed constants report (nr_tc_apply / const_pkt) */
static const char *const_fail_name(int k)
{
    return k == 1 ? "no builder rows (refused)" : k == 7 ? "row outside the block and bone rows" : "?";
}

/* src: [0] draw context, [1] camera view packet, [2] light packet, [3] object
 * matrix packet (item +0x14), [4] model info packet (+0x18), [5] skin packet
 * (+0x1C), [6] the mesh's texture/material packet (DrawListWriteTexEnvPacket) */
static int game_constants(const uint32_t *src, int variant, nr_cblock **out)
{
    uint32_t key[6];
    int e;
    const nr_note *lt = NULL, *vt;
    g_tcu = tc_level();   /* (cut3d2) typed constants */
    if (src[2]) {
        key[2] = 0;
        /* the request's light packet: the copy written there for this context (see g_lpk) */
        g_nst.req_light++;
        lt = lpk_of(src[0], src[2]);
        if (!lt) {
            g_nst.req_unknown++;
            /* not a light key the builder named for this context (named before the renderer attached, or
             * the table recycled it): rows registered under it are used in place; else the context's last
             * light rows */
            if (req_resolve(1, src[0], src[2], &lt)) { g_nst.req_inplace++; key[2] = src[2]; lt = NULL; }
        }
        if (lt) key[2] = lt->pkt;
    } else {
        lt = light_of(src[0]);
        key[2] = lt ? lt->pkt : 0;
    }
    key[0] = cam_of(src[0]);
    key[1] = src[1]; key[3] = src[3];
    vt = NULL;
    if (src[1]) {
        /* the request's view packet: the copy written there for this context (item 4) */
        g_nst.req_view++;
        if (!req_resolve(0, src[0], src[1], &vt) && !vt) {
            g_nst.view_bad++;
            key[1] = 0;                 /* neither noted nor a self-contained block: no view */
        } else if (!vt) g_nst.view_inplace++;
        if (!vt) g_nst.view_unknown++;
    }
    if (variant & NRV_SHADOW) {
        uint32_t pl = plane_of(src[0]);
        if (pl) key[2] = pl;   /* (cache key; the region itself comes from lstate_of below) */
    } key[4] = src[4]; key[5] = src[5];
    if (memcmp(key, g_base_key, sizeof key) != 0 || g_base_err > 0) {
        uint64_t tb0 = c3_begin();
        c3_cnt(C3X_CONST_BASE, 1);
        memcpy(g_base_key, key, sizeof key);
        memset(&g_base, 0, sizeof g_base);
        g_cst.models++;
        g_base_err = 0;
        if (!key[0]) { g_cst.no_cam++; g_base_err = 1; }
        else if (!key[1]) { g_cst.no_view++; g_base_err = 1; }
        else if (!key[2]) { g_cst.no_light++; g_base_err = 1; }
        else {
            int k;
            /* DMA order: camera matrix, view, lights, then the item's packets
             * (the object matrix's MSCAL 0 reads camera and lights) */
            for (k = 0; k < 6 && !g_base_err; k++) {
                if (k == 5 && !key[5]) break;
                if (k == 2 && (variant & NRV_SHADOW)) {
                    const nr_cblock *ls = lstate_of(src[0]);
                    if (!ls) { g_cst.no_light++; g_base_err = 1; break; }
                    memcpy(&g_base.c[30], &ls->c[30], 22 * sizeof(nr_qw));
                    {
                        int q;
                        g_base_shi = -1;
                        for (q = 0; q < 8; q++) if (g_shst[q].ctx == src[0] && g_shst[q].valid) g_base_shi = q;
                    }
                    continue;
                }
                if (k == 0) e = note_apply(&g_base, note_of(g_cam, src[0]), &g_nst.used_cam, 0);
                else if (k == 2 && lt) e = note_apply(&g_base, lt, &g_nst.used_light, 2);
                else if (k == 1 && vt) e = note_apply(&g_base, vt, &g_nst.used_view, 1);
                else e = const_pkt(&g_base, key[k], k);
                if (e) { g_cst.model_fail[err_slot(e)]++; g_base_err = -1 - k; }
            }
        }
        if (g_base_err > 0) g_base_err = -1;
        if (g_base_err == 0) g_base_err = 0;
        c3_end(C3_EE_CONSTBASE, tb0);
    }
    if (g_base_err) return -1;
    memcpy(&g_blk, &g_base, sizeof g_blk);
    c3_cnt(C3X_CONST_BYTES, sizeof g_blk);
    if (src[6]) {
        uint64_t tm0 = c3_begin();
        e = const_pkt(&g_blk, src[6], 6);
        c3_end(C3_EE_CONSTMAT, tm0);
        if (e) { g_cst.mat_fail[err_slot(e)]++; return -1; }
    }
    *out = &g_blk;
    return 0;
}

/* RG_NR_CENSUS=1: the material keys (emurt scene R4: row, lod, k4, k5 = nr_variant_key) of every mesh draw, with
 * how many were recorded natively; printed by nr_runtime_stats (coverage census, docs "Coverage") */
#define NR_CEN 256
static struct { uint32_t key; uint64_t n, native; int variant; } g_cen[NR_CEN];
static int g_cen_on = -1, g_cen_n;
static void census_note(const uint32_t *src, int variant, int native)
{
    int i;
    if (g_cen_on < 0) { const char *e = getenv("RG_NR_CENSUS"); g_cen_on = e && atoi(e) != 0; }
    if (!g_cen_on || !src || !src[7]) return;
    for (i = 0; i < g_cen_n; i++)
        if (g_cen[i].key == src[7]) break;
    if (i == g_cen_n) {
        if (g_cen_n == NR_CEN) return;
        g_cen[i].key = src[7];
        g_cen[i].variant = variant;
        g_cen_n++;
    }
    g_cen[i].n++;
    if (native) g_cen[i].native++;
}

/* screen rectangle of a rigid mesh: the 8 corners of its raw position
 * bounds through qw68-71 (none when a corner is at or behind w = 0) */
static int rigid_box(const nr_mesh *m, const nr_qw *c, float box[4])
{
    const float *ps = c[NRQ_POSSCALE].f;
    int k, j;
    box[0] = box[1] = 1e30f; box[2] = box[3] = -1e30f;
    for (k = 0; k < 8; k++) {
        float p[3], cl[4], q;
        for (j = 0; j < 3; j++) p[j] = m->bbox[(k >> j & 1) ? 3 + j : j] * (1.0f / 32768.0f) * ps[j];
        for (j = 0; j < 4; j++)
            cl[j] = c[NRQ_SCREEN].f[j] * p[0] + c[NRQ_SCREEN + 1].f[j] * p[1] + c[NRQ_SCREEN + 2].f[j] * p[2] + c[NRQ_SCREEN + 3].f[j];
        if (!(cl[3] > 1e-6f)) return 0;
        q = 1.0f / cl[3];
        if (cl[0] * q < box[0]) box[0] = cl[0] * q;
        if (cl[0] * q > box[2]) box[2] = cl[0] * q;
        if (cl[1] * q < box[1]) box[1] = cl[1] * q;
        if (cl[1] * q > box[3]) box[3] = cl[1] * q;
    }
    return 1;
}

static void clip_note(nr_rec *r, uint32_t ctx);
static void clip_note_emu(int variant, uint32_t ctx);
/* A textured mesh with a batch that unpacks no UVs (the VU program reads whatever an earlier
 * batch left in VU memory there: not reproducible) is drawn natively with UV 0 (one mesh on
 * the route, 5,149 draws to field 23,260; frames identical with and without it at 28 fields
 * of 19,100-23,250).  RG_NR_MISSUV=0: it stays on the VU program. */
static int miss_uv_ok(void)
{
    static int k = -1;
    if (k < 0) { const char *e = getenv("RG_NR_MISSUV"); k = !(e && e[0] == '0'); }
    return k;
}
/* (emurt lnrm) a mesh some part of which has no normal array draws the geometric normals nr_mesh.c baked into those
 * vertices (docs/NATIVE-RENDER.md "Normals of meshes without a normal array"); nothing is done per draw. */
/* (gfxquick) $RG_NR_DEBUG read once (it was a getenv per shadow record) */
static int nr_dbg_env(void)
{
    static int k = -1;
    if (k < 0) k = getenv("RG_NR_DEBUG") != NULL;
    return k;
}
/* (cut3d2) the request's material state onto the record, typed */
static void mat_state_note(nr_rec *r, uint32_t mat)
{
    uint64_t pr[10][2];
    int n, q;
    r->mst_n = 0;
    if (!nr_api3d_level() || !mat) return;
    n = nr_tc_mat_state(mat, pr, 10);
    if (n <= 0) { g_tcn.mst_none++; return; }
    for (q = 0; q < n; q++) nr_api_item_from_game((uint32_t)pr[q][1], pr[q][0], &r->mst[q]);
    r->mst_n = (uint32_t)n;
    g_tcn.mst_rec++;
}
int nr_api3d_mat_typed(uint32_t id)
{
    return g_rec && id && rec_of(id)->id == id && rec_of(id)->mst_n > 0;
}
/* (cut3d3) the shadow map's texture matrix per draw context (nr_api3d.h nr_api3d_proj_rows) */
static struct { uint32_t ctx; int valid; nr_qw q[4]; } g_proj[8];
static uint64_t g_proj_used, g_proj_none;
static int proj_slot(uint32_t ctx, int make)
{
    int i, free_i = -1;
    for (i = 0; i < 8; i++) {
        if (g_proj[i].ctx == ctx) return i;
        if (!g_proj[i].ctx && free_i < 0) free_i = i;
    }
    if (!make) return -1;
    i = free_i >= 0 ? free_i : (int)(ctx >> 4) & 7;
    g_proj[i].ctx = ctx;
    g_proj[i].valid = 0;
    return i;
}
static void proj_clear(uint32_t ctx) { int pi = proj_slot(ctx, 0); if (pi >= 0) g_proj[pi].valid = 0; }
void nr_api3d_proj_rows(uint32_t ctx, const void *rows)
{
    int i;
    if (!active() || !rows) return;
    i = proj_slot(ctx, 1);
    memcpy(g_proj[i].q, rows, sizeof g_proj[i].q);
    g_proj[i].valid = 1;
}
/* (cut3d3) census of the effect-model / shadow-caster emitters (nr_api3d.h) */
static uint64_t g_emit[2][2];
void nr_api3d_emit_note(int which, int native) { g_emit[which & 1][native ? 1 : 0]++; }
/* (cut3d3) rows the next request overrides (nr_api3d.h nr_api3d_row_next) */
static struct { int row; nr_qw q; } g_xrow[4];
static int g_xrow_n;
static uint64_t g_xrow_used;
void nr_api3d_row_next(int row, const void *q)
{
    if (g_xrow_n >= 4 || row < 0 || row >= NRQ_CONST_N || !q) return;
    g_xrow[g_xrow_n].row = row;
    memcpy(&g_xrow[g_xrow_n].q, q, 16);
    g_xrow_n++;
}
/* (cut3d4) RG_NR_EFFMODEL=0: the effect-model emitter's nodes (the requests with per-node rows) are
 * left to VU1 -- the A/B of their native draw: in the oracle twin the VU1 program draws them, in
 * the native-only exe they are not drawn (the picture without the draw, for a pixel mask) */
static int effmodel_on(void)
{
    static int k = -1;
    if (k < 0) { const char *e = getenv("RG_NR_EFFMODEL"); k = !(e && e[0] == '0'); }
    return k;
}
uint32_t nr_model_record2(uint32_t mesh_pkt, int variant, const uint32_t *src)
{
    nr_cblock *b = NULL;
    uint32_t id;
    int nx = g_xrow_n;
    g_xrow_n = 0;
    uint64_t t0, tr0 = c3_begin();   /* (cut3d census, RG_NR_C3DPROF) */
    c3_cnt(C3X_REQ, 1);
    if (!active() || !g_attached) { g_st.fallback_off++; return 0; }
    if (nx && !effmodel_on()) { g_st.meshes++; g_st.fallback_variant++; return 0; }   /* (cut3d4) */
    if (variant >= 0) {
        int ce;
        t0 = c3_begin();
        ce = game_constants(src, variant, &b);
        c3_end(C3_EE_CONST, t0);
        if (ce != 0) {
            g_st.meshes++;
            g_st.fallback_const++;
            census_note(src, variant, 0);
            clip_note_emu(variant, src[0]);
            c3_end(C3_EE_REC, tr0);
            return 0;
        }
    }
    g_rec_tme = b ? (int)((b->c[NRQ_MAT].u[0] >> 4) & 1) : -1;
    id = nr_model_record(mesh_pkt, variant);
    g_rec_tme = -1;
    census_note(src, variant, id != 0);
    if (id && b) {
        nr_rec *r = rec_of(id);
        t0 = c3_begin();
        c3_cnt(C3X_CONST_BYTES, sizeof r->c + sizeof r->bones);
        memcpy(r->c, b->c, sizeof r->c);
        r->xrows = nx;
        while (nx > 0) { nx--; r->c[g_xrow[nx].row] = g_xrow[nx].q; g_xrow_used++; }   /* (cut3d3) per-node rows */
        /* (emurt lnrm) a lit / environment-mapped draw of a mesh whose normals are all geometric (nr_mesh.h nrm_baked):
         * the one constant NR_BAKED_NRM_SCALE gives them the length of the look the user approved */
        if (r->mesh && r->mesh->nrm_baked && (r->variant & (NRV_ENVMAP | NRV_LIGHT)) && !(r->variant & (NRV_SHADOW | NRV_LINES))) {
            int k;
            for (k = 0; k < 3; k++) r->c[NRQ_NRMSCALE].f[k] *= NR_BAKED_NRM_SCALE;
        }
        if (r->variant & NRV_PROJ) {
            /* (cut3d3) rows 30-33 as VU memory has them at this draw: the texture matrix when the context
             * built one after its last light packet, else the light rows the block already holds */
            int pi = proj_slot(src[0], 0);
            if (pi >= 0 && g_proj[pi].valid) { memcpy(&r->c[30], g_proj[pi].q, sizeof g_proj[pi].q); g_proj_used++; }
            else g_proj_none++;
        }
        memcpy(r->bones, b->bones, sizeof r->bones);
        r->bones_hi = b->bones_hi;
        r->has_box = !(r->variant & (NRV_SKIN | NRV_SHADOW | NRV_LINES | NRV_ZSCALE)) ? rigid_box(r->mesh, r->c, r->box) : 0;
        memcpy(r->src, src, sizeof r->src);
        r->cam = g_base_key[0];
        mat_state_note(r, src[6]);
        r->sh.valid = 0;
        if ((r->variant & NRV_SHADOW) && nr_api3d_level() && g_base_shi >= 0) {
            r->sh.valid = 1;
            memcpy(r->sh.rgba, g_shst[g_base_shi].rgba, sizeof r->sh.rgba);
            memcpy(r->sh.blend, g_shst[g_base_shi].blend, sizeof r->sh.blend);
        }
        if ((r->variant & NRV_SHADOW) && g_dbg_info < 6 && nr_dbg_env()) {
            g_dbg_info++;
            fprintf(stderr, "nr shadow mesh %08X variant %03X: material key %08X\n", mesh_pkt, r->variant, src[7]);
        }
        r->filled = 1;
        r->has_bb = 0;
        c3_end(C3_EE_RECCOPY, t0);
        t0 = c3_begin();
        clip_note(r, src[0]);
        c3_end(C3_EE_CLIP, t0);
    } else {
        clip_note_emu(variant, src[0]);
    }
    c3_end(C3_EE_REC, tr0);
    return id;
}

/* RG_NR_DEBUG: one stderr line per mesh (first 16) a fallback keeps on the VU program */
static void fb_note(const nr_mesh *m, int variant, const char *why)
{
    static uint32_t seen[16];
    static int n;
    int k;
    g_st.fallback_mesh++;
    if (n >= 16 || !getenv("RG_NR_DEBUG")) return;
    for (k = 0; k < n; k++) if (seen[k] == m->place) return;
    seen[n++] = m->place;
    fprintf(stderr, "nr: mesh %08X variant %03X stays emulated (%s): prim mask %x, %u indices, %u batches%s, frame %u\n",
            m->place, variant, why, m->prim_mask, m->nidx, m->nbatch, m->batch_overflow ? " (overflow)" : "", g_frame_no);
}
uint32_t nr_model_record(uint32_t mesh_pkt, int variant)
{
    const nr_mesh *m;
    nr_rec *r;
    uint32_t id;
    if (!active() || !g_attached) { g_st.fallback_off++; return 0; }
    g_st.meshes++;
    if (variant < 0) { g_st.fallback_variant++; return 0; }
    if (variant & NRV_REFRACT) {
        /* RG_NR_REFRACT=0: the refraction material stays emulated */
        static int on = -1;
        if (on < 0) { const char *e = getenv("RG_NR_REFRACT"); on = !(e && e[0] == '0'); }
        if (!on) { g_st.fallback_variant++; return 0; }
    }
    {
        uint64_t tg0 = c3_begin();
        m = nr_mesh_get(mesh_pkt, (variant & NRV_SKIN) != 0);
        c3_end(C3_EE_MESHGET, tg0);
    }
    if (m->bad) { fb_note(m, variant, m->why ? m->why : "bad"); return 0; }
    {
        /* arrays the variant reads: UV (unless the environment map replaces
         * it), colours (vertex colour), normals (environment map, lights) */
        int need = 0;
        if (variant & NRV_SHADOW) {
            /* the shadow program takes each batch's vertices three at a time whatever the
             * batch PRIM says (strip / fan meshes too: the INSECT overlay's casters); a
             * non-list mesh needs every part's range (part[]) */
            if ((m->prim_mask & ~((1u << 3) | (1u << 4) | (1u << 5))) || (m->prim_mask != (1u << 3) && m->batch_overflow)) {
                static int pr;
                if (getenv("RG_NR_DEBUG") && pr < 8) {
                    pr++;
                    fprintf(stderr, "nr: shadow mesh %08X stays emulated: prim mask %x, %u batches%s\n", m->place, m->prim_mask,
                            m->nbatch, m->batch_overflow ? " (overflow)" : "");
                }
                g_st.fallback_mesh++;
                return 0;
            }
        } else if (variant & NRV_LINES) {
            /* the line program: its two layouts, every batch known */
            if ((m->prim_mask & ~((1u << 0x11) | (1u << 0x13))) || m->batch_overflow) { fb_note(m, variant, "lines"); return 0; }
        } else {
            if ((m->prim_mask & ~((1u << 3) | (1u << 4) | (1u << 5))) || !m->nidx) { fb_note(m, variant, "prim / no indices"); return 0; }
            /* UVs only matter when the material samples a texture ((cut3d3) the projected-texture program makes its own) */
            if (!(variant & (NRV_ENVMAP | NRV_REFRACT | NRV_REFLECT | NRV_PROJ)) && g_rec_tme != 0 && !miss_uv_ok()) need |= NR_MISS_UV;
            if (variant & NRV_VCOL) need |= NR_MISS_COL;
            /* the reflection kind on a mesh without normals reads whatever an earlier batch
             * left (not reproducible, like the UV-less mesh): drawn with N = 0 (UV from the
             * view direction alone) unless RG_NR_MISSUV=0 */
            if ((variant & NRV_REFLECT) && !miss_uv_ok()) need |= NR_MISS_NRM;
        }
        if (m->missing & need) {
            static int printed;
            static uint32_t last_pkt[16];
            int seen = 0, q;
            g_st.fallback_mesh++;
            for (q = 0; q < printed && q < 16; q++) if (last_pkt[q] == m->place) seen = 1;
            if (!seen && printed < 16 && getenv("RG_NR_DEBUG")) {
                last_pkt[printed] = m->place;
                printed++;
                fprintf(stderr, "nr: mesh %08X variant %03X stays emulated: arrays missing %x (needs %x), %u batches, frame %u\n",
                        m->place, variant, m->missing, need, m->nbatch, g_frame_no);
            }
            return 0;
        }
    }
    if (!g_rec) {
        g_rec = (nr_rec *)calloc(NR_RECS, sizeof(nr_rec));
        if (!g_rec) return 0;
    }
#ifdef RG_HAVE_GPU
    /* (cut3d2) level 7 decodes at load, so ids no longer grow in draw order: a per-mesh flag */
    if (!(variant & (NRV_SHADOW | NRV_LINES)) && (nr_api3d_level() ? !m->warmed : m->id > g_prewarm_hi) && g_store_gr && prewarm_on()) {
        /* a mesh decoded just now (ids only grow): its GPU copy is made here on the EE thread,
         * not at its first draw on the GS worker (docs/NATIVE-RENDER.md "Pre-warm") */
        gpu_nr_mesh pm;
        pm.id = m->id;
        pm.vtx = m->vtx;
        pm.nvtx = m->nvtx;
        pm.stride = sizeof(nr_vtx);
        pm.idx = m->idx;
        pm.nidx = m->nidx;
        gpu_nr_mesh_prewarm(g_store_gr, &pm);
        ((nr_mesh *)m)->warmed = 1;
        if (m->id > g_prewarm_hi) g_prewarm_hi = m->id;
    }
#endif
    id = g_next++;
    if (id % NR_RECS == 0) id = g_next++;      /* keep ids nonzero mod the ring too */
    r = rec_of(id);
    r->id = id;
    r->variant = variant | (m->uvwide ? NRV_UVWIDE : 0);   /* (cut3d3) nr_mesh.h uvwide */
    r->mesh = m;
    r->part = 0;
    r->xrows = 0;
    r->filled = 0;
    r->has_box = 0;
    r->frame = g_frame_no;
    r->lxs = g_frame_xs;
    g_st.recorded++;
    c3_cnt((variant & NRV_SHADOW) ? C3X_REC_SHADOW : (variant & NRV_LINES) ? C3X_REC_LINES : C3X_REC_MESH, 1);
    if (!(variant & (NRV_SHADOW | NRV_LINES))) {
        if (variant & NRV_ZSCALE) c3_cnt(C3X_REC_ZSCALE, 1);
        if (variant & NRV_SKIN) c3_cnt(C3X_REC_SKIN, 1);
    }
    return id;
}

/* ---- (cut3d) typed particles, game side (nr_api3d.h) ---------------
 * The particles of one EffQuadDrawNodes_1a7890 call gather here (EE); nr_api3d_part_end makes
 * the record: the constant block from the builders' packets (as a mesh draw: game_constants)
 * and a copy of the particles in the record's slot. */
static nr_qw *g_pt;
static uint32_t g_pt_n, g_pt_cap;
void nr_api3d_part_begin(void) { g_pt_n = 0; }
void nr_api3d_part_add(const void *pos, const void *scl, const void *corners, const void *uv, const void *col)
{
    nr_qw *q;
    if (g_pt_n == g_pt_cap) {
        uint32_t nc = g_pt_cap ? g_pt_cap * 2 : 256;
        nr_qw *nb = (nr_qw *)realloc(g_pt, (size_t)nc * 6 * sizeof(nr_qw));
        if (!nb) return;
        g_pt = nb;
        g_pt_cap = nc;
    }
    q = &g_pt[(size_t)g_pt_n * 6];
    memcpy(&q[0], pos, 16);
    memcpy(&q[1], scl, 16);
    memcpy(&q[2], corners, 32);
    memcpy(&q[4], uv, 16);
    memcpy(&q[5], col, 16);
    g_pt_n++;
}
uint32_t nr_api3d_part_end(const uint32_t *src)
{
    nr_cblock *b = NULL;
    nr_rec *r;
    uint32_t id;
#if NR_ONLY
    if (!nr_api3d_level() || !active() || !g_attached || !g_pt_n) return 0;
#else
    if (!(nr_api3d_level() || nr_orc_on()) || !active() || !g_attached || !g_pt_n) return 0;   /* (lane orc) the oracle's adapter draws them */
#endif
    if (game_constants(src, 0, &b) != 0 || !b) { g_a3.part_refused++; return 0; }
    if (!g_rec) {
        g_rec = (nr_rec *)calloc(NR_RECS, sizeof(nr_rec));
        if (!g_rec) return 0;
    }
    id = g_next++;
    if (id % NR_RECS == 0) id = g_next++;
    r = rec_of(id);
    if (r->pin_cap < g_pt_n) {
        nr_qw *nb = (nr_qw *)realloc(r->pin, (size_t)g_pt_n * 6 * sizeof(nr_qw));
        if (!nb) return 0;
        r->pin = nb;
        r->pin_cap = g_pt_n;
    }
    r->filled = 0;
    r->id = id;
    r->variant = 0;
    r->mesh = NULL;
    r->part = 1;
    r->xrows = 0;
    r->has_box = 0;
    r->has_bb = 0;
    r->frame = g_frame_no;
    r->lxs = g_frame_xs;
    memcpy(r->c, b->c, sizeof r->c);
    memcpy(r->src, src, sizeof r->src);
    mat_state_note(r, src[6]);
    memcpy(r->pin, g_pt, (size_t)g_pt_n * 6 * sizeof(nr_qw));
    r->pin_n = g_pt_n;
    r->filled = 1;
    g_a3.part_recs++;
    g_a3.part_in += g_pt_n;
    c3_cnt(C3X_PART_RECS, 1);
    return id;
}

/* ---- (cut3d3) deferred free of replaced meshes (RG_NR_MESHGC=0: keep them) ----
 * A model load rebuilds its group packets at the addresses an unloaded model used: nr_mesh.c
 * decodes the new packet into the table slot and hands the old mesh here (nr_mesh_set_retire).
 * Who may still hold the old pointer, and when each lets go:
 *  - records of frames up to the retire (the worker draws them in order), the two frame lists and
 *    the interpolation recorder's NR_IP_SLOTS logs: gone once the worker has begun MGC_FRAMES
 *    frames after its first frame newer than the retire;
 * All of it on the EE thread (nr_frame_begin); the worker only publishes its frame counters. */
#define MGC_FRAMES (NR_IP_SLOTS + 3u)
typedef struct mgc_ent { nr_mesh *m; uint32_t frame, wseq; int wset; } mgc_ent;
static mgc_ent *g_mgc;
static uint32_t g_mgc_n, g_mgc_cap;
static volatile uint32_t g_w_frame, g_w_fseq;   /* worker: the frame of its last record, frames it began */
static struct { uint64_t retired, freed, freed_bytes, pend_bytes; uint32_t max_pend; uint64_t gpu_now; } g_mgs;
static int mgc_on(void)
{
    static int k = -1;
    if (k < 0) { const char *e = getenv("RG_NR_MESHGC"); k = nr_api3d_level() && !(e && e[0] == '0'); }
    return k;
}
/* (cut3d4) the GPU copies (the backends key vertex / index buffers by mesh id; ids are never reused):
 * released on the worker, in queue order, once the mesh itself is freed.  mgc_gpu_now: a mesh the GC
 * frees (every holder is past it already).  RG_NR_MESHGC_GPU=0: keep them (the backends' LRU alone). */
static int mgc_gpu_on(void)
{
    static int k = -1;
    if (k < 0) { const char *e = getenv("RG_NR_MESHGC_GPU"); k = mgc_on() && !(e && e[0] == '0'); }
    return k;
}
#if defined(RG_HAVE_GPU) && NR_ONLY   /* (the worker queue and levels >= 7 exist in native-only builds) */
static void w_mesh_release(void *user, const void *data)
{
    uint32_t id;
    (void)user;
    memcpy(&id, data, 4);
    gpu_nr_mesh_release(g_store_gr, id);
}
#endif
static void mgc_gpu_now(uint32_t id)
{
    if (!mgc_gpu_on()) return;
#if defined(RG_HAVE_GPU) && NR_ONLY
    if (!g_store_gr) return;
    g_mgs.gpu_now++;
    if (nr_q_on()) nr_q_call(w_mesh_release, NULL, &id, 4);
    else gpu_nr_mesh_release(g_store_gr, id);
#else
    (void)id;
#endif
}
static void mgc_retire(nr_mesh *m)
{
    mgc_ent *e;
    if (g_mgc_n == g_mgc_cap) {
        uint32_t nc = g_mgc_cap ? g_mgc_cap * 2 : 256;
        mgc_ent *nb = (mgc_ent *)realloc(g_mgc, (size_t)nc * sizeof *nb);
        if (!nb) return;   /* (no memory: the mesh stays allocated, as before) */
        g_mgc = nb;
        g_mgc_cap = nc;
    }
    e = &g_mgc[g_mgc_n++];
    e->m = m;
    e->frame = g_frame_no;
    e->wseq = 0;
    e->wset = 0;
    g_mgs.retired++;
    g_mgs.pend_bytes += nr_mesh_bytes(m);
    if (g_mgc_n > g_mgs.max_pend) g_mgs.max_pend = g_mgc_n;
}
static void mgc_run(void)
{
    uint32_t i = 0, wf = g_w_frame, ws = g_w_fseq;
    while (i < g_mgc_n) {
        mgc_ent *e = &g_mgc[i];
        if (!e->wset) {
            if ((int32_t)(wf - e->frame) > 0) { e->wset = 1; e->wseq = ws; }
            i++;
            continue;
        }
        if (ws - e->wseq < MGC_FRAMES) { i++; continue; }
        g_mgs.freed++;
        g_mgs.freed_bytes += nr_mesh_bytes(e->m);
        g_mgs.pend_bytes -= nr_mesh_bytes(e->m);
        mgc_gpu_now(e->m->id);   /* (cut3d4) */
        nr_mesh_free(e->m);
        *e = g_mgc[--g_mgc_n];
    }
}
/* per frame (EE): the hook, the collection, and RG_NR_MESHGC_LOG=N: a line every N frames */
static void mgc_frame(void)
{
    static int hooked, logn = -1;
    if (logn < 0) { const char *e = getenv("RG_NR_MESHGC_LOG"); logn = e ? atoi(e) : 0; }
    if (!hooked && mgc_on()) { hooked = 1; nr_mesh_set_retire(mgc_retire); }
    if (g_mgc_n) mgc_run();
    if (logn > 0 && g_frame_no % (uint32_t)logn == 0) {
        const nr_mesh_stats *ms = nr_mesh_get_stats();
#ifdef RG_HAVE_GPU
        {   /* (cut3d4) the backend's copies (read from the EE thread: a statistic) */
            uint64_t gb[3] = { 0, 0, 0 };
            if (g_store_gr) gpu_nr_mesh_gpu_bytes(g_store_gr, gb);
            fprintf(stderr, "nr meshgc gpu: frame %u: GPU mesh copies %llu (%.2f MB vertex + index), released %llu (requests: freed meshes %llu)\n",
                    g_frame_no, (unsigned long long)gb[0], (double)gb[1] / 1e6, (unsigned long long)gb[2], (unsigned long long)g_mgs.gpu_now);
        }
#endif
        fprintf(stderr, "nr meshgc: frame %u: meshes live %llu (%.2f MB decoded), retired %llu freed %llu (%.2f MB), pending %u (%.2f MB)\n",
                g_frame_no, (unsigned long long)ms->live, (double)ms->live_bytes / 1e6, (unsigned long long)g_mgs.retired,
                (unsigned long long)g_mgs.freed, (double)g_mgs.freed_bytes / 1e6, g_mgc_n, (double)g_mgs.pend_bytes / 1e6);
    }
}
static void mgc_stats(FILE *f)
{
    const nr_mesh_stats *ms = nr_mesh_get_stats();
    if (!mgc_on() && !g_mgs.retired) return;
    fprintf(f, "native render mesh GC (RG_NR_MESHGC=%d): replaced meshes retired %llu, freed %llu (%.2f MB), pending %u (%.2f MB, most %u); "
               "meshes live at exit %llu (%.2f MB decoded)\n", mgc_on(),
            (unsigned long long)g_mgs.retired, (unsigned long long)g_mgs.freed, (double)g_mgs.freed_bytes / 1e6, g_mgc_n,
            (double)g_mgs.pend_bytes / 1e6, g_mgs.max_pend, (unsigned long long)ms->live,
            (double)ms->live_bytes / 1e6);
#ifdef RG_HAVE_GPU
    {
        uint64_t gb[3] = { 0, 0, 0 };
        if (g_store_gr) gpu_nr_mesh_gpu_bytes(g_store_gr, gb);
        fprintf(f, "native render mesh GC, GPU copies (cut3d4, RG_NR_MESHGC_GPU=%d): alive at exit %llu (%.2f MB vertex + index), released %llu "
                   "(requests: freed meshes %llu)\n", mgc_gpu_on(), (unsigned long long)gb[0],
                (double)gb[1] / 1e6, (unsigned long long)gb[2], (unsigned long long)g_mgs.gpu_now);
    }
#endif
}

/* ---- shadow volumes (nr_shvol.h) ----------------------------------------
 * The record's faces: positions decoded VU-exactly from the mesh (itof15 x
 * qw77, skinned by the record's bone rows), taken three at a time in batch
 * order (the mesh's triangle list = consecutive triples), and run through
 * nr_shvol_faces with the record's constants. */
typedef struct shbuf { float (*pos)[3]; uint32_t cap; nr_shface *f; int fcap; } shbuf;
/* one vertex's decoded position as the decode pieces compute it */
static void decode_pos(const nr_rec *r, const nr_vtx *x, float p[3])
{
    const float *ps = r->c[NRQ_POSSCALE].f;
    uint32_t k;
    p[0] = nr_shvol_pos(x->px, ps[0]);
    p[1] = nr_shvol_pos(x->py, ps[1]);
    p[2] = nr_shvol_pos(x->pz, ps[2]);
    if (r->variant & NRV_SKIN) {
        const float *rows[4][4];
        float w[4];
        int nb = 0;
        for (k = 0; k < 4; k++) {
            if (!x->wgt[k]) continue;
            rows[nb][0] = r->bones[x->bone[k]].f;
            rows[nb][1] = r->bones[x->bone[k] + 1].f;
            rows[nb][2] = r->bones[x->bone[k] + 2].f;
            rows[nb][3] = r->bones[x->bone[k] + 3].f;
            w[nb] = nr_shvol_weight(x->wgt[k]);
            nb++;
        }
        if (nb) nr_shvol_skin(p, (const float *const (*)[4])rows, w, nb, p);
        else p[0] = p[1] = p[2] = 0.0f;
    }
}
/* the line program's records for batch b of a line record */
typedef struct lnbuf { float (*pos)[3]; uint32_t cap; nr_lnrec *rec; int rcap; } lnbuf;
static int line_records(const nr_rec *r, uint32_t b, lnbuf *lb, int *four)
{
    const nr_mesh *m = r->mesh;
    uint32_t i, first = m->part[b].vfirst, n = m->part[b].n;
    if (n > lb->cap) { lb->cap = n + 64; lb->pos = (float (*)[3])realloc(lb->pos, lb->cap * sizeof *lb->pos); }
    if ((int)n > lb->rcap) { lb->rcap = (int)n + 16; lb->rec = (nr_lnrec *)realloc(lb->rec, (size_t)lb->rcap * sizeof *lb->rec); }
    if (!lb->pos || !lb->rec) return 0;
    for (i = 0; i < n; i++) decode_pos(r, &m->vtx[first + i], lb->pos[i]);
    *four = m->part[b].prim == 0x13;
    return nr_strand_records(r->c, (const float (*)[3])lb->pos, n, *four, lb->rec, lb->rcap);
}
static int shadow_faces(const nr_rec *r, shbuf *b)
{
    const nr_mesh *m = r->mesh;
    uint32_t i, k, n = m->nidx, bi = 0, bo = 0;
    const float *ps = r->c[NRQ_POSSCALE].f;
    /* lists: the index array (consecutive triples); strip / fan meshes: each batch's
     * vertices in order, three at a time (n % 3 left over per batch, like the program) */
    int raw = m->prim_mask != (1u << 3);
    if (raw) {
        n = 0;
        for (bi = 0; bi < m->nbatch && bi < NR_MESH_MAXB; bi++) n += m->part[bi].n / 3u * 3u;
        bi = 0;
    }
    if (n > b->cap) {
        b->cap = n + 256;
        b->pos = (float (*)[3])realloc(b->pos, b->cap * sizeof *b->pos);
    }
    if ((int)(n / 3 * 5) > b->fcap) {
        b->fcap = (int)(n / 3 * 5) + 64;
        b->f = (nr_shface *)realloc(b->f, (size_t)b->fcap * sizeof *b->f);
    }
    if (!b->pos || !b->f) return 0;
    for (i = 0; i < n; i++) {
        const nr_vtx *x;
        if (raw) {
            while (bo >= m->part[bi].n / 3u * 3u) { bi++; bo = 0; }
            x = &m->vtx[m->part[bi].vfirst + bo++];
        } else {
            x = &m->vtx[m->idx[i]];
        }
        float p[3];
        p[0] = nr_shvol_pos(x->px, ps[0]);
        p[1] = nr_shvol_pos(x->py, ps[1]);
        p[2] = nr_shvol_pos(x->pz, ps[2]);
        if (r->variant & NRV_SKIN) {
            const float *rows[4][4];
            float w[4];
            int nb = 0;
            for (k = 0; k < 4; k++) {
                if (!x->wgt[k]) continue;
                rows[nb][0] = r->bones[x->bone[k]].f;
                rows[nb][1] = r->bones[x->bone[k] + 1].f;
                rows[nb][2] = r->bones[x->bone[k] + 2].f;
                rows[nb][3] = r->bones[x->bone[k] + 3].f;
                w[nb] = nr_shvol_weight(x->wgt[k]);
                nb++;
            }
            if (nb) nr_shvol_skin(p, (const float *const (*)[4])rows, w, nb, p);
            else p[0] = p[1] = p[2] = 0.0f;
        }
        b->pos[i][0] = p[0]; b->pos[i][1] = p[1]; b->pos[i][2] = p[2];
    }
    return nr_shvol_faces(r->c, (const float (*)[3])b->pos, n, b->f, b->fcap);
}

/* ---- the Z-scale meshes' screen range --------------------------------------
 * The Z-scale draws (outputs 0x43CA90 / 0x43CD40 / 0x43D110) keep a running min / max of every vertex's
 * screen vector (x, y, scaled and clamped Z, clamped fog), and the offscreen character composite
 * (ModelDrawOffscreenCompositeMaybe_16aac0, its sprites ScreenTexOverlayWriteSpriteMaybe_16a890) sizes each
 * part's rectangle with it.  Each Z-scale record's min / max is computed at record time from its constants
 * (bbox_compute) and merged into the draw context's range (g_cl, below). */
/* the screen-vector min / max of a Z-scale record's vertices (position-only
 * transcription of nr_meshvs_vertex: x, y, z * 87.z min qw1.y, fog clamp) into
 * r->bb_lo / bb_hi, and its screen box (coherence rectangle).  Record time, EE. */
static void bbox_compute(nr_rec *r)
{
    const nr_mesh *m = r->mesh;
    const nr_qw *c = r->c;
    const float *ps = c[NRQ_POSSCALE].f, *fg = c[NRQ_FOG].f;
    const float *s0 = c[NRQ_SCREEN].f, *s1 = c[NRQ_SCREEN + 1].f, *s2 = c[NRQ_SCREEN + 2].f, *s3 = c[NRQ_SCREEN + 3].f;
    float zs = c[NRQ_MAT].f[2], zmax = c[NRQ_ZMAX].f[1];
    static const union { uint32_t u; float f; } w255 = { 0x3B808081u };
    nr_qw lo, hi;
    uint32_t i, k;
    int skin = (r->variant & NRV_SKIN) != 0, wok = 1;
    float bx0 = 1e30f, by0 = 1e30f, bx1 = -1e30f, by1 = -1e30f;
    for (k = 0; k < 4; k++) { lo.f[k] = 3.0e38f; hi.f[k] = -3.0e38f; }
    for (i = 0; i < m->nvtx; i++) {
        const nr_vtx *x = &m->vtx[i];
        float p[3], cl[4], q, v[4];
        p[0] = (float)x->px * (1.0f / 32768.0f) * ps[0];
        p[1] = (float)x->py * (1.0f / 32768.0f) * ps[1];
        p[2] = (float)x->pz * (1.0f / 32768.0f) * ps[2];
        if (skin) {
            float a0 = 0, a1 = 0, a2 = 0;
            for (k = 0; k < 4; k++) {
                const float *r0, *r1, *r2, *r3;
                float w, px, py, pz;
                if (!x->wgt[k]) continue;
                w = (float)x->wgt[k] * w255.f;
                r0 = r->bones[x->bone[k]].f; r1 = r->bones[x->bone[k] + 1].f;
                r2 = r->bones[x->bone[k] + 2].f; r3 = r->bones[x->bone[k] + 3].f;
                px = p[0] * w; py = p[1] * w; pz = p[2] * w;
                a0 += r0[0] * px + r1[0] * py + r2[0] * pz + r3[0] * w;
                a1 += r0[1] * px + r1[1] * py + r2[1] * pz + r3[1] * w;
                a2 += r0[2] * px + r1[2] * py + r2[2] * pz + r3[2] * w;
            }
            p[0] = a0; p[1] = a1; p[2] = a2;
        }
        for (k = 0; k < 4; k++) cl[k] = s0[k] * p[0] + s1[k] * p[1] + s2[k] * p[2] + s3[k];
        q = 1.0f / cl[3];
        v[0] = cl[0] * q;
        v[1] = cl[1] * q;
        if (!(cl[3] > 1e-6f)) wok = 0;
        if (v[0] < bx0) bx0 = v[0];
        if (v[0] > bx1) bx1 = v[0];
        if (v[1] < by0) by0 = v[1];
        if (v[1] > by1) by1 = v[1];
        v[2] = cl[2] * q * zs;
        if (v[2] > zmax) v[2] = zmax;
        v[3] = fg[0] + fg[3] * cl[3];
        if (v[3] > fg[1]) v[3] = fg[1];
        if (v[3] < fg[2]) v[3] = fg[2];
        for (k = 0; k < 4; k++) {
            if (v[k] < lo.f[k]) lo.f[k] = v[k];
            if (v[k] > hi.f[k]) hi.f[k] = v[k];
        }
    }
    r->bb_lo = lo;
    r->bb_hi = hi;
    r->has_bb = m->nvtx != 0;
    if (wok && m->nvtx) {
        r->box[0] = bx0; r->box[1] = by0; r->box[2] = bx1; r->box[3] = by1;
        r->has_box = 1;
    }
}
/* ---- offscreen composite (nr_comp.h, docs/NATIVE-RENDER.md "Offscreen composite")
 * The range as the EE builds the draw list: DrawListResetClipRangeMaybe_148040 (override: nr_clip_reset) starts
 * it at (2^24, -2^24), then every Z-scale record merges its screen min / max, and the composite's sprites
 * (nr_comp_sprite_raw) are built from it by the program's semantics (nr_comp_strips) as typed items of the
 * caller's raw session.  (emufinal finisher mesh r4, R6) the range is always known: a mesh the renderer refuses
 * is not drawn and adds nothing (counted), and no record list is kept for a VU program (the range used to be
 * made unknown by a refused Z-scale mesh in a clip range or by more than 1024 Z-scale records, and the
 * composite then was not drawn).  A run that begins mid-frame (a state load) starts with the reset range. */
int nr_comp_native(void) { return 1; }   /* (nr_im.c, RG_NR_MPG) */
static struct { nr_qw lo, hi; } g_cl = { { { 0x4B800000u, 0x4B800000u, 0x4B800000u, 0x4B800000u } },
                                         { { 0xCB800000u, 0xCB800000u, 0xCB800000u, 0xCB800000u } } };
static struct {
    uint64_t resets, sprites_native, sprites_vu, strips, refused_in_range, empty, emu_noz;
} g_cs;
void nr_clip_reset(uint32_t ctx)
{
    int k;
    (void)ctx;
    if (!active()) return;
    g_cs.resets++;
    for (k = 0; k < 4; k++) { g_cl.lo.u[k] = 0x4B800000u; g_cl.hi.u[k] = 0xCB800000u; }
}
/* record time: a record about to be drawn: a Z-scale record's screen range into the context's */
static void clip_note(nr_rec *r, uint32_t ctx)
{
    int k;
    (void)ctx;
    /* only the Z-scale outputs keep the range (none of the shadow / line / other pieces does) */
    if (!(r->variant & NRV_ZSCALE)) return;
    bbox_compute(r);
    if (r->has_bb)
        for (k = 0; k < 4; k++) {
            if (r->bb_lo.f[k] < g_cl.lo.f[k]) g_cl.lo.f[k] = r->bb_lo.f[k];
            if (r->bb_hi.f[k] > g_cl.hi.f[k]) g_cl.hi.f[k] = r->bb_hi.f[k];
        }
}
/* record time: a mesh the renderer refuses (not drawn), counted when the context's clip range is on (a Z-scale or
 * unknown variant: refused_in_range; another: emu_noz) */
static void clip_note_emu(int variant, uint32_t ctx)
{
    if (!ctx || *(const int32_t *)(uintptr_t)(ctx + 0x3CCCu) == 0) return;
    if (variant >= 0 && !(variant & NRV_ZSCALE)) g_cs.emu_noz++;
    else g_cs.refused_in_range++;
}

/* (cut8, RG_NR_API >= 6; nr_api.h "raw sessions") the same sprite into the builder's raw journal: the strips as
 * typed items (nr_api_raw_strips), no packet.  n >= 0 strips journalled; -1: not built here (the caller writes
 * the original packet, which ends the journal).  The z / w lanes of r that the packet form read from stale
 * packet memory are zero here. */
void nr_api_raw_strips(void *pkt, const int32_t *q, int n);   /* nr_api.c */
int nr_comp_sprite_raw(uint32_t ctx, const float *r, void *pkt)
{
    nr_comp_in in;
    nr_comp_strip st[32];
    int n;
    (void)ctx;
    if (!nr_api_raw(pkt)) { g_cs.sprites_vu++; return -1; }   /* (emufinal fx2d) the caller no longer tests it: no raw journal open on this builder = not drawn, counted */
#if NR_ONLY
    if (!active() || nr_mode() != NR_NATIVE) { g_cs.sprites_vu++; return -1; }
#else
    if (!active()) { g_cs.sprites_vu++; return -1; }   /* (lane orc) the oracle's adapter draws them in both modes */
#endif
    memcpy(in.rmin, r, 16);
    memcpy(in.rmax, r + 4, 16);
    memcpy(in.dy, r + 8, 16);
    in.ofs[0] = r[12];
    in.ofs[1] = r[13];
    in.i_reg = 0.0f;
    memcpy(in.lo, g_cl.lo.f, 12);
    memcpy(in.hi, g_cl.hi.f, 12);
    n = nr_comp_strips(&in, st, 32);
    if (n < 0) { g_cs.sprites_vu++; return -1; }
    g_cs.sprites_native++;
    if (n == 0) { g_cs.empty++; return 0; }
    g_cs.strips += (uint64_t)n;
    nr_api_raw_strips(pkt, &st[0].q[0][0], n);
    return n;
}

/* (emufinal finisher mesh r2) the composite program in the raw session ModelDrawOffscreenCompositeMaybe_16aac0 opened
 * (rg2d_raw_open): the session's program flag (nr_api_raw_microcode; the clip range is taken at it and the sprites
 * ScreenTexOverlayWriteSpriteMaybe_16a890 adds are the program's strips, nr_comp_sprite_raw).  The successor of the
 * CALL of the program's packet (0x445C60).  0, or -1 when no raw session is open on h (nothing drawn, counted) */
int nr_comp_program_raw(void *h)
{
    if (!nr_api_raw(h)) { g_cs.sprites_vu++; return -1; }
    return nr_api_raw_microcode(h) ? 0 : -1;
}

#ifdef RG_HAVE_GPU
/* ---- GS thread: the draw ---------------------------------------------------- */
static gpu_nr_draw g_draw;      /* GS thread only */
static int g_fault;             /* RG_NR_FAULT (test controls only) */
static int g_dbg, g_dbgn, g_dbgmax = 400;   /* RG_NR_DEBUG, RG_NR_DEBUG_MAX (lines, default 400) */
static int g_cullmode = 1;      /* RG_NR_CULL: 1 as the program, 0 off, -1 inverted (checks) */
static int g_nobox;             /* RG_NR_NOBOX=1: coherence rectangle = scissor (check) */
static int g_noswap;            /* RG_NR_NOSWAP=1: shadow faces change ALPHA (one batch per run of faces) */

/* The VU clipper's near plane as a GS Z (docs/NATIVE-RENDER.md "Near-plane clip (2026-10-31)").
 * The clipper (0x2620) and the guard-band output pieces test the vertex in the clip space of
 * qw72-75 (P2 = qw8-11 x view x object) with CLIPW: |z| <= w.  The screen matrix qw68-71 is
 * the camera's viewport (qw12-15, columns) times the same P2, whose Z column is (0, 0, sz, tz)
 * and W column (0, 0, 0, 1): GS Z = sz * z/w + tz, so the plane z = +-w is GS Z = tz +- sz,
 * the nearer one the larger Z.  0: not that form (no near clip beyond the hardware's). */
static int g_nearclip = -1;     /* RG_NR_NEARCLIP=0: off (the hardware's clip only; control) */
static float nr_near_z(const nr_qw *c)
{
    float sz = c[14].f[2], tz = c[15].f[2];
    if (g_nearclip < 0) { const char *e = getenv("RG_NR_NEARCLIP"); g_nearclip = !(e && e[0] == '0'); }
    if (!g_nearclip) return 0.0f;
    if (c[12].f[2] != 0.0f || c[13].f[2] != 0.0f || c[12].f[3] != 0.0f || c[13].f[3] != 0.0f ||
        c[14].f[3] != 0.0f || c[15].f[3] != 1.0f || !(sz != 0.0f) || !(fabsf(tz) < 1e12f))
        return 0.0f;
    return tz + fabsf(sz);
}

/* The VU clipper's clip space for GS_nr (nr_draw.hlsl; docs/NATIVE-RENDER.md "VU clipper
 * (2026-10-31)"): meshes with the clipper on (qw81.x bit 1) get rows 24-25 mapping the
 * homogeneous GS screen position (qw68-71 x p = viewport qw12-15 x clip) back to the clipper's
 * clip space qw72-75 with the guard scale qw105.xy (0.999) on x and y: (gx / vx, -gx tx / vx, gy / vy,
 * -gy ty / vy), (1 / sz, -tz / sz, 1, 0).  Rows zero (no clipper emulation) when the clipper is
 * off, the viewport is not that diagonal form, or RG_NR_CLIPEMU=0 (control). */
static int g_clipemu = -1;
static void nr_clip_cb(const nr_qw *c, gpu_nr_draw *g)
{
    float vx = c[12].f[0], vy = c[13].f[1], sz = c[14].f[2], tx = c[15].f[0], ty = c[15].f[1], tz = c[15].f[2];
    /* (the head piece 0x436CB0 writes qw105 = (0.999, 0.999, qw16.zw) when the clipper is on:
     * LOI 0x3F7FBE77; the scanned constants do not hold it) */
    const union { uint32_t u; float f; } g999 = { 0x3F7FBE77u };
    float gx = g999.f, gy = g999.f;
    if (g_clipemu < 0) { const char *e = getenv("RG_NR_CLIPEMU"); g_clipemu = !(e && e[0] == '0'); }
    if (!g_clipemu || !(c[NRQ_FLAGS].u[0] & 2u)) return;
    if (c[12].f[1] != 0.0f || c[12].f[2] != 0.0f || c[12].f[3] != 0.0f || c[13].f[0] != 0.0f || c[13].f[2] != 0.0f ||
        c[13].f[3] != 0.0f || c[14].f[0] != 0.0f || c[14].f[1] != 0.0f || c[14].f[3] != 0.0f || c[15].f[3] != 1.0f)
        return;
    if (!(fabsf(vx) > 1e-12f) || !(fabsf(vy) > 1e-12f) || !(fabsf(sz) > 1e-12f) || !(gx > 0.0f) || !(gy > 0.0f) ||
        !(fabsf(tx) < 1e12f) || !(fabsf(ty) < 1e12f) || !(fabsf(tz) < 1e12f) || !(gx < 1e12f) || !(gy < 1e12f))
        return;
    g->cb[24][0] = gx / vx;
    g->cb[24][1] = -gx * tx / vx;
    g->cb[24][2] = gy / vy;
    g->cb[24][3] = -gy * ty / vy;
    g->cb[25][0] = 1.0f / sz;
    g->cb[25][1] = -tz / sz;
    g->cb[25][2] = 1.0f;
}

static void build_cb_cv(const nr_qw *c, int v, gpu_nr_draw *g)
{
    int k;
    float m82[4], add[3];
    memset(g->cb, 0, sizeof g->cb);
    for (k = 0; k < 4; k++) memcpy(g->cb[k], c[NRQ_SCREEN + k].f, 16);
    memcpy(g->cb[4], c[NRQ_POSSCALE].f, 16);
    memcpy(g->cb[5], c[NRQ_NRMSCALE].f, 16);
    g->cb[6][0] = c[NRQ_UVSCALE].f[0];
    g->cb[6][1] = c[NRQ_UVSCALE].f[1];
    g->cb[6][2] = c[NRQ_UVOFS].f[0];
    g->cb[6][3] = c[NRQ_UVOFS].f[1];
    /* colour stage constants (0x43A620 / 0x43AEC0) */
    memcpy(m82, c[NRQ_COLMUL].f, 16);
    m82[3] *= c[NRQ_FLAGS].f[3];
    add[0] = c[NRQ_COLADD].f[0]; add[1] = c[NRQ_COLADD].f[1]; add[2] = c[NRQ_COLADD].f[2];
    for (k = 0; k < 4; k++) {
        if (c[NRQ_MAT].u[1] & 0x200) g->cb[7][k] = m82[k] * c[NRQ_MATCOL2].f[k];
        else g->cb[7][k] = m82[k] * c[NRQ_MATCOL].f[k] + (k < 3 ? add[k] : 0.0f) * 128.0f;
    }
    memcpy(g->cb[8], c[NRQ_COLCLAMP].f, 16);
    memcpy(g->cb[9], c[NRQ_FOG].f, 16);
    g->cb[10][0] = c[NRQ_MAT].f[2];
    g->cb[10][1] = c[NRQ_ZMAX].f[1];
    g->cb[10][3] = nr_near_z(c);
    /* environment map: view(24..26).xy x object rotation (64..66) */
    if (v & NRV_ENVMAP) {
        float e[3][2];
        for (k = 0; k < 3; k++) {
            const float *rr = c[NRQ_NRMMTX + k].f;
            e[k][0] = c[NRQ_VIEW].f[0] * rr[0] + c[NRQ_VIEW + 1].f[0] * rr[1] + c[NRQ_VIEW + 2].f[0] * rr[2];
            e[k][1] = c[NRQ_VIEW].f[1] * rr[0] + c[NRQ_VIEW + 1].f[1] * rr[1] + c[NRQ_VIEW + 2].f[1] * rr[2];
        }
        g->cb[12][0] = e[0][0]; g->cb[12][1] = e[0][1]; g->cb[12][2] = e[1][0]; g->cb[12][3] = e[1][1];
        g->cb[13][0] = e[2][0]; g->cb[13][1] = e[2][1];
    }
    if (v & NRV_REFLECT) {
        /* kind 0x43F100: object matrix rows qw60-63 (R[12..15]), camera position qw28
         * (R[16]), object rotation qw64-66 (R[17..19]); never with the lights (R[14..21]) */
        for (k = 0; k < 4; k++) memcpy(g->cb[12 + k], c[60 + k].f, 16);
        memcpy(g->cb[16], c[NRQ_CAMPOS].f, 16);
        for (k = 0; k < 3; k++) memcpy(g->cb[17 + k], c[NRQ_NRMMTX + k].f, 16);
    }
    if (v & NRV_PROJ) {
        /* (cut3d3) kind 0x43F450: the four columns (qw30..33, lanes x y w) x the object matrix rows qw60..63, as
         * the piece's mulax / madday / maddaz / maddw make them; colour (128, 128, 128, 82.w x 81.w x 128), not
         * clamped (the main piece 0x440C20 only converts it: ftoi0) */
        for (k = 0; k < 4; k++) {
            const float *o = c[60 + k].f;
            static const int lane[3] = { 0, 1, 3 };
            int l;
            for (l = 0; l < 3; l++) {
                int a = lane[l];
                g->cb[12 + k][l] = c[30].f[a] * o[0] + c[31].f[a] * o[1] + c[32].f[a] * o[2] + c[33].f[a] * o[3];
            }
            g->cb[12 + k][3] = 0.0f;
        }
        g->cb[7][0] = g->cb[7][1] = g->cb[7][2] = 128.0f;
        g->cb[7][3] = c[NRQ_COLMUL].f[3] * c[NRQ_FLAGS].f[3] * 128.0f;
        for (k = 0; k < 4; k++) g->cb[8][k] = 1.0e9f;
    }
    if (v & NRV_REFRACT) {
        /* kind 0x43ECD0: the clip matrix qw72-75, the material's offset / scale (qw82) */
        for (k = 0; k < 4; k++) memcpy(g->cb[12 + k], c[NRQ_CLIP + k].f, 16);
        g->cb[16][0] = (c[NRQ_COLMUL].f[0] - 1.0f) * 0.05f;
        g->cb[16][1] = (c[NRQ_COLMUL].f[1] - 1.0f) * 0.05f;
        g->cb[16][2] = c[NRQ_COLMUL].f[2];
        g->cb[16][3] = 0.0f;
    }
    if (v & NRV_LIGHT) {
        int j;
        for (k = 0; k < 3; k++) memcpy(g->cb[14 + k], c[NRQ_LIGHTDIR + k].f, 16);
        for (k = 0; k < 5; k++)
            for (j = 0; j < 4; j++) g->cb[17 + k][j] = c[NRQ_LIGHTCOL + k].f[j] * c[NRQ_COLMUL].f[j];
        g->cb[21][3] *= c[NRQ_FLAGS].f[3];
    }
    nr_clip_cb(c, g);
    {
        uint32_t vv = (uint32_t)v;
        memcpy(&g->cb[22][0], &vv, 4);
        memcpy(&g->cb[22][2], &c[NRQ_MAT].u[1], 4);   /* 87.y flags (0x43B120's 0x100 path) */
    }
    /* deliberate faults for the verification controls (RG_NR_FAULT, docs
     * "Verification"): 1 UV scale halved, 2 colour x 0.6, 3 everything 2 pixels
     * to the right */
    {
        /* ray tracing (docs/RAYTRACING.md): world placement and light 0, read by the Vulkan
         * backend only with graphics.raytracing on (nothing else reads these rows) */
        for (k = 0; k < 4; k++) memcpy(g->rt[k], c[60 + k].f, 16);
        for (k = 0; k < 3; k++) g->rt[4][k] = c[30 + k].f[0];
        g->rt[4][3] = 0.0f;
        memcpy(g->rt[5], c[NRQ_LIGHTCOL].f, 16);
        memcpy(g->rt[6], c[NRQ_LIGHTCOL + 4].f, 16);
        memcpy(g->rt[7], c[NRQ_CAMPOS].f, 16);
        /* rows 8-10: the drawn area's key light (nr_rt_area_light), row 8 w = 1 when it was handed
         * over in the last 8 frames (else 0: the renderer falls back to the lit draws' light 0) */
        memcpy(g->rt[8], g_rt_area, sizeof g_rt_area);
        g->rt[8][3] = g_rt_area_frame && (uint32_t)(g_frame_no - g_rt_area_frame) <= 8u ? 1.0f : 0.0f;
        memset(g->rt[11], 0, 16);
        g->rt_ok = GPU_NR_RT_MAGIC;
        g->rt_frame = 0;
    }
    if (g_fault == 1) { g->cb[6][0] *= 0.5f; g->cb[6][1] *= 0.5f; }
    else if (g_fault == 2) { for (k = 0; k < 3; k++) g->cb[7][k] *= 0.6f; }
    else if (g_fault == 3) { for (k = 0; k < 4; k++) g->cb[k][0] += 2.0f * g->cb[k][3]; }   /* screen x + 2 */
}
static void build_cb(const nr_rec *r, gpu_nr_draw *g)
{
    build_cb_cv(r->c, r->variant, g);
    g->rt_frame = r->frame;   /* ray tracing: the TLAS epoch (docs/RAYTRACING.md) */
}

/* the shadow program's GS output, generated natively: per face the register
 * packet (A+D writes and a PACKED RGBAQ, parsed from VU qw35 / qw38 as the
 * program kicks them), PRIM 5 + PRMODE qw87.x, and the fan's vertices with
 * the GS's XYZF2 rules (ADC: no drawing kick) */
static shbuf g_dsh;
static uint64_t g_sh_faces, g_sh_tris, g_sh_bad, g_sh_rtsup;   /* (rt4) g_sh_rtsup: shadow-volume records not drawn for the ray-traced ones */
/* (cut3d2) a face's state packet (VU qw35 / qw38) from the record's typed state: its blend and vertex colour */
static const nr_blend *shadow_packet(const nr_rec *r, uint32_t q, const uint8_t **rgba)
{
    int w = q == 38;
    if (!r->sh.valid || (q != 35 && q != 38)) { g_tcn.sh_parsed++; return NULL; }   /* (no typed state: the fan is not drawn, counted) */
    g_tcn.sh_typed++;
    *rgba = r->sh.rgba[w];
    return &r->sh.blend[w];
}
static int blend_eq(const nr_blend *a, const nr_blend *b)
{
    return a->a == b->a && a->b == b->b && a->c == b->c && a->d == b->d && a->fixed == b->fixed;
}
static nr_blend blend_swap_ab(nr_blend x) { uint8_t t = x.a; x.a = x.b; x.b = t; return x; }

/* the records' state writes: a group of the current draw state replaced, in stream order */
static void st_blend0(const nr_blend *b)   /* context 0's blend equation (the shadow program's) */
{
    nr_draw_state t;
    nr_draw_current(&t);
    t.c[0].blend.a = b->a; t.c[0].blend.b = b->b; t.c[0].blend.c = b->c; t.c[0].blend.d = b->d; t.c[0].blend.fixed = b->fixed;
    nr_draw_apply(&t, NR_DG_BLEND, 0);
}
static void st_prim(uint8_t type)          /* the renderer's own primitive: the type, no attributes */
{
    nr_draw_state t;
    nr_draw_current(&t);
    memset(&t.prim, 0, sizeof t.prim);
    t.prim.type = type;
    nr_draw_apply(&t, NR_DG_PRIM, -1);
}
/* a game state word (the material's mode word, the mesh's primitive word, the one-register packet's fog colour):
 * decoded at its use, the data boundary */
static void st_game_word(uint32_t kind, uint64_t w)
{
    nr_draw_state t;
    uint32_t g;
    nr_draw_current(&t);
    g = nr_draw_from_game_word(&t, kind, w);
    if (g) nr_draw_apply(&t, g, -1);
}
/* a material's one-register packet (qw41 at the kind qw41.z: the fog colour; 87.y bit 0x10 clears its data); 1 when it
 * is the fog colour */
static int st_regdata(const nr_rec *r)
{
    uint32_t kind = r->c[NRQ_REGDATA].u[2] & 0x7F;
    uint64_t dat = (uint64_t)r->c[NRQ_REGDATA].u[0] | ((uint64_t)r->c[NRQ_REGDATA].u[1] << 32);
    if (r->c[NRQ_MAT].u[1] & 0x10) dat &= 0xFFFFFFFF00000000ull;
    if (kind != NR_GW_FOG_COLOR) return 0;
    st_game_word(NR_GW_FOG_COLOR, dat);
    return 1;
}

/* generated primitives through the native immediate pipeline (gpu_nr_im_submit,
 * docs/NATIVE-RENDER.md "Generated primitives natively", checkpoint 9): a run of primitives
 * with one draw state is one native draw */
#define GEN_MAXP 2048
static gs_vertex g_gen_v[GEN_MAXP * 3];
static uint8_t g_gen_sw[GEN_MAXP];   /* per primitive: the blend with A / B swapped */
static int g_gen_n, g_gen_type, g_gen_anysw;
static uint64_t g_gen_nat, g_gen_emu, g_gen_runs;
static void gen_flush(gpu_renderer *gr, gpu_gs *gs)
{
    int i, nv;
    if (!g_gen_n) return;
    g_gen_runs++;
    if (gpu_nr_im_submit_swap(gr, g_gen_v, g_gen_n, g_gen_type, g_gen_anysw ? g_gen_sw : NULL) >= 0) {
        g_gen_nat += (uint64_t)g_gen_n;
    } else {
        nv = g_gen_type == NR_PRIM_LINE ? 2 : 3;
        gpu_nr_prims_begin(gr);
        for (i = 0; i < g_gen_n; i++) {
            gpu_nr_prims_alpha_swap(gr, g_gen_sw[i]);
            gs_draw_kick(gs, &g_gen_v[i * 3], nv, g_gen_type);
        }
        gpu_nr_prims_alpha_swap(gr, 0);
        gpu_nr_prims_end(gr);
        g_gen_emu += (uint64_t)g_gen_n;
    }
    g_gen_n = 0;
    g_gen_anysw = 0;
}
static void gen_prim_sw(gpu_renderer *gr, gpu_gs *gs, const gs_vertex *v, int type, int sw)
{
    if (g_gen_n && (type != g_gen_type || g_gen_n >= GEN_MAXP)) gen_flush(gr, gs);
    g_gen_type = type;
    memcpy(&g_gen_v[g_gen_n * 3], v, (size_t)(type == NR_PRIM_LINE ? 2 : 3) * sizeof(gs_vertex));
    g_gen_sw[g_gen_n] = (uint8_t)sw;
    g_gen_anysw |= sw;
    g_gen_n++;
}
static void gen_prim(gpu_renderer *gr, gpu_gs *gs, const gs_vertex *v, int type) { gen_prim_sw(gr, gs, v, type, 0); }
static void draw_shadow_im(const nr_rec *r, gpu_renderer *gr, gpu_gs *gs, int nf)
{
    int i, k, sw = 0;
    const int rtsup = gpu_nr_rt_chars_shadow(gr);   /* (rt4: ray-traced character shadows replace these; state kept) */
    gs_vertex v[4];
    nr_blend batch = nr_draw_cur()->c[0].blend;   /* (compared with the shadow program's blends) */
    uint32_t qb = nr_draw_vertex_q();
    g_gen_n = 0;
    g_gen_anysw = 0;
    if (rtsup) g_sh_rtsup++;
    st_prim(NR_PRIM_TRIANGLE_FAN);
    st_game_word(NR_GW_PRIM_ATTR, r->c[NRQ_MAT].u[0]);
    for (i = 0; i < nf; i++) {
        const nr_shface *f = &g_dsh.f[i];
        const uint8_t *rgba;
        const nr_blend *bl = shadow_packet(r, f->regq, &rgba);
        if (!bl) { g_sh_bad++; break; }
        /* the face's blend: a new draw when it changes (the colour is per vertex), except a blend that is the
         * draw's with A and B swapped (the faces alternate between the two: flagged primitives of the same draw) */
        if (!g_noswap) {
            nr_blend sx = blend_swap_ab(batch);
            if (blend_eq(bl, &batch)) sw = 0;
            else if (blend_eq(bl, &sx) && (bl->a != batch.a || bl->b != batch.b)) sw = 1;
            else {
                gen_flush(gr, gs);
                batch = *bl;
                st_blend0(&batch);
                sw = 0;
            }
        } else if (!blend_eq(bl, &nr_draw_cur()->c[0].blend)) {
            gen_flush(gr, gs);   /* (the run so far is drawn with the old blend) */
            st_blend0(bl);
        }
        for (k = 0; k < 4; k++) {
            memset(&v[k], 0, sizeof v[k]);
            v[k].x = (uint16_t)f->x[k];
            v[k].y = (uint16_t)f->y[k];
            v[k].z = ((uint32_t)f->z[k] >> 4) & 0xFFFFFFu;
            v[k].f = (uint8_t)((uint32_t)f->w[k] >> 4);
            v[k].r = rgba[0]; v[k].g = rgba[1]; v[k].b = rgba[2]; v[k].a = rgba[3];
            memcpy(&v[k].q, &qb, 4);
        }
        if (!((uint32_t)f->w[2] & 0x8000) && !rtsup) { gs_vertex t[3] = { v[0], v[1], v[2] }; gen_prim_sw(gr, gs, t, NR_PRIM_TRIANGLE, sw); g_sh_tris++; }
        if (!((uint32_t)f->w[3] & 0x8000) && !rtsup) { gs_vertex t[3] = { v[0], v[2], v[3] }; gen_prim_sw(gr, gs, t, NR_PRIM_TRIANGLE, sw); g_sh_tris++; }
        g_sh_faces++;
    }
    gen_flush(gr, gs);
    /* the state as the program leaves it: the last face's blend */
    if (sw) { nr_blend sx = blend_swap_ab(batch); st_blend0(&sx); }
    g_st.drawn++;
}

static void draw_shadow(const nr_rec *r, gpu_renderer *gr, gpu_gs *gs)
{
    uint64_t tf0 = c3_begin();
    int nf = shadow_faces(r, &g_dsh);
    c3_end(C3_W_SHFACES, tf0);
    if (nf > 0) c3_cnt(C3X_SH_FACES, (uint64_t)nf);
    if (nf <= 0) { g_st.drawn++; return; }
    draw_shadow_im(r, gr, gs, nf);
}

/* ---- frame list (nr.h) -------------------------------------------------- */
typedef struct frame_buf { nr_frame f; nr_frame_item *it; uint32_t cap; } frame_buf;
static frame_buf g_fb[2];
static int g_fb_cur;
static int g_fdump = -2;
static void frame_dump(const nr_frame *f)
{
    /* RG_NR_FRAMEDUMP=N: the frame list of frame N, as text, on stderr */
    uint32_t i;
    fprintf(stderr, "nr frame %u: %u native draws\n", f->number, f->count);
    for (i = 0; i < f->count; i++) {
        const nr_frame_item *t = &f->items[i];
        const nr_qw *c = (const nr_qw *)t->c;
        const nr_draw_ctx *s = &t->st;
        fprintf(stderr, "  %4u rec %u mesh %u (%u vtx) var %03X obj T %.2f %.2f %.2f target %u/%u fmt %u depth %u fmt %u "
                        "texture %u/%u %ux%u fmt %u blend %u%u%u%u fix %u box %s %.0f %.0f %.0f %.0f\n",
                i, t->id, t->mesh ? ((const nr_mesh *)t->mesh)->id : 0, t->mesh ? ((const nr_mesh *)t->mesh)->nvtx : 0,
                t->variant, c[63].f[0], c[63].f[1], c[63].f[2], (unsigned)s->color.base, (unsigned)s->color.stride,
                (unsigned)s->color.fmt, (unsigned)s->depth.base, (unsigned)s->depth.fmt, (unsigned)s->tex.base,
                (unsigned)s->tex.stride, (unsigned)s->tex.w, (unsigned)s->tex.h, (unsigned)s->tex.fmt, (unsigned)s->blend.a,
                (unsigned)s->blend.b, (unsigned)s->blend.c, (unsigned)s->blend.d, (unsigned)s->blend.fixed,
                t->has_box ? "yes" : "no", t->box[0], t->box[1], t->box[2], t->box[3]);
    }
}
static void frame_add(const nr_rec *r, gpu_renderer *gr, const gpu_gs *gs, int textured_mesh)
{
    frame_buf *b = &g_fb[g_fb_cur];
    nr_frame_item *t;
    int ctx;
    if (b->f.count && r->frame != b->f.number) {
        /* a new frame: publish this one */
        if (g_fdump == -2) { const char *e = getenv("RG_NR_FRAMEDUMP"); g_fdump = e ? atoi(e) : -1; }
        if (g_fdump >= 0 && b->f.number == (uint32_t)g_fdump) frame_dump(&b->f);
        g_fb_cur ^= 1;
        b = &g_fb[g_fb_cur];
        b->f.count = 0;
    }
    b->f.number = r->frame;
    if (b->f.count == b->cap) {
        b->cap = b->cap ? b->cap * 2 : 1024;
        b->it = (nr_frame_item *)realloc(b->it, b->cap * sizeof *b->it);
        if (!b->it) { b->cap = 0; b->f.count = 0; return; }
    }
    b->f.items = b->it;
    t = &b->it[b->f.count++];
    (void)gs;
    ctx = nr_draw_cur()->prim_attr.ctx & 1;
    t->id = r->id;
    t->mesh = r->mesh;
    t->variant = r->variant;
    t->c = r->c;
    t->bones = r->bones;
    memcpy(t->src, r->src, sizeof t->src);
    t->st = nr_draw_cur()->c[ctx];
    t->attr = nr_draw_cur()->prim_attr;
    t->has_box = r->has_box;
    memcpy(t->box, r->box, sizeof t->box);
    if (textured_mesh) gpu_nr_last_texkey(gr, t->texkey);
    else memset(t->texkey, 0, sizeof t->texkey);
}


/* the line program's GS output, generated natively: PRIM 1 + PRMODE qw87.x,
 * per record PACKED RGBAQ (16, 16, 16, alpha; Q kept) and four lines
 * (v0 v1, v2 v3, v4 v5, v6 v7); ADC records kick nothing */
static lnbuf g_dlb;
static uint64_t g_ln_recs, g_ln_lines;
/* Outlines on a wide canvas (docs/NATIVE-RENDER.md): the WIDE frame is drawn 512 wide and
 * stretched by 1 / xs to the canvas, so the strands' +-hw x offsets and the lines' one-pixel
 * x thickness came out 1 / xs times as wide as they are high (at 16:9: the vertical edges of
 * faces 1.33x as thick as the horizontal ones; 1.56x on the play-test 2560x1440 canvas).
 * At an internal scale > 1 both are narrowed by xs; at scale 1 the GS's pixel grid stays
 * (a narrower line would drop pixels).  RG_NR_LINE_XS=0: off. */
static float line_xs(const nr_rec *r, gpu_renderer *gr)
{
    static int on = -1;
    if (on < 0) { const char *e = getenv("RG_NR_LINE_XS"); on = !(e && e[0] == '0'); }
    if (!on || r->lxs >= 1.0f || gpu_get_scale(gr) <= 1) return 1.0f;
    return r->lxs;
}
static void draw_lines(const nr_rec *r, gpu_renderer *gr, gpu_gs *gs)
{
    uint32_t b;
    float lxs = line_xs(r, gr);
    for (b = 0; b < r->mesh->nbatch; b++) {
        int four, nr = line_records(r, b, &g_dlb, &four), i, k;
        uint32_t qb;
        if (nr <= 0) continue;
        /* a run per batch (the colour is per vertex) */
        st_prim(NR_PRIM_LINE);
        st_game_word(NR_GW_PRIM_ATTR, r->c[NRQ_MAT].u[0]);
        qb = nr_draw_vertex_q();
        g_gen_n = 0;
        gpu_set_im_line_xs(gr, lxs);   /* (gen_prim flushes full runs too) */
        for (i = 0; i < nr; i++) {
            const nr_lnrec *e = &g_dlb.rec[i];
            gs_vertex v[8];
            g_ln_recs++; c3_cnt(C3X_LN_RECS, 1);
            if (e->adc) continue;
            for (k = 0; k < 8; k++) {
                memset(&v[k], 0, sizeof v[k]);
                v[k].x = (uint16_t)e->x[k];
                v[k].y = (uint16_t)e->y[k];
                v[k].z = ((uint32_t)e->z[k] >> 4) & 0xFFFFFFu;
                v[k].f = (uint8_t)((uint32_t)e->adc >> 4);
                v[k].r = 16; v[k].g = 16; v[k].b = 16; v[k].a = (uint8_t)e->alpha;
                memcpy(&v[k].q, &qb, 4);
            }
            if (lxs < 1.0f) {
                /* v0 / v2 = a +- (hw, 0), v1 / v3 = b +- (hw, 0): hw x lxs about a and b */
                for (k = 0; k < 2; k++) {
                    int32_t c2 = e->x[k] + e->x[k + 2];   /* 2 x the endpoint (12.4) */
                    int32_t d = (int32_t)lrintf((float)(e->x[k] - e->x[k + 2]) * 0.5f * lxs);
                    v[k].x = (uint16_t)((c2 >> 1) + d);
                    v[k + 2].x = (uint16_t)((c2 >> 1) - d);
                }
            }
            for (k = 0; k < 8; k += 2) { gen_prim(gr, gs, &v[k], NR_PRIM_LINE); g_ln_lines++; }
        }
        gen_flush(gr, gs);
        gpu_set_im_line_xs(gr, 1.0f);
    }
    /* every batch's kick sets the primitive and the attribute mode, records or not */
    if (r->mesh->nbatch) {
        st_prim(NR_PRIM_LINE);
        st_game_word(NR_GW_PRIM_ATTR, r->c[NRQ_MAT].u[0]);
    }
    g_st.drawn++;
}

/* ---- interpolated presentation (nr_interp.h, docs/NATIVE-RENDER.md) ----------------
 * ip_note: a native mesh draw goes into the frame's log (copies of its constants);
 * nr_ip_mesh_cb: a replay of the frame's device commands (nr_iprec.cpp) asks for the mesh
 * draw's constant rows and bones, interpolated (nr_interp.c). */
static void ip_note(const nr_rec *r, const gpu_gs *gs)
{
    const nr_draw_state *ds = nr_draw_cur();
    (void)gs;
    if (!nr_ip_on()) return;
    nr_ip_note(r->id, r->mesh, r->variant, r->src[0], ds->c[ds->prim_attr.ctx & 1].color.base, r->has_box, r->box, r->c,
               r->bones, r->bones_hi);
}
int nr_ip_mesh_cb(uint32_t id, struct gpu_nr_draw *d)
{
    const nr_ip_draw *x = nr_ip_draw_for(id);
    if (!x || !x->interp) return 0;
    build_cb_cv((const nr_qw *)x->c, x->variant, d);
    if (x->variant & NRV_SKIN) memcpy(d->bones, x->bones, sizeof d->bones);
    return 1;
}

/* (rtnext, docs/RAYTRACING.md "RT12") the characters' current pose for the frame's TLAS: at the first record of a new frame
 * in the GS stream, every skinned record of that frame (the chain runs after the frame's records are built and filled) is
 * handed to the backend, which poses it (gpu_nr_rt_prepose).  Reads records only: no game state, no GS state */
static gpu_nr_draw g_pre;
static uint32_t g_pre_frame;
static uint64_t g_pre_st[2];   /* frames scanned, records handed */
static void rt_prepose_scan(gpu_renderer *gr, uint32_t frame)
{
    uint32_t i;
    g_pre_st[0]++;
    for (i = 0; i < NR_RECS; i++) {
        const nr_rec *q = &g_rec[i];
        const uint32_t id = q->id;
        const nr_mesh *m = q->mesh;
        if (!id || q->frame != frame || !q->filled || !m || !(q->variant & NRV_SKIN) || (q->variant & (NRV_SHADOW | NRV_LINES))) continue;
        g_pre.mesh.id = m->id;
        g_pre.mesh.vtx = m->vtx;
        g_pre.mesh.nvtx = m->nvtx;
        g_pre.mesh.stride = sizeof(nr_vtx);
        g_pre.mesh.idx = m->idx;
        g_pre.mesh.nidx = m->nidx;
        build_cb(q, &g_pre);
        memcpy(g_pre.bones, q->bones, sizeof g_pre.bones);
        g_pre.nbones_rows = NR_BONE_ROWS;
        if (q->id != id || q->frame != frame) continue;   /* (the slot was reused meanwhile) */
        gpu_nr_rt_prepose(gr, &g_pre);
        g_pre_st[1]++;
    }
}
/* (cut3d2; worker) a record's typed material state made current at this point of the stream: the items through
 * E1 (nr_imm.h nr_imm_apply_state; emurt gsin) */
static void mat_state_apply(const nr_rec *r, gpu_gs *gs)
{
#if NR_ONLY
    (void)gs;
    nr_imm_apply_state(r->mst, (int)r->mst_n);
    if (r->mst_n) { g_tcn.mst_applied++; g_tcn.mst_writes += r->mst_n; }
#else
    (void)r; (void)gs;
#endif
}
static void rec_draw(gpu_renderer *gr, gpu_gs *gs, uint32_t id);
static void gs_marker(void *user, gpu_renderer *gr, gpu_gs *gs, uint64_t value)
{
    uint32_t id = (uint32_t)value;
    (void)user;
    if (nr_mode() != NR_NATIVE) return;
    (void)gr; (void)gs; (void)id;
}
/* the native draw of record id (worker): from the marker's register write, or queued as a
 * typed draw at an order token (nr_api3d.h) */
static int proj_keep(void)
{
    static int k = -1;
    if (k < 0) { const char *e = getenv("RG_RT_PROJKEEP"); k = e && e[0] == '1'; }
    return k;
}
static void rec_draw(gpu_renderer *gr, gpu_gs *gs, uint32_t id)
{
    nr_rec *r;
    const nr_mesh *m;
    uint64_t t0, t1;
    if (!g_rec) return;
    r = rec_of(id);
    if (r->id != id) { g_st.stale_gs++; return; }
    if (!r->filled) { g_st.not_filled++; return; }
    if (r->part || !r->mesh) return;   /* (cut3d: typed particles are drawn by w_api3d_part) */
    if (r->frame != g_w_frame) { g_w_frame = r->frame; g_w_fseq++; }   /* (cut3d3) mesh GC: the worker's progress */
    mat_state_apply(r, gs);
    if (r->frame != g_pre_frame) {   /* (rtnext) a new frame's first record: its characters' poses first */
        g_pre_frame = r->frame;
        t0 = c3_begin();
        if (gpu_nr_rt_prepose_on(gr)) rt_prepose_scan(gr, r->frame);
        c3_end(C3_W_PREPOSE, t0);
    }
    t0 = c3_begin();
    if (r->variant & NRV_SHADOW) {
        frame_add(r, gr, gs, 0); draw_shadow(r, gr, gs); ip_note(r, gs);
        c3_cnt(C3X_W_SHADOW, 1);
        c3_end(C3_W_SHADOW, t0);
        return;
    }
    if (r->variant & NRV_LINES) {
        frame_add(r, gr, gs, 0); draw_lines(r, gr, gs); ip_note(r, gs);
        c3_cnt(C3X_W_LINES, 1);
        c3_end(C3_W_LINES, t0);
        return;
    }
    m = r->mesh;
    /* the state the skipped program would have set: the primitive and the attribute mode (header .x of the last
     * batch, 87.x) and the one-register packet (the fog colour) */
    st_game_word(NR_GW_PRIM, m->last_prim);
    st_game_word(NR_GW_PRIM_ATTR, r->c[NRQ_MAT].u[0]);
    (void)st_regdata(r);
    t1 = c3_begin();
    g_draw.mesh.id = m->id;
    g_draw.mesh.vtx = m->vtx;
    g_draw.mesh.nvtx = m->nvtx;
    g_draw.mesh.stride = sizeof(nr_vtx);
    g_draw.mesh.idx = m->idx;
    g_draw.mesh.nidx = m->nidx;
    build_cb(r, &g_draw);
    if (r->variant & NRV_SKIN) {
        memcpy(g_draw.bones, r->bones, sizeof g_draw.bones);
        g_draw.nbones_rows = NR_BONE_ROWS;
    } else {
        g_draw.nbones_rows = 0;
    }
    c3_end(C3_W_CB, t1);
    g_draw.cull = (r->variant & NRV_CULL) != 0 && g_cullmode != 0;
    g_draw.has_box = r->has_box && !g_nobox;
    memcpy(g_draw.box, r->box, sizeof g_draw.box);
    g_draw.cull_sign = r->c[NRQ_HAND].f[2] * ((r->c[NRQ_MAT].u[1] & 0x1000) ? -1.0f : 1.0f) * (g_cullmode < 0 ? -1.0f : 1.0f);
    if (g_dbg && (g_dbg > 1 || (r->variant & NRV_PROJ)) && g_dbgn < g_dbgmax) {
        /* RG_NR_DEBUG=2: the screen extent of every mesh from the native math on the CPU, and the GS state */
        float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f, z0 = 1e30f, z1 = -1e30f;
        uint32_t i, wneg = 0;
        for (i = 0; i < m->nvtx; i++) {
            const nr_vtx *x = &m->vtx[i];
            nr_vout e;
            int16_t pos[3] = { x->px, x->py, x->pz };
            int8_t nrm[3] = { x->nx, x->ny, x->nz };
            int16_t uv[2] = { x->u, x->v };
        uint8_t col[4] = { x->r, x->g, x->b, x->a };
            nr_meshvs_vertex(r->c, r->bones, r->variant, pos, nrm, uv, col, x->bone, x->wgt, &e);
            if (e.clip[3] <= 0) { wneg++; continue; }
            if (e.sx < x0) x0 = e.sx; if (e.sx > x1) x1 = e.sx;
            if (e.sy < y0) y0 = e.sy; if (e.sy > y1) y1 = e.sy;
            if (e.sz < z0) z0 = e.sz; if (e.sz > z1) z1 = e.sz;
        }
        g_dbgn++;
        const nr_draw_ctx *s0 = &nr_draw_cur()->c[0];
        const nr_prim_mode *pa = &nr_draw_cur()->prim_attr;
        fprintf(stderr, "nr draw %u: mesh %u group %08X var %02X nv %u | screen %.0f..%.0f x %.0f..%.0f z %.0f..%.0f w<=0 %u | "
                        "target %u/%u fmt %u mask %08X depth %u fmt %u test %u func %u write %u | atest %u func %u ref %u | "
                        "blend %u%u%u%u fix %u | attr ctx %u tex %u blend %u fog %u | offset %u %u\n",
                id, m->id, m->place, r->variant, m->nvtx, x0, x1, y0, y1, z0, z1, wneg,
                (unsigned)s0->color.base, (unsigned)s0->color.stride, (unsigned)s0->color.fmt, (unsigned)s0->color.write_mask,
                (unsigned)s0->depth.base, (unsigned)s0->depth.fmt, (unsigned)s0->depth.test, (unsigned)s0->depth.func,
                (unsigned)s0->depth.write, (unsigned)s0->atest.on, (unsigned)s0->atest.func, (unsigned)s0->atest.ref,
                (unsigned)s0->blend.a, (unsigned)s0->blend.b, (unsigned)s0->blend.c, (unsigned)s0->blend.d,
                (unsigned)s0->blend.fixed, (unsigned)pa->ctx, (unsigned)pa->textured, (unsigned)pa->blend, (unsigned)pa->fog,
                (unsigned)s0->offset.x, (unsigned)s0->offset.y);
        if (r->variant & NRV_PROJ)   /* (cut3d3) the projected-texture program's constants */
            fprintf(stderr, "nr proj %u: colour %g %g %g %g | cull %d sign %g | zscale %g zmax %g | texture %u/%u %ux%u fmt %u "
                            "wrap %u %u | proj rows %g %g %g / %g %g %g / %g %g %g / %g %g %g | prim %u 87.y %08X\n", id,
                    g_draw.cb[7][0], g_draw.cb[7][1], g_draw.cb[7][2], g_draw.cb[7][3], g_draw.cull, g_draw.cull_sign, g_draw.cb[10][0], g_draw.cb[10][1],
                    (unsigned)s0->tex.base, (unsigned)s0->tex.stride, (unsigned)s0->tex.w, (unsigned)s0->tex.h,
                    (unsigned)s0->tex.fmt, (unsigned)s0->smp.wrap_u, (unsigned)s0->smp.wrap_v,
                    g_draw.cb[12][0], g_draw.cb[12][1], g_draw.cb[12][2], g_draw.cb[13][0], g_draw.cb[13][1], g_draw.cb[13][2],
                    g_draw.cb[14][0], g_draw.cb[14][1], g_draw.cb[14][2], g_draw.cb[15][0], g_draw.cb[15][1], g_draw.cb[15][2],
                    m->last_prim, r->c[NRQ_MAT].u[1]);
        if (g_dbg > 2) {
            /* RG_NR_DEBUG=3: the camera's viewport columns qw12-15 (z, w), the clip
             * flags qw81.x, the guard band qw105 and the near-plane Z of the draw (R[10].w) */
            const nr_qw *c = r->c;
            fprintf(stderr, "nr cam %u: vp z %g %g %g %g w %g %g %g %g | 81.x %08X | 105 %g %g %g %g | 1.y %g | znear %g\n", id,
                    c[12].f[2], c[13].f[2], c[14].f[2], c[15].f[2], c[12].f[3], c[13].f[3], c[14].f[3], c[15].f[3],
                    c[NRQ_FLAGS].u[0], c[105].f[0], c[105].f[1], c[105].f[2], c[105].f[3], c[NRQ_ZMAX].f[1],
                    g_draw.cb[10][3]);
        }
    }
    if (nr_c3_on_ > 0) {
        /* (cut3d2 census) runs the device could draw with less: the same mesh as the record before
         * (instancing), also with the same material packet, also with the same constants but the
         * object rows 60-75 / 100-102 (a shared constant block + per-instance matrices) */
        static uint32_t lm, lmat;
        static nr_qw lc[NRQ_CONST_N];
        g_runs.recs++;
        if (m->id == lm) {
            g_runs.same_mesh++;
            if (r->src[6] == lmat) {
                g_runs.same_mat++;
                if (!memcmp(lc, r->c, 60 * sizeof(nr_qw)) && !memcmp(&lc[76], &r->c[76], 24 * sizeof(nr_qw)) &&
                    !memcmp(&lc[103], &r->c[103], 8 * sizeof(nr_qw)))
                    g_runs.same_const++;
            }
        }
        if (g_draw.cb[25][2] != 0.0f) g_runs.clip++;
        lm = m->id;
        lmat = r->src[6];
        memcpy(lc, r->c, sizeof lc);
    }
    /* (rtshadow) the game's projected shadow map (TaskDrawShadowMap_1f70f0: caster pass into the map and receiver pass,
     * both NRV_PROJ) gives way to the ray-traced character shadows, as the shadow volumes do (draw_shadow_im); the
     * skipped program's state above is kept.  $RG_RT_PROJKEEP=1: drawn anyway (the double shadow) */
    if ((r->variant & NRV_PROJ) && !proj_keep() && gpu_nr_rt_chars_shadow(gr)) { g_sh_rtsup++; g_st.drawn++; c3_end(C3_W_MESH, t0); return; }
    gpu_ip_set_mesh(id);   /* (interpolated presentation: the recorder tags the draw) */
    t1 = c3_begin();
    nr_c3_sample_enter();   /* (cut3d2) RG_NR_C3DSAMPLE */
    if (gpu_nr_submit(gr, &g_draw) < 0) g_st.gpu_fail++;
    else g_st.drawn++;
    nr_c3_sample_leave();
    c3_end(C3_W_SUBMIT, t1);
    gpu_ip_set_mesh(0);
    t1 = c3_begin();
    frame_add(r, gr, gs, 1);
    c3_end(C3_W_FADD, t1);
    t1 = c3_begin();
    ip_note(r, gs);
    c3_end(C3_W_IP, t1);
    c3_cnt(C3X_W_MESH, 1);
    c3_end(C3_W_MESH, t0);
}
const nr_frame *nr_frame_last(void) { return &g_fb[g_fb_cur ^ 1].f; }

/* ---- (cut3d) typed draws at order tokens (nr_api3d.h) ------------
 * EE, at the walker: everything the GS input got before the token is with the worker (the
 * walker flushed it); the draw follows it in the worker's queue.  Worker: the record's draw
 * with the GS state the stream left (the material's register packet: typed state is the 2D
 * lane's step), no register write, no record of the immediate decoder. */
#if NR_ONLY
/* a typed particle draw (worker): data = id, count, then count x 6 qwords.  What the particle
 * program's two packets did, without them: the one-register packet (qw41: FOGCOL, cleared by
 * 87.y bit 0x10; as the mesh draw), PRIM 4 + PRMODE 87.x, then per particle PRIM 4 and four
 * vertices (ST, RGBAQ, XYZF2: a strip of two triangles; ADC on all four = nothing drawn) */
static void w_api3d_part(void *user, const void *data)
{
    uint32_t hdr[2], k, i;
    gpu_renderer *gr = nr_gs_device();
    gpu_gs *gs = (gpu_gs *)nr_gs_state();
    const uint8_t *in = (const uint8_t *)data + 8;
    const nr_rec *r;
    nr_api3d_pmtx mt;
    uint64_t t0;
    (void)user;
    memcpy(hdr, data, 8);
    if (!gr || !gs || nr_mode() != NR_NATIVE || !g_rec) return;
    r = rec_of(hdr[0]);
    if (r->id != hdr[0] || !r->filled || !r->part) { g_a3.part_stale++; return; }
    nr_ip_w_settle();
    t0 = c3_begin();
    mat_state_apply(r, gs);   /* (cut3d2) */
    if (!st_regdata(r)) g_a3.part_regs++;
    st_prim(NR_PRIM_TRIANGLE_STRIP);
    st_game_word(NR_GW_PRIM_ATTR, r->c[NRQ_MAT].u[0] & 0xFFFFu);
    g_gen_n = 0;
    g_gen_anysw = 0;
    nr_api3d_part_mtx(r->c, &mt);
    for (k = 0; k < hdr[1]; k++) {
        nr_qw pi[6];
        nr_api3d_pquad q;
        gs_vertex v[4];
        uint32_t qb;
        memcpy(pi, in + (size_t)k * 96u, 96);
        nr_api3d_part_quad(r->c, &mt, pi, &q);
        for (i = 0; i < 4; i++) {
            memset(&v[i], 0, sizeof v[i]);
            v[i].x = (uint16_t)q.xyz[i][0];
            v[i].y = (uint16_t)q.xyz[i][1];
            v[i].z = ((uint32_t)q.xyz[i][2] >> 4) & 0xFFFFFFu;
            v[i].f = q.adc ? 0x00 : 0xFF;           /* XYZF2 word 3 = 0x8000 (ADC) / 0x7FFF */
            v[i].r = (uint8_t)q.rgba[0]; v[i].g = (uint8_t)q.rgba[1]; v[i].b = (uint8_t)q.rgba[2]; v[i].a = (uint8_t)q.rgba[3];
            v[i].q = q.st[i][2];
            v[i].s = q.st[i][0];
            v[i].t = q.st[i][1];
        }
        g_a3.part_quads++;
        c3_cnt(C3X_PART_QUADS, 1);
        if (q.adc) g_a3.part_adc++;
        else {
            gs_vertex t1[3] = { v[0], v[1], v[2] }, t2[3] = { v[1], v[2], v[3] };
            gen_prim(gr, gs, t1, NR_PRIM_TRIANGLE);
            gen_prim(gr, gs, t2, NR_PRIM_TRIANGLE);
        }
        /* the current q as the vertices leave it */
        memcpy(&qb, &v[3].q, 4);
        nr_draw_set_vertex_q(qb);
    }
    gen_flush(gr, gs);
    c3_end(C3_W_PART, t0);
}
static void w_api3d_draw(void *user, const void *data)
{
    uint32_t id;
    gpu_renderer *gr = nr_gs_device();
    nr_gs *gs = nr_gs_state();
    (void)user;
    memcpy(&id, data, 4);
    if (!gr || !gs || nr_mode() != NR_NATIVE) return;
    nr_ip_w_settle();   /* (interpolated presentation: a replay's in-between images out of the targets first) */
    rec_draw(gr, (gpu_gs *)gs, id);
}
#endif
void nr_api3d_draw(uint32_t id)
{
    c3_cnt(C3X_TOKENS, 1);
#if NR_ONLY
    if (g_rec && rec_of(id)->id == id && rec_of(id)->part) {
        /* typed particles: the particles travel in the worker's queue (the record keeps the constants) */
        const nr_rec *r = rec_of(id);
        uint32_t hdr[2] = { id, r->pin_n };
        nr_q_call2(w_api3d_part, NULL, hdr, 8, r->pin, r->pin_n * 96u);
        return;
    }
    /* (cut3d3) no marker form: queued (nothing is ever in flight ahead of it) */
    g_a3.queued++;
    nr_q_call(w_api3d_draw, NULL, &id, 4);
#endif
}
#else
const nr_frame *nr_frame_last(void) { static nr_frame none; return &none; }
void nr_api3d_draw(uint32_t id) { (void)id; }
#endif

void nr_runtime_gpu_config(struct gpu_config *gc)
{
#ifdef RG_HAVE_GPU
    (void)gc;   /* native draws work with either depth mode (nr_draw.hlsl NR_ZROV) */
#else
    (void)gc;
#endif
}

/* The lens-flare depth probe and other local->host reads (libgraph
 * rg_gs_store_hook, docs/NATIVE-RENDER.md "Lens-flare depth probe"): the GS
 * worker finishes what is queued (the frame the probe reads), then the
 * transfer is made on the model directly: the renderer serves the read from
 * its early copy of the depth target (deterministic: exactly the bytes the
 * VIF1 FIFO path delivers), no DMA, no VIF1, no FIFO. */
static uint64_t g_store_n;
#if defined(RG_HAVE_GPU) && NR_ONLY
/* Probe reads off the EE's wait (docs/NATIVE-RENDER.md "Interpolation throughput (2026-10-30)",
 * "Probe drain"): with probe lag in force (real-time play: gpu_config.probe_lag) a small depth read
 * (the lens flare's 8x8 probes) is queued to the GS worker, which makes it at its place in the GS
 * stream into a result slot (gpu_mem_read with probe lag: the previous probe group's copy, no GPU
 * wait), and the EE is answered at once with the result of the previous read of the same rectangle
 * (one probe group of the EE's own sequence earlier; waiting only if the worker has not reached
 * that one yet: a frame behind).  The answer is a function of the GS stream (deterministic); the
 * EE never drains the worker for a probe, so the worker's presents keep their slots.  The first
 * read of a rectangle (and one whose earlier result was recycled) is served at once as before
 * (drain).  Tests, traces and save states run without probe lag: exact reads, unchanged.
 * $RG_PROBE_ASYNC=0: off (control). */
#define PROBE_SLOTS 64u
#define PROBE_BYTES 1024
typedef struct probe_req { uint32_t seq; int bytes; gs_mem_rect rc; } probe_req;
static struct {
    uint8_t buf[PROBE_SLOTS][PROBE_BYTES];
    volatile uint32_t done[PROBE_SLOTS];   /* (worker) the seq whose result the slot holds */
    int rc[PROBE_SLOTS];
} g_pr;
typedef struct probe_key { gs_mem_rect rc; int bytes; uint32_t seq; uint64_t mark; } probe_key;
static probe_key g_pk[32];
static int g_npk;
static uint32_t g_pseq;
static uint64_t g_probe_async, g_probe_first, g_probe_waited;
static void w_probe(void *user, const void *data)
{
    probe_req q;
    uint32_t k;
    (void)user;
    memcpy(&q, data, sizeof q);
    k = q.seq % PROBE_SLOTS;
    g_pr.rc[k] = gpu_mem_read(g_store_gr, &q.rc, g_pr.buf[k], (uint32_t)q.bytes);
    __atomic_store_n(&g_pr.done[k], q.seq, __ATOMIC_RELEASE);
}
static int probe_async(const gs_mem_rect *rc, void *dst, int bytes, int fifo_bytes)
{
    static int on = -1;
    probe_req q;
    probe_key *e = NULL;
    int i, r;
    if (on < 0) { const char *x = getenv("RG_PROBE_ASYNC"); on = !(x && x[0] == '0'); }
    if (!on || !g_store_gr || !gpu_probe_lag_on(g_store_gr) || fifo_bytes > PROBE_BYTES || !nr_q_on()) return -1;
    if ((rc->psm & 0x30) != 0x30 || rc->w > 16 || rc->h > 16) return -1;   /* (the probe lag's own test) */
    for (i = 0; i < g_npk; i++)
        if (!memcmp(&g_pk[i].rc, rc, sizeof *rc) && g_pk[i].bytes == fifo_bytes) { e = &g_pk[i]; break; }
    if (!e) {
        if (g_npk >= (int)(sizeof g_pk / sizeof g_pk[0])) return -1;
        e = &g_pk[g_npk++];
        memset(e, 0, sizeof *e);
        e->rc = *rc;
        e->bytes = fifo_bytes;
    }
    q.seq = ++g_pseq;
    q.bytes = fifo_bytes;
    q.rc = *rc;
    nr_q_call(w_probe, NULL, &q, sizeof q);
    if (!e->seq || g_pseq - e->seq >= PROBE_SLOTS) {
        /* first read of this rectangle (or its last result recycled): this read's own result */
        e->seq = q.seq;
        e->mark = nr_q_mark();
        nr_q_wait_mark(e->mark);
        g_probe_first++;
    } else {
        uint32_t k = e->seq % PROBE_SLOTS;
        if (__atomic_load_n(&g_pr.done[k], __ATOMIC_ACQUIRE) != e->seq) { nr_q_wait_mark(e->mark); g_probe_waited++; }
        memcpy(dst, g_pr.buf[k], (size_t)bytes);
        r = g_pr.rc[k] != 0 ? -2 : 0;
        e->seq = q.seq;
        e->mark = nr_q_mark();
        g_probe_async++;
        return r == 0 ? 0 : 1;   /* (1: the read failed then: the caller's -1) */
    }
    {
        uint32_t k = e->seq % PROBE_SLOTS;
        if (g_pr.rc[k] != 0) return 1;
        memcpy(dst, g_pr.buf[k], (size_t)bytes);
        return 0;
    }
}
#endif
#ifdef RG_HAVE_GPU
static int native_readback(const nr_readback *q, void *dst)
{
    static uint8_t *buf;
    static int cap;
    gpu_gs *gs = g_store_gr ? gpu_attached_state(g_store_gr) : NULL;
    const int bytes = q->bytes, fifo_bytes = q->fifo_bytes;
    if (!gs || bytes <= 0 || fifo_bytes < bytes) return -1;
    if (fifo_bytes > cap) {
        free(buf);
        buf = (uint8_t *)malloc((size_t)fifo_bytes);
        cap = buf ? fifo_bytes : 0;
        if (!buf) return -1;
    }
#if NR_ONLY
    {
        /* the device reads the rectangle from the GPU (early copy of its pages) once the worker
         * has run what is queued; (gsm stage C) the request's typed reference as the device's rectangle */
        gs_mem_rect rc;
        rc.bp = q->src.base & 0x3FFFu;
        rc.bw = ((uint32_t)q->src.stride >> 6) & 0x3Fu;
        rc.psm = (int)(nr_tf_to_game(q->src.fmt) & 0x3Fu);
        rc.x = (uint32_t)q->x & 0x7FFu;
        rc.y = (uint32_t)q->y & 0x7FFu;
        rc.w = (uint32_t)q->w & 0xFFFu;
        rc.h = (uint32_t)q->h & 0xFFFu;
        nr_ip_settle();   /* (an interpolated image in the device: the exact frame first) */
        {
            int r = probe_async(&rc, dst, bytes, fifo_bytes);
            if (r == 0) { g_store_n++; return 0; }
            if (r > 0) return -1;
        }
        nr_q_drain();
        if (gpu_mem_read(g_store_gr, &rc, buf, (uint32_t)fifo_bytes) != 0) return -1;
    }
#else
    {
        /* (the oracle twin: the GS model's FIFO read, by its registers) */
        const uint64_t bitblt = (uint64_t)(q->src.base & 0x3FFFu) | ((uint64_t)(((uint32_t)q->src.stride >> 6) & 0x3Fu) << 16) |
                                ((uint64_t)(nr_tf_to_game(q->src.fmt) & 0x3Fu) << 24);
        const uint64_t trxpos = (uint64_t)((uint32_t)q->x & 0x7FFu) | ((uint64_t)((uint32_t)q->y & 0x7FFu) << 16);
        const uint64_t trxreg = (uint64_t)((uint32_t)q->w & 0xFFFu) | ((uint64_t)((uint32_t)q->h & 0xFFFu) << 32);
        gs_async_drain(gs);
        gs_write_reg(gs, GS_BITBLTBUF, bitblt);
        gs_write_reg(gs, GS_TRXPOS, trxpos);
        gs_write_reg(gs, GS_TRXREG, trxreg);
        gs_write_reg(gs, GS_TRXDIR, 1);
        if ((int)gs_read_fifo(gs, buf, (uint32_t)fifo_bytes) < fifo_bytes) return -1;
    }
#endif
    memcpy(dst, buf, (size_t)bytes);
    g_store_n++;
    return 0;
}
#if !RG_NATIVE_ONLY
/* (the oracle twin's libgraph: the game's transfer words -> the typed request) */
static int native_store_words(uint64_t bitblt, uint64_t trxpos, uint64_t trxreg, void *dst, int bytes, int fifo_bytes)
{
    nr_readback q;
    memset(&q, 0, sizeof q);
    q.src.base = (uint32_t)(bitblt & 0x3FFF);
    q.src.stride = (uint16_t)(((bitblt >> 16) & 0x3F) << 6);
    q.src.fmt = nr_tf_from_game((uint32_t)((bitblt >> 24) & 0x3F));
    q.x = (int)(trxpos & 0x7FF);
    q.y = (int)((trxpos >> 16) & 0x7FF);
    q.w = (int)(trxreg & 0xFFF);
    q.h = (int)((trxreg >> 32) & 0xFFF);
    q.bytes = bytes;
    q.fifo_bytes = fifo_bytes;
    return native_readback(&q, dst);
}
#endif
#endif
int (*nr_native_readback_fn(void))(const nr_readback *, void *)
{
#ifdef RG_HAVE_GPU
    const char *e = getenv("RG_NR_STORE");
    if (nr_mode() != NR_NATIVE || (e && e[0] == '0')) return NULL;
    return native_readback;
#else
    return NULL;   /* no renderer to serve the read: the DMA path */
#endif
}
#if !RG_NATIVE_ONLY
int (*nr_native_store_fn(void))(uint64_t, uint64_t, uint64_t, void *, int, int)
{
#ifdef RG_HAVE_GPU
    return nr_native_readback_fn() ? native_store_words : NULL;
#else
    return NULL;
#endif
}
#endif

void nr_runtime_attach_gpu(struct gpu_renderer *r)
{
#ifdef RG_HAVE_GPU
    if (!active() || !r) return;
    {
        const char *f = getenv("RG_NR_FAULT");
        g_fault = f ? atoi(f) : 0;
        f = getenv("RG_NR_DEBUG");
        g_dbg = f ? atoi(f) : 0;
        f = getenv("RG_NR_DEBUG_MAX");
        if (f) g_dbgmax = atoi(f);
        f = getenv("RG_NR_CULL");
        if (f) g_cullmode = atoi(f);
        f = getenv("RG_NR_NOBOX");
        g_nobox = f && atoi(f) != 0;
        f = getenv("RG_NR_NOSWAP");
        g_noswap = f && atoi(f) != 0;
    }
    gpu_set_native_handler(r, gs_marker, NULL);
    g_store_gr = r;
    g_attached = 1;
#else
    (void)r;
#endif
}

static int cen_cmp(const void *a, const void *b)
{
    uint64_t x = ((const uint64_t *)a)[0], y = ((const uint64_t *)b)[0];
    return x < y ? 1 : x > y ? -1 : 0;
}

void nr_runtime_stats(FILE *f)
{
    nr_ip_stats(f);   /* interpolated presentation (when on) */
    if (g_cen_n && f) {
        /* sort by draws (n), descending */
        static uint64_t ord[NR_CEN][2];
        int i;
        uint64_t tot = 0, nat = 0;
        for (i = 0; i < g_cen_n; i++) { ord[i][0] = g_cen[i].n; ord[i][1] = (uint64_t)i; tot += g_cen[i].n; nat += g_cen[i].native; }
        qsort(ord, (size_t)g_cen_n, sizeof ord[0], cen_cmp);
        fprintf(f, "native render census: %llu mesh draws, %llu native (%.1f %%); material keys (row lod k4 k5: draws native variant):\n",
                (unsigned long long)tot, (unsigned long long)nat, tot ? 100.0 * (double)nat / (double)tot : 0.0);
        for (i = 0; i < g_cen_n && i < 40; i++) {
            int k = (int)ord[i][1];
            fprintf(f, "  %u %u %u %u: %llu %llu %d\n",
                    (g_cen[k].key >> 12) & 0xFFFu, (g_cen[k].key >> 8) & 15u, (g_cen[k].key >> 4) & 15u, g_cen[k].key & 15u,
                    (unsigned long long)g_cen[k].n, (unsigned long long)g_cen[k].native, g_cen[k].variant);
        }
    }
    const nr_mesh_stats *ms = nr_mesh_get_stats();
    if (!active() || !f) return;
    nr_c3_stats(f, g_frame_no);   /* (cut3d census, RG_NR_C3DPROF) */
    nr_c3_sample_dump();        /* (cut3d2) RG_NR_C3DSAMPLE */
    if (g_runs.recs)
        fprintf(f, "cut3d2 runs: mesh records %llu, same mesh as the record before %llu, and the same material %llu, and the same "
                   "constants but the object rows %llu; with the VU clipper (geometry shader) %llu\n",
                (unsigned long long)g_runs.recs, (unsigned long long)g_runs.same_mesh, (unsigned long long)g_runs.same_mat,
                (unsigned long long)g_runs.same_const, (unsigned long long)g_runs.clip);
    if (nr_api3d_level())
        fprintf(f, "native render API 3D (level %d): typed draws queued %llu, as marker writes (PATH2 busy) %llu\n",
                nr_api3d_level(), (unsigned long long)g_a3.queued, (unsigned long long)g_a3.fallback);
    if (nr_api3d_level())
        fprintf(f, "native render API 3D: typed particle draws %llu (%llu particles in; refused: %llu, drawn through the packets), "
                   "worker: quads %llu (%llu outside the guard band), stale %llu, register packets other than FOGCOL %llu\n",
                (unsigned long long)g_a3.part_recs, (unsigned long long)g_a3.part_in, (unsigned long long)g_a3.part_refused,
                (unsigned long long)g_a3.part_quads, (unsigned long long)g_a3.part_adc, (unsigned long long)g_a3.part_stale,
                (unsigned long long)g_a3.part_regs);
    if (nr_api3d_level()) {
        /* (cut3d2) kinds: camera view light object info skin material shadow-light-region */
        int k;
        fprintf(f, "native render API 3D typed constants: interpreter calls 0 (no interpreter: deleted); typed");
        for (k = 0; k < 8; k++) fprintf(f, " %llu", (unsigned long long)g_tcn.typed[k]);
        fprintf(f, "; interpreted (no builder rows)");
        for (k = 0; k < 8; k++) fprintf(f, " %llu", (unsigned long long)g_tcn.interp[k]);
        fprintf(f, " (camera view light object info skin material light-region)");
        fprintf(f, "\n");
        nr_tc_stats(f);
    }
    if (nr_api3d_level())
        fprintf(f, "native render API 3D typed material state: records with typed state %llu (their register packets not sent), "
                   "without (packet sent) %llu; worker: states set %llu (%llu register values)\n",
                (unsigned long long)g_tcn.mst_rec, (unsigned long long)g_tcn.mst_none, (unsigned long long)g_tcn.mst_applied,
                (unsigned long long)g_tcn.mst_writes);
    if (nr_api3d_level())
        fprintf(f, "native render API 3D mesh identity from the builder: groups prepared %llu (parsed at load %llu, %.1f MB; replaced an older "
                   "mesh %llu), lookups answered from a prepared group %llu of %llu, parsed at draw time: other skin variant %llu, "
                   "not prepared (refused) %llu; meshes given geometric normals (parts without a normal array) %llu\n",
                (unsigned long long)ms->built, (unsigned long long)ms->built_decodes, (double)ms->load_bytes / 1e6,
                (unsigned long long)ms->built_replaced, (unsigned long long)ms->built_hits, (unsigned long long)ms->lookups,
                (unsigned long long)ms->late_variant, (unsigned long long)ms->late_unknown, (unsigned long long)ms->baked);
    if (nr_api3d_level())
        fprintf(f, "native render API 3D level 9: constant packets emptied %llu (material static rows %llu; not readable %llu), "
                   "constants refused (no builder rows) %llu\n",
                (unsigned long long)g_l9.done[0], (unsigned long long)g_l9.done[1], (unsigned long long)g_l9.not_ret,
                (unsigned long long)g_l9.refused);
    if (g_emit[0][0] + g_emit[0][1] + g_emit[1][0] + g_emit[1][1])
        fprintf(f, "native render emitters (cut3d3): effect-model nodes %llu native, %llu left to VU1; shadow-caster meshes %llu native, %llu left to VU1\n",
                (unsigned long long)g_emit[0][1], (unsigned long long)g_emit[0][0], (unsigned long long)g_emit[1][1],
                (unsigned long long)g_emit[1][0]);
    if (g_proj_used + g_proj_none)
        fprintf(f, "native render: projected-texture draws (NRV_PROJ) with the context's texture matrix %llu, with the light rows %llu", (unsigned long long)g_proj_used, (unsigned long long)g_proj_none), fputc(10, f);
    if (g_xrow_used)
        fprintf(f, "native render: per-node constant rows applied (effect models, nr_api3d_row_next) %llu\n", (unsigned long long)g_xrow_used);
    if (ms->bone_row_hi)   /* (cut3d5) */
        fprintf(f, "native render mesh decoder: skin records name bone rows %u..%u (block %d..%d)\n", ms->bone_row_lo,
                ms->bone_row_hi + 3, NR_BONE_ROW0, NR_BONE_ROW0 + NR_BONE_ROWS - 1);
    if (ms->uvwide || ms->bad)
        fprintf(f, "native render mesh decoder: refused %llu, UVs above 32767 (stored minus 32768, NRV_UVWIDE) %llu decodes\n",
                (unsigned long long)ms->bad, (unsigned long long)ms->uvwide);
    if (nr_api3d_level())
        fprintf(f, "native render API 3D typed shadow state: fan register packets from state %llu, parsed from rows 35 / 38 %llu\n",
                (unsigned long long)g_tcn.sh_typed, (unsigned long long)g_tcn.sh_parsed);
    nr_imm_stats(f);
    nr_fx_stats(f);
    nr_mem_stats(f);
    mgc_stats(f);
#ifdef RG_HAVE_GPU
    if (g_store_n) fprintf(f, "native render: local->host reads served natively (no VIF1/FIFO) %llu\n",(unsigned long long)g_store_n);
#endif
#if defined(RG_HAVE_GPU) && NR_ONLY
    if (g_probe_async || g_probe_first)
        fprintf(f, "native render: probe reads off the EE's wait %llu (first of a rectangle %llu, waited for the worker %llu)\n",
                (unsigned long long)g_probe_async, (unsigned long long)g_probe_first, (unsigned long long)g_probe_waited);
#endif
    fprintf(f, "native render: meshes %llu recorded %llu (fallback: variant %llu mesh %llu off %llu); "
               "drawn %llu (not filled %llu, stale %llu, gpu fail %llu); "
               "mesh cache: lookups %llu parses %llu refused %llu\n",
            (unsigned long long)g_st.meshes, (unsigned long long)g_st.recorded,
            (unsigned long long)g_st.fallback_variant, (unsigned long long)g_st.fallback_mesh,
            (unsigned long long)g_st.fallback_off, (unsigned long long)g_st.drawn,
            (unsigned long long)g_st.not_filled, (unsigned long long)g_st.stale_gs,
            (unsigned long long)g_st.gpu_fail, (unsigned long long)ms->lookups,
            (unsigned long long)ms->decodes, (unsigned long long)ms->bad);
    {
        int k;
        fprintf(f, "native render constants (%s): model items %llu (no camera %llu, no view %llu, no light %llu); scan failures model",
                "game",
                (unsigned long long)g_cst.models, (unsigned long long)g_cst.no_cam, (unsigned long long)g_cst.no_view,
                (unsigned long long)g_cst.no_light);
        for (k = 1; k < 12; k++) if (g_cst.model_fail[k]) fprintf(f, " [%s] %llu", const_fail_name(k), (unsigned long long)g_cst.model_fail[k]);
        fprintf(f, ", material");
        for (k = 1; k < 12; k++) if (g_cst.mat_fail[k]) fprintf(f, " [%s] %llu", const_fail_name(k), (unsigned long long)g_cst.mat_fail[k]);
        fprintf(f, "; meshes left emulated %llu\n", (unsigned long long)g_st.fallback_const);
        if (g_nst.view_bad || g_nst.uncopyable || g_nst.req_unknown)
            fprintf(f, "native render constants notes (typed rows): %llu named (%llu without registered rows), applied camera %llu "
                    "light %llu view %llu; request view keys %llu (not noted %llu: in place %llu, neither %llu); request light "
                    "keys %llu (not noted %llu: in place %llu)\n",
                    (unsigned long long)g_nst.notes, (unsigned long long)g_nst.uncopyable, (unsigned long long)g_nst.used_cam,
                    (unsigned long long)g_nst.used_light, (unsigned long long)g_nst.used_view, (unsigned long long)g_nst.req_view,
                    (unsigned long long)g_nst.view_unknown, (unsigned long long)g_nst.view_inplace, (unsigned long long)g_nst.view_bad,
                    (unsigned long long)g_nst.req_light, (unsigned long long)g_nst.req_unknown, (unsigned long long)g_nst.req_inplace);
    }
    if (g_cs.resets || g_cs.sprites_native || g_cs.sprites_vu)
        fprintf(f, "native render composite (%s): clip ranges %llu, sprites native %llu (%llu strips, %llu empty) / not built %llu; "
                   "refused meshes in a clip range: Z-scale %llu, other %llu\n",
                "native",
                (unsigned long long)g_cs.resets, (unsigned long long)g_cs.sprites_native, (unsigned long long)g_cs.strips,
                (unsigned long long)g_cs.empty, (unsigned long long)g_cs.sprites_vu, (unsigned long long)g_cs.refused_in_range,
                (unsigned long long)g_cs.emu_noz);
#ifdef RG_HAVE_GPU
    if (g_gen_runs)
        fprintf(f, "native render generated primitives (shadow faces, line strands): %llu native, %llu not drawn, %llu runs\n",
                (unsigned long long)g_gen_nat, (unsigned long long)g_gen_emu, (unsigned long long)g_gen_runs);
    if (g_ln_recs)
        fprintf(f, "native render line strands: records %llu, lines %llu\n", (unsigned long long)g_ln_recs,
                (unsigned long long)g_ln_lines);
    if (g_sh_faces || g_sh_bad)
        fprintf(f, "native render shadow volumes: faces %llu, triangles %llu, state packets not covered %llu; records left to the ray-traced shadows %llu\n",
                (unsigned long long)g_sh_faces, (unsigned long long)g_sh_tris, (unsigned long long)g_sh_bad, (unsigned long long)g_sh_rtsup);
#endif
}

#if !NR_ONLY
/* (lane orc) the oracle twin's adapter (nr_orc3d.c) reads a typed draw's record */
int nr_orc_rec3d(uint32_t id, nr_orc3d_rec *o)
{
    const nr_rec *r;
    if (!g_rec || !id) return -1;
    r = rec_of(id);
    if (r->id != id) return -1;
    o->variant = r->variant; o->part = r->part; o->xrows = r->xrows;
    o->place = r->mesh ? r->mesh->place : 0;
    o->c = r->c; o->bones = r->bones; o->bones_hi = r->bones_hi; o->src = r->src;
    o->pin = r->pin; o->pin_n = r->part ? r->pin_n : 0;
    return 0;
}
#endif
