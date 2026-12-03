/* SPDX-License-Identifier: CC0-1.0 */
/* Immediate draws (nr_imm.h; lane emurt gsin 2026-11-20, successor of nr_im.c). */
#include "nr_imm.h"
#include "nr_api.h"
#include "nr_cmd.h"
#include "nr.h"
#include "nr_q.h"
#include "nr_display.h"
#include "../../../include/port/rg_fl.h"   /* (rg_native_render has no include/ on its path) */
#if !(defined(RG_NATIVE_ONLY) && RG_NATIVE_ONLY)
#include "nr_oracle_gs.h"   /* (lane orc) the oracle twin's consumer of the list */
#endif

#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(RG_NATIVE_ONLY) && RG_NATIVE_ONLY && defined(RG_HAVE_GPU)
#define IMM_DEV 1
#include "gs.h"         /* the device's vertex type (gs_vertex) and primitive classes */
#include "gpu.h"
#include "nr_draw.h"
#include "nr_texstore.h"
#include "nr_sfx.h"
#include "nr_interp.h"
#else
#define IMM_DEV 0
#endif

/* ---- records ------------------------------------------------------------------------------------------------------
 * A ring of 16-byte entries written by the game thread and read by the worker (which lags by at most about a field;
 * the ring holds many frames).  An entry is an item (nr_api_item, as the producer made it) or a nested record. */
#define IMM_RING (1u << 21)          /* entries: 32 MB */
#define IMM_RECS 65536u
enum { E_ITEM = 0, E_RUN = 1 };
typedef struct imm_ent {
    nr_api_item it;                  /* E_ITEM; E_RUN: it.raw = the nested record's id, it.op = NRA_NOP */
} imm_ent;
typedef char imm_ent_is_16[sizeof(imm_ent) == 16 ? 1 : -1];
#define ENT_RUN_OP 0xFEu             /* (an item kind no producer makes: the nested record entry) */
#define ENT_RUN_OP_ ENT_RUN_OP
typedef struct imm_rec {
    uint32_t id;
    uint32_t n;                      /* entries */
    uint64_t start;                  /* ring position */
    int comp;                        /* the session carried the offscreen composite's program */
    int xs;                          /* bit 0: squeezed in X by the layout, bit 1: scaled in Y */
    const char *task;                /* the game task that built it */
    uint32_t frame;                  /* game frame (nr_frame_no) */
    int kind;                        /* 0 a game list, 1 a session, 2 a run */
    int nodraw;                      /* a game state list: its vertex items draw nothing (they never did) */
} imm_rec;
static imm_ent *g_ring;
static uint64_t g_wpos;              /* game thread: next ring entry (monotonic) */
static imm_rec *g_recs;
static uint32_t g_next = 1;
static int g_xs_pending;

static const char *g_task;
const char *nr_imm_task(const char *name) { const char *o = g_task; g_task = name; return o; }
const char *nr_imm_task_peek(void) { return g_task; }
void nr_imm_note_xscaled(void) { g_xs_pending |= 1; }
void nr_imm_note_yscaled(void) { g_xs_pending |= 2; }

static struct {
    uint64_t runs, run_items, run_abort, run_other, sess, sess_pure, sess_empty, sess_foreign, sess_over, sess_segs,
             sess_items, game_recs, game_items, queued, ee_drop;
    uint64_t w_runs, w_stale, w_items, w_prims, w_kicks, batches, prims_drawn, refused, skipped, kept, flush_state,
             flush_tex, flush_prim, flush_attr, flush_full, flush_end, joined, frozen, thawed, copies;
    uint64_t sfx_skipped, sfx_zonly, sfx_box, sfx_hires, sfx_focus;
} g_st;

static int ring_init(void)
{
    if (!g_ring) {
        g_ring = (imm_ent *)malloc((size_t)IMM_RING * sizeof *g_ring);
        g_recs = (imm_rec *)calloc(IMM_RECS, sizeof *g_recs);
        if (!g_ring || !g_recs) { free(g_ring); free(g_recs); g_ring = NULL; g_recs = NULL; return 0; }
    }
    return 1;
}
int nr_imm_on(void)
{
#if IMM_DEV
    return nr_mode() == NR_NATIVE;
#elif !(defined(RG_NATIVE_ONLY) && RG_NATIVE_ONLY)
    return nr_orc_on();   /* (lane orc) the oracle twin keeps the records for its GS-model adapter */
#else
    return 0;
#endif
}
static void put_item(const nr_api_item *it)
{
    g_ring[g_wpos & (IMM_RING - 1)].it = *it;
    g_wpos++;
}
/* the record's state items so far, by kind: a plain state item equal to the record's last item of its kind is left out
 * (the worker would find the state as it is and do nothing; nested records and the record's start forget) */
static struct { uint8_t have[256]; nr_api_item last[256]; } g_dd;
static void dd_reset(void) { memset(g_dd.have, 0, sizeof g_dd.have); }
static int dd_plain(uint32_t op)
{
    uint32_t k = op & 0x7Fu;
    if (op == 0xFFu || op == ENT_RUN_OP_ || k <= NRA_VTX || k == NRA_TEX || k == NRA_TEX + 1 || k == NRA_MARK ||
        (k >= NRA_COPY_AREAS && k <= NRA_COPY_DIR))
        return 0;
    return 1;
}
static void put_item_dd(const nr_api_item *it)
{
    if (it->op == NRA_NOP) { g_st.ee_drop++; return; }   /* (no effect on the worker) */
    if (dd_plain(it->op)) {
        if (g_dd.have[it->op] && memcmp(&g_dd.last[it->op], it, sizeof *it) == 0) { g_st.ee_drop++; return; }
        g_dd.have[it->op] = 1;
        g_dd.last[it->op] = *it;
    }
    put_item(it);
}
static void put_run(uint32_t id)
{
    nr_api_item it;
    dd_reset();   /* (the nested record may leave any state) */
    memset(&it, 0, sizeof it);
    it.op = ENT_RUN_OP;
    it.raw = id;
    put_item(&it);
}
static uint32_t rec_make2(uint64_t start, int kind, int xs, const char *task, int comp, int nodraw)
{
    uint32_t id = g_next++;
    imm_rec *r;
    if (g_next >= 0x7FFFFFFFu) g_next = 1;
    r = &g_recs[id % IMM_RECS];
    r->id = id;
    r->n = (uint32_t)(g_wpos - start);
    r->start = start;
    r->comp = comp;
    r->xs = xs;
    r->task = task;
    r->frame = nr_frame_no();
    r->kind = kind;
    r->nodraw = nodraw;
    return id;
}
#define rec_make(st, k, xs, t, c) rec_make2(st, k, xs, t, c, 0)
/* an E2 record at a place of the game's list */
static void fl_put(void *place, uint16_t kind, uint16_t flags, uint32_t id, uint32_t span)
{
    nr_cmd c;
    memset(&c, 0, sizeof c);
    c.kind = kind;
    c.flags = flags;
    c.id = id;
    c.span = span;
    rg_fl_put(rg_fl_list_of(place), &c);
}

/* ---- runs: consecutive closed segments of one builder ---------------------------------------------------------- */
static struct {
    void *pkt;                       /* the builder with an open run */
    uint8_t *slot;                   /* its slot (3 qwords) */
    const uint8_t *top;              /* where the next segment of the run starts */
    uint64_t start;
    uint32_t ids[4096];              /* the session's runs (their layout flags: nr_imm_end_prim) */
    int nids;
} g_run;
static const void *g_ra;
static int g_lay;
void nr_imm_caller(const void *ra, int layout_scans) { g_ra = ra; g_lay = layout_scans; }

/* the raw session's segments (one builder's session: GsPktInit .. DrawListEndPrim) */
typedef struct sj_seg { uint8_t *slot; uint32_t first, n; int run, comp; uint32_t run_id; } sj_seg;
#define SJ_SEGS 2048
static struct {
    void *pkt;
    nr_api_item *it;
    uint32_t nit, cap;
    sj_seg seg[SJ_SEGS];
    int nseg, over, dead, ended;
    void *end_place;                 /* where the session's list end stands (nr_imm_session_end) */
} g_sj;

int nr_imm_raw_on(void) { return nr_imm_on(); }
static void sj_reset(void)
{
    g_sj.nseg = 0; g_sj.nit = 0; g_sj.over = 0; g_sj.dead = 0; g_sj.ended = 0;
    g_sj.pkt = NULL;
    g_sj.end_place = NULL;
}
static int sj_owner(void *pkt)
{
    if (g_sj.pkt == pkt) return 1;
    if (g_sj.nseg && !g_sj.ended) return 0;   /* another builder's session holds the journal */
    sj_reset();
    g_sj.pkt = pkt;
    return 1;
}
static void sj_run_slot(void *pkt, uint8_t *slot)
{
    if (!nr_imm_raw_on() || !sj_owner(pkt)) return;
    if (g_sj.nseg >= SJ_SEGS) { g_sj.over = 1; g_st.sess_over++; return; }
    g_sj.seg[g_sj.nseg].slot = slot; g_sj.seg[g_sj.nseg].first = g_sj.nit; g_sj.seg[g_sj.nseg].n = 0;
    g_sj.seg[g_sj.nseg].run = 1; g_sj.seg[g_sj.nseg].comp = 0; g_sj.seg[g_sj.nseg].run_id = 0;
    g_sj.nseg++;
}

static void run_finish(void)
{
    uint32_t id;
    int k;
    id = rec_make(g_run.start, 2, g_xs_pending, g_task, 0);
    fl_put(g_run.slot, NR_CMD_PRIMS, 0, id, 48);
    for (k = g_sj.nseg - 1; k >= 0; k--)   /* (the session's run slot: its record, nested at EndPrim) */
        if (g_sj.seg[k].run && g_sj.seg[k].slot == g_run.slot) { g_sj.seg[k].run_id = id; break; }
    if (g_run.nids < (int)(sizeof g_run.ids / sizeof g_run.ids[0])) g_run.ids[g_run.nids++] = id;
    g_run.pkt = NULL;
    g_st.runs++;
}

int nr_imm_can_take(void *pkt) { return nr_imm_on() && ring_init() && (!g_run.pkt || g_run.pkt == pkt); }

int nr_imm_close_items(void *pkt, void *base_, const nr_api_item *items, int n, uint32_t qw)
{
    const uint8_t *base = (const uint8_t *)base_;
    int newrun, k;
    if (!nr_imm_on() || qw < 3 || !ring_init()) return 0;
    if (g_run.pkt && g_run.pkt != pkt) { g_st.run_other++; return 0; }
    if (g_run.pkt && base != g_run.top) run_finish();   /* something else went into the list: the run ends before it */
    newrun = !g_run.pkt;
    if (newrun) { g_run.start = g_wpos; dd_reset(); }
    for (k = 0; k < n; k++) put_item_dd(&items[k]);
    g_st.run_items += (uint64_t)n;
    (void)g_ra; (void)g_lay;
    if (newrun) {
        g_run.pkt = pkt;
        g_run.slot = (uint8_t *)base_;
        g_run.top = base + 48;
        sj_run_slot(pkt, (uint8_t *)base_);
        return 2;
    }
    return 1;
}
void nr_imm_end(void *pkt)
{
    if (g_run.pkt && g_run.pkt == pkt) run_finish();
    if (g_sj.pkt == pkt) g_sj.ended = 1;
}
void nr_imm_session_end(void *pkt, void *place)
{
    fl_put(place, NR_CMD_LIST_END, 0, 0, 16);
    if (g_sj.pkt == pkt) g_sj.end_place = place;
}
void nr_imm_abort(void *pkt)
{
    g_run.nids = 0;   /* (a session begins: runs left here ended without an EndPrim) */
    if (g_run.pkt && g_run.pkt == pkt) {
        g_wpos = g_run.start;   /* the builder is initialised again with a run open: its session was never ended */
        g_run.pkt = NULL;
        g_st.run_abort++;
    }
    /* this builder's session begins: journals another builder left without an EndPrim stay until that builder's
     * next session; a session that ended without one is spent */
    if (g_sj.pkt == pkt || !g_sj.nseg || g_sj.ended) sj_reset();
}

int nr_imm_raw_can_take(void *pkt)
{
    return nr_imm_raw_on() && ring_init() && (!g_run.pkt || g_run.pkt == pkt) && (g_sj.pkt == pkt || !g_sj.nseg || g_sj.ended) &&
           !(g_sj.pkt == pkt && g_sj.over);
}
int nr_imm_raw_seg(void *pkt, void *base, const nr_api_item *items, int n, int comp, int dead)
{
    sj_seg *sg;
    if (!nr_imm_raw_on() || !ring_init() || n < 0) return 0;
    if (g_run.pkt && g_run.pkt != pkt) { g_st.run_other++; return 0; }
    if (!sj_owner(pkt) || g_sj.over) return 0;
    if (g_sj.nseg >= SJ_SEGS || g_sj.nit + (uint32_t)n > (1u << 20)) { g_sj.over = 1; g_st.sess_over++; return 0; }
    if (g_sj.nit + (uint32_t)n > g_sj.cap) {
        uint32_t nc = g_sj.cap ? g_sj.cap * 2u : 4096u;
        nr_api_item *ni;
        while (nc < g_sj.nit + (uint32_t)n) nc *= 2u;
        ni = (nr_api_item *)realloc(g_sj.it, (size_t)nc * sizeof *ni);
        if (!ni) return 0;
        g_sj.it = ni;
        g_sj.cap = nc;
    }
    if (g_run.pkt == pkt) run_finish();   /* (the segment stood between the run's segments and the next one's) */
    sg = &g_sj.seg[g_sj.nseg];
    sg->slot = (uint8_t *)base; sg->first = g_sj.nit; sg->n = g_sj.dead ? 0u : (uint32_t)n; sg->run = 0;
    sg->comp = g_sj.dead ? 0 : comp; sg->run_id = 0;
    if (sg->n) memcpy(g_sj.it + g_sj.nit, items, (size_t)n * sizeof *items);
    g_sj.nit += sg->n;
    if (dead && !g_sj.dead) g_sj.dead = 1;   /* (the list ended inside this segment: nothing after it is drawn) */
    fl_put(base, NR_CMD_MARKER, 0, 0, 48);   /* (the segment's slot: replaced by the session's record at EndPrim) */
    g_sj.nseg++;
    g_st.sess_segs++;
    return 1;
}
/* the session's list is its slots one after the other from pkt and its end right after them */
static int sj_layout_ok(uint32_t pkt)
{
    int k;
    if (!g_sj.nseg || g_sj.over) return 0;
    for (k = 0; k < g_sj.nseg; k++)
        if ((uint32_t)(uintptr_t)g_sj.seg[k].slot != pkt + 48u * (uint32_t)k) return 0;
    return g_sj.end_place && (uint32_t)(uintptr_t)g_sj.end_place == pkt + 48u * (uint32_t)g_sj.nseg;
}
int nr_imm_end_prim(uint32_t pkt)
{
    int xs = g_xs_pending, k, comp = 0;
    uint64_t start;
    uint32_t id;
    g_xs_pending = 0;
    if (!nr_imm_on() || !pkt || !ring_init()) return 0;
    if (g_run.nids) {
        /* the session's runs: the layout flags of the whole session */
        for (k = 0; k < g_run.nids; k++) {
            imm_rec *ar = &g_recs[g_run.ids[k] % IMM_RECS];
            if (ar->id == g_run.ids[k]) ar->xs |= xs;
        }
        g_run.nids = 0;
    }
    if (!g_sj.nseg) {
        if (!g_sj.over && g_sj.end_place == (void *)(uintptr_t)pkt) g_st.sess_empty++;   /* nothing but the list end */
        sj_reset();
        return 0;
    }
    if (!sj_layout_ok(pkt)) g_st.sess_foreign++;   /* (something else stood in the session's list: its slots run as they are) */
    if (g_sj.over) { sj_reset(); return 0; }
    if (g_sj.nseg == 1 && g_sj.seg[0].run) { g_st.sess_pure++; sj_reset(); return 0; }   /* one run: its record stands */
    start = g_wpos;
    dd_reset();
    for (k = 0; k < g_sj.nseg; k++) {
        const sj_seg *sg = &g_sj.seg[k];
        if (sg->run) {
            if (sg->run_id) put_run(sg->run_id);
            continue;
        }
        {
            uint32_t j;
            for (j = 0; j < sg->n; j++) put_item_dd(&g_sj.it[sg->first + j]);
            g_st.sess_items += sg->n;
        }
        comp |= sg->comp;
    }
    sj_reset();
    id = rec_make(start, 1, xs, g_task, comp);
    fl_put((void *)(uintptr_t)pkt, NR_CMD_PRIMS, 0, id, 48);
    fl_put((void *)(uintptr_t)(pkt + 48), NR_CMD_LIST_END, NR_RECF_LAST, 0, 16);
    g_st.sess++;
    return 1;
}

uint32_t nr_imm_rec_from_game(const uint64_t *pairs, int n, int draws)
{
    uint64_t start;
    int k;
    if (!nr_imm_on() || !ring_init() || n <= 0) return 0;
    start = g_wpos;
    for (k = 0; k < n; k++) {
        nr_api_item it;
        nr_api_item_from_game((uint32_t)(pairs[2 * k + 1] & 0xFF), pairs[2 * k], &it);
        put_item(&it);
    }
    g_st.game_recs++;
    g_st.game_items += (uint64_t)n;
    return rec_make2(start, 0, 0, NULL, 0, !draws);
}
void nr_imm_queue(uint32_t id)
{
    if (!id) return;
    g_st.queued++;
    nr_q_call(nr_imm_worker_call, NULL, &id, 4);
}

/* ==================================================================================================== the worker */
#if IMM_DEV
#define IM_MAXP 4096                /* the batch (primitives) */
#define VSZ ((uint32_t)sizeof(gs_vertex))
static gs_vertex g_pv[IM_MAXP * 3];
static int g_pn, g_ptype;           /* batched primitives, their class */
static uint32_t g_pattr;            /* their attribute key (attr_key) */
/* the batch belongs to the record that put its first primitive in: its layout flags, composite flag, task and frame */
static int g_b_xs, g_b_comp, g_b_join;
static const char *g_b_task;
static uint32_t g_b_frame;
static int g_live = 1;              /* (the record runs from the worker's queue) */
static int g_rec_join;
/* a frozen batch: the state it was built under (g_fz_st) */
static int g_fz;
static nr_draw_state g_fz_st;
#define IM_SEGS 64
static int g_seg[IM_SEGS], g_nseg;
static gs_vertex *g_fv;
extern int gpu_nr_im_mergeable(struct gpu_renderer *r);   /* nr_dev.cpp */

/* the state the device has (refreshed from nr_draw_current at a record's start; kept as the record changes it) */
static nr_draw_state g_cur;
static nr_draw_state g_t;   /* (perf lane) exec_item's scratch: g_cur when g_t_ok */
static int g_t_ok;
/* current vertex attributes and the vertex queue (immediate-mode semantics) */
static struct {
    uint8_t r, g, b, a;
    float q, s, t;
    uint16_t u, v;
    uint8_t f;
    gs_vertex vq[3];
    int vq_n;
} g_va;

static int g_run_depth, g_xs_cur, g_rec_comp, g_rec_nodraw;
static const imm_rec *g_rec_cur;
static int g_xs_dev;

/* the attribute key of the primitives being kicked: gouraud, textured, fog, blend, antialias, texel
 * coordinates, context, fixed fragment (bits 3-10, the layout nr_sfx_batch reads) */
static uint32_t attr_key(const nr_prim_mode *m)
{
    return ((uint32_t)(m->gouraud & 1) << 3) | ((uint32_t)(m->textured & 1) << 4) | ((uint32_t)(m->fog & 1) << 5) |
           ((uint32_t)(m->blend & 1) << 6) | ((uint32_t)(m->antialias & 1) << 7) | ((uint32_t)(m->uv_texels & 1) << 8) |
           ((uint32_t)(m->ctx & 1) << 9) | ((uint32_t)(m->fixed_frag & 1) << 10);
}
/* the typed mode of a batch's key (attr_key's inverse: the attributes nr_sfx_batch reads) */
static nr_prim_mode key_mode(uint32_t k, int type)
{
    nr_prim_mode m;
    memset(&m, 0, sizeof m);
    m.type = (uint8_t)type;
    m.gouraud = (uint8_t)((k >> 3) & 1u); m.textured = (uint8_t)((k >> 4) & 1u); m.fog = (uint8_t)((k >> 5) & 1u);
    m.blend = (uint8_t)((k >> 6) & 1u); m.antialias = (uint8_t)((k >> 7) & 1u); m.uv_texels = (uint8_t)((k >> 8) & 1u);
    m.ctx = (uint8_t)((k >> 9) & 1u); m.fixed_frag = (uint8_t)((k >> 10) & 1u);
    return m;
}
static uint32_t cur_attr(void) { return attr_key(g_cur.prim_attr_from_prim ? &g_cur.prim : &g_cur.prim_attr); }

static inline int batch_ctx_same(void)
{
    return g_b_xs == g_xs_cur && g_b_comp == g_rec_comp && g_b_task == (g_rec_cur ? g_rec_cur->task : NULL) &&
           g_b_frame == (g_rec_cur ? g_rec_cur->frame : 0);
}
static inline void batch_ctx_set(void)
{
    g_b_xs = g_xs_cur; g_b_comp = g_rec_comp;
    g_b_task = g_rec_cur ? g_rec_cur->task : NULL;
    g_b_frame = g_rec_cur ? g_rec_cur->frame : 0;
    g_b_join = g_rec_join;
}
static int seg_mark(void)
{
    if (g_nseg && g_seg[g_nseg - 1] == g_pn) return 1;
    if (g_nseg >= IM_SEGS) return 0;
    g_seg[g_nseg++] = g_pn;
    return 1;
}
static void fz_freeze(void)
{
    if (g_fz) return;
    memcpy(&g_fz_st, &g_cur, sizeof g_cur);
    g_fz = 1;
    g_st.frozen++;
}
/* everything a draw reads is at the kept value (the primitive's type aside) */
static int fz_same(void)
{
    nr_draw_state a, b;
    memcpy(&a, &g_cur, sizeof a);
    memcpy(&b, &g_fz_st, sizeof b);
    a.prim.type = b.prim.type = 0;
    return memcmp(&a, &b, sizeof a) == 0;
}

static void flush_body(gpu_renderer *gr);
static void flush_(gpu_renderer *gr)
{
    int dev = g_xs_dev, fz = g_fz;
    if (!g_pn) return;
    if (fz) nr_draw_apply(&g_fz_st, NR_DG_ALL, -1);   /* a frozen batch: under the state it was built with */
    if (g_b_xs != dev) gpu_set_im_xfree(gr, g_b_xs);
    g_fv = g_pv;
    if (g_nseg) {
        /* a joined batch: one draw, or its parts (each one a batch the executor would have drawn by itself) */
        int nv = g_ptype == GS_PRIM_TRIANGLE ? 3 : g_ptype == GS_PRIM_POINT ? 1 : 2;
        int k, a0 = 0, c0 = -1, merge, total = g_pn, m;
        m = gpu_nr_im_mergeable(gr);   /* 0: never one draw; bit 1 / bit 2: the alpha classes the device looks at */
        merge = m != 0;
        for (k = 0; k <= g_nseg && merge && (m & 6); k++) {
            int a1 = k < g_nseg ? g_seg[k] : total, i, j, c = 0;
            for (i = a0; i < a1 && c != 3; i++)
                for (j = 0; j < nv; j++) {
                    uint8_t al = g_pv[i * 3 + j].a;
                    if (al > 0x80) { c = 3; break; }
                    if (al == 0x80) c = 2;
                }
            c = ((m & 2) && c == 3 ? 1 : 0) | ((m & 4) && c >= 2 ? 2 : 0);
            if (a1 > a0) { if (c0 < 0) c0 = c; else if (c != c0) merge = 0; }
            a0 = a1;
        }
        if (!merge) {
            a0 = 0;
            for (k = 0; k <= g_nseg; k++) {
                int a1 = k < g_nseg ? g_seg[k] : total;
                if (a1 > a0) {
                    g_fv = g_pv + a0 * 3;
                    g_pn = a1 - a0;
                    flush_body(gr);
                }
                a0 = a1;
            }
            g_pn = 0;
        }
        g_nseg = 0;
    }
    if (g_pn) flush_body(gr);
    g_fv = g_pv;
    if (g_b_xs != dev) gpu_set_im_xfree(gr, dev);
    if (fz) nr_draw_apply(&g_cur, NR_DG_ALL, -1);
    g_fz = 0;
}
static void flush_r(gpu_renderer *gr, uint64_t *why)
{
    if (!g_pn) return;
    if (why) (*why)++;
    flush_(gr);
}
void gpu_nr_ovd_batch_end(void);   /* nr_dev.cpp (lane imovd: the RG_NR_OVD census's batch tag ends) */
static void flush_body_(gpu_renderer *gr);
static void flush_body(gpu_renderer *gr)
{
    flush_body_(gr);
    gpu_nr_ovd_batch_end();
}
static void flush_body_(gpu_renderer *gr)
{
    int r;
    struct nr_gs *gs = nr_gs_state();
    if (!g_pn) return;
    g_st.batches++;
    {
        /* screen effects (nr_sfx.c): the pass's class from the task that built the record */
        const nr_prim_mode bm = key_mode(g_pattr, g_ptype);
        int a = nr_sfx_batch(gr, gs, g_fv, g_pn, g_ptype, &bm, g_b_task, g_b_frame);
        if (a == NR_SFX_SKIP) { g_st.sfx_skipped++; g_pn = 0; return; }
        if (a == NR_SFX_ZONLY) {
            /* the pass writes depth only: every colour channel masked */
            int c = (int)bm.ctx;
            nr_draw_state m;
            memcpy(&m, &g_cur, sizeof m);
            m.c[c].color.write_mask = 0xFFFFFFFFu;
            nr_draw_apply(&m, NR_DG_TARGET, c);
            r = gpu_nr_im_submit(gr, g_fv, g_pn, g_ptype);
            nr_draw_apply(&g_cur, NR_DG_TARGET, c);
            g_st.sfx_zonly++;
            g_pn = 0;
            (void)r;
            return;
        }
        if (a == NR_SFX_HIRES) {
            r = gpu_nr_im_submit(gr, g_fv, g_pn, g_ptype);
            gpu_set_im_hires(gr, 0, 0.0f, 0.0f, 0.0f, 0);
            g_st.sfx_hires++;
            if (r == 0) g_st.prims_drawn += (uint64_t)g_pn;
            g_pn = 0;
            return;
        }
        if (a == NR_SFX_FOCUSLP) {
            gpu_set_im_focus(gr, nr_sfx_focus_k());
            r = gpu_nr_im_submit(gr, g_fv, g_pn, g_ptype);
            gpu_set_im_focus(gr, 0);
            g_st.sfx_focus++;
            if (r == 0) g_st.prims_drawn += (uint64_t)g_pn;
            g_pn = 0;
            return;
        }
        if (a == NR_SFX_BOX || a == NR_SFX_BOX2) {
            gpu_set_im_box(gr, a == NR_SFX_BOX2 ? 2 : 1);
            r = gpu_nr_im_submit(gr, g_fv, g_pn, g_ptype);
            gpu_set_im_box(gr, 0);
            g_st.sfx_box++;
            if (r == 0) g_st.prims_drawn += (uint64_t)g_pn;
            g_pn = 0;
            return;
        }
    }
    r = gpu_nr_im_submit(gr, g_fv, g_pn, g_ptype);
    if (r == 0) g_st.prims_drawn += (uint64_t)g_pn;
    else if (r > 0) g_st.skipped++;
    else g_st.refused++;
    g_pn = 0;
}

/* ---- items -> E1 state: the typed fields of each item kind (nr_api.h) onto nr_draw_state ---- */
static uint8_t tf(uint32_t code) { return nr_tf_from_game(code); }
static void prim_of(nr_prim_mode *m, const nr_api_item *it)
{
    m->type = (uint8_t)(it->prim.type & 7);
    m->gouraud = (uint8_t)(it->prim.gouraud & 1);
    m->textured = (uint8_t)(it->prim.textured & 1);
    m->fog = (uint8_t)(it->prim.fog & 1);
    m->blend = (uint8_t)(it->prim.blend & 1);
    m->antialias = (uint8_t)(it->prim.aa1 & 1);
    m->uv_texels = (uint8_t)(it->prim.uv & 1);
    m->ctx = (uint8_t)(it->prim.ctx_fix & 1);
    m->fixed_frag = (uint8_t)((it->prim.ctx_fix >> 1) & 1);
}
static const uint8_t k_zfunc[4] = { NR_CMP_NEVER, NR_CMP_ALWAYS, NR_CMP_GEQUAL, NR_CMP_GREATER };
/* the state an item sets (s: the current state, changed in place).  Returns the groups written; *ctx the context of a
 * per-context group (-1 none).  A word form (a game word that carried bits outside the fields) is decoded at its data
 * boundary (nr_draw_from_game_word). */
static uint32_t item_state(nr_draw_state *s, const nr_api_item *it, int *ctx)
{
    uint32_t op = it->op;
    int x = 0;
    nr_draw_ctx *c;
    *ctx = -1;
    if (NRA_IS_WORD(op)) {
        uint32_t k = op & 0x7Fu;
        switch (k) {   /* (the per-context kinds: context 2 = kind + 1) */
        case NRA_TEX + 1: case NRA_WRAP + 1: case NRA_SAMPLER + 1: case NRA_XYOFFSET + 1: case NRA_SCISSOR + 1:
        case NRA_BLEND + 1: case NRA_TEST + 1: case NRA_FBA + 1: case NRA_TARGET + 1: case NRA_DEPTH + 1:
            *ctx = 1;
            break;
        case NRA_TEX: case NRA_WRAP: case NRA_SAMPLER: case NRA_XYOFFSET: case NRA_SCISSOR: case NRA_BLEND: case NRA_TEST:
        case NRA_FBA: case NRA_TARGET: case NRA_DEPTH:
            *ctx = 0;
            break;
        default:
            break;
        }
        return nr_draw_from_game_word(s, k, it->raw);
    }
    switch (op) {
    case NRA_TEX + 1: case NRA_WRAP + 1: case NRA_SAMPLER + 1: case NRA_XYOFFSET + 1: case NRA_SCISSOR + 1:
    case NRA_BLEND + 1: case NRA_TEST + 1: case NRA_FBA + 1: case NRA_TARGET + 1: case NRA_DEPTH + 1:
        x = 1;
        op--;
        break;
    default:
        break;
    }
    c = &s->c[x];
    switch (op) {
    case NRA_PRIM: prim_of(&s->prim, it); return NR_DG_PRIM;
    case NRA_PRMODE: prim_of(&s->prim_attr, it); return NR_DG_PRIM_ATTR;
    case NRA_PRMODECONT: s->prim_attr_from_prim = (uint8_t)(it->flag & 1); return NR_DG_PRIM_ATTR;
    case NRA_TEX: {
        uint32_t lw = it->tex.tw & 15u, lh = it->tex.th & 15u, e = it->ex;
        *ctx = x;
        c->tex.base = it->tex.base & 0x3FFFu;
        c->tex.stride = (uint16_t)((it->tex.tbw & 0x3Fu) << 6);
        c->tex.fmt = tf(it->tex.psm);
        c->tex.w = (uint16_t)(1u << lw);
        c->tex.h = (uint16_t)(1u << lh);
        c->smp.use_alpha = (uint8_t)(it->tex.tcc & 1);
        c->smp.fn = (uint8_t)(it->tex.tfx & 3);
        c->tex.pal.base = e & 0x3FFFu;
        c->tex.pal.fmt = tf((e >> 14) & 0xFu);
        c->tex.pal.layout = (uint8_t)((e >> 18) & 1u);
        c->tex.pal.offset = (uint8_t)((e >> 19) & 0x1Fu);
        c->tex.pal.rule = (uint8_t)((e >> 24) & 7u);
        c->tex.pal.line_w = s->pal_line.w;
        c->tex.pal.line_x = s->pal_line.x;
        c->tex.pal.line_y = s->pal_line.y;
        return NR_DG_TEX;
    }
    case NRA_WRAP:
        *ctx = x;
        c->smp.wrap_u = (uint8_t)(it->wrap.wms & 3);
        c->smp.wrap_v = (uint8_t)(it->wrap.wmt & 3);
        c->smp.u_min = (uint16_t)(it->wrap.minu & 0x3FF);
        c->smp.u_max = (uint16_t)(it->wrap.maxu & 0x3FF);
        c->smp.v_min = (uint16_t)(it->wrap.minv & 0x3FF);
        c->smp.v_max = (uint16_t)(it->ex & 0x3FF);
        return NR_DG_WRAP;
    case NRA_SAMPLER: {
        uint32_t kk = it->sampler.k & 0xFFFu;
        *ctx = x;
        c->smp.lod_fixed = (uint8_t)(it->sampler.lcm & 1);
        c->smp.mip_max = (uint8_t)(it->sampler.mxl & 7);
        c->smp.mag = (uint8_t)(it->sampler.mmag & 1);
        c->smp.min = (uint8_t)(it->sampler.mmin & 7);
        c->smp.mip_auto = (uint8_t)(it->sampler.mtba & 1);
        c->smp.lod_shift = (uint8_t)(it->sampler.l & 3);
        c->smp.lod_bias = (int16_t)((kk & 0x800u) ? (int32_t)kk - 0x1000 : (int32_t)kk);
        return NR_DG_SAMPLER;
    }
    case NRA_XYOFFSET:
        *ctx = x;
        c->offset.x = it->xyoffset.x;
        c->offset.y = it->xyoffset.y;
        return NR_DG_OFFSET;
    case NRA_SCISSOR:
        *ctx = x;
        c->scissor.x0 = (uint16_t)(it->scissor[0] & 0x7FF);
        c->scissor.x1 = (uint16_t)(it->scissor[1] & 0x7FF);
        c->scissor.y0 = (uint16_t)(it->scissor[2] & 0x7FF);
        c->scissor.y1 = (uint16_t)(it->scissor[3] & 0x7FF);
        return NR_DG_SCISSOR;
    case NRA_BLEND:
        *ctx = x;
        c->blend.a = (uint8_t)(it->blend.a & 3);
        c->blend.b = (uint8_t)(it->blend.b & 3);
        c->blend.c = (uint8_t)(it->blend.c & 3);
        c->blend.d = (uint8_t)(it->blend.d & 3);
        c->blend.fixed = it->blend.fix;
        return NR_DG_BLEND;
    case NRA_TEST: {
        /* (the item's test fields in the game word's bit order: fail rule = bits 12-13, destination test = 14, its
         * pass value = 15; nr_api.h) */
        uint32_t fail = (uint32_t)(it->test.date & 1) | ((uint32_t)(it->test.datm & 1) << 1);
        *ctx = x;
        c->atest.on = (uint8_t)(it->test.ate & 1);
        c->atest.func = (uint8_t)(it->test.atst & 7);
        c->atest.ref = it->test.aref;
        c->atest.fail = (uint8_t)fail;
        c->atest.dst_on = (uint8_t)(it->test.afail & 1);
        c->atest.dst_pass_set = (uint8_t)((it->test.afail >> 1) & 1);
        c->depth.test = (uint8_t)(it->test.zte & 1);
        c->depth.func = k_zfunc[it->test.ztst & 3];
        return NR_DG_ATEST | NR_DG_DEPTH;
    }
    case NRA_FBA: *ctx = x; c->blend.alpha_fix = (uint8_t)(it->flag & 1); return NR_DG_ALPHA_FIX;
    case NRA_TARGET:
        *ctx = x;
        c->color.base = (uint32_t)(it->target.fbp & 0x1FF) << 5;
        c->color.tag = (uint8_t)(it->ex & 0x7F);
        c->color.stride = (uint16_t)((it->target.fbw & 0x3F) << 6);
        c->color.fmt = tf(it->target.psm);
        c->color.write_mask = it->target.mask;
        return NR_DG_TARGET;
    case NRA_DEPTH:
        *ctx = x;
        c->depth.base = (uint32_t)(it->depth.zbp & 0x1FF) << 5;
        c->depth.fmt = tf(0x30u | (it->depth.psm & 0xFu));
        c->depth.write = (uint8_t)!(it->depth.nowrite & 1);
        return NR_DG_DEPTH;
    case NRA_TEXA:
        s->texalpha.alpha0 = it->texa.ta0;
        s->texalpha.black_clear = (uint8_t)(it->texa.aem & 1);
        s->texalpha.target_op = 0;
        s->texalpha.alpha1 = it->texa.ta1;
        return NR_DG_TEXALPHA;
    case NRA_DTHE: s->dither = (uint8_t)(it->flag & 1); return NR_DG_DITHER;
    case NRA_COLCLAMP: s->color_clamp = (uint8_t)(it->flag & 1); return NR_DG_CLAMP;
    default: return 0;
    }
}
static int groups_same(const nr_draw_state *a, const nr_draw_state *b, uint32_t g, int ctx)
{
    int k0 = ctx < 0 ? 0 : ctx, k1 = ctx < 0 ? 1 : ctx, k;
#define NE(fld) (memcmp(&a->fld, &b->fld, sizeof a->fld) != 0)
    for (k = k0; k <= k1; k++) {
        if ((g & NR_DG_TARGET) && NE(c[k].color)) return 0;
        if ((g & NR_DG_DEPTH) && NE(c[k].depth)) return 0;
        if ((g & NR_DG_ATEST) && NE(c[k].atest)) return 0;
        if ((g & (NR_DG_BLEND | NR_DG_ALPHA_FIX)) && NE(c[k].blend)) return 0;
        if ((g & NR_DG_TEX) && NE(c[k].tex)) return 0;
        if ((g & (NR_DG_TEX | NR_DG_SAMPLER | NR_DG_WRAP | NR_DG_MIP)) && NE(c[k].smp)) return 0;
        if ((g & NR_DG_SCISSOR) && NE(c[k].scissor)) return 0;
        if ((g & NR_DG_OFFSET) && NE(c[k].offset)) return 0;
    }
    if ((g & NR_DG_PRIM) && NE(prim)) return 0;
    if ((g & NR_DG_PRIM_ATTR) && (NE(prim_attr) || NE(prim_attr_from_prim))) return 0;
    if ((g & NR_DG_TEXALPHA) && NE(texalpha)) return 0;
    if ((g & NR_DG_FOG) && NE(fog_color)) return 0;
    if ((g & NR_DG_DITHER) && (NE(dither) || NE(dither_matrix))) return 0;
    if ((g & NR_DG_CLAMP) && NE(color_clamp)) return 0;
    if ((g & NR_DG_PABE) && NE(pixel_alpha_blend)) return 0;
    if ((g & NR_DG_SCANMASK) && NE(scan_mask)) return 0;
    if ((g & NR_DG_PAL_LINE) && NE(pal_line)) return 0;
#undef NE
    return 1;
}

/* ---- vertices ---- */
static const int k_need[8] = { 1, 2, 2, 3, 3, 3, 2, 0 };
static void kick(gpu_renderer *gr, uint16_t x, uint16_t y, uint32_t z, int draw)
{
    gs_vertex nv;
    int type = (int)(g_cur.prim.type & 7);
    memset(&nv, 0, sizeof nv);
    nv.x = x; nv.y = y; nv.z = z; nv.f = g_va.f;
    nv.r = g_va.r; nv.g = g_va.g; nv.b = g_va.b; nv.a = g_va.a;
    nv.q = g_va.q; nv.s = g_va.s; nv.t = g_va.t;
    nv.u = g_va.u; nv.v = g_va.v;
    g_st.w_kicks++;
    if (k_need[type] == 0) return;
    g_va.vq[g_va.vq_n++] = nv;
    if (g_va.vq_n < k_need[type]) return;
    if (draw) {
        int cls = type >= GS_PRIM_TRIANGLE && type <= GS_PRIM_TRIFAN ? GS_PRIM_TRIANGLE : type == GS_PRIM_SPRITE ? GS_PRIM_SPRITE
                : (type == GS_PRIM_LINE || type == GS_PRIM_LINESTRIP) ? GS_PRIM_LINE : GS_PRIM_POINT;
        uint32_t a = cur_attr();
        gs_vertex *dst;
        if (g_fz) {
            if (fz_same() && seg_mark()) { g_fz = 0; g_st.thawed++; }
            else flush_r(gr, &g_st.flush_state);
        }
        if (g_pn && !batch_ctx_same()) flush_r(gr, &g_st.flush_attr);   /* (a batch an earlier record left open) */
        if (g_pn && (cls != g_ptype || a != g_pattr || g_pn >= IM_MAXP)) flush_r(gr, g_pn >= IM_MAXP ? &g_st.flush_full : &g_st.flush_attr);
        if (!g_pn) batch_ctx_set();
        g_ptype = cls;
        g_pattr = a;
        dst = &g_pv[g_pn * 3];
        memset(dst, 0, 3u * VSZ);
        memcpy(dst, g_va.vq, (size_t)k_need[type] * VSZ);
        if (cls == GS_PRIM_TRIANGLE && !(a & 8)) {
            /* flat shading: the colour of the last vertex */
            dst[0].r = dst[1].r = dst[2].r; dst[0].g = dst[1].g = dst[2].g;
            dst[0].b = dst[1].b = dst[2].b; dst[0].a = dst[1].a = dst[2].a;
        }
        g_pn++;
        g_st.w_prims++;
    }
    switch (type) {
    case GS_PRIM_LINESTRIP: g_va.vq[0] = g_va.vq[1]; g_va.vq_n = 1; break;
    case GS_PRIM_TRISTRIP: g_va.vq[0] = g_va.vq[1]; g_va.vq[1] = g_va.vq[2]; g_va.vq_n = 2; break;
    case GS_PRIM_TRIFAN: g_va.vq[1] = g_va.vq[2]; g_va.vq_n = 2; break;
    default: g_va.vq_n = 0; break;
    }
}
static uint16_t fx16(float v, uint32_t mask) { return (uint16_t)((uint32_t)(v * 16.0f + 0.5f) & mask); }

/* ---- transfers left in game lists (until the frame list names copies as E1 records: lane scene) ---- */
static struct { uint32_t sbp, sbw, spsm, dbp, dbw, dpsm, sx, sy, dx, dy, w, h; } g_xf;
static int item_copy(gpu_renderer *gr, const nr_api_item *it)
{
    switch (it->op) {
    case NRA_COPY_AREAS: case NRA_COPY_POS: case NRA_COPY_SIZE: case NRA_COPY_DIR:
        flush_r(gr, &g_st.flush_state);   /* (not a plain state write: an open batch is drawn first) */
        break;
    default:
        return 0;
    }
    switch (it->op) {
    case NRA_COPY_AREAS:
        g_xf.sbp = it->copy_areas.sbp; g_xf.sbw = it->copy_areas.sbw; g_xf.spsm = it->copy_areas.spsm;
        g_xf.dbp = it->copy_areas.dbp; g_xf.dbw = it->copy_areas.dbw; g_xf.dpsm = it->copy_areas.dpsm;
        return 1;
    case NRA_COPY_POS:
        g_xf.sx = it->copy_pos.sx; g_xf.sy = it->copy_pos.sy; g_xf.dx = it->copy_pos.dx; g_xf.dy = it->copy_pos.dy;
        return 1;
    case NRA_COPY_SIZE: g_xf.w = it->copy_size.w; g_xf.h = it->copy_size.h; return 1;
    case NRA_COPY_DIR:
        if ((it->flag & 3) == 2 && g_xf.w && g_xf.h) {
            nr_texref s, d;
            memset(&s, 0, sizeof s);
            memset(&d, 0, sizeof d);
            s.base = g_xf.sbp; s.stride = (uint16_t)(g_xf.sbw << 6); s.fmt = tf(g_xf.spsm);
            d.base = g_xf.dbp; d.stride = (uint16_t)(g_xf.dbw << 6); d.fmt = tf(g_xf.dpsm);
            nr_texstore_run_copy(&s, (int)g_xf.sx, (int)g_xf.sy, &d, (int)g_xf.dx, (int)g_xf.dy, (int)g_xf.w, (int)g_xf.h);
            g_st.copies++;
        }
        return 1;
    default:
        return 0;
    }
}

/* one item, in order */
static void exec_item(gpu_renderer *gr, const nr_api_item *it)
{
    uint32_t g;
    int ctx, k = NRA_IS_WORD(it->op) ? (it->op & 0x7F) : it->op;
    g_st.w_items++;
    switch (it->op) {
    case NRA_COLOR: {
        uint32_t qb = (uint32_t)(it->raw >> 32);
        g_va.r = it->c.r; g_va.g = it->c.g; g_va.b = it->c.b; g_va.a = it->c.a;
        memcpy(&g_va.q, &qb, 4);
        return;
    }
    case NRA_ST: g_va.s = it->st.s; g_va.t = it->st.t; return;
    case NRA_UV: g_va.u = fx16(it->uv.u, 0x3FFF); g_va.v = fx16(it->uv.v, 0x3FFF); return;
    case NRA_WORD | NRA_UV:   /* (a texel-coordinate word with bits outside its fields: the fields) */
        g_va.u = (uint16_t)(it->raw & 0x3FFF); g_va.v = (uint16_t)((it->raw >> 16) & 0x3FFF);
        return;
    case NRA_VTX: if (g_rec_nodraw) return; kick(gr, fx16(it->v.x, 0xFFFF), fx16(it->v.y, 0xFFFF), it->ex, 1); return;
    case NRA_VTXF:
        if (g_rec_nodraw) return;
        g_va.f = it->fog;
        kick(gr, fx16(it->v.x, 0xFFFF), fx16(it->v.y, 0xFFFF), it->ex & 0xFFFFFFu, 1);
        return;
    case NRA_NOP:
        return;
    default:
        break;
    }
    if (item_copy(gr, it)) return;
    /* (perf lane) the item's state onto g_t, kept equal to g_cur between items (g_t_ok): one 328-byte copy per item that
     * changes the state (g_cur = g_t) instead of two (t = g_cur, g_cur = t), none for an unchanged one */
    if (!g_t_ok) { memcpy(&g_t, &g_cur, sizeof g_t); g_t_ok = 1; }
    g = item_state(&g_t, it, &ctx);
    if (!g) { g_t_ok = 0; return; }   /* (a kind without draw state: whatever it set is not kept) */
    if (k == NRA_PRIM) {
        if (g_pn && !g_fz && attr_key(&g_t.prim) != g_pattr && g_cur.prim_attr_from_prim) {
            if (g_b_join && g_live) fz_freeze();
            else flush_r(gr, &g_st.flush_prim);
        }
        memcpy(&g_cur, &g_t, sizeof g_cur);
        nr_draw_apply(&g_cur, NR_DG_PRIM, -1);
        g_va.vq_n = 0;   /* (a primitive starts: no queued vertices) */
        return;
    }
    if (k == NRA_TEX || k == NRA_TEX + 1) {
        int c = ctx < 0 ? 0 : ctx;
        if (g_pn) {
            if (!groups_same(&g_t, &g_cur, NR_DG_TEX, c) || nr_texstore_palette_would_load(&g_t.c[c].tex.pal, c, g_t.c[c].tex.fmt))
                flush_r(gr, &g_st.flush_tex);
            else
                g_st.kept++;
        }
        memcpy(&g_cur, &g_t, sizeof g_cur);
        nr_draw_apply(&g_cur, NR_DG_TEX, c);
        nr_texstore_palette(&g_cur.c[c].tex.pal, c, g_cur.c[c].tex.fmt);
        return;
    }
    /* a plain state group: an unchanged value keeps the batch, a changed one freezes it (joinable) or draws it */
    if (groups_same(&g_t, &g_cur, g, ctx)) {
        /* (an item kind writes only fields its groups compare: g_t is g_cur again; a game word: not known, copied anew) */
        if (NRA_IS_WORD(it->op)) g_t_ok = 0;
        if (g_pn) g_st.kept++;
        return;   /* (unchanged: nothing to make current) */
    }
    if (g_pn && g_b_join && g_live) fz_freeze();
    else flush_r(gr, &g_st.flush_state);
    memcpy(&g_cur, &g_t, sizeof g_cur);
    nr_draw_apply(&g_cur, g, ctx);
}
/* typed state items made current outside a record (the 3D records' material state, nr_scene.c): each item onto the
 * device's current state through E1, a texture item's palette through the texture store */
void nr_imm_apply_state(const nr_api_item *items, int n)
{
    int q;
    for (q = 0; q < n; q++) {
        nr_draw_state t;
        uint32_t g;
        int ctx, c;
        memcpy(&t, nr_draw_cur(), sizeof t);
        g = item_state(&t, &items[q], &ctx);
        if (!g) continue;   /* (a kind without draw state) */
        nr_draw_apply(&t, g, ctx);
        c = ctx < 0 ? 0 : ctx;
        if (g & NR_DG_TEX) nr_texstore_palette(&t.c[c].tex.pal, c, t.c[c].tex.fmt);
    }
}

static int rec_valid(uint32_t id)
{
    const imm_rec *r;
    if (!g_recs) return 0;
    r = &g_recs[id % IMM_RECS];
    return r->id == id && __atomic_load_n(&g_wpos, __ATOMIC_ACQUIRE) - r->start <= IMM_RING - (IMM_RING >> 3);
}

static void run(gpu_renderer *gr, uint32_t id)
{
    const imm_rec *r;
    uint64_t pos, end;
    int outer_xs = g_xs_cur, outer_comp = g_rec_comp, outer_pn = g_pn, outer_join, outer_nodraw = g_rec_nodraw;
    const imm_rec *outer_rec = g_rec_cur;
    if (!rec_valid(id)) {
        if (outer_pn) flush_r(gr, &g_st.flush_end);
        g_st.w_stale++;
        return;
    }
    r = &g_recs[id % IMM_RECS];
    if (g_run_depth == 0) { memcpy(&g_cur, nr_draw_cur(), sizeof g_cur); g_t_ok = 0; }   /* (the device's state: other draws may have changed it) */
    /* batches across records: an open batch goes on in this record when its context is the same (below) */
    if (outer_pn) {
        if (g_b_join && g_live && seg_mark()) { if (r->kind == 2) g_st.joined++; }
        else flush_r(gr, &g_st.flush_end);
    }
    {
        int rj = 0;
        if (r->kind == 2 && g_live) {
            const imm_rec *nrec = r->task || !outer_rec ? r : outer_rec;
            if (nr_sfx_task_none(nrec->task)) {
                gpu_enhance e;
                gpu_get_enhance(gr, &e);
                rj = e.flash == 0;
            }
        }
        outer_join = g_rec_join;
        g_rec_join = rj;
    }
    g_run_depth++;
    g_xs_cur = r->xs;
    g_st.w_runs++;
    g_rec_comp = r->comp;
    g_rec_nodraw = r->nodraw;
    g_rec_cur = r->task || !outer_rec ? r : outer_rec;   /* (an untagged inner record: the outer one's task) */
    gpu_set_im_xfree(gr, r->xs);
    g_xs_dev = r->xs;
    pos = r->start;
    end = r->start + r->n;
    while (pos < end) {
        const nr_api_item *it = &g_ring[pos & (IMM_RING - 1)].it;
        pos++;
        if (it->op == ENT_RUN_OP) {
            /* a nested record: it may leave any state (its batch may stay open into ours) */
            run(gr, (uint32_t)it->raw);
            continue;
        }
        exec_item(gr, it);
    }
    if (!(g_pn && g_b_join && g_live)) flush_r(gr, &g_st.flush_end);
    g_rec_join = outer_join;
    gpu_set_im_xfree(gr, g_run_depth > 1 ? outer_xs : 0);
    g_xs_dev = g_run_depth > 1 ? outer_xs : 0;
    g_xs_cur = outer_xs;
    g_run_depth--;
    g_rec_comp = outer_comp;
    g_rec_nodraw = outer_nodraw;
    g_rec_cur = outer_rec;
}
void nr_imm_run(uint32_t id)
{
    gpu_renderer *gr = nr_gs_device();
    nr_ip_w_rec(id);   /* interpolated presentation: the frame's log */
    if (gr && g_ring) run(gr, id);
}
void nr_imm_worker_call(void *user, const void *data)
{
    uint32_t id;
    (void)user;
    memcpy(&id, data, 4);
    nr_imm_run(id);
}
void nr_imm_batch_flush(void)
{
    if (g_pn && nr_gs_device()) {
        nr_ip_w_live();   /* (an interpolated pass may have left its own picture in the targets) */
        flush_r(nr_gs_device(), &g_st.flush_end);
    }
}
void nr_imm_batch_tick(int begin)
{
    /* a tick (a present; an interpolated pass) must neither draw the open batch (where it is drawn would depend on
     * timing) nor add to it: set aside, put back */
    static gs_vertex *sv;
    static int sn, stype, sxs, scomp, sjoin, sfz, sseg[IM_SEGS], snseg;
    static uint32_t sattr, sframe;
    static const char *stask;
    static nr_draw_state sfzst;
    if (begin) {
        sn = 0;
        if (!g_pn) return;
        if (!sv) sv = (gs_vertex *)malloc(sizeof g_pv);
        if (!sv) { nr_imm_batch_flush(); return; }
        memcpy(sv, g_pv, (size_t)g_pn * 3u * VSZ);
        sn = g_pn; stype = g_ptype; sattr = g_pattr; sxs = g_b_xs; scomp = g_b_comp; stask = g_b_task; sframe = g_b_frame; sjoin = g_b_join;
        sfz = g_fz; memcpy(&sfzst, &g_fz_st, sizeof sfzst);
        snseg = g_nseg; memcpy(sseg, g_seg, sizeof sseg);
        g_pn = 0; g_fz = 0; g_nseg = 0;
    } else if (sn) {
        memcpy(g_pv, sv, (size_t)sn * 3u * VSZ);
        g_pn = sn; g_ptype = stype; g_pattr = sattr; g_b_xs = sxs; g_b_comp = scomp; g_b_task = stask; g_b_frame = sframe; g_b_join = sjoin;
        g_fz = sfz; memcpy(&g_fz_st, &sfzst, sizeof sfzst);
        g_nseg = snseg; memcpy(g_seg, sseg, sizeof sseg);
        sn = 0;
    }
}
void nr_imm_reset(void)
{
    memset(&g_va, 0, sizeof g_va);
    memset(&g_xf, 0, sizeof g_xf);
}
void nr_imm_ss_get(uint8_t out[NR_IMM_SS_BYTES])
{
    memset(out, 0, NR_IMM_SS_BYTES);
    out[0] = g_va.r; out[1] = g_va.g; out[2] = g_va.b; out[3] = g_va.a;
    memcpy(out + 4, &g_va.q, 4); memcpy(out + 8, &g_va.s, 4); memcpy(out + 12, &g_va.t, 4);
    memcpy(out + 16, &g_va.u, 2); memcpy(out + 18, &g_va.v, 2);
    out[20] = g_va.f;
}
void nr_imm_ss_set(const uint8_t in[NR_IMM_SS_BYTES])
{
    memset(&g_va, 0, sizeof g_va);
    g_va.r = in[0]; g_va.g = in[1]; g_va.b = in[2]; g_va.a = in[3];
    memcpy(&g_va.q, in + 4, 4); memcpy(&g_va.s, in + 8, 4); memcpy(&g_va.t, in + 12, 4);
    memcpy(&g_va.u, in + 16, 2); memcpy(&g_va.v, in + 18, 2);
    g_va.f = in[20];
}
#else
void nr_imm_apply_state(const nr_api_item *items, int n) { (void)items; (void)n; }
void nr_imm_run(uint32_t id) { (void)id; }
void nr_imm_worker_call(void *user, const void *data) { (void)user; (void)data; }
void nr_imm_batch_flush(void) {}
void nr_imm_batch_tick(int begin) { (void)begin; }
void nr_imm_reset(void) {}
void nr_imm_ss_get(uint8_t out[NR_IMM_SS_BYTES]) { memset(out, 0, NR_IMM_SS_BYTES); }
void nr_imm_ss_set(const uint8_t in[NR_IMM_SS_BYTES]) { (void)in; }
static int rec_valid(uint32_t id)
{
    const imm_rec *r;
    if (!g_recs) return 0;
    r = &g_recs[id % IMM_RECS];
    return r->id == id && g_wpos - r->start <= IMM_RING - (IMM_RING >> 3);
}
#endif
#if !(defined(RG_NATIVE_ONLY) && RG_NATIVE_ONLY)
/* (lane orc) the oracle's adapter reads a record's items in order (nested records in place, each with its own state-list flag) */
static void rec_walk(uint32_t id, void (*fn)(void *, const nr_api_item *, int), void *u, int depth)
{
    const imm_rec *r;
    uint64_t pos, end;
    if (depth > 16 || !rec_valid(id)) return;
    r = &g_recs[id % IMM_RECS];
    for (pos = r->start, end = r->start + r->n; pos < end; pos++) {
        const nr_api_item *it = &g_ring[pos & (IMM_RING - 1)].it;
        if (it->op == ENT_RUN_OP) { rec_walk((uint32_t)it->raw, fn, u, depth + 1); continue; }
        fn(u, it, r->nodraw);
    }
}
int nr_imm_rec_walk(uint32_t id, void (*fn)(void *, const nr_api_item *, int), void *u)
{
    if (!rec_valid(id)) return -1;
    rec_walk(id, fn, u, 0);
    return 0;
}
#endif

int nr_imm_rec_valid(uint32_t id) { return rec_valid(id); }
void nr_imm_rec_info(uint32_t id, uint64_t *sig, uint32_t *nvtx, uint64_t *vhash)
{
    const imm_rec *r;
    uint64_t pos, end, s = 1469598103934665603ull, v = 1469598103934665603ull;
    uint32_t nv = 0;
    *sig = *vhash = 0;
    *nvtx = 0;
    if (!rec_valid(id)) return;
    r = &g_recs[id % IMM_RECS];
    for (pos = r->start, end = r->start + r->n; pos < end; pos++) {
        const nr_api_item *it = &g_ring[pos & (IMM_RING - 1)].it;
        uint64_t w[2];
        memcpy(w, it, 16);
        switch (it->op) {
        case NRA_VTX: case NRA_VTXF:
            nv++;
            /* fall through */
        case NRA_COLOR: case NRA_ST: case NRA_UV: case NRA_WORD | NRA_UV:
            v = (v ^ w[0]) * 1099511628211ull;
            v = (v ^ w[1]) * 1099511628211ull;
            break;
        default:
            s = (s ^ w[0]) * 1099511628211ull;
            s = (s ^ w[1]) * 1099511628211ull;
            break;
        }
    }
    *sig = s;
    *vhash = v;
    *nvtx = nv;
}

void nr_imm_stats(FILE *f)
{
    if (!f) return;
    fprintf(f, "native immediate draws: runs %llu (%llu items; aborted %llu, other builder %llu), sessions %llu (of one run %llu, "
               "empty %llu, foreign list %llu, overflowed %llu; raw segments %llu, %llu items), game lists %llu (%llu items), "
               "queued at once %llu; items left out (no effect) %llu\n",
            (unsigned long long)g_st.runs, (unsigned long long)g_st.run_items, (unsigned long long)g_st.run_abort,
            (unsigned long long)g_st.run_other, (unsigned long long)g_st.sess, (unsigned long long)g_st.sess_pure,
            (unsigned long long)g_st.sess_empty, (unsigned long long)g_st.sess_foreign, (unsigned long long)g_st.sess_over,
            (unsigned long long)g_st.sess_segs, (unsigned long long)g_st.sess_items, (unsigned long long)g_st.game_recs,
            (unsigned long long)g_st.game_items, (unsigned long long)g_st.queued, (unsigned long long)g_st.ee_drop);
#if IMM_DEV
    fprintf(f, "native immediate draws (worker): records run %llu (stale %llu), items %llu, vertices %llu, primitives %llu; batches %llu "
               "(primitives drawn %llu, refused %llu, nothing to draw %llu), kept across unchanged state %llu; drawn because of: "
               "state %llu, texture %llu, primitive attributes %llu, class / attributes %llu, full %llu, record end %llu; joined %llu, "
               "frozen %llu, thawed %llu; copies %llu\n",
            (unsigned long long)g_st.w_runs, (unsigned long long)g_st.w_stale, (unsigned long long)g_st.w_items,
            (unsigned long long)g_st.w_kicks, (unsigned long long)g_st.w_prims, (unsigned long long)g_st.batches,
            (unsigned long long)g_st.prims_drawn, (unsigned long long)g_st.refused, (unsigned long long)g_st.skipped,
            (unsigned long long)g_st.kept, (unsigned long long)g_st.flush_state, (unsigned long long)g_st.flush_tex,
            (unsigned long long)g_st.flush_prim, (unsigned long long)g_st.flush_attr, (unsigned long long)g_st.flush_full,
            (unsigned long long)g_st.flush_end, (unsigned long long)g_st.joined, (unsigned long long)g_st.frozen,
            (unsigned long long)g_st.thawed, (unsigned long long)g_st.copies);
    if (g_st.sfx_skipped || g_st.sfx_zonly || g_st.sfx_box || g_st.sfx_hires)
        fprintf(f, "native immediate draws: screen-effect batches left out %llu, drawn depth-only %llu, box-filtered %llu, "
                   "at the internal resolution %llu (nr_sfx.c)\n",
                (unsigned long long)g_st.sfx_skipped, (unsigned long long)g_st.sfx_zonly,
                (unsigned long long)g_st.sfx_box, (unsigned long long)g_st.sfx_hires);
    if (g_st.sfx_focus)
        fprintf(f, "native immediate draws: focus blur composites %llu, frame pre-filtered under %llu (nr_sfx.c NR_SFX_FOCUSLP)\n",
                (unsigned long long)g_st.sfx_focus, (unsigned long long)gpu_focus_lp_count());
    nr_sfx_stats(f);
#endif
    nr_api_stats(f);
}
