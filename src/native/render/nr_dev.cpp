/* SPDX-License-Identifier: CC0-1.0 */
/* The native renderer's device (docs/NATIVE-RENDER.md "Checkpoint 10"): render targets, the
 * decoded-texture cache, native mesh and immediate draws, CLUT loads, transfers and the display
 * on the GPU, driven by the native state block (nr_gs.h).  RG_NATIVE_ONLY only: what rg_gpu's
 * gpu_core.cpp is for the oracle twin, without the GS model behind it.  Local memory is the
 * GPU's alone (the mirror): no CPU copy, no page coherence with one, no GS-exact draw path.
 * The graphics API lives behind GpuBackend (src/gpu/gpu_internal.h; nr_d3d11.cpp). */
#if defined(RG_NATIVE_ONLY) && RG_NATIVE_ONLY
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <chrono>
#include <map>
#include <string>
#include <unordered_map>
#include <tuple>
#include <vector>

#include "gpu_internal.h"
#include "nr_gs.h"
#include "nr_display.h"   /* (emurt gsin) the display description */
#include "nr_texconv.h"   /* (gsm stage A: was nr_gsmem.h) */
#include "nr_interp.h"
#include "nr_texrep.h"
#include "nr_target.h"
#include "nr_draw.h"   /* (emurt tex) the typed draw state (E1) */
#include "nr_texstore.h"   /* (emurt tex) E1 store counters */

#define gs_pixel_addr nr_tc_addr
#define gs_psm_bpp nr_tc_bpp

#define BITS(v, lo, n) ((uint32_t)(((uint64_t)(v) >> (lo)) & ((1ull << (n)) - 1ull)))

/* ------------------------------------------------------------ page sets */
/* Local memory = 512 pages of 8 KB.  Coherence is tracked per page. */
struct Pages {
    uint32_t w[16];
    void clear() { memset(w, 0, sizeof w); }
    void all() { memset(w, 0xFF, sizeof w); }
    void set(uint32_t p) { p &= 511; w[p >> 5] |= 1u << (p & 31); }
    bool get(uint32_t p) const { p &= 511; return (w[p >> 5] >> (p & 31)) & 1; }
    bool any() const { for (int i = 0; i < 16; i++) if (w[i]) return true; return false; }
    bool overlaps(const Pages &o) const
    {
        for (int i = 0; i < 16; i++) if (w[i] & o.w[i]) return true;
        return false;
    }
    void add(const Pages &o) { for (int i = 0; i < 16; i++) w[i] |= o.w[i]; }
    void sub(const Pages &o) { for (int i = 0; i < 16; i++) w[i] &= ~o.w[i]; }
    Pages and_(const Pages &o) const { Pages r; for (int i = 0; i < 16; i++) r.w[i] = w[i] & o.w[i]; return r; }
};

static int psm_is16(int psm)
{
    return psm == GS_PSMCT16 || psm == GS_PSMCT16S || psm == GS_PSMZ16 || psm == GS_PSMZ16S;
}

/* page geometry: width/height of a page in pixels, pages per buffer row */
static void page_geom(int psm, uint32_t bw, int *pw, int *ph, uint32_t *bwp)
{
    switch (psm) {
    case GS_PSMCT16: case GS_PSMCT16S: case GS_PSMZ16: case GS_PSMZ16S:
        *pw = 64; *ph = 64; *bwp = bw; break;
    case GS_PSMT8: *pw = 128; *ph = 64; *bwp = bw >> 1; break;
    case GS_PSMT4: *pw = 128; *ph = 128; *bwp = bw >> 1; break;
    default: *pw = 64; *ph = 32; *bwp = bw; break;
    }
}

/* Pages touched by the rectangle [x0,x1) x [y0,y1) of buffer (bp, bw, psm).
 * Exact at page granularity (a non-page-aligned bp spills into the next
 * page, which is included). */
static Pages pages_of_calc(uint32_t bp, uint32_t bw, int psm, int x0, int y0, int x1, int y1);
/* pages_of is a pure function of its arguments and the same rectangles come every frame (CLUT
 * loads, textures, targets): a small per-thread memo (docs/NATIVE-RENDER.md "Throughput";
 * $RG_NR_PAGEMEMO=0 off) */
static Pages pages_of(uint32_t bp, uint32_t bw, int psm, int x0, int y0, int x1, int y1)
{
    static int on = -1;
    if (on < 0) { const char *e = getenv("RG_NR_PAGEMEMO"); on = !(e && e[0] == '0'); }
    if (!on) return pages_of_calc(bp, bw, psm, x0, y0, x1, y1);
    struct M { uint32_t k[4]; Pages p; bool ok; };
    static thread_local M memo[256];
    uint32_t k[4] = { bp | ((uint32_t)psm << 24), bw, (uint32_t)(x0 & 0xFFFF) | ((uint32_t)y0 << 16),
                      (uint32_t)(x1 & 0xFFFF) | ((uint32_t)y1 << 16) };
    if (x0 < -32768 || y0 < -32768 || x1 > 32767 || y1 > 32767 || x0 > 32767 || y0 > 32767 || x1 < -32768 ||
        y1 < -32768 || bp > 0xFFFFFF || psm < 0 || psm > 255)
        return pages_of_calc(bp, bw, psm, x0, y0, x1, y1);
    uint32_t h = (k[0] * 0x9E3779B1u) ^ (k[1] * 0x85EBCA77u) ^ (k[2] * 0xC2B2AE3Du) ^ (k[3] * 0x27D4EB2Fu);
    M &m = memo[(h ^ (h >> 15)) & 255u];
    if (m.ok && !memcmp(m.k, k, sizeof k)) return m.p;
    m.p = pages_of_calc(bp, bw, psm, x0, y0, x1, y1);
    memcpy(m.k, k, sizeof k);
    m.ok = true;
    return m.p;
}
static Pages pages_of_calc(uint32_t bp, uint32_t bw, int psm, int x0, int y0, int x1, int y1)
{
    Pages p;
    p.clear();
    if (x1 <= x0 || y1 <= y0) return p;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > 2048) x1 = 2048;
    if (y1 > 2048) y1 = 2048;
    int pw, ph;
    uint32_t bwp;
    page_geom(psm, bw, &pw, &ph, &bwp);
    uint32_t base = bp >> 5;
    int spill = (bp & 31) != 0;
    if (spill) {
        /* A buffer that does not start on a page: the pages of the blocks
         * the rectangle covers, exactly (each block lies in one page).  The
         * page-grid estimate below adds the next page of every page, which
         * made the game's CLUT loads (16x16 at odd blocks next to a drawn
         * buffer) read back a page the GPU had drawn, once per frame
         * (docs/GPU.md "Checkpoint 4"). */
        int bwk = 0, bhk = 0;
        switch (psm) {
        case GS_PSMCT32: case GS_PSMCT24: case GS_PSMZ32: case GS_PSMZ24:
        case GS_PSMT8H: case GS_PSMT4HL: case GS_PSMT4HH: bwk = 8; bhk = 8; break;
        case GS_PSMCT16: case GS_PSMCT16S: case GS_PSMZ16: case GS_PSMZ16S: bwk = 16; bhk = 8; break;
        case GS_PSMT8: bwk = 16; bhk = 16; break;
        case GS_PSMT4: bwk = 32; bhk = 16; break;
        default: break;
        }
        if (bwk && (int64_t)((x1 - 1) / bwk - x0 / bwk + 1) * ((y1 - 1) / bhk - y0 / bhk + 1) <= 4096) {
            for (int by = y0 / bhk; by <= (y1 - 1) / bhk; by++)
                for (int bx = x0 / bwk; bx <= (x1 - 1) / bwk; bx++)
                    p.set(gs_pixel_addr(psm, bp, bw, (uint32_t)(bx * bwk), (uint32_t)(by * bhk), NULL) >> 13);
            return p;
        }
    }
    for (int r = y0 / ph; r <= (y1 - 1) / ph; r++)
        for (int c = x0 / pw; c <= (x1 - 1) / pw; c++) {
            uint32_t pg = base + (uint32_t)c + (uint32_t)r * bwp;
            p.set(pg);
            if (spill) p.set(pg + 1);
        }
    return p;
}

static Pages pages_of_rect(const gs_mem_rect *r)
{
    return pages_of(r->bp, r->bw, r->psm, (int)r->x, (int)r->y, (int)(r->x + r->w),
                    (int)(r->y + r->h));
}

/* ------------------------------------------------------------- targets */
struct Rt {
    int id;            /* backend id */
    int depth;
    uint32_t bp, bw;
    int psm;
    int w, h;          /* native: w = bw*64, h = rows owned (multiple of page height) */
    int h_alloc;       /* rows of the backend target (rt_alloc_rows) */
    int h_vp;          /* rows the draws' viewport is made for: 1024 / 2048 as before the rows
                          change (NDC and the rasterizer's positions unchanged) */
    Pages pages;
    int has_dirty;
    GpuRect dirty;     /* newer than the mirror */
    int crov_sticky;   /* (gfxperf, $RG_NR_STICKY) its last immediate draw went through the colour view */
    int stale;         /* the mirror is newer than the target */
    Pages stale_pages; /* ... in these pages (the rest still current: rt_copy_pages) */
    /* (tgt5, RG_NR_TGT >= 3: targets by id) */
    int nid;           /* the registry's target id (nr_target.h; 0: no name, the place alone) */
    int parked;        /* another named target was bound over its pages: kept with its pixels (not written to the
                        * image, not dropped), not the owner of its place until its id is bound again */
    uint64_t seq;      /* the last draw into it (the order dirty targets sharing pages are written to the image) */
    uint64_t ver;      /* (tgt6) changes at every bind for a draw / load (rt_bind): what a copy of its pixels is valid for */
    uint32_t last_frame;   /* EE frame of its last bind (parked targets unused for long are dropped) */
    Pages dirty_pages; /* (with has_dirty) the pages its draws touched since the last write-back: `dirty` is their box */
    Pages lazy;        /* (cut10, $RG_NR_LAZYLOAD) stale pages a bind did not load: the image holds what a load would have put
                        * there; loaded when a draw touches them or the object is read (rt_settle) */
    /* (fimage) blocks an upload wrote whole after the target took its pixels (fim_merge): in the image they are the
     * upload's (a source), the target holds the same values; not this target's dirt for texture reads (fim_tex_clean).
     * A draw into their pages makes them its own again; cleared with the dirt (rt_writeback) */
    uint32_t fim_clean[512];
    int fim_nclean;
    uint32_t f2uid;    /* (fimage2) unique per target object (the holder map names objects, not reused backend ids) */
};

/* (tgt6, RG_NR_TGT >= 4) a live work buffer sampled by a mesh: a backend target of the texture's own size
 * (2^TW x 2^TH native units: mesh texture coordinates are normalised to it) holding a copy of the buffer's pixels
 * at the internal resolution, made when the buffer changed since the last copy (Rt::ver).  Never in local memory. */
struct MeshView { int id, src_id, w, h; uint64_t ver; };
/* A work buffer's twin at the frame's internal resolution (gpu_set_im_hires, screen effects
 * "enhanced"): a backend target (w x h native units at the backend's scale) holding what the
 * effect chain drew into the work buffer (bp, bw, psm), its coordinates scaled by (sx, sy).
 * Never in local memory; drawn and read only by the chain's draws. */
struct Twin {
    int id;
    uint32_t bp, bw;
    int psm;
    int w, h;
    float sx, sy;
    uint32_t frame;    /* the EE frame the chain last drew it in */
    int valid;         /* every draw into it this frame could be reproduced */
    uint32_t shuf;     /* (p6left) the EE frame its CT16 view was channel-shuffled in (RG -> BA, the soft
                        * shadow's blur into alpha): the frame draw reads alpha from green (PF_SHUF16) */
};

/* ------------------------------------------------------- batched state */
/* The registers that shape a draw.  A primitive whose key differs from the
 * pending batch's flushes it. */
struct Key {   /* (emurt tex) the typed draw state a draw reads (nr_draw.h); memset before filling: no padding, compared bytewise */
    nr_prim_mode attr;   /* the attribute set the draw uses (type and gouraud 0) */
    nr_targetref color;
    nr_depth depth;
    nr_atest atest;
    nr_blend blend;      /* (with alpha_fix) */
    uint8_t pabe, colclamp, dither, scanmask;
    int8_t dimx[16];
    nr_rgb fog;
    nr_rect16 scissor;
    nr_texref tex;       /* (the palette's load rule 0: not part of what is drawn) */
    nr_sampler smp;
    nr_texalpha texa;
    uint64_t clut_gen;
};
static_assert(sizeof(Key) == 176, "Key has implicit padding");
/* the blend's A B C D selectors as one byte (the census, the batch decisions, the shader's constant) */
static inline uint32_t blend_abcd(const nr_blend &a) { return (uint32_t)(a.a | (a.b << 2) | (a.c << 4) | (a.d << 6)); }
/* the shader constants of the fog colour / dither matrix (nr_draw.hlsl: 8-bit R G B; 4 bits per matrix entry) */
static inline uint32_t fogcol_rgb(const nr_rgb &f) { return (uint32_t)f.r | ((uint32_t)f.g << 8) | ((uint32_t)f.b << 16); }
static inline uint64_t dimx_cb(const int8_t *m)
{
    uint64_t v = 0;
    for (int i = 0; i < 16; i++) v |= (uint64_t)((uint32_t)(int32_t)m[i] & 7u) << (4 * i);
    return v;
}
/* the device's internal numbers of the typed state (the remaining local-memory model keys its pages by them) */
static inline int ilog2u(uint32_t v) { int l = 0; while (l < 15 && (1u << l) < v) l++; return l; }
static inline int key_tpsm(const Key &k) { return (int)nr_tf_to_game(k.tex.fmt); }
static inline uint32_t key_tbw(const Key &k) { return (uint32_t)k.tex.stride >> 6; }
static inline int key_tw(const Key &k) { return ilog2u(k.tex.w); }
static inline int key_th(const Key &k) { return ilog2u(k.tex.h); }
static inline int key_cpsm(const Key &k) { return (int)(nr_tf_to_game(k.tex.pal.fmt) & 0xFu); }
/* a diagnostic identity of a group (log lines that printed the register word) */
static inline unsigned long long key_h(const void *p, size_t n)
{
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < n; i++) h = (h ^ ((const uint8_t *)p)[i]) * 1099511628211ull;
    return (unsigned long long)h;
}

struct Derived {
    int ctx;
    int tme, fge, abe, fst, iip;
    uint32_t fbp, fbw, fbmsk; int fpsm;
    int nid;                    /* (tgt5) FRAME bits 9-15: the registry's target id (RG_NR_TGT >= 3) */
    uint32_t zbp; int zpsm, zmsk;
    int zte, ztst;
    int ate, atst, afail, date, datm;
    int need_dst, merge, need_depth;
    uint32_t cmask_base;
    int scx0, scy0, scx1, scy1;  /* half-open native */
    int skip;                   /* nothing can be written */
    int serial;                 /* primitives may not overlap within a batch */
    int hbyte_tex;              /* the texture reads only bits 24-31 of each word
                                   (T8H, T4HL, T4HH) */
    int rov;                    /* ordered blending: one draw through the colour
                                   target's rasterizer-ordered view */
    GpuDrawCB cb;
    GpuZFunc zfunc;
    GpuPass pass[2];
    int npass;
    /* texture pages */
    Pages tex_pages;     /* every page any primitive of this state can sample */
    int indexed;
    int tex_lvl0;        /* only mip level 0 can be sampled */
    /* feedback: the texture can alias memory this state draws into (the
     * colour buffer, or the Z buffer when Z is written) */
    int feedback;
    int zwrite_any;
    int fb_feedback, zb_feedback;   /* FRAME / ZBUF pages are in the write set */
    /* direct sampling of a live render target (docs/GPU.md "Direct sampling") */
    uint32_t tbp, tbw;
    int tpsm;
    int direct_ok;       /* the texture format can be read from a target */
    GpuRect tex_wrap;    /* level-0 texels the wrap mode can reach */
    /* FRAME and ZBUF share pages inside the scissor: the reference interleaves
     * colour and Z writes per pixel, so the software rasterizer draws */
    int alias;
};

/* A small region the CPU reads back every frame (GfxEndFrame's 8x8 Z read):
 * its pages are copied to a staging slot right after the last batch that
 * writes them, so the read waits only for that copy, not for the rest of
 * the frame queued behind it (docs/GPU.md "Checkpoint 4"). */
struct HotRead {
    int used;
    gs_mem_rect rc;
    Pages pages;
    int state;          /* 0: no copy; 1: copy valid in `slot`; 2: written since */
    int slot;
    uint64_t last;      /* LRU */
};

/* Probe lag (real-time play only, docs/NATIVE-THREADS.md "3h"): the copy of a depth probe's
 * page neighbourhood taken at one probe group, served to the next group's probes, so the read
 * maps a copy the GPU finished a frame ago instead of waiting for the frame being drawn. */
struct LagRead {
    int used;
    Pages pages;
    int slot;
    uint64_t serial;    /* the slot's copy serial when taken (a newer copy reused the slot) */
    uint64_t gen;       /* the write generation it was taken at (lag_gen) */
};

/* the last transfer into a rectangle (redundant upload elision): same rectangle, same bytes,
 * and none of its blocks written since: local memory already holds exactly those bytes */
struct Elide {
    uint32_t key[7];
    uint64_t hash;
    uint32_t epoch;
    std::vector<uint16_t> blocks;
    int used;
};

struct gpu_renderer;
static void twins_free(gpu_renderer *r);
struct gpu_renderer {
    gpu_config cfg;
    int scale;
    GpuBackend *be;
    gpu_gs *gs;
    gpu_stats stats;
    std::vector<Rt> rts;
    /* Pages a GPU draw wrote since their last host->local upload (item 8, BRINGUP.md): a
     * texture there is a render result (post pass, CLUT trick) and keeps the GS filter;
     * a texture uploaded after the draw is ordinary even while a target spans its pages
     * (short-lived targets inside the character texture pool) */
    Pages drawn;
    FILE *filt_log;      /* measurement: $RG_NR_FILTLOG (per native draw: filter choice and why) */
    int rov;                    /* the backend draws through ordered views */
    int zrov;                   /* ... and tests depth in the shader (any depth test with rov) */
    uint64_t clut_uploaded_gen;
    int clut_valid;
    /* CLUT generations follow the CLUT's contents, not its loads: the game
     * reloads an unchanged palette before every few sprites (TEX0.CLD), and
     * a new generation would end the batch (docs/GPU.md "Performance") */
    uint64_t clut_seen_loads;  /* gs->stats.clut_loads last compared */
    uint64_t clut_gen_id;      /* generation of clut_copy */
    uint16_t clut_copy[512];   /* the CLUT of generation clut_gen_id */
    /* GPU-side CLUT loads: the CLUT words whose cells the last load into them made on the GPU
     * (the CLUT buffer is newer than gs->clut / clut_copy there) */
    uint8_t clut_own[256];
    int clut_own_any;
    int clut_force;            /* a CPU load since: next key is a new generation */
    int no_cpu_clut;           /* $RG_NR_CPUCLUT=0: every CLUT load on the GPU */
    uint64_t clut_cpu, clut_gpu_n, clut_dry_gpu;
    /* (gsm stage C) write stamps per page, epochs and content keys per block, the holder map: the store's registry
     * (nr_texreg.h tr_page_stamp / tr_epoch / tr_key / tr_last_ex), not the device */
    double x_t[5];
    std::vector<Elide> elide;            /* by rectangle hash */
    uint64_t x_n, x_bytes, x_elided, x_elided_bytes, l2l_n, l2h_n;
    double x_us;
    double kick_px;        /* target pixels drawn since the last kick */
    double kick_at;        /* kick every this many (0: never; $RG_GPU_KICK_PX) */
    FILE *trace;           /* measurement: $RG_GPU_TRACE (draws, memory ops, displays) */
    FILE *rt_log;          /* measurement: $RG_GPU_RT_LOG (target creates / drops, displays) */
    HotRead hot[4];        /* early-copied read-back regions */
    uint64_t hot_tick;
    int probe_lag;         /* gpu_config.probe_lag / $RG_GPU_PROBE_LAG: depth probes a group late */
    LagRead lag[8];
    uint64_t snap_serial;  /* early copies taken; per slot, the serial of the copy it holds */
    uint64_t snap_slot_serial[GpuBackend::SNAP_SLOTS];
    uint64_t lag_hits, lag_misses, lag_copies;
    uint64_t lag_cur, lag_prev;   /* the current and the previous probe group (lag_gen) */
    int no_early;          /* $RG_GPU_NO_EARLY_READ=1: read back at the read only */
    char name[128];
    gpu_enhance enh;       /* renderer enhancements (docs/GPU.md "Graphics settings") */
    /* native draws (docs/NATIVE-RENDER.md): the marker handler and counters */
    gpu_native_fn nat_fn;
    void *nat_user;
    gpu_nr_stats nrs;
    /* content key per page for the native texture cache (from the registry's tr_key), cached by tr_page_stamp */
    uint32_t page_hash[512];
    uint32_t page_hash_stamp[512];
    uint64_t nr_clut_hash_gen;
    uint32_t nr_clut_hash;
    const uint64_t *disp_preg; /* gpu_set_display_regs: PCRTC register snapshot (NULL: nr_hw's) */
    uint32_t nr_last_key[8];   /* the last native draw's decoded-texture key (gpu_nr_last_texkey) */
    const uint32_t *im_runs;   /* gpu_nr_im_submit_swap: the runs of the draw being made */
    int im_nruns;
    int im_crov;               /* gpu_nr_im_submit: the draw goes through the colour target's ordered view */
    int im_crov_ok;            /* ... or could (a state the ordered view's back end draws as the GS does) */
    int nr_sticky;             /* (gfxperf) $RG_NR_STICKY=1: a target that took a colour-view draw keeps its
                                * colour-view-capable immediate draws there until a mesh draw or a write-back
                                * (fewer RTV <-> view switches; a different picture: USER decision, default 0) */
    uint64_t im_sticky_draws;
    int im_xfree;              /* gpu_set_im_xfree: squeezed 2D, sprites not snapped in X when upscaled
                                * (bit 0); bit 1: scaled in Y too (UI scale): not snapped in Y, PF_SHARPY */
    float im_line_xs;          /* gpu_set_im_line_xs (0 = 1): y-major lines' x thickness in native pixels */
    int im_box;                /* gpu_set_im_box: a screen-effect pass's minifying read of a live target
                                * box-filtered over the footprint (nr_sfx.c "enhanced", nr_draw.hlsl PF_BOX) */
    int im_focus;              /* (ptbugs3) gpu_set_im_focus: the focus blur's composite; its pre-filter's
                                * box in native pixels x 100 (nr_sfx.c NR_SFX_FOCUSLP, focus_prefilter) */
    /* gpu_set_im_hires: screen-effect chains at the internal resolution (work buffers' twins) */
    int im_hires;
    int im_hmode;              /* (p6left) 1 bloom, 2 the soft shadow (its own twin cap) */
    float im_hsx, im_hsy, im_hbox;
    uint32_t im_hframe;
    std::vector<Twin> twins;
    std::vector<MeshView> mviews;   /* (tgt6) freed with the twins */
    /* $RG_NR_IMFB_CENSUS=1: approximated immediate states by (reason, FRAME, TEX0), primitives */
    int fb_census;
    std::map<std::tuple<int, uint64_t, uint64_t>, uint64_t> fbc;
    int no_gslin;              /* $RG_NR_GSLIN=0: immediate bilinear by the hardware sampler */
    int no_fbrect;             /* $RG_NR_FBRECT=0: texture feedback decided on whole pages (checkpoint 8) */
    /* (tgt4, RG_NR_TGT >= 2) the draw about to bind its colour target overwrites every pixel the target owns
     * (rows [0, tgt_ov)): a target created for it is not loaded from the local-memory image first */
    int tgt_ov;
    int tgt_nid;               /* (tgt5) the resolved id of the colour target the batch being submitted binds */
    int t6_op;                 /* (tgt6, RG_NR_TGT >= 4) the target operation the batch being submitted is (NR_TOP_*; 0: a draw) */
    uint64_t tgt_ov_loads, tgt_ov_seen;
    int no_asat;               /* $RG_NR_ASAT=0: blend factor As > 0x80 saturated by the dual-source blend */
    uint64_t im_asat_prims, im_asat_tex_prims;
    /* graphics.pipeline = direct (lane direct 2026-11-13, docs/NATIVE-RENDER.md "Direct pipeline"):
     * direct_env: $RG_NR_DIRECT (-1 unset: gpu_enhance.direct); direct_keep: $RG_NR_DIRECT_KEEP, bits of the
     * states that stay in the exact ordered-view path in direct mode (1 CT16 frame, 2 DATE, 4 partial
     * FBMSK, 8 AFAIL, 16 blend C = Ad, 32 COLCLAMP / PABE / SCANMSK, 64 As > 0x80, 128 same-buffer strip
     * runs keep their snapshot per split); counters for the exit line */
    int direct_env, direct_keep, direct_ok;
    /* $RG_NR_DIRECT_HI: the alpha blend's factor above 1 in a second draw of the pixels with As > 0x80:
     * 0 never (the factor saturates at 1), 1 with a vertex alpha above 0x80, 2 (default) also with a
     * texture the GPU drew (the exact mode's rule) */
    int direct_hi;
    uint64_t im_direct_prims[8], im_direct_draws, im_direct_legacy, im_direct_nosplit, im_direct_hi;
    int im_amax;               /* the immediate draw being made has a vertex alpha above 0x80 */
    uint64_t im_crov_prims;
    uint64_t im_approx[12];    /* immediate primitives drawn natively where the oracle's GS draw path drew (why) */
    uint64_t im_fb_split;      /* texture-feedback primitives drawn one by one */
    /* (gfxperf3) $RG_NR_FBX: same-buffer feedback runs in two passes (gpu_nr_im_submit_swap fbx_*):
     * nr_draw_resolved's hook: fbx_mode 1 = this draw takes the pass's snapshot, 2 = it reuses it
     * (GpuNrDraw.tex_snap 2); fbx_sc = the backend draw's scissor (the coherence keeps the GS one);
     * fbx_ok: -1 the hook was not reached, 0 the draw was not a plain own-target snapshot, 1 done */
    int fbx_mode, fbx_ok, fbx_ct, fbx_w, fbx_h;
    GpuRect fbx_sc;
    int fbx_scr, fbx_copy;     /* mode 5: sample the scratch target fbx_scr (a copy of the layer's start);
                                * fbx_copy: this draw first copies fbx_crect of the target into it */
    GpuRect fbx_crect;
    int fbx_g, fbx_gfirst;     /* the draw's group, 1 = its first draw: the early-copy and kick bookkeeping
                                * once per group, in group order after the passes (as the split draws) */
    std::vector<Pages> fbx_hot;
    std::vector<char> fbx_hot_have;
    uint64_t fbx_st[12];   /* (exit line; [9]: draws of the current run) */
    /* replay (gpu_nr_replay_*): offscreen colour / depth pair */
};

/* $RG_NR_FBCENSUS=1 (measurement, gfxperf2): where the own-target snapshots (tex_snap) come from:
 * [0] same-buffer runs, [1] one-by-one feedback primitives, [2] other draws; same-buffer run splits
 * [3], of them [4] whose exact (no margin) read box meets the run's exact write box, [5] whose
 * primitive maps texels 1:1 onto its pixels (U - X, V - Y the same at every vertex), [6] same-buffer
 * submissions, [7] primitives in them; =2 also prints the first 200 splits */
#define FBX_DEFAULT 1   /* (gfxperf3) $RG_NR_FBX default: feedback strips in two passes */
static int fbc_on = -1, fbc_cat = 2, fbc_logn;
#define NR_DIRECT_KEEP_DEFAULT 0
/* graphics.pipeline = direct in force ($RG_NR_DIRECT overrides the setting) */
static inline int nr_direct(const gpu_renderer *r) { return r->direct_ok && (r->direct_env >= 0 ? r->direct_env : r->enh.direct); }
/* The GS blend ((A - B) * C >> 7) + D for the direct pipeline (gpu_internal.h GpuNrDraw.direct): the
 * source term S = Cs * (csa + csb * F) is the shader's (sm: nr_draw.hlsl DR_SM), the destination's
 * coefficient cda + cdb * F a fixed-function factor; C = Ad: the stored alpha as the factor (Ad / 255,
 * the draw made twice where that gives Ad / 128).  approx: the form is not expressible (nearest used) */
struct DBlend { int sm, dst, op, src, twice, approx; };
static DBlend direct_blend(int A, int B, int C, int D)
{
    DBlend b = { 0, 0, 0, 0, 0, 0 };
    int csa = D == 0, csb = (A == 0) - (B == 0), cda = D == 1, cdb = (A == 1) - (B == 1);
    int sneg = 0, dneg = 0;
    if (C == 1) {
        if (csb == 0 && cdb == 0) { b.sm = csa ? 0 : 4; b.dst = cda; return b; }
        if (csa == 0 && csb != 0 && cdb == 0) {
            /* Cd * cda +- Cs * Ad / 128 */
            if (cda) { b.src = 1; b.dst = 1; b.op = csb < 0 ? 1 : 0; b.twice = 1; }
            else if (csb > 0) { b.src = 1; b.twice = 2; }   /* Cs * Ad / 128: Cs * Ad / 255 written, then added once more */
            else b.sm = 4;
            return b;
        }
        if (csa == 0 && csb == 1 && cda == 1 && cdb == -1) { b.src = 1; b.dst = 5; b.twice = 1; b.approx = 1; return b; }   /* (Cs - Cd) * Ad + Cd */
        if (csa == 1 && csb == -1 && cda == 0 && cdb == 1) { b.src = 2; b.dst = 4; b.twice = 1; b.approx = 1; return b; }   /* (Cd - Cs) * Ad + Cs */
        if (csb == 0) {
            /* Cs * csa + Cd * (cda + cdb * Ad / 128) */
            b.sm = csa ? 0 : 4;
            b.approx = 1;
            if (cda == 0 && cdb == 1) b.dst = 4;
            else if (cda == 1 && cdb == -1) b.dst = 5;
            else if (cda == 0 && cdb == -1) { b.dst = 4; b.op = 2; }
            else b.dst = 1;
            return b;
        }
        b.approx = 1;   /* (the rest: as if Ad = 0x80) */
        C = 2;
    }
    if (csb == 0) b.sm = csa ? 0 : 4;
    else if (csa == 0 && csb == 1) b.sm = 1;
    else if (csa == 1 && csb == -1) b.sm = 2;
    else if (csa == 0 && csb == -1) { b.sm = 1; sneg = 1; }
    else b.sm = 3;
    if (cdb == 0) b.dst = cda ? 1 : 0;
    else if (cda == 0 && cdb == 1) b.dst = 2;
    else if (cda == 1 && cdb == -1) b.dst = 3;
    else if (cda == 0 && cdb == -1) { b.dst = 2; dneg = 1; }
    else if (csa == 0 && csb == 0) { b.sm = 6; b.src = 3; b.dst = 1; return b; }   /* Cd * (1 + F): F x Cd + Cd */
    else { b.dst = 1; b.approx = 1; }
    if (sneg && dneg) { b.sm = 4; b.dst = 0; }           /* (negative: clamps to 0) */
    else b.op = sneg ? 1 : dneg ? 2 : 0;
    return b;
}
/* (lane direct, 2026-11-13) $RG_NR_CENSUS=1 (measurement, tools/native/direct_census.py): every native draw's
 * pixel-pipeline state combination, counted over the run; exit lines "nr census: KEY | draws N prims M first F".
 * docs/NATIVE-RENDER.md "Direct pipeline" */
struct NrCensus { uint64_t draws, prims; uint32_t first; };
static std::map<std::string, NrCensus> g_nr_census;
static int nr_census_on = -1;
static void nr_census_add(const Key &k, const Derived &d, int im, int type, int nprim, int amax, int crov, int why, uint32_t frame)
{
    static const char L[4] = { 's', 'd', '0', '?' }, CL[4] = { 's', 'd', 'F', '?' };
    const int abe0 = (int)k.attr.blend;
    const int A = (int)k.blend.a, B = (int)k.blend.b, C = (int)k.blend.c, D = (int)k.blend.d;
    const int f16 = psm_is16(d.fpsm);
    char key[256], bl[40] = "-", at[40] = "-";
    if (abe0) snprintf(bl, sizeof bl, "(%c-%c)*%c+%c%s", L[A], L[B], CL[C], L[D], d.abe ? "" : "=off");
    if (abe0 && C == 2) snprintf(bl + strlen(bl), sizeof bl - strlen(bl), " FIX%02X", (unsigned)k.blend.fixed);
    if (d.ate) snprintf(at, sizeof at, "atst%d ref%02X afail%d", d.atst, (unsigned)k.atest.ref, d.afail);
    snprintf(key, sizeof key, "%s f%s blend %s a>80:%d pabe%d fba%d date%d/%d %s colclamp%d dthe%d fbmsk %08X%s z%d/w%d tme%d tcc%d scan%d crov%d why%d",
             im ? (type == GS_PRIM_SPRITE ? "im-sprite" : type == GS_PRIM_TRIANGLE ? "im-tri" : "im-line") : "mesh",
             f16 ? "16" : d.fpsm == GS_PSMCT24 ? "24" : "32", bl, amax, (int)(k.pabe), (int)(k.blend.alpha_fix), d.date, d.datm, at,
             (int)(k.colclamp), f16 ? (int)(k.dither) : 0, (unsigned)d.fbmsk, d.merge ? "(partial)" : "", (int)d.zfunc,
             d.pass[0].zwrite, d.tme, d.tme ? (int)k.smp.use_alpha : 0, (int)(k.scanmask), crov, why);
    NrCensus &c = g_nr_census[key];
    if (!c.draws) c.first = frame;
    c.draws++;
    c.prims += (uint64_t)nprim;
}
static uint64_t fbc[8];
/* $RG_NR_CLUTTIME=1 (measurement, gfxperf2): wall time in CLUT loads (gpu_clut_load) */
static int clut_time_on = -1;
static double clut_time_us;
static uint64_t clut_time_n;
static GpuRect fbc_ew;
static int rect_overlap(const GpuRect &a, const GpuRect &b)
{
    return a.x0 < b.x1 && b.x0 < a.x1 && a.y0 < b.y1 && b.y0 < a.y1;
}
static void rect_union(GpuRect &a, const GpuRect &b)
{
    if (b.x0 < a.x0) a.x0 = b.x0;
    if (b.y0 < a.y0) a.y0 = b.y0;
    if (b.x1 > a.x1) a.x1 = b.x1;
    if (b.y1 > a.y1) a.y1 = b.y1;
}

/* CPU-side wait accounting (gpu_stats.download_us / kick_us) */
static double now_us()
{
    return std::chrono::duration<double, std::micro>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

/* ================================================== mirror coherence */


/* ---- block geometry: a block is 256 contiguous bytes in every format; its size in pixels */
static int blk_dims(int psm, int *bwk, int *bhk)
{
    switch (psm) {
    case GS_PSMCT32: case GS_PSMCT24: case GS_PSMZ32: case GS_PSMZ24:
    case GS_PSMT8H: case GS_PSMT4HL: case GS_PSMT4HH: *bwk = 8; *bhk = 8; return 1;
    case GS_PSMCT16: case GS_PSMCT16S: case GS_PSMZ16: case GS_PSMZ16S: *bwk = 16; *bhk = 8; return 1;
    case GS_PSMT8: *bwk = 16; *bhk = 16; return 1;
    case GS_PSMT4: *bwk = 32; *bhk = 16; return 1;
    default: return 0;
    }
}


/* ---- (apicut4) textures by upload: sources, the deferred image, the CPU decode ---------------
 * docs/NATIVE-RENDER.md "API cut 4".  On with RG_NR_API >= 3 ($RG_NR_TEXSRC=0 / 1 overrides).
 * Every complete host->local transfer is an upload the device keeps the bytes of (a source: the
 * game's texels or palette as they came, linear, with its destination):
 *  - ownership: per 256-byte block and bit plane (bits 0-23, 24-27, 28-31 of the words: what CT24 /
 *    T4HL / T4HH / T8H writes leave alone) the source that last wrote all of it; a block written
 *    since by anything else (a part of a block, a target write-back, a copy) has no owner in the
 *    planes written;
 *  - a texture whose texels all have owners is drawn from them: its content key is made of the
 *    owners' content, and on a miss of the decoded-texture cache the
 *    texels are decoded on the CPU from the sources' bytes -- straight from
 *    the linear bytes when one upload of the texture's own format covers it, else from the owners
 *    swizzled into a scratch copy of the blocks (format views: T8 over a CT32 upload, the 4HL / 4HH
 *    / 8H planes) -- with the one decoder (tx_decode: the arithmetic of CS_decode / tex_fetch);
 *  - the image: the transfer is not written into the mirror until a
 *    consumer reads or partly overwrites its pages in its planes (tx_flush: render-target loads and
 *    write-backs, local->local copies, reads to the host, CLUT loads on the GPU, decodes from the
 *    image, the display from the mirror; mem_flush = all of it: dumps, state saves, replacement
 *    reads).  A deferred upload every bit of which a later upload writes is dropped unwritten.
 * Block epochs, content keys, kept palette words, elision, page stamps and stale marks are kept at
 * the upload, as before: only the bytes' way into the mirror waits. */
#include <deque>
#define XXH_INLINE_ALL
#include "../../../third_party/xxhash/xxhash.h"
extern "C" int nr_imm_on(void);   /* (emurt integ) gsin E3 switch (old level / flag queries) */
static inline int tx_planes(int psm)
{
    switch (psm) {
    case GS_PSMCT24: case GS_PSMZ24: return 1;
    case GS_PSMT8H: return 6;
    case GS_PSMT4HL: return 2;
    case GS_PSMT4HH: return 4;
    default: return 7;
    }
}
struct TxSrc {
    gs_mem_rect rc;
    uint32_t npx, bytes, rows;
    uint8_t planes, used, deferred;
    uint32_t seq;
    uint32_t owned;                 /* (block, plane) pairs it owns */
    uint32_t live;                  /* blocks where a deferred write of it is not yet overwritten */
    uint32_t dqpos;
    uint64_t oid;                   /* content + geometry */
    Pages pages;
    uint32_t di;                    /* its bytes: TxData index */
    std::vector<uint16_t> blocks;
};
/* the bytes of sources, shared by content (oid: bytes + destination): the same upload coming again
 * (a texture group's packets every frame) takes the buffer it left, without a copy; buffers nobody
 * refers to wait in a queue of $RG_NR_TEXSRC_MB (default 32) megabytes */
struct TxData { std::vector<uint8_t> bytes; uint64_t oid; uint32_t refs, tick; uint8_t used; };
/* a texture state resolved to its owners (memo by registers, valid while its pages' stamps hold) */
struct TxRes {
    uint32_t k0, k6, smax, gen;
    uint8_t valid, owned, nown, linear;   /* (apicut5) owned 2: the first hrows rows only (see tx_resolve) */
    uint16_t hrows;
    uint32_t key_lo, key_hi;
    uint32_t own[4];
};
enum { TXF_WB = 0, TXF_LOAD, TXF_COPY, TXF_READ, TXF_CLUT, TXF_DECODE, TXF_XFER, TXF_DISPLAY, TXF_ALL, TXF_CAP, TXF_N };
static struct TxState {
    int on = -1, clamp = 0;   /* (emufinal tex r3: lazy / key / CPU decode always on, the check gone) */
    uint64_t n_res_part, n_part_draws, n_part_unproven;
    int voidw = 0;                  /* (apicut5) $RG_NR_TEXVOID: write-backs void the deferred uploads they overwrite */
    uint64_t n_void, n_void_bytes, n_stale_skip, n_wb_skip;
    int chain = 0;                  /* (apicut5) $RG_NR_TEXCHAIN: deferred uploads chained by shared blocks, not pages */
    uint64_t n_chain_hit, n_chain_miss;
    const gpu_renderer *owner = NULL;
    std::vector<TxSrc> src;
    std::vector<uint32_t> freel;
    std::vector<uint32_t> own;      /* [block * 4 + plane]: source index + 1; (apicut5) slot 3: the palette-sized upload
                                       (<= 1024 bytes, CT32 / CT16) that wrote the block last, whole or in part */
    std::vector<uint32_t> own_ep;   /* the block's epoch the owners were set at */
    std::vector<uint32_t> dwp;      /* [block * 4 + plane]: the deferred source whose write there is still to come, index + 1 */
    std::vector<TxData> data;
    std::vector<uint32_t> data_free;
    std::unordered_map<uint64_t, uint32_t> by_oid;
    std::vector<std::pair<uint32_t, uint32_t>> limbo;   /* (data index, tick) of unreferenced buffers, oldest first from limbo_head */
    size_t limbo_head = 0;
    uint64_t limbo_bytes = 0, limbo_max = 32u << 20;
    uint32_t tick = 0;
    uint64_t n_shared, n_shared_bytes, n_copied_bytes, n_evicted;
    std::vector<uint32_t> dq;       /* deferred sources in upload order (~0u: gone) */
    uint32_t ndef = 0, seq = 0, gen = 1;
    Pages defpages[3];              /* a superset of the deferred sources' pages, per plane */
    TxRes res[1024];
    std::vector<uint32_t> out;      /* the decoded texels of the draw being made */
    /* statistics */
    uint64_t n_src, n_src_bytes, n_def, n_def_bytes, n_super, n_super_bytes, n_applied[TXF_N], n_applied_bytes[TXF_N];
    uint64_t n_flush[TXF_N], n_flush_scan;
    uint64_t n_res, n_res_calc, n_res_owned, n_res_blocks, n_keyed, n_cpu_lin, n_cpu_gen, n_cpu_px, n_gpu_dec, n_gpu_dec_owned;
    uint64_t n_unowned[4];          /* resolve failures: [0] stale block, [1] no owner, [2] unknown format, [3] owners > 4 */
    /* diagnostics: uploads written for a consumer by (why, destination); textures that do not resolve /
     * are decoded on the GPU by (registers, reason: 0 stale block, 1 no owner, 2 format, 3 owners > 4, 4 CLUT on the GPU, 5 other) */
    struct { uint32_t why, bp, psm, w, h; uint64_t n, bytes; } d_ap[40];
    struct { uint32_t k0, k6, why; uint64_t n; } d_un[40], d_gd[40];
    double us_keep, us_apply, us_res, us_dec;
} g_tx;
/* ---- (apicut5) palettes as sources (RG_NR_API >= 4; emufinal tex r3: $RG_NR_PAL / $RG_NR_PALCHECK retired) --------
 * docs/NATIVE-RENDER.md "API cut 5".  The palette of an indexed texture state (CBP, CPSM, CSA, 16 or 256
 * entries, CSM1) is the bytes of the upload that wrote its 16 x 16 / 8 x 2 rectangle last (owner slot 3
 * of its blocks: one palette-sized upload at CBP covering the rectangle).  The draw takes the entries
 * from that source: its key carries the palette's content id instead of a CLUT generation, the
 * decoded-texture key the palette's content hash, the CPU decode and the replacement names read the
 * entries, and the backend's CLUT buffer is written only when the GPU has to decode from the image.
 * No TEX0-triggered load happens for such a palette (nr_gs.c tex0_written asks gpu_nr_pal_owned).
 * A palette without such a source stays on the CLUT cells (loaded at its TEX0 write; counted by
 * reason).  TxPal.cells: the entries where a load would have put them in the CLUT cells (the layout
 * every consumer reads), the other cells zero. */
struct TxPal {
    uint32_t k, stamp, gen, hash;
    uint8_t valid, ok, why, gpu;    /* (funpack2) gpu: a GPU palette handle (cells unknown on the CPU) */
    uint16_t pg[2];
    uint64_t id;
    uint16_t cells[512];
};
static struct TxPalState {
    int mode = -1;                  /* 0 off (no sources on this device), 1 by source */
    TxPal memo[256];
    uint32_t skip[2];               /* per context: the palette (k + 1) whose load the last TEX0 write skipped */
    uint64_t n_q, n_calc, n_ok, n_fail[6], n_draw, n_draw_cells, n_late, n_lost, n_up, n_wb;
    uint64_t n_ld, n_ld_fail, n_ld_why[4];   /* (funpack2) palettes sourced by their CLUT load (by tx_pal reason), loads not readable on the CPU */
    uint64_t n_gpu_load, n_gpu_moved, n_gpu_draw, gseq;   /* (funpack2) GPU palette handles: loads made, changed since the TEX0 write, draws */
    struct { uint32_t k; uint64_t id; } t0[64];            /* (funpack2) the handle the last TEX0 write of palette k resolved */
    struct { uint32_t k, why; uint64_t n; } d_fail[24];
} g_txp;
static const TxPal *tx_pal(gpu_renderer *r, uint32_t cbp, int cpsm, int csm, uint32_t csa, uint32_t n);
extern "C" int nr_xxh3_avx2_ok(void);   /* (updedup) nr_xxh.c */
extern "C" uint64_t nr_xxh3_64_avx2(const void *p, size_t n);
/* (lane updedup) $RG_NR_UPDEDUP=1: the upload / video-memory bookkeeping fast paths (exact: the same results) */
static int upd_fast()
{
    static int on = -1;
    if (on < 0) { const char *e = getenv("RG_NR_UPDEDUP"); on = !e || !*e ? 1 : *e != '0' ? (e[0] == '2' ? 2 : 1) : 0; }   /* (perfint) default 1 */
    return on;
}
/* (updedup) the producer's hash of the next transfer's bytes (nr_texstore.c up_post_hash): used when mem_xfer_ex is
 * called with exactly that buffer; RG_NR_UPDEDUP=2 also hashes the bytes on the worker and counts disagreements */
static struct { const uint8_t *p; uint32_t n; uint64_t h; uint64_t used, checked, bad; } g_upre;
extern "C" int gpu_upd_fast(void) { return upd_fast(); }
extern "C" uint64_t gpu_upd_xxh3(const void *p, size_t n)
{
    return n > 240u && nr_xxh3_avx2_ok() ? nr_xxh3_64_avx2(p, n) : (uint64_t)XXH3_64bits(p, n);
}
extern "C" void gpu_upd_prehash(const uint8_t *data, uint32_t bytes, uint64_t h) { g_upre.p = data; g_upre.n = bytes; g_upre.h = h; }
static const TxPal *tx_pal_tex0(gpu_renderer *r, const nr_texref &tex);
static const uint16_t *tx_pal_draw(gpu_renderer *r, const nr_texref &tex, uint64_t clut_gen, const TxPal **pp);
static void tx_pal_upload(gpu_renderer *r, const TxPal *p, uint64_t clut_gen);
static uint64_t tx_pal_key(gpu_renderer *r, const gpu_gs *gs, const nr_texref &tex, int c);
static int clut_load(gpu_renderer *r, gpu_gs *gs, const gs_mem_rect *rc, int csm, uint32_t csa, int cpsm, uint32_t n, int dry);
static int tx_pal_loadsrc(gpu_renderer *r, TxPal &e, uint32_t k, uint32_t cbp, int cpsm, uint32_t csa, uint32_t n);   /* (funpack2) */
extern "C" int nr_api_fp2(void);
static int tx_on(const gpu_renderer *r);
static void tx_own_clear(uint32_t b, int planes);
static void tx_gpu_block(uint32_t b, uint32_t prev_ep, uint32_t ep, int planes);
static void tx_reset(gpu_renderer *r);
static int c10_load(gpu_renderer *r, Rt &t, const GpuRect &rc);   /* (cut10) */
static int c12_try(gpu_renderer *r, Rt &t, const GpuRect &rc);   /* (cut12) a load composed from the blocks' holders */
static int c12_comp();
static int f2_compose(gpu_renderer *r, Rt &t, const GpuRect &rc);   /* (fimage2) a load planned from the holder map */
static int c10_lazy();
static void c10_note_bind();
/* (cut10) the rectangle a draw can write, inside wb: the mesh's screen box, or the immediate vertices' box */
static void c10_vbox(const gpu_gs *gs, const Derived &d, const gpu_nr_draw *nd, const GpuImVtx *iv, uint32_t niv, GpuRect &wb)
{
    const nr_offset xy = nr_draw_cur()->c[d.ctx].offset;
    const float ofx = (float)xy.x / 16.0f, ofy = (float)xy.y / 16.0f;
    float fx0 = 1e30f, fy0 = 1e30f, fx1 = -1e30f, fy1 = -1e30f;
    if (iv && niv)
        for (uint32_t i = 0; i < niv; i++) {
            fx0 = std::min(fx0, iv[i].x); fx1 = std::max(fx1, iv[i].x);
            fy0 = std::min(fy0, iv[i].y); fy1 = std::max(fy1, iv[i].y);
        }
    else if (nd && nd->has_box) { fx0 = nd->box[0]; fy0 = nd->box[1]; fx1 = nd->box[2]; fy1 = nd->box[3]; }
    else return;
    fx0 -= ofx; fx1 -= ofx; fy0 -= ofy; fy1 -= ofy;
    if (!(fx0 > -1e6f && fy0 > -1e6f && fx1 < 1e6f && fy1 < 1e6f && fx1 >= fx0 && fy1 >= fy0)) return;
    const int bx0 = (int)floorf(fx0) - 1, by0 = (int)floorf(fy0) - 1, bx1 = (int)ceilf(fx1) + 2, by1 = (int)ceilf(fy1) + 2;
    if (bx0 > wb.x0) wb.x0 = bx0;
    if (by0 > wb.y0) wb.y0 = by0;
    if (bx1 < wb.x1) wb.x1 = bx1;
    if (by1 < wb.y1) wb.y1 = by1;
}
static void rt_settle(gpu_renderer *r, Rt &t, const Pages &want);
static void rt_settle_all(gpu_renderer *r, Rt &t);
/* (fimage) the image's traffic: [0] write-backs, [1] target loads, [2] reinterpretations (bytes of the destination),
 * [3] upload batches, [4] local copies; calls and bytes */
static struct { uint64_t n[5], bytes[5]; uint32_t f0, f1; int seen; } g_fimt;
static volatile uint32_t g_filt_frame;   /* $RG_NR_FILTLOG: EE frame (gpu_nr_filtlog_frame) */
static inline void fimt_bytes(int k, uint64_t b)
{
    g_fimt.n[k]++;
    g_fimt.bytes[k] += b;
    const uint32_t f = (uint32_t)g_filt_frame;
    if (!g_fimt.seen) { g_fimt.f0 = f; g_fimt.seen = 1; }
    g_fimt.f1 = f;
}
static inline void fimt_add(int k, int psm, const GpuRect &c)
{
    const int bpp = nr_tc_bpp(psm) ? nr_tc_bpp(psm) : 32;
    if (c.x1 > c.x0 && c.y1 > c.y0) fimt_bytes(k, ((uint64_t)(c.x1 - c.x0) * (uint64_t)(c.y1 - c.y0) * (uint64_t)bpp + 7u) / 8u);
}
static int g_fim_nskip;          /* (fimage) the targets that took the upload being made (fim_merge) */
static Rt *g_fim_skip[64];
static void fim_clear(Rt &t);
static int fim_overlay(gpu_renderer *r, Rt &t, const GpuRect &rc);
static int fim_up();

#include "nr_texreg.h"   /* (gsm stage B) the store: the registry (stage A's shadow is gone with the image) */
#include "nr_texconv.h"
#include <string>

/* ---- block bookkeeping (checkpoint 10: no CPU copy; who wrote each block last) ---- */
static inline uint32_t mix32(uint32_t h, uint32_t v) { return (h ^ v) * 16777619u; }
/* a GPU write (target write-back, local->local copy) of rectangle d of buffer (bp, bw, psm):
 * every block it touches gets a new epoch, no kept transfer, a unique content key */
static int g_c12_hold_on;   /* (cut12) the holder census / composer is on: write-backs tag their writers with the
                            * target (backend id + 1, tr_rows_begin's tag; tr_last_ex answers it) */
/* (fimage2, docs/NATIVE-RENDER.md "Final cut fimage2") the holder map: per block the kind of its last writer and the target
 * object (f2uid) whose write-back wrote it, at that epoch.  Kept at every level (bookkeeping only) */
enum { F2K_NONE = 0, F2K_UPW, F2K_UPP, F2K_WB, F2K_COPY, F2K_LOAD, F2K_WBP, F2K_N };   /* (p11) WBP: a write-back over part of the block */
static uint32_t g_f2_uid;
/* (gsm stage C) the holder map's kind of block b from the registry's last write operation */
static int f2_kind_of(uint32_t b, uint32_t *hold)
{
    int k, whole;
    uint32_t tgt, tag;
    tr_last_ex(b, &k, &whole, &tgt, &tag);
    *hold = 0;
    switch (k) {
    case TRK_UPLOAD: case TRK_COPYUP: return whole ? F2K_UPW : F2K_UPP;
    case TRK_WB:
        if (!tgt) return F2K_COPY;
        if (whole) *hold = tgt;
        return whole ? F2K_WB : F2K_WBP;
    case TRK_COPY: return F2K_COPY;
    case TRK_LOAD: return F2K_LOAD;
    default: return F2K_NONE;
    }
}
/* (cut12) the target (backend id + 1) whose write-back was the last write of block b, 0 */
static uint32_t c12_hold_of(uint32_t b)
{
    int k, whole;
    uint32_t tgt, tag;
    tr_last_ex(b, &k, &whole, &tgt, &tag);
    return k == TRK_WB ? tag : 0u;
}
static void blk_write_gpu(gpu_renderer *r, uint32_t bp, uint32_t bw, int psm, GpuRect d, int texrep = 0)
{
    int bwk, bhk;
    if (d.x0 < 0) d.x0 = 0;
    if (d.y0 < 0) d.y0 = 0;
    if (d.x1 > 2048) d.x1 = 2048;
    if (d.y1 > 2048) d.y1 = 2048;
    if (d.x1 <= d.x0 || d.y1 <= d.y0) return;
    if (!blk_dims(psm, &bwk, &bhk)) bwk = bhk = 8;
    if (bw == 0) bw = 1;
    /* (docs/TEXTURES.md; texrep: 0 a target write-back, 1 a local copy done on the CPU copy too,
     * 2 a local copy from blocks it does not know) */
    if (nr_texrep_on() && texrep != 1) nr_texrep_gpu_write(bp, bw, psm, d.x0, d.y0, d.x1, d.y1, texrep == 2);
    for (int by = d.y0 / bhk; by <= (d.y1 - 1) / bhk; by++)
        for (int bx = d.x0 / bwk; bx <= (d.x1 - 1) / bwk; bx++) {
            uint32_t b = (gs_pixel_addr(psm, bp, bw, (uint32_t)(bx * bwk), (uint32_t)(by * bhk), NULL) >> 8) & 16383u;
            tx_gpu_block(b, tr_epoch_prev(b), tr_epoch(b), tx_planes(psm));   /* (apicut4; gsm stage C: the registry's epochs) */
        }
}

/* A texture reading pages tp is ordinary (the texture-filter enhancement applies) unless a
 * live render target spans pages of it that a GPU draw wrote since their last upload
 * (item 8, docs/BRINGUP.md): page overlap alone also caught character textures uploaded
 * into a pool slot after a short-lived target there had drawn (that old rule and its
 * $RG_NR_TEXRT switch are gone, emufinal tex r4).  why: the deciding target, if any. */
static int tex_pages_ordinary(const gpu_renderer *r, const Pages &tp, const Rt **why)
{
    if (why) *why = NULL;
    for (const Rt &t : r->rts) {
        if (t.parked || !t.pages.overlaps(tp)) continue;
        if (t.pages.and_(tp).overlaps(r->drawn)) {
            if (why) *why = &t;
            return 0;
        }
    }
    return 1;
}

/* (apicut3) who uses the local-memory image, for the texture-handle step (out/apicut/PLAN.md step 3;
 * tools/native/texmem_census.py reads the exit line): calls by consumer */
static struct {
    uint64_t rt_writeback, rt_load_rows, rt_load_stale, mem_read, mem_copy, mem_save, mem_load, texrep_read, target_read;
} g_lmc;
/* (tgt4) $RG_NR_TGTCENSUS=1 (tools/native/tgt_census.py reads the exit lines): per target (its place; the
 * name the registry gives it at RG_NR_TGT >= 1) and per game task: creates, draws, target switches, texture
 * reads of a target, own-target snapshots, write-backs to the local-memory image, loads from it */
struct TgtCount { uint64_t creates, drops, draws, sampled, snaps, wb, wb_px, loads, load_px; int w, h; };
struct TaskCount { uint64_t draws, prims, switches, sampled, snaps, wb, loads; std::map<uint64_t, uint64_t> tgt; };
static struct {
    int on = -1;
    uint64_t presents_described, presents_regs, switches, draws;
    uint32_t frame0 = 0, frame1 = 0;   /* EE frames seen (gpu_nr_filtlog_frame) */
    uint64_t last_key = ~0ull;
    const char *task = "(none)";
    int prof = -1;                      /* with $RG_GPU_PROFILE=4: GPU time per task (prof_tag keys GPT_N + 512 + index) */
    std::vector<std::string> prof_names;
    std::map<uint64_t, TgtCount> tgt;
    std::map<std::string, TaskCount> tasks;
} g_tgc;
static inline int tgc_on()
{
    if (g_tgc.on < 0) { const char *e = getenv("RG_NR_TGTCENSUS"); g_tgc.on = e && e[0] == '1'; }
    return g_tgc.on;
}
static inline uint64_t tgc_key(const Rt &t) { return ((uint64_t)(t.depth & 1) << 40) | ((uint64_t)t.bp << 16) | ((uint64_t)(t.bw & 0xFF) << 8) | (uint64_t)(t.psm & 0xFF); }
static inline TgtCount &tgc_t(const Rt &t) { TgtCount &c = g_tgc.tgt[tgc_key(t)]; if (t.w > c.w) c.w = t.w; if (t.h > c.h) c.h = t.h; return c; }
static inline TaskCount &tgc_task() { return g_tgc.tasks[g_tgc.task ? g_tgc.task : "(none)"]; }
/* the game task whose draws follow (nr_sfx.c per immediate batch; "(mesh)" for native mesh draws) */
/* (lane imovd) the immediate batch the following draws belong to, for the RG_NR_OVD census (GpuNrDraw.ovd_task /
 * ovd_cls): its game task and screen-effect class (nr_sfx.c); nr_imm.c ends the batch (task "(no batch)") */
static const char *g_ovd_task = "(no batch)";
static int g_ovd_cls = -1;
extern "C" void gpu_nr_tgt_task(const char *task) { g_tgc.task = task ? task : "(none)"; g_ovd_task = task ? task : "(untagged)"; g_ovd_cls = -1; }
extern "C" void gpu_nr_ovd_cls(int cls) { g_ovd_cls = cls; }
extern "C" void gpu_nr_ovd_batch_end(void) { g_ovd_task = "(no batch)"; g_ovd_cls = -1; }
static void tgc_prof(gpu_renderer *r)
{
    if (g_tgc.prof < 0) { const char *e = getenv("RG_GPU_PROFILE"); g_tgc.prof = e && e[0] == '4'; }
    if (!g_tgc.prof) return;
    const char *t = g_tgc.task ? g_tgc.task : "(none)";
    size_t i = 0;
    for (; i < g_tgc.prof_names.size(); i++) if (g_tgc.prof_names[i] == t) break;
    if (i == g_tgc.prof_names.size()) { if (i >= 256) return; g_tgc.prof_names.push_back(t); }
    r->be->prof_tag(GPT_N + 512 + (int)i);
}
static void tgc_print(const gpu_renderer *r, FILE *f)
{
    if (!tgc_on()) return;
    for (size_t i = 0; i < g_tgc.prof_names.size(); i++) {
        double ms = 0, n = 0;
        if (r->be && r->be->prof_get(GPT_N + 512 + (int)i, &ms, &n))
            fprintf(f, "  gpu task \"%s\" %.1f ms %.0f segments\n", g_tgc.prof_names[i].c_str(), ms, n);
    }
    fprintf(f, "native target census: frames %u, draws %llu, target switches %llu, presents described %llu / from registers %llu\n",
            g_tgc.frame1 - g_tgc.frame0 + 1, (unsigned long long)g_tgc.draws, (unsigned long long)g_tgc.switches, (unsigned long long)g_tgc.presents_described,
            (unsigned long long)g_tgc.presents_regs);
    for (const auto &e : g_tgc.tgt) {
        const TgtCount &c = e.second;
        const uint32_t bp = (uint32_t)(e.first >> 16) & 0xFFFFFF, bw = (uint32_t)(e.first >> 8) & 0xFF;
        const int psm = (int)(e.first & 0xFF), depth = (int)(e.first >> 40) & 1;
        nr_target id = 0;
        const nr_target_info *ti = nr_target_w_at(bp, bw, psm, depth, &id);
        fprintf(f, "  tgt %s bp %04X bw %u psm %02X %dx%d name %s creates %llu drops %llu draws %llu sampled %llu snapshots %llu "
                   "writebacks %llu (%llu px) loads %llu (%llu px)\n", depth ? "z" : "c", bp, bw, psm, c.w, c.h, ti ? ti->name : "-",
                (unsigned long long)c.creates, (unsigned long long)c.drops, (unsigned long long)c.draws, (unsigned long long)c.sampled,
                (unsigned long long)c.snaps, (unsigned long long)c.wb, (unsigned long long)c.wb_px, (unsigned long long)c.loads,
                (unsigned long long)c.load_px);
    }
    for (const auto &e : g_tgc.tasks) {
        const TaskCount &c = e.second;
        fprintf(f, "  task \"%s\" draws %llu prims %llu switches %llu sampled %llu snapshots %llu writebacks %llu loads %llu targets",
                e.first.c_str(), (unsigned long long)c.draws, (unsigned long long)c.prims, (unsigned long long)c.switches,
                (unsigned long long)c.sampled, (unsigned long long)c.snaps, (unsigned long long)c.wb, (unsigned long long)c.loads);
        for (const auto &t : c.tgt) fprintf(f, " %04X/%u/%02X:%llu", (uint32_t)(t.first >> 16) & 0xFFFFFF, (uint32_t)(t.first >> 8) & 0xFF,
                                            (uint32_t)(t.first & 0xFF), (unsigned long long)t.second);
        fprintf(f, "\n");
    }
}

static void hot_cpu_write(gpu_renderer *r, const Pages &p);
/* (tgt5) $RG_NR_TGT >= 3: device targets by target id (docs/NATIVE-RENDER.md "Targets by id (2026-11-15, tgt5)").
 * A draw names its colour target by the registry's id (bits 9-15 of the frame word the game's buffer binding
 * wrote: DrawEnvSetFrameFromDesc_144fe0; without one: the id last bound at the place, or the registry's by place).
 * The device object is the place (base, width, format); the id is its label.  Two work buffers of the scratch
 * area whose places differ and share pages are two objects: binding one PARKS the other (rt_bind) instead of
 * writing it to the image and dropping it, and binding a parked one again resumes it with its own pixels, no load
 * (the name table re-uses the area per pass: what another pass left there is not the buffer's content).
 * The image is written from a target when something reads those pages as memory (every reader's write-back loop
 * as before); dirty targets sharing pages go in the order of their last draws (rt_writeback).  Buffers outside
 * the scratch area, depth buffers and two formats of one place (views) keep the rules of the levels below. */
static struct { uint64_t parks, resumes, ordered, lru, anon, tagged, by_last, by_place, seq, partial, partial_rects, voided, stale_kept, flow_marks, ov_resume; uint32_t scratch0; uint8_t last[512 * 64]; } g_t3;
static inline void t3_init()
{
    static int on = -1;
    if (on < 0) {
        on = 1;
        /* the scratch area: the blocks after the scene's frame / display / depth set (GfxSetVideoMode_1451f0), where
         * the name table places every work buffer per pass ($RG_NR_TGT_SCRATCH=hex block address) */
        const char *e = getenv("RG_NR_TGT_SCRATCH");
        g_t3.scratch0 = e && *e ? (uint32_t)strtoul(e, NULL, 16) : 0x2A00u;
        /* pixels flow between buffers that share memory exactly as through the image: a draw makes the pages it
         * touches stale in the parked buffers that own them (reloaded when resumed).  (emufinal tex p07: the
         * $RG_NR_TGT_FLOW=0 alternative, measured not identical, deleted) */
    }
}
/* (tgt6) RG_NR_TGT >= 4 and the lane's switches / counters (docs/NATIVE-RENDER.md "Target operations (2026-11-15, tgt6)") */
static struct { uint64_t elide_drawn, wb_rects_merged, wb_rects_out, ops_shuf, ops_shuf_refused, ops_other, tex_live, tex_live_refused, tex_live_copies, ver; } g_t6;
/* (tgt6) at level >= 4 meshes sample a live work buffer through a copy at the internal resolution.
 * (tgt7) on (the view-vs-image self-check $RG_NR_TGT_MESHTEX=2 is deleted, emurt tex): the x1
 * difference tgt6 left (64.8 dB on boot:save2) was the sampler -- the decoded copy of these buffers counts as an
 * ordinary texture and takes the anisotropic sampler, the view took the bilinear one (nr_draw_resolved, dir_why 6) */
static int t3_resolve(int tag, uint32_t bp, uint32_t bw, int psm, int depth)
{
    const uint32_t k = ((bp >> 5) & 511u) * 64u + (bw & 63u);
    if (tag) { if (!depth) g_t3.last[k] = (uint8_t)tag; g_t3.tagged++; return tag; }
    if (!depth && g_t3.last[k]) { g_t3.by_last++; return g_t3.last[k]; }
    nr_target id = 0;
    nr_target_w_at(bp, bw, psm, depth, &id);
    if (id) g_t3.by_place++; else g_t3.anon++;
    return (int)id;
}
static void rt_writeback(gpu_renderer *r, Rt &t);
/* (tgt5) t holds pixels newer than the image in pages p.  Level >= 3: by the pages its draws touched (a texture
 * uploaded into, or read from, the unused rows of a live work buffer no longer writes the buffer back); below:
 * by the pages it owns, as before */
static inline int rt_dirty_in(const Rt &t, const Pages &p)
{
    return t.has_dirty && t.dirty_pages.overlaps(p);
}
/* (tgt5 census) why targets are written to the image: write-backs made (dirty targets) by the caller's reason */
enum { WBC_EVICT = 0, WBC_LOAD, WBC_ORDER, WBC_DROP, WBC_HOT, WBC_UPLOAD, WBC_CLUT, WBC_READ, WBC_COPY, WBC_ALL, WBC_DISPLAY, WBC_TEX, WBC_SHARED, WBC_N };
static uint64_t g_wbc[WBC_N], g_wbc_parked[WBC_N];
static std::map<std::string, uint64_t> g_wbtex;
static int g_wbc_cur;
struct WbCause { int prev; explicit WbCause(int c) : prev(g_wbc_cur) { g_wbc_cur = c; } ~WbCause() { g_wbc_cur = prev; } };
/* (tgt5) the image is about to be read in pages p for target t (a load): other targets dirty there go first */
static void t3_flush_others(gpu_renderer *r, const Rt *t, const Pages &p)
{
    WbCause wc(WBC_LOAD);
    for (Rt &x : r->rts)
        if (&x != t && rt_dirty_in(x, p)) rt_writeback(r, x);
}
/* ---- (gsm stage B) the store: the registry's GPU side is the backend's store buffer (nr_texreg.h) ---- */
static int st_grow(void *u, uint32_t cap) { return ((GpuBackend *)u)->store_grow(cap) ? 1 : 0; }
static void st_put(void *u, const uint32_t *runs, uint32_t n, const uint8_t *blob, uint32_t nb) { ((GpuBackend *)u)->store_put(runs, n, blob, nb); }
static void st_compose(void *u, uint32_t b, uint32_t off) { ((GpuBackend *)u)->store_compose(b, off); }
static int st_get(void *u, uint32_t off, uint32_t len, uint8_t *out) { return ((GpuBackend *)u)->store_get(off, len, out) ? 1 : 0; }
static void st_pre(void *) { tr_flush(); }
static void st_attach(gpu_renderer *r)
{
    tr_gpu g = {};
    g.user = r->be; g.grow = st_grow; g.put = st_put; g.compose = st_compose; g.get = st_get;
    tr_attach(&g);
    r->be->store_pre = st_pre;
    r->be->store_runs_dirty = tr_runs_dirty;   /* (perf lane) */
    r->be->store_rd = GpuBackend::SR_LOAD | GpuBackend::SR_DECODE | GpuBackend::SR_PAL | GpuBackend::SR_HOST | GpuBackend::SR_DISP;
}
/* a target write-back: the store's writer, its rows made on the GPU (CS_store_wb_*) */
struct TrProf { int ph; uint64_t t0; explicit TrProf(int p) : ph(p), t0(tr_prof_on ? tr_prof_now() : 0) {} ~TrProf() { if (tr_prof_on) tr_prof_add(ph, t0, 1); } };
static void dev_writeback(gpu_renderer *r, const Rt &t, const GpuRect &c, uint32_t tag)
{
    TrProf tp_(TRP_WB);
    /* (perf lane, REPORT.md source B) a flush only when the write-back's shader reads stored words that are not on the
     * GPU yet: CS_store_wb_depth reads the rect's old values (bits a float depth cannot hold stay), CS_store_wb_color
     * reads nothing of the store.  The rows go into a new allocation (tr_rows_begin), which no pending put can target
     * (a range freed since the last flush is reused only after the next one, h_release).  A flush before every
     * write-back was most of the flushes (town 11,805 of 14,577: one CS_store_scatter + barrier each on Vulkan, one
     * Map + unbind on D3D11) */
    /* A depth write-back over rows of the previous one only (each frame's depth target written back again) reads them
     * straight from those rows (tr_rows_prev, CS_store_wb_depth's U[3]): one load per pixel instead of the table walk
     * (st_word), and no flush for their unsent table entries */
    uint32_t prev[4] = { 0, 0, 0, 0 };
    if (tr_flush_due()) tr_flush();
    if ((t.depth || (t.psm & 0x30) == 0x30) && !tr_rows_prev(t.psm, t.bp, t.bw, c.x0, c.y0, c.x1, c.y1, prev) &&
        tr_rect_dirty(t.psm, t.bp, t.bw, c.x0, c.y0, c.x1, c.y1))
        tr_flush();
    uint32_t off;
    const uint32_t wi = tr_rows_begin(TRK_WB, t.psm, t.bp, t.bw, c.x0, c.y0, c.x1, c.y1, t.f2uid, &off, tag);
    if (wi == 0xFFFFFFFFu) return;
    { TrProf tb_(TRP_WB_BE); r->be->store_wb(t.id, t.bp, t.bw, t.psm, c, off, prev[0] ? prev : NULL); }
    tr_rows_end(wi);
}
/* a local->local copy as the store's writer: the source read through the store into the copy's rows */
static void dev_copy_store(gpu_renderer *r, const uint32_t u[3][4])
{
    TrProf tp_(TRP_COPY);
    tr_flush();
    uint32_t off;
    const int dx = (int)u[2][2], dy = (int)u[2][3];
    const uint32_t wi = tr_rows_begin(TRK_COPY, (int)u[2][1], u[1][3], u[2][0], dx, dy, dx + (int)u[1][1], dy + (int)u[1][2], 0, &off);
    if (wi == 0xFFFFFFFFu) return;
    r->be->store_copy(u, off);
    tr_rows_end(wi);
}
/* (gsm stage B, dev only: $RG_GSM_F2CHECK=N, every Nth f2-composed load at scale 1) stage A's open point: a load the
 * holder map composed (f2_compose) checked texel by texel against what GS memory holds there -- the store's words,
 * with the pixels of other colour targets dirty over the same words on top (their own pixels, not written back yet:
 * stage A's shadow could only skip those pages).  Exit line "gsm f2 check" */
static uint32_t to_stored_rgba(int psm, uint32_t c)   /* gs_common.hlsli to_stored */
{
    const uint32_t r = c & 255u, g = (c >> 8) & 255u, b = (c >> 16) & 255u, a = c >> 24;
    if (psm_is16(psm)) return ((r >> 3) & 31u) | (((g >> 3) & 31u) << 5) | (((b >> 3) & 31u) << 10) | ((a >> 7) << 15);
    return (psm == GS_PSMCT24 || psm == GS_PSMZ24) ? (c & 0xFFFFFFu) : c;
}
static struct { uint64_t calls, checked, px, top, top_amb, bad, bad_top, bad_calls; std::string ex; } g_f2c;
static void f2_check(gpu_renderer *r, const Rt &t, const GpuRect &rc)
{
    static int every = -1;
    if (every < 0) { const char *e = getenv("RG_GSM_F2CHECK"); every = e && atoi(e) > 0 ? atoi(e) : 0; }
    if (!every || t.depth || r->scale != 1) return;
    if ((g_f2c.calls++) % (uint64_t)every) return;
    GpuRect d = rc;
    if (d.x1 > t.w) d.x1 = t.w;
    if (d.y1 > t.h) d.y1 = t.h;
    const int w = d.x1 - d.x0, h = d.y1 - d.y0;
    if (w <= 0 || h <= 0) return;
    static std::vector<uint32_t> px, vals, xp;
    px.resize((size_t)w * (size_t)h);
    if (r->be->rt_read(t.id, d, px.data()) != 0) return;
    g_f2c.checked++;
    /* the store's words of the pages read */
    const Pages pg = pages_of(t.bp, t.bw, t.psm, d.x0, d.y0, d.x1, d.y1);
    static std::vector<uint32_t> words;
    static int16_t off[512];
    words.clear();
    for (uint32_t p = 0; p < 512; p++) {
        off[p] = -1;
        if (!pg.get(p)) continue;
        off[p] = (int16_t)(words.size() / 2048u);
        words.resize(words.size() + 2048u);
        if (!r->be->store_read(p * 2048u, 2048u, &words[words.size() - 2048u])) return;
    }
    struct F { static const uint32_t *fetch(void *u, uint32_t b) { const uint32_t *wd = (const uint32_t *)u; const int o = off[(b >> 5) & 511u];
                                                                    return o < 0 ? NULL : wd + (size_t)o * 2048u + (b & 31u) * 64u; } };
    vals.resize(px.size());
    nr_tc_view(t.psm, t.bp, t.bw ? t.bw : 1, d.x0, d.y0, w, h, F::fetch, words.data(), vals.data());
    /* the dirty colour targets' own pixels over those words: word -> (value bits, mask, how many targets) */
    std::unordered_map<uint32_t, std::pair<std::pair<uint32_t, uint32_t>, int>> top;
    for (const Rt &x : r->rts) {
        if (&x == &t || x.depth || !x.has_dirty || !x.dirty_pages.overlaps(pg)) continue;
        GpuRect xd = x.dirty;
        if (xd.x1 > x.w) xd.x1 = x.w;
        if (xd.y1 > x.h) xd.y1 = x.h;
        const int xw = xd.x1 - xd.x0, xh = xd.y1 - xd.y0;
        if (xw <= 0 || xh <= 0) continue;
        xp.resize((size_t)xw * (size_t)xh);
        if (r->be->rt_read(x.id, xd, xp.data()) != 0) continue;
        for (int yy = 0; yy < xh; yy++)
            for (int xx = 0; xx < xw; xx++) {
                const uint32_t ax = (uint32_t)(xd.x0 + xx), ay = (uint32_t)(xd.y0 + yy);
                if (!x.dirty_pages.get((nr_tc_addr(x.psm, x.bp, x.bw, ax, ay, NULL) >> 13) & 511u)) continue;
                uint32_t wd, m, sh;
                nr_tc_word(x.psm, x.bp, x.bw ? x.bw : 1, ax, ay, &wd, &m, &sh);
                const uint32_t c = xp[(size_t)yy * (size_t)xw + (size_t)xx];
                const uint32_t v = to_stored_rgba(x.psm, c);
                auto &e = top[wd];
                e.first.first = (e.first.first & ~(m << sh)) | ((v << sh) & (m << sh));
                e.first.second |= m << sh;
                e.second++;
            }
    }
    const uint32_t cm = (t.psm == GS_PSMCT24) ? 0x00FFFFFFu : psm_is16(t.psm) ? 0x80F8F8F8u : 0xFFFFFFFFu;
    uint64_t nb = 0;
    for (int yy = 0; yy < h; yy++)
        for (int xx = 0; xx < w; xx++) {
            const size_t i = (size_t)yy * (size_t)w + (size_t)xx;
            uint32_t exp = vals[i];
            int istop = 0;
            if (!top.empty()) {
                uint32_t wd, m, sh;
                nr_tc_word(t.psm, t.bp, t.bw ? t.bw : 1, (uint32_t)(d.x0 + xx), (uint32_t)(d.y0 + yy), &wd, &m, &sh);
                auto it = top.find(wd);
                if (it != top.end() && (it->second.first.second & (m << sh))) {
                    const uint32_t base = (exp & m) << sh;
                    exp = (((base & ~it->second.first.second) | (it->second.first.first & it->second.first.second)) >> sh) & m;
                    istop = 1 + (it->second.second > 1);
                }
            }
            g_f2c.px++;
            if (istop) { g_f2c.top++; if (istop == 2) g_f2c.top_amb++; }
            if ((px[i] ^ nr_tc_stored_to_rgba(t.psm, exp)) & cm) {
                nb++;
                if (istop) g_f2c.bad_top++; else g_f2c.bad++;
                if (g_f2c.ex.empty()) {
                    char e[256];
                    snprintf(e, sizeof e, "target psm %d bp %u bw %u (%d,%d) got %08x expected %08x (%s)", t.psm, t.bp, t.bw, d.x0 + xx,
                             d.y0 + yy, px[i], nr_tc_stored_to_rgba(t.psm, exp), istop ? "dirty target's pixel" : "store");
                    g_f2c.ex = e;
                }
            }
        }
    if (nb) g_f2c.bad_calls++;
}
static void f2_check_print(FILE *f)
{
    if (!g_f2c.checked || !f) return;
    fprintf(f, "gsm f2 check: loads %llu checked %llu with mismatches %llu; texels %llu, under dirty targets %llu (several %llu); "
               "mismatched: store %llu, dirty targets' pixels %llu%s%s\n",
            (unsigned long long)g_f2c.calls, (unsigned long long)g_f2c.checked, (unsigned long long)g_f2c.bad_calls,
            (unsigned long long)g_f2c.px, (unsigned long long)g_f2c.top, (unsigned long long)g_f2c.top_amb, (unsigned long long)g_f2c.bad,
            (unsigned long long)g_f2c.bad_top, g_f2c.ex.empty() ? "" : "; first: ", g_f2c.ex.c_str());
}
static void rt_writeback(gpu_renderer *r, Rt &t)
{
    g_lmc.rt_writeback++;
    t.crov_sticky = 0;   /* (RG_NR_STICKY: until a non-draw operation reads the target) */
    if (!t.has_dirty) return;
    GpuRect d = t.dirty;
    if (d.x1 > t.w) d.x1 = t.w;
    if (d.y1 > t.h) d.y1 = t.h;
    if (d.x1 > d.x0 && d.y1 > d.y0) {
        /* (tgt5) targets drawn earlier that are dirty in the same pages go to the image first */
        const Pages dp = t.dirty_pages;
        for (Rt &x : r->rts)
            if (&x != &t && x.has_dirty && x.seq < t.seq && x.dirty_pages.overlaps(dp)) { WbCause wc(WBC_ORDER); g_t3.ordered++; rt_writeback(r, x); }
        /* ... and only the pages its draws touched are written: the rest of the box is not this target's to
         * write (another buffer's pixels, a texture uploaded there).  Runs of touched pages along a page row. */
        Pages box = pages_of(t.bp, t.bw, t.psm, d.x0, d.y0, d.x1, d.y1);
        Pages untouched = box;
        untouched.sub(t.dirty_pages);
        if (untouched.any() && !(t.bp & 31)) {
            int pw, ph;
            uint32_t bwp;
            page_geom(t.psm, t.bw, &pw, &ph, &bwp);
            int n = 0;
            /* (tgt6) the runs first, in page order (rows ascending); a run with the columns of the rectangle the row
             * above ended with extends it: the same pixels in fewer backend calls */
            GpuRect rs[512];
            int nr = 0, nruns = 0;
            for (uint32_t pg = 0; pg < 512 && bwp; pg++) {
                if (!box.get(pg) || !t.dirty_pages.get(pg)) continue;
                const uint32_t k = (pg - (t.bp >> 5)) & 511u;
                const int cy = (int)(k / bwp) * ph;
                uint32_t e = pg + 1;   /* (the run: next pages of the same page row, touched) */
                while (e < 512 && ((e - (t.bp >> 5)) & 511u) / bwp == k / bwp && box.get(e) && t.dirty_pages.get(e)) e++;
                GpuRect c = { (int)(k % bwp) * pw, cy, (int)(k % bwp) * pw + (int)(e - pg) * pw, cy + ph };
                if (c.x0 < d.x0) c.x0 = d.x0;
                if (c.y0 < d.y0) c.y0 = d.y0;
                if (c.x1 > d.x1) c.x1 = d.x1;
                if (c.y1 > d.y1) c.y1 = d.y1;
                pg = e - 1;
                if (c.x1 <= c.x0 || c.y1 <= c.y0) continue;
                nruns++;
                int m = -1;   /* (tgt6) runs with the same columns in consecutive page rows: one rectangle (D3D11: cost per call) */
                for (int i = nr - 1; i >= 0; i--)   /* (page order wraps at 512: rows may come out of order then, no merge) */
                        if (rs[i].y1 == c.y0 && rs[i].x0 == c.x0 && rs[i].x1 == c.x1) { m = i; break; }
                if (m >= 0) { rs[m].y1 = c.y1; g_t6.wb_rects_merged++; }
                else if (nr < 512) rs[nr++] = c;
            }
            for (int i = 0; i < nr; i++) {
                const GpuRect &c = rs[i];
                dev_writeback(r, t, c, g_c12_hold_on ? (uint32_t)t.id + 1u : 0u);   /* (cut12: the holder census's tag) */
                fimt_add(0, t.psm, c);   /* (fimage) */
                blk_write_gpu(r, t.bp, t.bw, t.psm, c);
                n++;
            }
            g_t6.wb_rects_out += (uint64_t)n;
            (void)nruns;
            g_t3.partial++;
            g_t3.partial_rects += (uint64_t)n;
            r->stats.rt_writebacks++;
            g_wbc[g_wbc_cur]++;
            if (t.parked) g_wbc_parked[g_wbc_cur]++;
            if (tgc_on()) { TgtCount &c = tgc_t(t); c.wb++; c.wb_px += (uint64_t)(d.x1 - d.x0) * (uint64_t)(d.y1 - d.y0); tgc_task().wb++; }
            t.has_dirty = 0;
            t.dirty_pages.clear();
            fim_clear(t);   /* (fimage) */
            return;
        }
    }
    if (d.x1 > d.x0 && d.y1 > d.y0) {
        dev_writeback(r, t, d, g_c12_hold_on ? (uint32_t)t.id + 1u : 0u);   /* (cut12: the holder census's tag) */
        fimt_add(0, t.psm, d);   /* (fimage) */
        blk_write_gpu(r, t.bp, t.bw, t.psm, d);
        r->stats.rt_writebacks++;
        g_wbc[g_wbc_cur]++;
        if (t.parked) g_wbc_parked[g_wbc_cur]++;
        if (tgc_on()) { TgtCount &c = tgc_t(t); c.wb++; c.wb_px += (uint64_t)(d.x1 - d.x0) * (uint64_t)(d.y1 - d.y0); tgc_task().wb++; }
    }
    t.has_dirty = 0;
    t.dirty_pages.clear();
    fim_clear(t);   /* (fimage) */
}

static void rt_load_rows(gpu_renderer *r, Rt &t, int y0, int y1)
{
    g_lmc.rt_load_rows++;
    if (y1 <= y0) return;
    GpuRect rc = { 0, y0, t.w, y1 };
    if (f2_compose(r, t, rc)) { f2_check(r, t, rc); r->stats.rt_loads++; return; }   /* (fimage2) planned from the holder map */
    if (c12_try(r, t, rc)) { r->stats.rt_loads++; return; }   /* (cut12) from the holders: nothing written to the image */
    if (fim_overlay(r, t, rc)) { r->stats.rt_loads++; return; }   /* (fimage) the image, the dirty targets over it */
    t3_flush_others(r, &t, pages_of(t.bp, t.bw, t.psm, 0, y0, t.w, y1));   /* (tgt5) */
    if (!c10_load(r, t, rc)) {   /* (cut10) from the owners, not the image */
    r->be->rt_load(t.id, t.bp, t.bw, t.psm, rc);
    fimt_add(1, t.psm, rc);   /* (fimage) */
    }
    r->stats.rt_loads++;
    if (tgc_on()) { TgtCount &c = tgc_t(t); c.loads++; c.load_px += (uint64_t)t.w * (uint64_t)(y1 - y0); tgc_task().loads++; }
}

static void rt_drop(gpu_renderer *r, size_t i)
{
    if (r->rt_log) {
        const Rt &t = r->rts[i];
        fprintf(r->rt_log, "X %d bp %u bw %u psm %02x h %d dirty %d\n", t.depth, t.bp, t.bw, t.psm, t.h, t.has_dirty);
    }
    { WbCause wc(WBC_DROP); rt_writeback(r, r->rts[i]); }
    if (tgc_on()) tgc_t(r->rts[i]).drops++;
    r->be->rt_destroy(r->rts[i].id);
    r->rts.erase(r->rts.begin() + (long)i);
    r->stats.rt_drops++;
}







static char g_be_notice[160];   /* (rt4) a backend fallback the player should see (gpu_nr_backend_notice) */
extern "C" void gpu_nr_filtlog_frame(uint32_t frame) { g_filt_frame = frame; }
struct ShCount { uint64_t n = 0; uint32_t first = 0, last = 0; };
static std::map<std::string, ShCount> g_shcount;   /* (rt5) $RG_NR_SHCOUNT=1 */
static void clut_resolve(gpu_renderer *r);

/* the mirror is written (a transfer, a copy): early copies of those pages are void */
static void hot_cpu_write(gpu_renderer *r, const Pages &p)
{
    for (HotRead &h : r->hot)
        if (h.used && h.pages.overlaps(p)) h.state = 0;
}



/* ====================================================== render targets */
static int page_h(int psm) { return psm_is16(psm) ? 64 : 32; }

/* o holds the same pixels as a target (depth, bp, psm) would in the pages they share, page
 * for page: same kind and format, page-aligned bases (any widths); its stale pages are not
 * copied */
static int rt_page_compatible(const gpu_renderer *r, const Rt &o, int depth, uint32_t bp, int psm)
{
    (void)r;
    return o.depth == depth && o.psm == psm && o.h > 0 && (o.bp & 31) == 0 &&
           (bp & 31) == 0 && (psm == GS_PSMCT32 || psm == GS_PSMCT24 || psm_is16(psm) || psm == GS_PSMZ32 ||
                              psm == GS_PSMZ24);
}

/* t holds current texels in pages rp: not stale there (a CPU write into another page of a
 * stale target leaves these as drawn; item 8: the game uploads textures into the top rows
 * of the view it composites characters from, and the next composite pass read the 1x mirror) */
static int rt_current_in(const gpu_renderer *r, const Rt &t, const Pages &rp)
{
    (void)r;
    if (!t.stale) return 1;
    return !t.stale_pages.overlaps(rp);
}

/* the pixel origin of page pg in target t (pg inside t's pages) */
static void rt_page_xy(const Rt &t, uint32_t pg, int *x, int *y)
{
    int pw, ph;
    uint32_t bwp;
    page_geom(t.psm, t.bw, &pw, &ph, &bwp);
    if (bwp == 0) bwp = 1;
    uint32_t i = (pg - t.bp / 32u) & 511u;   /* (local memory wraps) */
    *x = (int)(i % bwp) * pw;
    *y = (int)(i / bwp) * ph;
}

/* t is stale: load its stale pages among rows [0, h) from the mirror (runs of pages in a
 * row as one load).  0: not page-aligned, the caller loads every row. */
static int rt_load_page_set(gpu_renderer *r, Rt &t, int h, const Pages &sp);
static int rt_load_stale_pages(gpu_renderer *r, Rt &t, int h)
{
    g_lmc.rt_load_stale++;
    if (t.bp & 31) return 0;
    Pages sp = pages_of(t.bp, t.bw, t.psm, 0, 0, t.w, h).and_(t.stale_pages);
    if (!c12_comp()) t3_flush_others(r, &t, sp);   /* (tgt5); (cut12) composing: per rectangle in rt_load_page_set */
    return rt_load_page_set(r, t, h, sp);
}
/* (cut10: split from rt_load_stale_pages) pages sp of t among rows [0, h), runs of pages in a row as one load */
static int rt_load_page_set(gpu_renderer *r, Rt &t, int h, const Pages &sp)
{
    int pw, ph;
    uint32_t bwp;
    page_geom(t.psm, t.bw, &pw, &ph, &bwp);
    int n = 0;
    for (uint32_t pg = 0; pg < 512; pg++) {
        if (!sp.get(pg)) continue;
        int x, y;
        rt_page_xy(t, pg, &x, &y);
        uint32_t e = pg + 1;
        while (e < 512 && sp.get(e)) {
            int x2, y2;
            rt_page_xy(t, e, &x2, &y2);
            if (y2 != y || x2 != x + (int)(e - pg) * pw) break;
            e++;
        }
        int x1 = x + (int)(e - pg) * pw, y1 = y + ph;
        if (x1 > t.w) x1 = t.w;
        if (y1 > h) y1 = h;
        if (x1 > x && y1 > y) {
            GpuRect rc = { x, y, x1, y1 };
            if (f2_compose(r, t, rc)) { f2_check(r, t, rc); r->stats.rt_loads++; n += (int)(e - pg); pg = e - 1; continue; }   /* (fimage2) */
            if (c12_try(r, t, rc)) { r->stats.rt_loads++; n += (int)(e - pg); pg = e - 1; continue; }   /* (cut12) from the holders */
            if (fim_overlay(r, t, rc)) { r->stats.rt_loads++; n += (int)(e - pg); pg = e - 1; continue; }   /* (fimage) */
            if (c12_comp()) t3_flush_others(r, &t, pages_of(t.bp, t.bw, t.psm, x, y, x1, y1));   /* (cut12) the image path: others first */
            if (!c10_load(r, t, rc)) {   /* (cut10) from the owners, not the image */
            r->be->rt_load(t.id, t.bp, t.bw, t.psm, rc);
            fimt_add(1, t.psm, rc);   /* (fimage) */
            }
            r->stats.rt_loads++;
            n += (int)(e - pg);
        }
        pg = e - 1;
    }
    FILE *lf = r->filt_log ? r->filt_log : r->rt_log;
    if (lf) fprintf(lf, "L bp %u bw %u psm %02x stale pages %d\n", t.bp, t.bw, t.psm, n);
    return 1;
}

/* rows [y0, y1) of t were just loaded from the mirror: the pages src (written back, about
 * to be destroyed) also holds are copied from it at the internal resolution; runs of pages
 * consecutive in both targets go as one copy */
static void rt_copy_pages(gpu_renderer *r, Rt &t, const Rt &src, int y0, int y1)
{
    int pw, ph;
    uint32_t bwp;
    page_geom(t.psm, t.bw, &pw, &ph, &bwp);
    Pages tp = pages_of(t.bp, t.bw, t.psm, 0, y0, t.w, y1);
    Pages sp = pages_of(src.bp, src.bw, src.psm, 0, 0, src.w, src.h);
    Pages both = tp.and_(sp);
    both.sub(src.stale_pages);   /* (the mirror is newer there) */
    both.sub(src.lazy);          /* (cut10: not loaded; the mirror holds them) */
    if (!both.any()) return;
    int n = 0;
    for (uint32_t pg = 0; pg < 512; pg++) {
        if (!both.get(pg)) continue;
        int tx, ty, sx, sy;
        rt_page_xy(t, pg, &tx, &ty);
        rt_page_xy(src, pg, &sx, &sy);
        /* extend along a row while the next page follows in both */
        uint32_t e = pg + 1;
        while (e < 512 && both.get(e)) {
            int tx2, ty2, sx2, sy2;
            rt_page_xy(t, e, &tx2, &ty2);
            rt_page_xy(src, e, &sx2, &sy2);
            int k = (int)(e - pg);
            if (ty2 != ty || sy2 != sy || tx2 != tx + k * pw || sx2 != sx + k * pw) break;
            e++;
        }
        int wpx = (int)(e - pg) * pw;
        if (ty < y0 || ty + ph > y1 || sy + ph > src.h || tx + wpx > t.w || sx + wpx > src.w) {
            pg = e - 1;
            continue;   /* (a page not wholly inside both: keep the mirror's copy) */
        }
        GpuRect sr = { sx, sy, sx + wpx, sy + ph };
        if (r->be->rt_copy(t.id, tx, ty, src.id, sr)) n += (int)(e - pg);
        pg = e - 1;
    }
    FILE *lf = r->filt_log ? r->filt_log : r->rt_log;
    if (lf && n)
        fprintf(lf, "C bp %u bw %u -> bp %u bw %u psm %02x pages %d\n", src.bp, src.bw, t.bp, t.bw, t.psm, n);
}

/* format-changing views at the internal resolution (checkpoint 12; reint_view): $RG_NR_REINT=
 *   0  off (checkpoint 11: a target bound over another format's is loaded from the 1x mirror,
 *      immediates read at most 2 texels past a target directly),
 *   1  (default) a target bound over a live target of another format is filled from it at the
 *      internal resolution (rt_bind), and immediates read up to 4 texels past a target directly,
 *   2  also: an immediate that reads a live target as another format samples a reinterpreted
 *      copy at the internal resolution (measured on the ch07_rosa battle at x3: the CT16 dust
 *      effect at the characters' feet turns blockier than through the 1x mirror; off) */
static struct { uint64_t views, binds, margin, refused; int last_src; } g_reint;
static int reint_level()
{
    static int lv = -1;
    if (lv < 0) { const char *e = getenv("RG_NR_REINT"); lv = e && *e ? atoi(e) : 1; }
    return lv;
}
static int reint_on() { return reint_level() >= 1; }
static int reint_fmt(int psm) { return psm == GS_PSMCT32 || psm == GS_PSMCT24 || psm == GS_PSMCT16 || psm == GS_PSMCT16S; }

/* Rows a target with h owned rows is allocated with (docs/NATIVE-RENDER.md "Target rows"): the
 * next power of two above h (at least one row past the owned ones, as the 1024 / 2048 rows always
 * had: bilinear and clamped reads at the bottom edge see the same zero rows), at most h_vp.  Powers
 * of two keep the sampling scale of a target read directly ((1 << th) / rows) exact.  The game's
 * frame targets own 448 rows (512 allocated, was 1024), work targets 64-384: every clear, clone,
 * copy and snapshot of a whole target shrinks with it.  $RG_NR_RTROWS=0: 1024 / 2048 (before). */
static int rt_alloc_rows(int h, int h_vp)
{
    static int on = -1;
    if (on < 0) { const char *e = getenv("RG_NR_RTROWS"); on = !(e && e[0] == '0'); }
    if (!on) return h_vp;
    int a = 64;
    while (a < h + 1) a <<= 1;
    return a < h_vp ? a : h_vp;
}

/* Find or create the target (bp,bw,psm), owning at least rows [0, need_h).
 * Other targets overlapping its pages are written back and dropped
 * (`keep` = the partner bound in the same draw). */
static Rt *rt_bind(gpu_renderer *r, int depth, uint32_t bp, uint32_t bw, int psm,
                   int need_h, int keep_id, int nid = 0)
{
    t3_init();
    if (bw == 0) bw = 1;
    int ph = page_h(psm);
    if (need_h < 1) need_h = 1;
    if (need_h > 2048) need_h = 2048;
    int want_h = (need_h + ph - 1) / ph * ph;
    if (want_h > 2048) want_h = 2048;
    Rt *t = NULL;
    int created = 0;
    for (Rt &x : r->rts)
        if (x.depth == depth && x.bp == bp && x.bw == bw && x.psm == psm) { t = &x; break; }
    if (t && nid) t->nid = nid;   /* (tgt5: the name is a label; the object is the place) */
    int old_h = t ? t->h : 0;
    int new_h = t && t->h > want_h ? t->h : want_h;
    Pages np = pages_of(bp, bw, psm, 0, 0, (int)bw * 64, new_h);
    /* evict overlapping others.  One holding the same format page for page (another
     * view of the same memory: the game draws through page-offset FBPs and small work
     * targets inside its frame buffer) is written back but kept until this target is
     * loaded, then its pages are copied in at the internal resolution (rt_copy_pages):
     * through the 1x mirror alone everything drawn so far lost its upscaled detail
     * (item 8, docs/BRINGUP.md: low-res model parts) */
    Rt srcs[4], rsrcs[4];
    int nsrc = 0, nrsrc = 0;
    for (size_t i = 0; i < r->rts.size();) {
        Rt &o = r->rts[i];
        if (&o != t && o.id != keep_id && o.pages.overlaps(np)) {
            if (!depth && !o.depth && (o.bp != bp || o.bw != bw) && bp >= g_t3.scratch0 && o.bp >= g_t3.scratch0) {
                /* (tgt5) another work buffer of the scratch area: parked with its pixels, nothing written */
                if (!o.parked) {
                    o.parked = 1;
                    g_t3.parks++;
                    if (r->rt_log) fprintf(r->rt_log, "P %d bp %u bw %u psm %02x h %d dirty %d id %d (parked by id %d)\n", o.depth, o.bp, o.bw, o.psm, o.h, o.has_dirty, o.nid, nid);
                }
                i++;
                continue;
            }
            int tid = t ? t->id : -1;
            if (o.lazy.any() && !o.parked) {   /* (cut10) about to be read as an object (page copy, reinterpretation) or dropped */
                rt_settle_all(r, o);
                if (tid >= 0) { t = NULL; for (Rt &x : r->rts) if (x.id == tid) { t = &x; break; } }
            }
            if (o.parked && !(!depth && !o.depth && o.bp == bp && o.bw == bw)) {
                /* (tgt5) a parked target under one that is not a view of its place: the image is the truth there */
                rt_drop(r, i);
                if (tid >= 0) {
                    t = NULL;
                    for (Rt &x : r->rts) if (x.id == tid) { t = &x; break; }
                }
                continue;
            }
            if (nsrc < 4 && rt_page_compatible(r, o, depth, bp, psm)) {
                if (r->rt_log)
                    fprintf(r->rt_log, "X %d bp %u bw %u psm %02x h %d dirty %d (pages kept)\n", o.depth, o.bp, o.bw, o.psm,
                            o.h, o.has_dirty);
                rt_writeback(r, o);
                srcs[nsrc++] = o;
                r->rts.erase(r->rts.begin() + (long)i);
                r->stats.rt_drops++;
            } else if (reint_on() && nrsrc < 4 && !depth && !o.depth && !o.stale && o.psm != psm && reint_fmt(o.psm) &&
                       reint_fmt(psm) && !(o.bp & 31) && !(bp & 31)) {
                /* a colour target of another format over these pages (the CT16 trick): written
                 * back, kept until this one is loaded, then reinterpreted into it at the
                 * internal resolution */
                if (r->rt_log)
                    fprintf(r->rt_log, "X %d bp %u bw %u psm %02x h %d dirty %d (reinterpreted)\n", o.depth, o.bp, o.bw, o.psm,
                            o.h, o.has_dirty);
                rt_writeback(r, o);
                rsrcs[nrsrc++] = o;
                r->rts.erase(r->rts.begin() + (long)i);
                r->stats.rt_drops++;
            } else {
                rt_drop(r, i);
            }
            if (tid >= 0) {
                t = NULL;
                for (Rt &x : r->rts) if (x.id == tid) { t = &x; break; }
            }
            continue;
        }
        i++;
    }
    if (t && t->parked) {   /* (tgt5) its id is bound again: the same object, its own pixels */
        t->parked = 0;
        g_t3.resumes++;
        if (r->rt_log) fprintf(r->rt_log, "U %d bp %u bw %u psm %02x h %d id %d\n", depth, bp, bw, psm, t->h, nid);
    }
    if (!t) {
        /* (tgt5) parked targets not bound for 600 EE frames go (written to the image if dirty) */
        const uint32_t fr = (uint32_t)g_filt_frame;
        for (size_t i = 0; i < r->rts.size();) {
            if (r->rts[i].parked && r->rts[i].id != keep_id && fr > r->rts[i].last_frame + 600u) { g_t3.lru++; rt_drop(r, i); continue; }
            i++;
        }
    }
    if (t) t->last_frame = (uint32_t)g_filt_frame;
    if (!t) {
        Rt n;
        memset(&n, 0, sizeof n);
        n.nid = nid;
        n.f2uid = ++g_f2_uid;   /* (fimage2) */
        n.last_frame = (uint32_t)g_filt_frame;
        n.depth = depth; n.bp = bp; n.bw = bw; n.psm = psm;
        n.w = (int)bw * 64;
        n.h = 0;
        n.h_vp = new_h <= 1024 ? 1024 : 2048;
        n.h_alloc = rt_alloc_rows(new_h, n.h_vp);
        n.id = r->be->rt_create(depth, n.w, n.h_alloc);
        if (n.id < 0) return NULL;
        r->rts.push_back(n);
        t = &r->rts.back();
        r->stats.rt_creates++;
        if (tgc_on()) tgc_t(*t).creates++;
        created = 1;
        if (r->rt_log) fprintf(r->rt_log, "R %d bp %u bw %u psm %02x h %d keep %d\n", depth, bp, bw, psm, new_h, keep_id);
        old_h = 0;
    }
    int ly0 = new_h, ly1 = new_h;   /* rows loaded from the mirror now */
    if (t->stale && !depth && bp >= g_t3.scratch0 && t->h > 0 && r->tgt_ov > 0 && r->tgt_ov >= t->h && new_h <= t->h) {
        /* (tgt5) the batch being bound overwrites every pixel the buffer owns: nothing of the image can be seen */
        g_t3.ov_resume++;
        t->stale = 0;
        t->stale_pages.clear();
        t->lazy.clear();   /* (cut10) */
    } else if (t->stale && c10_lazy() && !depth && bp >= g_t3.scratch0 && old_h > 0 && !(t->bp & 31)) {
        /* (cut10) loads on touch: the stale pages the buffer has not drawn into since its last write-back are not loaded now;
         * those it has (dirty) are, as before */
        g_lmc.rt_load_stale++;
        Pages sp = pages_of(t->bp, t->bw, t->psm, 0, 0, t->w, old_h).and_(t->stale_pages);
        t3_flush_others(r, t, sp);   /* (tgt5) */
        Pages now = t->has_dirty ? sp.and_(t->dirty_pages) : Pages();
        if (!t->has_dirty) now.clear();
        if (now.any()) rt_load_page_set(r, *t, old_h, now);
        sp.sub(now);
        t->lazy.add(sp);
        c10_note_bind();
        t->stale = 0;
        t->stale_pages.clear();
    } else if (t->stale) {
        /* only the pages the CPU wrote: the rest still holds what was drawn at the
         * internal resolution (item 8: a texture upload into a page the frame target
         * claims reloaded the whole frame at 1x) */
        if (!rt_load_stale_pages(r, *t, old_h)) {
            rt_load_rows(r, *t, 0, old_h);
            ly0 = 0;
            ly1 = old_h;
        }
        t->stale = 0;
        t->stale_pages.clear();
    }
    if (new_h > old_h) {
        if (new_h > t->h_vp) t->h_vp = 2048;
        int a = rt_alloc_rows(new_h, t->h_vp);
        if (a > t->h_alloc) {
            if (r->rt_log)
                fprintf(r->rt_log, "G %d bp %u bw %u psm %02x h %d -> %d rows %d -> %d\n", t->depth, t->bp, t->bw, t->psm,
                        old_h, new_h, t->h_alloc, a);
            t->h_alloc = a;
            r->be->rt_resize(t->id, t->w, t->h_alloc);
        }
        t->h = new_h;
        t->pages = np;
        if (created && !depth && r->tgt_ov == new_h) {
            /* (tgt4) a whole-target overwrite is the first operation: nothing of the image's rows, nor of the
             * evicted targets' pages, can be seen after it */
            r->tgt_ov_loads++;
            if (r->rt_log) fprintf(r->rt_log, "O bp %u bw %u psm %02x h %d (overwrite: not loaded)\n", bp, bw, psm, new_h);
        } else {
            rt_load_rows(r, *t, old_h, new_h);
            if (ly0 > old_h) ly0 = old_h;
            ly1 = new_h;
        }
    }
    for (int i = 0; i < nsrc; i++) {
        if (ly1 > ly0) rt_copy_pages(r, *t, srcs[i], ly0, ly1);
        r->be->rt_destroy(srcs[i].id);
    }
    for (int i = 0; i < nrsrc; i++) {
        if (ly1 > ly0) {
            GpuRect dr = { 0, ly0, t->w, ly1 }, sr = { 0, 0, rsrcs[i].w, rsrcs[i].h };
            fimt_add(2, t->psm, dr);   /* (fimage) */
            if (false /* (gsm stage B: the reinterpretation through an image scratch is gone; refused: the 1x load from the store stands) */)
                g_reint.binds++;
            else
                g_reint.refused++;
            FILE *lf = r->filt_log ? r->filt_log : r->rt_log;
            if (lf)
                fprintf(lf, "I bp %u bw %u psm %02x -> bp %u bw %u psm %02x rows %d-%d\n", rsrcs[i].bp, rsrcs[i].bw, rsrcs[i].psm,
                        t->bp, t->bw, t->psm, ly0, ly1);
        }
        r->be->rt_destroy(rsrcs[i].id);
    }
    t->ver = ++g_t6.ver;   /* (tgt6) bound for a draw (and whatever was loaded for it) */
    return t;
}

static Rt *rt_find_id(gpu_renderer *r, int id)
{
    for (Rt &x : r->rts) if (x.id == id) return &x;
    return NULL;
}

/* ================================================== state derivation */
static void make_key(gpu_renderer *r, const gpu_gs *gs, const nr_draw_state *s, Key *k)
{
    const nr_prim_mode &attr = s->prim_attr_from_prim ? s->prim : s->prim_attr;
    int c = (int)attr.ctx & 1;
    const nr_draw_ctx &x = s->c[c];
    memset(k, 0, sizeof *k);
    k->attr = attr;   /* textured, fog, blend, antialias, uv_texels, ctx, fixed_frag */
    k->attr.type = 0; k->attr.gouraud = 0;
    k->color = x.color;
    k->depth = x.depth;
    k->atest = x.atest;
    k->blend = x.blend;
    k->pabe = s->pixel_alpha_blend;
    k->colclamp = s->color_clamp;
    k->dither = s->dither;
    memcpy(k->dimx, s->dither_matrix, sizeof k->dimx);
    k->fog = s->fog_color;
    k->scanmask = s->scan_mask;
    k->scissor = x.scissor;
    if (attr.textured) {
        k->tex = x.tex;
        k->tex.pal.rule = 0;   /* (the palette's load rule: not part of the draw) */
        k->tex.pal.line_w = k->tex.pal.line_x = k->tex.pal.line_y = 0;
        k->smp = x.smp;
        k->texa = s->texalpha;
        if (nr_tf_indexed(k->tex.fmt)) {
            /* (apicut5) a sourced palette: its content id; the CLUT cells are not read */
            if (g_txp.mode > 0 && (k->clut_gen = tx_pal_key(r, gs, k->tex, c)) != 0) {
            } else {
            if (gs->stats.clut_loads != r->clut_seen_loads) {
                r->clut_seen_loads = gs->stats.clut_loads;
                if (r->clut_force || memcmp(gs->clut, r->clut_copy, sizeof r->clut_copy) != 0) {
                    memcpy(r->clut_copy, gs->clut, sizeof r->clut_copy);
                    r->clut_gen_id++;
                    r->clut_force = 0;
                }
            }
            k->clut_gen = r->clut_gen_id;
            }
        }
    }
}

static uint32_t to_stored16(uint32_t c)
{
    return ((c >> 3) & 31u) | (((c >> 11) & 31u) << 5) | (((c >> 19) & 31u) << 10) |
           ((c >> 31) << 15);
}

/* The texels of mip level lv (W x H) that the wrap mode can address:
 * gs_tex.c REPEAT/CLAMP [0, size), REGION_CLAMP [min, max],
 * REGION_REPEAT (c & min) | max. */
static GpuRect wrap_rect(const Key &k, int lv, int W, int H)
{
    int wms = (int)k.smp.wrap_u, wmt = (int)k.smp.wrap_v;
    int minu = (int)k.smp.u_min, maxu = (int)k.smp.u_max;
    int minv = (int)k.smp.v_min, maxv = (int)k.smp.v_max;
    int u0 = 0, u1 = W, v0 = 0, v1 = H;
    if (wms == 2) { u0 = minu >> lv; u1 = (maxu >> lv) + 1; }
    else if (wms == 3) { u0 = maxu; u1 = (minu | maxu) + 1; }
    if (wmt == 2) { v0 = minv >> lv; v1 = (maxv >> lv) + 1; }
    else if (wmt == 3) { v0 = maxv; v1 = (minv | maxv) + 1; }
    if (u1 > 1024) u1 = 1024;
    if (v1 > 1024) v1 = 1024;
    if (u1 <= u0) u1 = u0 + 1;
    if (v1 <= v0) v1 = v0 + 1;
    GpuRect rc = { u0, v0, u1, v1 };
    return rc;
}

/* texture pages for every mip level that can be sampled */
static Pages tex_pages(const Key &k)
{
    Pages p;
    p.clear();
    int psm = (int)key_tpsm(k);
    int tw = (int)key_tw(k), th = (int)key_th(k);
    if (tw > 10) tw = 10;
    if (th > 10) th = 10;
    int mxl = (int)k.smp.mip_max;
    if (mxl > 6) mxl = 6;
    int mmin = (int)k.smp.min;
    if (mmin < 2 || mmin > 5) mxl = 0;
    for (int lv = 0; lv <= mxl; lv++) {
        uint32_t tbp, tbw;
        if (lv == 0) { tbp = (uint32_t)k.tex.base; tbw = (uint32_t)key_tbw(k); }
        else { tbp = k.smp.mip_base[lv - 1]; tbw = (uint32_t)k.smp.mip_stride[lv - 1] >> 6; }
        int W = 1 << (tw - lv < 0 ? 0 : tw - lv), H = 1 << (th - lv < 0 ? 0 : th - lv);
        GpuRect rc = wrap_rect(k, lv, W, H);
        p.add(pages_of(tbp, tbw ? tbw : 1, psm, rc.x0, rc.y0, rc.x1, rc.y1));
    }
    return p;
}

static void derive(gpu_renderer *r, const gpu_gs *gs, const Key &k, Derived *d)
{
    memset(d, 0, sizeof *d);
    const nr_prim_mode &attr = k.attr;
    d->ctx = (int)attr.ctx & 1;
    d->tme = (int)attr.textured;
    d->fge = (int)attr.fog;
    d->abe = (int)attr.blend;
    d->fst = (int)attr.uv_texels;
    d->fbp = k.color.base;
    d->nid = (int)k.color.tag;   /* (tgt5) the target id the game's buffer binding wrote (0: none) */
    d->fbw = (uint32_t)k.color.stride >> 6;
    d->fpsm = (int)nr_tf_to_game(k.color.fmt);
    d->fbmsk = (uint32_t)k.color.write_mask;
    d->zbp = k.depth.base;
    d->zpsm = (int)nr_tf_to_game(k.depth.fmt);
    d->zmsk = !k.depth.write;
    d->ate = (int)k.atest.on;
    d->atst = (int)k.atest.func;   /* (nr_cmp: the same order as the device's alpha-test numbers) */
    uint32_t aref = (uint32_t)k.atest.ref;
    d->afail = (int)k.atest.fail;
    d->date = (int)k.atest.dst_on;
    d->datm = (int)k.atest.dst_pass_set;
    d->zte = (int)k.depth.test;
    d->ztst = k.depth.func == NR_CMP_NEVER ? 0 : k.depth.func == NR_CMP_ALWAYS ? 1 : k.depth.func == NR_CMP_GEQUAL ? 2 : 3;
    int fpsm = d->fpsm;
    int f16 = psm_is16(fpsm);
    /* the frame formats the GS can draw into */
    if (!(fpsm == GS_PSMCT32 || fpsm == GS_PSMCT24 || f16)) { d->skip = 1; return; }
    if (d->zte && d->ztst == 0) { d->skip = 1; return; }
    if (d->ate && d->atst == 1) d->ate = 0;                    /* ALWAYS */
    if (d->ate && d->atst == 0 && d->afail == 0) { d->skip = 1; return; }

    const nr_rect16 &sc = k.scissor;
    d->scx0 = (int)sc.x0; d->scx1 = (int)sc.x1 + 1;
    d->scy0 = (int)sc.y0; d->scy1 = (int)sc.y1 + 1;
    int fw = (int)(d->fbw ? d->fbw : 1) * 64;
    if (d->scx1 > fw) d->scx1 = fw;
    if (d->scx1 <= d->scx0 || d->scy1 <= d->scy0) { d->skip = 1; return; }

    /* blend: decide whether the destination is needed */
    int A = (int)k.blend.a, B = (int)k.blend.b, C = (int)k.blend.c,
        Dd = (int)k.blend.d;
    uint32_t fix = (uint32_t)k.blend.fixed;
    int abe = d->abe;
    uint32_t rgb_keep = 0;   /* blend leaves RGB = Cd: mask RGB instead */
    if (abe && A == B) {
        if (Dd == 0) abe = 0;                       /* result = Cs */
        else if (Dd == 1 && !k.pabe) { abe = 0; rgb_keep = 1; } /* result = Cd (PABE would
                                                    write Cs where As < 0x80) */
    } else if (abe && A == 0 && B == 2 && C == 2 && fix == 128 && Dd == 2) {
        abe = 0;                                    /* Cs * 128 >> 7 = Cs */
    }
    if (r->cfg.fault == 1 && d->abe) abe = 1;      /* control: keep the shader blend */
    d->abe = abe;

    /* FBMSK: channel write mask, or merge in the shader */
    uint32_t cm = 0;
    int merge = 0;
    if (f16) {
        uint32_t m = to_stored16(d->fbmsk);
        uint32_t fld[4] = { m & 31u, (m >> 5) & 31u, (m >> 10) & 31u, (m >> 15) & 1u };
        uint32_t full[4] = { 31, 31, 31, 1 };
        for (int i = 0; i < 4; i++) {
            if (fld[i] == 0) cm |= 1u << i;
            else if (fld[i] != full[i]) merge = 1;
        }
    } else {
        for (int i = 0; i < 4; i++) {
            uint32_t b = (d->fbmsk >> (8 * i)) & 255u;
            if (b == 0) cm |= 1u << i;
            else if (b != 255) merge = 1;
        }
        if (fpsm == GS_PSMCT24) cm &= 7u;
    }
    if (merge) cm = fpsm == GS_PSMCT24 ? 7u : 15u;
    if (rgb_keep) cm &= 8u;
    int date = d->date && (fpsm == GS_PSMCT32 || f16);
    d->merge = merge;
    d->need_dst = abe || date || merge;
    d->cmask_base = cm;
    d->need_depth = (d->zte && d->ztst >= 2) || !d->zmsk;
    d->zfunc = !d->need_depth ? GZ_OFF
             : (!d->zte || d->ztst == 1) ? GZ_ALWAYS : (d->ztst == 2 ? GZ_GEQUAL : GZ_GREATER);

    /* passes (alpha test FAIL modes) */
    int zw = !d->zmsk;
    if (d->ate && d->afail != 0) {
        int n = 0;
        if (d->atst != 0) { d->pass[n].failpass = 0; d->pass[n].zwrite = zw; d->pass[n].cmask = cm; n++; }
        switch (d->afail) {
        case 1: d->pass[n].failpass = 1; d->pass[n].zwrite = 0; d->pass[n].cmask = cm; n++; break;
        case 2: if (zw) { d->pass[n].failpass = 1; d->pass[n].zwrite = 1; d->pass[n].cmask = 0; n++; } break;
        default: d->pass[n].failpass = 1; d->pass[n].zwrite = 0; d->pass[n].cmask = cm & 7u; n++; break;
        }
        d->npass = n;
    } else {
        d->pass[0].failpass = 0; d->pass[0].zwrite = zw; d->pass[0].cmask = cm;
        d->npass = 1;
    }
    d->serial = d->need_dst || d->npass > 1;
    /* Ordered blending (docs/GPU.md "Performance"): the colour target's
     * rasterizer-ordered view does every pixel's read-modify-write in
     * primitive order, both alpha-test passes in one draw.  Overlapping
     * primitives then share one batch and need no destination snapshot; the
     * shader computes exactly what the snapshot path does.  The view is
     * written whether or not the depth test passes, so a depth target is
     * allowed only when its test cannot fail (ZTE=0 or ZTST ALWAYS), and
     * then only with the same Z write for both alpha-test passes (one draw
     * has one depth write mask); depth writes keep primitive order like any
     * output-merger operation.  With depth in an ordered view too
     * (r->zrov, docs/PERF-3D.md) the shader tests and writes Z per pixel in
     * primitive order, so any depth test and per-pass Z write masks work. */
    int rov_depth_ok = !d->need_depth || r->zrov;
    if (d->need_depth && !r->zrov && d->zfunc == GZ_ALWAYS) {
        rov_depth_ok = 1;
        for (int i = 1; i < d->npass; i++)
            if (d->pass[i].zwrite != d->pass[0].zwrite) rov_depth_ok = 0;
    }
    if (d->serial && rov_depth_ok && r->cfg.fault == 6) {
        d->serial = 0;      /* control: overlapping primitives read one snapshot */
    } else if (d->serial && r->rov && rov_depth_ok) {
        d->serial = 0;
        d->rov = 1;
        uint32_t ctl = 0;
        for (int i = 0; i < d->npass; i++) {
            if (d->pass[i].failpass) ctl |= 0x100u | ((d->pass[i].cmask & 15u) << 4);
            else ctl |= 0x200u | (d->pass[i].cmask & 15u);
        }
        d->cb.d[11][1] = ctl;
    }

    /* constants */
    uint32_t (*D)[4] = d->cb.d;
    uint32_t fl = 0;
    if (d->tme) fl |= GF_TME;
    if (d->fge) fl |= GF_FGE;
    if (abe) fl |= GF_ABE;
    if (d->fst) fl |= GF_FST;
    if (date) fl |= GF_DATE;
    if (d->datm) fl |= GF_DATM;
    if (d->ate) fl |= GF_ATE;
    if (d->need_dst) fl |= GF_NEEDDST;
    if (k.colclamp) fl |= GF_COLCLAMP;
    if (k.dither) fl |= GF_DTHE;
    if (k.blend.alpha_fix) fl |= GF_FBA;
    if (k.pabe) fl |= GF_PABE;
    if (merge) fl |= GF_MERGE;
    fl |= (uint32_t)k.scanmask << 12;
    fl |= (uint32_t)d->atst << 14;
    D[0][2] = (uint32_t)r->scale;
    D[0][3] = fl;
    D[1][0] = (uint32_t)fpsm;
    D[1][1] = d->fbmsk;
    D[1][2] = aref;
    D[1][3] = (uint32_t)d->zpsm;
    D[2][0] = (uint32_t)(A | (B << 2) | (C << 4) | (Dd << 6));
    D[2][1] = fix;
    D[2][2] = fogcol_rgb(k.fog);
    D[2][3] = d->zpsm == GS_PSMZ24 ? 0xFFFFFFu
            : (d->zpsm == GS_PSMZ16 || d->zpsm == GS_PSMZ16S) ? 0xFFFFu : 0xFFFFFFFFu;
    D[3][0] = (uint32_t)dimx_cb(k.dimx);
    D[3][1] = (uint32_t)(dimx_cb(k.dimx) >> 32);
    D[3][2] = (uint32_t)r->cfg.fault;
    if (d->tme) {
        const nr_sampler &sm = k.smp;
        int psm = key_tpsm(k);
        D[4][0] = (uint32_t)psm;
        D[4][1] = (uint32_t)key_tw(k) | ((uint32_t)key_th(k) << 4) | ((uint32_t)sm.use_alpha << 8) |
                  ((uint32_t)sm.fn << 9);
        D[4][2] = (uint32_t)key_cpsm(k) | ((uint32_t)k.tex.pal.offset << 4);
        D[4][3] = (uint32_t)sm.wrap_u | ((uint32_t)sm.wrap_v << 2) | ((uint32_t)sm.mag << 4) |
                  ((uint32_t)sm.min << 5) | ((uint32_t)sm.mip_max << 8) | ((uint32_t)sm.lod_fixed << 11) |
                  ((uint32_t)sm.lod_shift << 12);
        D[5][0] = (uint32_t)sm.u_min; D[5][1] = (uint32_t)sm.u_max;
        D[5][2] = (uint32_t)sm.v_min; D[5][3] = (uint32_t)sm.v_max;
        D[6][0] = (uint32_t)(int32_t)sm.lod_bias;
        D[6][1] = (uint32_t)k.texa.alpha0; D[6][2] = (uint32_t)k.texa.alpha1; D[6][3] = (uint32_t)k.texa.black_clear;
        for (int lv = 0; lv < 7; lv++) {
            uint32_t tbp, tbw;
            if (lv == 0) { tbp = (uint32_t)k.tex.base; tbw = key_tbw(k); }
            else { tbp = sm.mip_base[lv - 1]; tbw = (uint32_t)sm.mip_stride[lv - 1] >> 6; }
            D[7 + lv / 2][(lv & 1) * 2] = tbp;
            D[7 + lv / 2][(lv & 1) * 2 + 1] = tbw;
        }
        d->tex_pages = tex_pages(k);
        d->indexed = k.clut_gen != 0;
        int mxl = (int)sm.mip_max, mmin = (int)sm.min;
        d->tex_lvl0 = mxl == 0 || mmin < 2 || mmin > 5;
        d->zwrite_any = !d->zmsk;
        /* Texels that live in bits 24-31 (T8H, T4HL, T4HH) are never written
         * by a 24-bit frame (CT24) or Z buffer (Z24): the GS keeps the high
         * byte, and so do the write-backs (docs/GPU.md "Performance").  Such
         * a buffer is not part of the feedback write set and is not written
         * back for the texture. */
        d->hbyte_tex = psm == GS_PSMT8H || psm == GS_PSMT4HL || psm == GS_PSMT4HH;
        d->fb_feedback = !(d->hbyte_tex && fpsm == GS_PSMCT24);
        d->zb_feedback = d->zwrite_any && !(d->hbyte_tex && d->zpsm == GS_PSMZ24);
        Pages w;
        w.clear();
        if (d->fb_feedback) w.add(pages_of(d->fbp, (uint32_t)(fw / 64), fpsm, 0, 0, fw, d->scy1));
        if (d->zb_feedback) w.add(pages_of(d->zbp, (uint32_t)(fw / 64), d->zpsm, 0, 0, fw, d->scy1));
        d->feedback = d->tex_pages.overlaps(w);
        /* direct sampling: level 0 only, no CLUT, and a format whose texel
         * value a target holds exactly (CT32/CT24/CT16/CT16S colour, Z24
         * and Z16/Z16S depth; Z32 above 2^24 does not survive D32_FLOAT) */
        d->tbp = (uint32_t)k.tex.base;
        d->tbw = key_tbw(k);
        d->tpsm = psm;
        {
            int tw0 = key_tw(k), th0 = key_th(k);
            if (tw0 > 10) tw0 = 10;
            if (th0 > 10) th0 = 10;
            d->tex_wrap = wrap_rect(k, 0, 1 << tw0, 1 << th0);
        }
        d->direct_ok = !r->cfg.rtt_native && d->tex_lvl0 && !d->indexed && d->tbw != 0 &&
                       (psm == GS_PSMCT32 || psm == GS_PSMCT24 || psm == GS_PSMCT16 ||
                        psm == GS_PSMCT16S || psm == GS_PSMZ24 || psm == GS_PSMZ16 ||
                        psm == GS_PSMZ16S);
    }
    /* FRAME and ZBUF on the same pages (inside the scissor) while Z is
     * tested or written: two GPU targets cannot interleave their writes the
     * way the reference does per pixel, so these primitives are drawn by the
     * software rasterizer (on_draw). */
    if (d->need_depth && r->cfg.fault != 3) {
        uint32_t bw = (uint32_t)(fw / 64);
        d->alias = pages_of(d->fbp, bw, fpsm, d->scx0, d->scy0, d->scx1, d->scy1)
                       .overlaps(pages_of(d->zbp, bw, d->zpsm, d->scx0, d->scy0, d->scx1, d->scy1));
    }
    (void)gs;
}



/* Copy the pages of a hot read region to a staging slot now: the mirror
 * first made current for them (uploads, write-backs of targets dirty
 * there; GPU work, no wait). */
static void hot_snapshot(gpu_renderer *r, HotRead &h)
{
    /* (tgt5) parked targets dirty there first, whole (the order rule of rt_writeback) */
    for (Rt &t : r->rts)
        if (t.parked && rt_dirty_in(t, h.pages)) { WbCause wc(WBC_HOT); rt_writeback(r, t); }
    for (Rt &t : r->rts) {
        if (!rt_dirty_in(t, h.pages)) continue;
        /* only the target's pixels on those pages (the target stays dirty
         * elsewhere): each page is a pw x ph cell of a page-aligned buffer */
        int pw, ph;
        uint32_t bwp;
        page_geom(t.psm, t.bw, &pw, &ph, &bwp);
        bool cells = !(t.bp & 31) && bwp > 0;
        for (uint32_t pg = 0; pg < 512 && cells; pg++) {
            if (!h.pages.get(pg) || !t.pages.get(pg)) continue;
            if (!t.dirty_pages.get(pg)) continue;   /* (tgt5: not a page its draws touched) */
            int k = (int)((pg - (t.bp >> 5)) & 511u);
            GpuRect c = { (int)(k % bwp) * pw, (int)(k / bwp) * ph, (int)(k % bwp) * pw + pw, (int)(k / bwp) * ph + ph };
            GpuRect d = t.dirty;
            if (c.x0 > d.x0) d.x0 = c.x0;
            if (c.y0 > d.y0) d.y0 = c.y0;
            if (c.x1 < d.x1) d.x1 = c.x1;
            if (c.y1 < d.y1) d.y1 = c.y1;
            if (d.x1 > t.w) d.x1 = t.w;
            if (d.y1 > t.h) d.y1 = t.h;
            if (d.x1 <= d.x0 || d.y1 <= d.y0) continue;
            if (!pages_of(t.bp, t.bw, t.psm, d.x0, d.y0, d.x1, d.y1).and_(h.pages).any()) { cells = false; break; }
            dev_writeback(r, t, d, 0);   /* (no holder-census tag here, as before) */
            fimt_add(0, t.psm, d);   /* (fimage) */
            blk_write_gpu(r, t.bp, t.bw, t.psm, d);
        }
        if (!cells) { WbCause wc(WBC_HOT); rt_writeback(r, t); }
    }
    uint32_t runs[16];
    int n = 0;
    for (uint32_t pg = 0; pg < 512 && n < 8;) {
        if (!h.pages.get(pg)) { pg++; continue; }
        uint32_t e = pg;
        while (e < 512 && h.pages.get(e)) e++;
        runs[2 * n] = pg * 8192u;
        runs[2 * n + 1] = (e - pg) * 8192u;
        n++;
        pg = e;
    }
    h.slot = r->be->snap_copy(runs, n);
    h.state = h.slot >= 0 ? 1 : 0;
    if (h.slot >= 0) {
        r->stats.early_copies++;
        if (h.slot < GpuBackend::SNAP_SLOTS) r->snap_slot_serial[h.slot] = ++r->snap_serial;
    }
}

/* after a batch: early copies of the pages it wrote are void; regions
 * written before and left alone by this batch are copied now (their last
 * write is queued) */
static void hot_after_batch(gpu_renderer *r, const Pages &wp)
{
    for (HotRead &h : r->hot) {
        if (!h.used) continue;
        if (h.pages.overlaps(wp)) {
            if (r->cfg.fault != 16) h.state = 2;
            else if (h.state != 1) hot_snapshot(r, h);   /* control: a copy outlives later writes */
        }
        else if (h.state == 2) hot_snapshot(r, h);
    }
}










/* ---- GPU-side CLUT loads (docs/NATIVE-RENDER.md "GPU-side CLUT loads") ----------
 * A CLUT load whose source the GPU holds newer data for (a dirty target, pages newer in
 * the mirror: the game draws a palette and loads it as the CLUT) would read back.  It is
 * made on the GPU instead: the source written back into the mirror (GPU work), the
 * mirror's CPU-newer pages uploaded, then CS_clut does the model's CLUT arithmetic
 * (gs_tex.c gs_tex0_written) into the CLUT buffer.  The words it wrote are owned by the
 * GPU (clut_own) until a CPU load writes them again; CPU uploads leave them alone
 * (set_clut_part); a CPU user of the values (gpu_sync, software draws, CPU texture
 * decodes) reads them back (clut_resolve). */
static void clut_words(int csm, uint32_t csa, int cpsm, uint32_t n, uint8_t *own, uint8_t v)
{
    int is32 = cpsm == GS_PSMCT32 || cpsm == GS_PSMCT24;
    for (uint32_t c = 0; c < 512; c++) {
        uint32_t i = (is32 && csm == 0) ? (((c & 255) - (csa & 15) * 16) & 255) : ((c - csa * 16) & 511);
        if (i < n) own[c >> 1] = v;
    }
}
/* the texture of key k reads CLUT words the GPU loaded (their values are not in clut_copy:
 * the native texture key takes the generation instead) */
static int clut_tex_gpu(const gpu_renderer *r, const Key &k)
{
    if (!r->clut_own_any) return 0;
    int psm = (int)key_tpsm(k), cpsm = (int)key_cpsm(k);
    uint32_t csa = (uint32_t)k.tex.pal.offset;
    uint32_t n = (psm == GS_PSMT8 || psm == GS_PSMT8H) ? 256u : 16u;
    uint8_t w[256];
    memset(w, 0, sizeof w);
    clut_words(0, csa, cpsm, n, w, 1);    /* the words such a load writes = the words the texture reads */
    for (int i = 0; i < 256; i++)
        if (w[i] && r->clut_own[i]) return 1;
    return 0;
}
static void clut_resolve(gpu_renderer *r)
{
    if (!r->clut_own_any || !r->gs) return;
    GpuClutCB c;
    if (r->be->clut_read(&c)) {
        const uint32_t *w = &c.c[0][0];
        for (int i = 0; i < 256; i++) {
            if (!r->clut_own[i]) continue;
            r->gs->clut[2 * i] = (uint16_t)w[i];
            r->gs->clut[2 * i + 1] = (uint16_t)(w[i] >> 16);
            r->clut_copy[2 * i] = (uint16_t)w[i];
            r->clut_copy[2 * i + 1] = (uint16_t)(w[i] >> 16);
        }
    }
    memset(r->clut_own, 0, sizeof r->clut_own);
    r->clut_own_any = 0;
    r->stats.clut_resolves++;
}


/* ==================================================== local memory on the GPU
 * (docs/NATIVE-RENDER.md "Checkpoint 10").  The mirror is the only copy of the GS's 4 MB:
 * transfers are merged into it on the GPU (data / mask words the CPU builds from the transfer
 * bytes with the GS address functions), copies and CLUT loads read it there, and the one
 * read-back is the lens-flare probe's small region (early copy). */
static uint64_t fnv64(const uint8_t *d, size_t n)
{
    uint64_t h = 1469598103934665603ull;
    size_t i = 0;
    for (; i + 8 <= n; i += 8) {
        uint64_t v;
        memcpy(&v, d + i, 8);
        h = (h ^ v) * 1099511628211ull;
    }
    for (; i < n; i++) h = (h ^ d[i]) * 1099511628211ull;
    return h;
}
/* the pages rows [y, y + rows) of rc can touch (every page when the rectangle wraps at 2048) */
static Pages xfer_pages(const gs_mem_rect &rc, uint32_t rows)
{
    Pages p;
    if (rc.x + rc.w > 2048 || rc.y + rows > 2048) { p.all(); return p; }
    return pages_of(rc.bp, rc.bw ? rc.bw : 1, rc.psm, (int)rc.x, (int)rc.y, (int)(rc.x + rc.w), (int)(rc.y + rows));
}
/* the mirror changed in pages p (a transfer or a copy): targets there reload those pages, early
 * copies of them are void */
static void store_written(gpu_renderer *r, const Pages &p, int planes = 7)
{
    for (Rt &t : r->rts)
        if (t.pages.overlaps(p)) {
            /* (apicut5; planes: the bit planes the transfer wrote, 7 = not told) a target whose format holds none of them
             * keeps its pixels: they did not change */
            if (!(planes & tx_planes(t.psm))) { g_tx.n_stale_skip++; continue; }
            { int m = 0; for (int k = 0; k < g_fim_nskip; k++) m |= g_fim_skip[k] == &t; if (m) continue; }   /* (fimage) took the upload */
            t.stale = 1; t.stale_pages.add(p);
        }
    hot_cpu_write(r, p);
}

/* a format's pixel -> (word in the block, bit shift) table (blocks are 256 bytes in every
 * format; its pixel size from blk_dims) */
struct BlkTab { uint32_t bwk, bhk, mask; uint8_t word[512], shift[512]; };
static const BlkTab *blk_tab(int psm)
{
    static BlkTab tab[64];
    static uint8_t have[64];
    psm &= 63;
    if (!have[psm]) {
        BlkTab &t = tab[psm];
        int bwk, bhk;
        if (!blk_dims(psm, &bwk, &bhk)) { bwk = 8; bhk = 8; }
        t.bwk = (uint32_t)bwk;
        t.bhk = (uint32_t)bhk;
        for (int y = 0; y < bhk; y++)
            for (int x = 0; x < bwk; x++) {
                uint32_t w, m, sh;
                nr_tc_word(psm, 0, 4, (uint32_t)x, (uint32_t)y, &w, &m, &sh);
                t.word[y * bwk + x] = (uint8_t)(w & 63u);
                t.shift[y * bwk + x] = (uint8_t)sh;
                t.mask = m >> sh;
            }
        have[psm] = 1;
    }
    return &tab[psm];
}

/* the (data, mask) words of the first npx pixels of a transfer into rc (BPP bits per pixel): the
 * block's arrangement is the same everywhere, so one address per block, then each pixel's word
 * and bits inside the block from a table (nr_tc_word of block 0) */



/* (gsm stage B) a scratch of block words for the CPU paths that swizzle sources (tx_decode, own_raster,
 * f2_gload): (data, mask) per word of the blocks a call touches only, by block -- no image-sized array.  Indexed as
 * the old 4 MB (data, mask) array was: [2 * word] data, [2 * word + 1] mask; blocks are zero until written and
 * zeroed again by the caller (zero_block) */
struct BlkScratch {
    uint16_t map[16384];   /* block -> slot + 1 */
    std::vector<uint32_t> pool;
    std::vector<uint16_t> freel;
    uint32_t nslot = 0;
    BlkScratch() { memset(map, 0, sizeof map); }
    uint32_t &operator[](size_t i)
    {
        const uint32_t w = (uint32_t)(i >> 1), b = (w >> 6) & 16383u;
        uint32_t s = map[b];
        if (!s) {
            if (!freel.empty()) { s = freel.back(); freel.pop_back(); }
            else { s = ++nslot; pool.resize((size_t)s * 128u, 0u); }
            map[b] = (uint16_t)s;
        }
        return pool[(size_t)(s - 1u) * 128u + ((w & 63u) << 1) + (i & 1u)];
    }
    void zero_block(uint32_t b)
    {
        b &= 16383u;
        const uint32_t s = map[b];
        if (!s) return;
        memset(&pool[(size_t)(s - 1u) * 128u], 0, 128u * sizeof(uint32_t));
        map[b] = 0;
        freel.push_back((uint16_t)s);
    }
};
static BlkScratch g_bs;

/* the (data, mask) words of the first npx pixels of a transfer into rc (BPP bits per pixel): the
 * block's arrangement is the same everywhere, so one address per block, then each pixel's word
 * and bits inside the block from a table (nr_tc_word of block 0).
 * (bhitch) need: NULL = every block; else only the pixels of the blocks b with need[b] are written (own_raster reads
 * only the blocks of its rectangle: a small load of a large upload swizzled the whole upload, ~6 ms per load at the
 * battle results); a row of blocks without a needed one is skipped whole.  The words written into the needed
 * blocks are the same, in the same order, as without need. */
template <int BPP>
static void xfer_fill(const gs_mem_rect &rc, int psm, const uint8_t *data, uint32_t npx, BlkScratch &dm, uint8_t *btouch,
                      std::vector<uint16_t> &blist, const uint8_t *need = NULL)
{
    const BlkTab *bt = blk_tab(psm);
    const uint32_t bwk = bt->bwk, bhk = bt->bhk, msk = bt->mask;
    const bool full = BPP == 32 && msk == 0xFFFFFFFFu;
    uint32_t row_by = ~0u;
    bool row_any = true;
    for (uint32_t i = 0, py = 0; i < npx; py++) {
        uint32_t y = (rc.y + py) & 2047u, cy = y & (bhk - 1), base = 0, bx_last = ~0u;
        const uint8_t *wrow = &bt->word[cy * bwk], *srow = &bt->shift[cy * bwk];
        uint32_t n = rc.w < npx - i ? rc.w : npx - i;
        if (need) {
            if (y / bhk != row_by) {   /* (once per row of blocks) does it hold a needed block? */
                row_by = y / bhk;
                row_any = false;
                for (uint32_t px = 0; px < rc.w && !row_any;) {
                    const uint32_t x = (rc.x + px) & 2047u;
                    row_any = need[(nr_tc_addr(psm, rc.bp, rc.bw, x & ~(bwk - 1), y & ~(bhk - 1), NULL) >> 8) & 16383u] != 0;
                    px += bwk - (x & (bwk - 1));
                }
            }
            if (!row_any) { i += n; continue; }
        }
        bool skip = false;
        for (uint32_t px = 0; px < n; px++, i++) {
            uint32_t x = (rc.x + px) & 2047u, bxk = x / bwk;
            if (bxk != bx_last) {
                base = (nr_tc_addr(psm, rc.bp, rc.bw, x & ~(bwk - 1), y & ~(bhk - 1), NULL) >> 2) & 0xFFFC0u;
                bx_last = bxk;
                uint32_t b = base >> 6;
                skip = need && !need[b];
                if (!skip && !btouch[b]) { btouch[b] = 1; blist.push_back((uint16_t)b); }
            }
            if (skip) {   /* the rest of this block's columns in the row */
                uint32_t run = bwk - (x & (bwk - 1));
                if (run > n - px) run = n - px;
                px += run - 1;
                i += run - 1;
                continue;
            }
            uint32_t e = x & (bwk - 1), w = base + wrow[e], v;
            if (BPP == 32) memcpy(&v, data + 4u * i, 4);
            else if (BPP == 24) v = (uint32_t)data[3u * i] | ((uint32_t)data[3u * i + 1] << 8) | ((uint32_t)data[3u * i + 2] << 16);
            else if (BPP == 16) v = (uint32_t)data[2u * i] | ((uint32_t)data[2u * i + 1] << 8);
            else if (BPP == 8) v = data[i];
            else v = (data[i >> 1] >> ((i & 1) * 4)) & 15u;
            if (full) {
                dm[2 * w] = v;
                dm[2 * w + 1] = 0xFFFFFFFFu;
            } else {
                uint32_t sh = srow[e], m = msk << sh;
                dm[2 * w] = (dm[2 * w] & ~m) | ((v << sh) & m);
                dm[2 * w + 1] |= m;
            }
        }
    }
}

/* (bhitch) xfer_fill's need map for a read of rectangle (x, y, w, h) of buffer (bp, bw, psm): the blocks it reads, as
 * the readers address them (block (bx * bwk, by * bhk)); NULL with $RG_NR_OWNFILL=0 (every block: the old cost).
 * xfer_need_end clears the map again.  One reader at a time (the GS worker). */
static std::vector<uint8_t> g_need;
static std::vector<uint16_t> g_needl;
static const uint8_t *xfer_need_begin(int psm, uint32_t bp, uint32_t bw, int x, int y, int w, int h, int bwk, int bhk)
{
    static int on = -1;
    if (on < 0) { const char *e = getenv("RG_NR_OWNFILL"); on = !(e && e[0] == '0'); }
    if (!on) return NULL;
    if (g_need.empty()) g_need.assign(16384, 0);
    g_needl.clear();
    if (w > 0 && h > 0)
        for (int by = y / bhk; by <= (y + h - 1) / bhk; by++)
            for (int bx = x / bwk; bx <= (x + w - 1) / bwk; bx++) {
                const uint32_t b = (nr_tc_addr(psm, bp, bw, (uint32_t)(bx * bwk), (uint32_t)(by * bhk), NULL) >> 8) & 16383u;
                if (!g_need[b]) { g_need[b] = 1; g_needl.push_back((uint16_t)b); }
            }
    return g_need.data();
}
static void xfer_need_end()
{
    for (uint16_t b : g_needl) g_need[b] = 0;
    g_needl.clear();
}

/* ---- (apicut4) textures by upload (declarations and the scheme: above blk_write_gpu) ---- */
static int tx_on(const gpu_renderer *r)
{
    TxState &T = g_tx;
    if (T.on < 0) {
        const char *e = getenv("RG_NR_TEXSRC");
        T.on = e && *e ? e[0] != '0' : nr_imm_on();
        if (r->cfg.fault) T.on = 0;   /* (the fault-injection controls test the GPU paths) */
        e = getenv("RG_NR_TEXCLAMP"); T.clamp = e && *e ? e[0] != '0' : nr_imm_on();   /* (apicut5) */
        e = getenv("RG_NR_TEXVOID"); T.voidw = e && *e ? e[0] != '0' : nr_imm_on();
        e = getenv("RG_NR_TEXCHAIN"); T.chain = e && *e ? e[0] != '0' : nr_imm_on();
        g_txp.mode = T.on && nr_imm_on();   /* (apicut5) palettes as sources: with the sources, at level 4 */
        if (T.on) {
            T.owner = r;
            T.own.assign(16384u * 4u, 0u);
            T.own_ep.assign(16384u, 0u);
            T.dwp.assign(16384u * 4u, 0u);
            e = getenv("RG_NR_TEXSRC_MB");
            if (e && *e) T.limbo_max = (uint64_t)atol(e) << 20;
            for (int q = 0; q < 3; q++) T.defpages[q].clear();
            memset(T.res, 0, sizeof T.res);
        }
    }
    return T.on && T.owner == r;
}
static void tx_src_free(uint32_t id)
{
    TxState &T = g_tx;
    TxSrc &s = T.src[id];
    TxData &d = T.data[s.di];
    s.used = 0;
    T.freel.push_back(id);
    if (--d.refs == 0) {
        d.tick = ++T.tick;
        if (T.limbo.size() > 4096u + 4u * T.data.size()) {
            /* (apicut5) entries of buffers taken again since (stale ticks) were dropped only by the budget's
             * loop below, so the queue grew by every release: live entries moved to the front */
            size_t k = 0;
            for (size_t i = T.limbo_head; i < T.limbo.size(); i++) {
                const std::pair<uint32_t, uint32_t> o = T.limbo[i];
                const TxData &x = T.data[o.first];
                if (x.used && !x.refs && x.tick == o.second) T.limbo[k++] = o;
            }
            T.limbo.resize(k);
            T.limbo_head = 0;
        }
        T.limbo.push_back(std::make_pair(s.di, d.tick));
        T.limbo_bytes += d.bytes.size();
        while (T.limbo_bytes > T.limbo_max && T.limbo_head < T.limbo.size()) {
            std::pair<uint32_t, uint32_t> o = T.limbo[T.limbo_head++];
            TxData &x = T.data[o.first];
            if (!x.used || x.refs || x.tick != o.second) continue;   /* (taken again since) */
            T.limbo_bytes -= x.bytes.size();
            T.by_oid.erase(x.oid);
            std::vector<uint8_t>().swap(x.bytes);
            x.used = 0;
            T.data_free.push_back(o.first);
            T.n_evicted++;
        }
    }
}
static inline const uint8_t *tx_bytes(const TxSrc &s) { return g_tx.data[s.di].bytes.data(); }
static void tx_own_clear(uint32_t b, int planes)
{
    TxState &T = g_tx;
    planes |= 8;   /* (apicut5) any write ends the block's last palette-sized upload */
    for (int q = 0; q < 4; q++) {
        if (!((planes >> q) & 1)) continue;
        uint32_t o = T.own[b * 4u + (uint32_t)q];
        if (!o) continue;
        T.own[b * 4u + (uint32_t)q] = 0;
        TxSrc &s = T.src[o - 1u];
        if (--s.owned == 0 && !s.deferred) tx_src_free(o - 1u);
    }
}
/* a GPU write of block b in planes (blk_write_gpu): no owner there any more */
static void tx_gpu_block(uint32_t b, uint32_t prev_ep, uint32_t ep, int planes)
{
    TxState &T = g_tx;
    if (T.on <= 0) return;
    tx_own_clear(b, T.own_ep[b] != prev_ep ? 7 : planes);
    T.own_ep[b] = ep;
}
/* a complete transfer kept as a source (pinned until mem_xfer has gone through its blocks) */
static uint32_t tx_keep(const gs_mem_rect &rc, const uint8_t *data, uint32_t bytes, uint32_t npx, uint32_t rows, uint64_t oid,
                        const Pages &tp, int planes, const std::vector<uint16_t> &blist)
{
    TxState &T = g_tx;
    double t0 = now_us();
    uint32_t id;
    if (!T.freel.empty()) { id = T.freel.back(); T.freel.pop_back(); }
    else { id = (uint32_t)T.src.size(); T.src.emplace_back(); }
    TxSrc &s = T.src[id];
    s.rc = rc; s.npx = npx; s.bytes = bytes; s.rows = rows;
    s.planes = (uint8_t)planes; s.used = 1; s.deferred = 2;
    s.seq = ++T.seq; s.owned = 0; s.live = 0; s.dqpos = 0; s.oid = oid; s.pages = tp;
    {
        auto it = T.by_oid.find(oid);
        if (it != T.by_oid.end() && T.data[it->second].bytes.size() == bytes) {
            TxData &d = T.data[it->second];
            if (!d.refs) T.limbo_bytes -= d.bytes.size();   /* (its queue entry is stale now: tick) */
            d.refs++;
            d.tick = ++T.tick;
            s.di = it->second;
            T.n_shared++;
            T.n_shared_bytes += bytes;
        } else {
            uint32_t di;
            if (it != T.by_oid.end()) T.by_oid.erase(it);   /* (the same key, another size: never; the old buffer ends with its references) */
            if (!T.data_free.empty()) { di = T.data_free.back(); T.data_free.pop_back(); }
            else { di = (uint32_t)T.data.size(); T.data.emplace_back(); }
            TxData &d = T.data[di];
            d.bytes.assign(data, data + bytes);
            d.oid = oid; d.refs = 1; d.tick = ++T.tick; d.used = 1;
            T.by_oid[oid] = di;
            s.di = di;
            T.n_copied_bytes += bytes;
        }
    }
    s.blocks = blist;
    T.n_src++;
    T.n_src_bytes += bytes;
    T.us_keep += now_us() - t0;
    return id;
}
/* a superseded deferred source: every bit it would have written was written by later uploads */
static void tx_drop(uint32_t id)
{
    TxState &T = g_tx;
    TxSrc &s = T.src[id];
    if (s.deferred != 1) return;
    s.deferred = 0;
    T.dq[s.dqpos] = ~0u;
    T.ndef--;
    T.n_super++;
    T.n_super_bytes += s.bytes;
    if (!s.owned) tx_src_free(id);
}
/* the blocks of transfer txi (index + 1; 0: not kept) about to be written at epoch ep (the block
 * epochs still hold the previous write): owners and pending deferred writers, per block and plane.
 * The counters of the sources that lose blocks are updated per run of the same source. */
static void tx_xfer_blocks(gpu_renderer *r, const std::vector<uint16_t> &bl, const std::vector<uint8_t> &bfull, uint32_t ep, int planes,
                           uint32_t txi, int defer)
{
    TxState &T = g_tx;
    uint32_t ao = 0, an = 0;        /* a run of cleared owners: source index + 1, (block, plane) pairs */
    uint32_t ad = 0, adn = 0;       /* a run of pending writers this transfer covers */
    uint32_t nown = 0, nlive = 0;   /* this transfer's own counts */
    auto own_flush = [&]() {
        if (ao && an) {
            TxSrc &o = T.src[ao - 1u];
            o.owned -= an;
            if (!o.owned && !o.deferred) tx_src_free(ao - 1u);
        }
        an = 0;
    };
    auto dw_flush = [&]() {
        if (ad && adn) {
            TxSrc &o = T.src[ad - 1u];
            o.live -= adn;
            if (!o.live) tx_drop(ad - 1u);
        }
        adn = 0;
    };
    gs_mem_rect nrc;
    memset(&nrc, 0, sizeof nrc);
    if (txi) nrc = T.src[txi - 1u].rc;
    /* (apicut5) a palette-sized upload: the last writer of each of its blocks (slot 3) */
    const bool palsz = txi && T.src[txi - 1u].bytes <= 1024u &&
                       (nrc.psm == GS_PSMCT32 || nrc.psm == GS_PSMCT16 || nrc.psm == GS_PSMCT16S);
    uint32_t nfast = 0;
    for (size_t k = 0; k < bl.size(); k++) {
        const uint32_t b = bl[k];
        const int geo = (bfull[k] >> 1) & 1;
        if (planes == 7 && geo && txi) {
            /* (apicut5) every bit of the block is written: all its owners go, the transfer takes planes 0-2
             * (slot 3 when palette-sized), the deferred writes still to come there are void */
            uint32_t *ow = &T.own[b * 4u], *dw = &T.dwp[b * 4u];
            T.own_ep[b] = ep;
            for (int q = 0; q < 4; q++) {
                const uint32_t o = ow[q];
                if (o) { if (o != ao) { own_flush(); ao = o; } an++; }
            }
            ow[0] = ow[1] = ow[2] = txi;
            ow[3] = palsz ? txi : 0u;
            for (int q = 0; q < 3; q++) {
                const uint32_t p = dw[q];
                if (p) { if (p != ad) { dw_flush(); ad = p; } adn++; }
            }
            dw[0] = dw[1] = dw[2] = defer ? txi : 0u;
            nfast++;
            continue;
        }
        const int clr = T.own_ep[b] != tr_epoch(b) ? 7 : planes;
        T.own_ep[b] = ep;
        {
            const uint32_t i3 = b * 4u + 3u, o = T.own[i3];
            if (o) {
                if (o != ao) { own_flush(); ao = o; }
                an++;
            }
            T.own[i3] = palsz ? txi : 0u;
            if (palsz) nown++;
        }
        for (int q = 0; q < 3; q++) {
            const uint32_t i = b * 4u + (uint32_t)q;
            if ((clr >> q) & 1) {
                const uint32_t o = T.own[i];
                if (o) {
                    if (o != ao) { own_flush(); ao = o; }
                    an++;
                    T.own[i] = 0;
                }
            }
            if (!((planes >> q) & 1)) continue;
            if (geo && txi) { T.own[i] = txi; nown++; }
            const uint32_t p = T.dwp[i];
            if (p) {
                /* the deferred write of this plane of the block that is still to come: void when this
                 * transfer writes every bit of it (the whole block, or the very same rectangle); else
                 * it stays counted (that source is never dropped: written when a consumer needs it) */
                bool covers = geo != 0;
                if (!covers && txi) {
                    const gs_mem_rect &c = T.src[p - 1u].rc;
                    covers = c.bp == nrc.bp && c.bw == nrc.bw && c.psm == nrc.psm && c.x == nrc.x && c.y == nrc.y && c.w == nrc.w && c.h == nrc.h;
                }
                if (covers) {
                    if (p != ad) { dw_flush(); ad = p; }
                    adn++;
                }
            }
            T.dwp[i] = defer ? txi : 0u;
            if (defer) nlive++;
        }
    }
    own_flush();
    dw_flush();
    nown += nfast * (3u + (palsz ? 1u : 0u));
    if (defer) nlive += nfast * 3u;
    if (txi) { T.src[txi - 1u].owned += nown; T.src[txi - 1u].live += nlive; }
}
/* a consumer reads (or partly overwrites) pages p in planes: the deferred uploads there go into the
 * mirror first, and with each every older deferred upload that shares pages and planes with it
 * (upload order per bit is kept); the others stay deferred */
/* local memory replaced as a whole (a state load): no source describes it any more */
static void tx_reset(gpu_renderer *r)
{
    TxState &T = g_tx;
    (void)r;
    if (T.on <= 0) return;
    for (size_t i = 0; i < T.dq.size(); i++)
        if (T.dq[i] != ~0u) { T.src[T.dq[i]].deferred = 0; T.src[T.dq[i]].live = 0; }
    T.dq.clear();
    T.ndef = 0;
    std::fill(T.dwp.begin(), T.dwp.end(), 0u);
    for (uint32_t b = 0; b < 16384u; b++) { tx_own_clear(b, 7); T.own_ep[b] = ~0u; }
    g_txp.skip[0] = g_txp.skip[1] = 0;
    for (size_t i = 0; i < T.src.size(); i++)
        if (T.src[i].used && !T.src[i].owned && !T.src[i].deferred) tx_src_free((uint32_t)i);
    for (int q = 0; q < 3; q++) T.defpages[q].clear();
    T.gen++;
}
static void tx_diag(decltype(g_tx.d_un) &tab, uint32_t k0, uint32_t k6, uint32_t why)
{
    for (int i = 0; i < 40; i++) {
        auto &a = tab[i];
        if (a.n && !(a.k0 == k0 && a.k6 == k6 && a.why == why)) continue;
        a.k0 = k0; a.k6 = k6; a.why = why; a.n++;
        break;
    }
}
/* the widest rectangle of buffer width bw no two pixels of which share an address (linear reads) */
static inline uint32_t tx_eff_width(int psm, uint32_t bw)
{
    return (psm == GS_PSMT8 || psm == GS_PSMT4) ? (bw >> 1) * 128u : bw * 64u;
}
/* the texture (tbp, tbw, psm, 2^tw0 x 2^th0) by its owners; smax: the newest stamp of its pages */
static TxRes *tx_resolve(gpu_renderer *r, uint32_t tbp, uint32_t tbw, int psm, int tw0, int th0, uint32_t smax)
{
    TxState &T = g_tx;
    uint32_t k0 = tbp | (tbw << 14) | ((uint32_t)psm << 20), k6 = (uint32_t)tw0 | ((uint32_t)th0 << 4);
    uint32_t hsh = (k0 * 0x9E3779B1u) ^ (k6 * 0x85EBCA77u);
    TxRes &e = T.res[(hsh ^ (hsh >> 13)) & 1023u];
    T.n_res++;
    if (e.valid && e.k0 == k0 && e.k6 == k6 && e.smax == smax && e.gen == T.gen) return &e;
    double t0 = now_us();
    T.n_res_calc++;
    memset(&e, 0, sizeof e);
    e.k0 = k0; e.k6 = k6; e.smax = smax; e.gen = T.gen; e.valid = 1;
    int bwk, bhk;
    if (!blk_dims(psm, &bwk, &bhk)) { T.n_unowned[2]++; return &e; }
    const int planes = tx_planes(psm), W = 1 << tw0, H = 1 << th0;
    const uint32_t bw = tbw ? tbw : 1;
    uint64_t hk = 1469598103934665603ull;
    int nown = 0, why = 0, HL = H;
    uint32_t last = 0;
    /* the owners of rows [0, hl): -1, or the first row with a block that has no owner (why: 0 / 1) */
    auto scan = [&](int hl) -> int {
        hk = 1469598103934665603ull;
        nown = 0;
        last = 0;
        for (int y = 0; y < hl; y += bhk)
            for (int x = 0; x < W; x += bwk) {
                uint32_t b = (nr_tc_addr(psm, tbp, bw, (uint32_t)x, (uint32_t)y, NULL) >> 8) & 16383u;
                T.n_res_blocks++;
                if (T.own_ep[b] != tr_epoch(b)) { why = 0; return y; }
                for (int q = 0; q < 3; q++) {
                    if (!((planes >> q) & 1)) continue;
                    uint32_t o = T.own[b * 4u + (uint32_t)q];
                    if (!o) { why = 1; return y; }
                    if (o != last) {
                        int i, m = nown < 4 ? nown : 4;
                        last = o;
                        for (i = 0; i < m; i++) if (e.own[i] == o) break;
                        if (i == m) { if (nown < 4) e.own[nown] = o; if (nown < 5) nown++; }
                    }
                    hk = (hk ^ T.src[o - 1u].oid) * 1099511628211ull;
                }
            }
        return -1;
    };
    int fy = scan(H);
    if (fy >= 0) {
        /* (apicut5, $RG_NR_TEXCLAMP) the rows above the first block without an owner are the texture's
         * uploads (a 512 x 416 atlas, the fonts, the movie frame under TH = 9): owned in those rows; a
         * draw may use it when it samples nothing below them (tx_rows_proven) */
        if (!T.clamp || fy == 0 || fy > 0xFFFF) { T.n_unowned[why]++; tx_diag(T.d_un, k0, k6, (uint32_t)why); T.us_res += now_us() - t0; return &e; }
        HL = fy;
        memset(e.own, 0, sizeof e.own);
        if (scan(HL) >= 0) { T.n_unowned[why]++; T.us_res += now_us() - t0; return &e; }   /* (never: the same blocks) */
        hk = (hk ^ (0xC1A40000ull | (uint64_t)HL)) * 1099511628211ull;
        T.n_res_part++;
    }
    if (nown > 4) T.n_unowned[3]++;
    e.owned = HL < H ? 2 : 1;
    e.hrows = (uint16_t)(HL < H ? HL : 0);
    e.nown = (uint8_t)nown;
    e.key_lo = (uint32_t)hk ^ 0x7E57u;
    e.key_hi = (uint32_t)(hk >> 32);
    if (nown == 1) {
        const TxSrc &s = T.src[e.own[0] - 1u];
        const uint32_t ew = tx_eff_width(psm, bw);
        e.linear = s.rc.psm == psm && s.rc.bp == tbp && (s.rc.bw ? s.rc.bw : 1u) == bw && s.rc.x == 0 && s.rc.y == 0 &&
                   (uint32_t)W <= s.rc.w && (uint32_t)HL <= s.rc.h && s.rc.w <= ew && s.npx == s.rc.w * s.rc.h;
    }
    T.n_res_owned++;
    T.us_res += now_us() - t0;
    return &e;
}
/* (apicut5) the immediate primitives iv sample rows [0, hrows) of their H-row texture only: every
 * vertex's v (texels) lies inside, with the bilinear footprint's half texel (lin) kept off the rows
 * below, and off row -1 when the texture repeats (it would wrap to the last row).  Meshes: not proven */
static bool tx_rows_proven(const GpuImVtx *iv, uint32_t niv, int lin, int clamp_v, int hrows, int H)
{
    if (!iv || !niv) return false;
    float lo = 1e30f, hi = -1e30f;
    for (uint32_t i = 0; i < niv; i++) {
        const float q = iv[i].q;
        if (!(q > 0.0f)) return false;
        const float v = iv[i].t / q * (float)H;
        if (!(v == v)) return false;
        if (v < lo) lo = v;
        if (v > hi) hi = v;
    }
    const float m = lin ? 0.5f : 0.0f;
    return lo >= (clamp_v ? 0.0f : m) && hi <= (float)hrows - m;
}
/* The decoder: the texels CS_decode writes for the draw g (gs_draw.hlsl tex_fetch of level 0 over
 * g.dec_rect, as r | g << 8 | b << 16 | a << 24), from the texture's owners instead of the mirror.
 * clut: the CLUT cells (clut_copy).  NULL: not decodable here (the GPU decodes from the image). */
static const uint32_t *tx_decode(gpu_renderer *r, const GpuNrDraw &g, const TxRes &e, const Derived &d, const uint16_t *clut)
{
    TxState &T = g_tx;
    const GpuDrawCB &cb = g.dec_cb;
    const int psm = d.tpsm, W = g.dec_rect.x1 - g.dec_rect.x0, H = g.dec_rect.y1 - g.dec_rect.y0;
    const uint32_t tbp = d.tbp, bw = d.tbw ? d.tbw : 1;
    if (!e.owned || e.nown < 1 || e.nown > 4 || g.dec_rect.x0 || g.dec_rect.y0 || W <= 0 || H <= 0 || W > 1024 || H > 1024) return NULL;
    if ((int)cb.d[4][0] != psm || cb.d[7][0] != tbp || (cb.d[7][1] != d.tbw && cb.d[7][1] != bw)) return NULL;
    const int bpp = gs_psm_bpp(psm);
    if (!bpp) return NULL;
    double t0 = now_us();
    const uint32_t ta0 = cb.d[6][1], ta1 = cb.d[6][2], aem = cb.d[6][3];
    const uint32_t cpsm = cb.d[4][2] & 15u, csa = (cb.d[4][2] >> 4) & 31u;
    const bool indexed = bpp <= 8;
    auto ex24 = [&](uint32_t c) -> uint32_t { c &= 0xFFFFFFu; return c | (((aem && c == 0) ? 0u : ta0) << 24); };
    auto ex16 = [&](uint32_t c) -> uint32_t {
        uint32_t a = (c & 0x8000u) ? ta1 : ((aem && (c & 0x7FFFu) == 0) ? 0u : ta0);
        return ((c & 31u) << 3) | (((c >> 5) & 31u) << 11) | (((c >> 10) & 31u) << 19) | (a << 24);
    };
    uint32_t lut[256];
    if (indexed) {
        for (uint32_t raw = 0; raw < 256u; raw++) {
            if (cpsm == GS_PSMCT32 || cpsm == GS_PSMCT24) {
                uint32_t i = ((csa & 15u) * 16u + raw) & 255u;
                uint32_t c = (uint32_t)clut[i] | ((uint32_t)clut[i + 256u] << 16);
                lut[raw] = cpsm == GS_PSMCT24 ? ex24(c) : c;
            } else {
                lut[raw] = ex16(clut[(csa * 16u + raw) & 511u]);
            }
        }
    }
    T.out.resize((size_t)W * (size_t)H);
    uint32_t *out = T.out.data();
    /* (apicut5) a texture owned in its first rows: the rows below are never sampled by its draws; zero */
    const int HD = e.owned == 2 && (int)e.hrows < H ? (int)e.hrows : H;
    if (HD < H) memset(out + (size_t)HD * (size_t)W, 0, (size_t)(H - HD) * (size_t)W * 4u);
    if (e.linear) {
        const TxSrc &s = T.src[e.own[0] - 1u];
        const uint8_t *sd = tx_bytes(s);
        const uint32_t sw = s.rc.w;
        for (int y = 0; y < HD; y++) {
            uint32_t *o = out + (size_t)y * (size_t)W;
            const size_t i0 = (size_t)y * sw;
            switch (bpp) {
            case 32: memcpy(o, sd + i0 * 4u, (size_t)W * 4u); break;
            case 24:
                for (int x = 0; x < W; x++) {
                    const uint8_t *p = sd + (i0 + (size_t)x) * 3u;
                    o[x] = ex24((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16));
                }
                break;
            case 16:
                for (int x = 0; x < W; x++) {
                    const uint8_t *p = sd + (i0 + (size_t)x) * 2u;
                    o[x] = ex16((uint32_t)p[0] | ((uint32_t)p[1] << 8));
                }
                break;
            case 8:
                for (int x = 0; x < W; x++) o[x] = lut[sd[i0 + (size_t)x]];
                break;
            default:
                for (int x = 0; x < W; x++) {
                    size_t i = i0 + (size_t)x;
                    o[x] = lut[(sd[i >> 1] >> ((i & 1u) * 4u)) & 15u];
                }
                break;
            }
        }
        T.n_cpu_lin++;
    } else {
        /* the owners swizzled into the scratch words in upload order (each owns whole blocks in
         * its planes: the last writer of a plane of a block is its owner), read with the texture
         * format's block table, then the scratch zeroed again */
        uint32_t ord[4];
        int n = e.nown;
        for (int i = 0; i < n; i++) ord[i] = e.own[i] - 1u;
        for (int i = 1; i < n; i++)
            for (int j = i; j > 0 && T.src[ord[j]].seq < T.src[ord[j - 1]].seq; j--) { uint32_t t = ord[j]; ord[j] = ord[j - 1]; ord[j - 1] = t; }
        static std::vector<uint16_t> kl;
        static std::vector<uint8_t> kt;
        if (kt.empty()) kt.assign(16384, 0);
        BlkScratch &dm = g_bs;   /* (gsm stage B: was r->dm, a 4 MB array) */
        kl.clear();
        const BlkTab *bt = blk_tab(psm);
        const int bwk = (int)bt->bwk, bhk = (int)bt->bhk;
        const uint8_t *nd = xfer_need_begin(psm, tbp, bw, 0, 0, W, HD, bwk, bhk);   /* (bhitch) the blocks read below */
        for (int i = 0; i < n; i++) {
            const TxSrc &s = T.src[ord[i]];
            switch (gs_psm_bpp(s.rc.psm)) {
            case 32: xfer_fill<32>(s.rc, s.rc.psm, tx_bytes(s), s.npx, dm, kt.data(), kl, nd); break;
            case 24: xfer_fill<24>(s.rc, s.rc.psm, tx_bytes(s), s.npx, dm, kt.data(), kl, nd); break;
            case 16: xfer_fill<16>(s.rc, s.rc.psm, tx_bytes(s), s.npx, dm, kt.data(), kl, nd); break;
            case 8: xfer_fill<8>(s.rc, s.rc.psm, tx_bytes(s), s.npx, dm, kt.data(), kl, nd); break;
            default: xfer_fill<4>(s.rc, s.rc.psm, tx_bytes(s), s.npx, dm, kt.data(), kl, nd); break;
            }
        }
        xfer_need_end();
        const uint32_t msk = bt->mask;
        for (int y0 = 0; y0 < HD; y0 += bhk)
            for (int x0 = 0; x0 < W; x0 += bwk) {
                const uint32_t base = (nr_tc_addr(psm, tbp, bw, (uint32_t)x0, (uint32_t)y0, NULL) >> 2) & 0xFFFC0u;
                for (int py = 0; py < bhk && y0 + py < HD; py++) {
                    uint32_t *o = out + (size_t)(y0 + py) * (size_t)W + (size_t)x0;
                    const uint8_t *wr = &bt->word[py * bwk], *sr = &bt->shift[py * bwk];
                    for (int px = 0; px < bwk && x0 + px < W; px++) {
                        uint32_t raw = (dm[2u * (base + wr[px])] >> sr[px]) & msk;
                        o[px] = bpp == 32 ? raw : bpp == 24 ? ex24(raw) : bpp == 16 ? ex16(raw) : lut[raw & 255u];
                    }
                }
            }
        for (uint16_t b : kl) {
            kt[b] = 0;
            dm.zero_block(b);
        }
        T.n_cpu_gen++;
    }
    T.n_cpu_px += (uint64_t)W * (uint64_t)H;
    T.us_dec += now_us() - t0;
    return out;
}
/* ---- (cut10) the image on demand: RG_NR_API >= 8 (docs/NATIVE-RENDER.md "API cut 10") ----------------
 * What still wrote the deferred uploads into the image in normal play (level 7, battle route): target loads of pages an
 * upload went into (59 % of the bytes), local -> local copies (16 %), target write-backs over pages an upload partly
 * holds (24 %).  At level 8:
 *  - $RG_NR_OWNLOAD (default on): a colour target loads a rectangle whose blocks all have owners (sources: uploads,
 *    deferred or not; nothing else wrote them since, no other target holds newer pixels there) from the owners' bytes
 *    (own_raster: the arithmetic of tx_decode's "from blocks" path, raw stored values; from_stored as PS_load_color
 *    does) through the backend's rt_load_px instead of from the image: the deferred uploads stay deferred;
 *  - $RG_NR_OWNCOPY (default on): a local -> local copy (same format, rectangles that do not share a page) of owned
 *    pixels is an upload of those pixels to the destination (mem_xfer_ex: the destination's blocks take a source,
 *    deferred like any upload) instead of a GPU copy inside the image;
 *  - $RG_NR_OWNDRY=1: checks only, counted (the level-7 behaviour).
 * Refusals are counted by reason (exit line "native image on demand (cut10)"). */
static void mem_xfer_ex(gpu_renderer *r, const gs_mem_rect *rc0, const uint8_t *data, uint32_t npx, int copy);
struct C12Ras { std::vector<uint32_t> px; uint32_t tick; };
static struct C12State {   /* (cut12) the owner raster cache; the holder census ($RG_NR_HOLDCENSUS=1) */
    int on = -1, cache = 1, census = 0;
    std::unordered_map<uint64_t, C12Ras> ras;
    uint64_t bytes = 0, cap = 64ull << 20;
    uint64_t hit, miss, evict, hit_px, miss_px;
    double us_hit, us_miss;
    uint64_t cs_loads, cs_px, cs_comp, cs_comp_px, cs_blk_src, cs_blk_tgt, cs_blk_tgt_fmt, cs_blk_tgt_gone, cs_blk_other, cs_wb_ok;
    int comp = 0;   /* $RG_NR_COMPOSE */
    uint64_t co_try, co_ok, co_px, co_copies, co_rasters, co_ref[10];
    double co_us;
} g_c12;
static struct C10State {
    int on = -1, load = 0, copy = 0, dry = 0, lazy = 0;
    uint64_t ld_n, ld_own, ld_px, ld_fail[8], cp_n, cp_own, cp_bytes, cp_fail[8], rs_n, rs_owners;
    uint64_t lz_binds, lz_settles, lz_pages, lz_all;
    double us, lz_us;
} g_c10;
static int c10_on();
static int c10_lazy() { return c10_on() && g_c10.lazy; }
/* (fimage, docs/NATIVE-RENDER.md "Final cut fimage") level 8's image on demand combined with level 9, and the lane's
 * typed operations (fim_*) on top of it.  (emufinal tex p06) always: $RG_NR_IMG / $RG_NR_IMG2 retired */
static void c10_note_bind() { g_c10.lz_binds++; }
/* (cut10) load t's lazy pages among want that nothing marked stale since (those wait for its next bind) */
static void rt_settle(gpu_renderer *r, Rt &t, const Pages &want)
{
    Pages p = t.lazy.and_(want);
    p.sub(t.stale_pages);
    if (!p.any()) return;
    double t0 = now_us();
    g_c10.lz_settles++;
    t3_flush_others(r, &t, p);
    g_c10.lz_pages += (uint64_t)rt_load_page_set(r, t, t.h, p) ? 1u : 0u;
    t.lazy.sub(p);
    t.ver = ++g_t6.ver;   /* (tgt6: copies of its pixels are stale) */
    g_c10.lz_us += now_us() - t0;
}
static void rt_settle_all(gpu_renderer *r, Rt &t) { g_c10.lz_all++; Pages a; a.all(); rt_settle(r, t, a); }
static int c10_on()
{
    C10State &C = g_c10;
    if (C.on < 0) {
        if (g_tx.on < 0) return 0;   /* (decided with the sources, at the first upload: the level is known by then) */
        C.on = nr_imm_on() && g_tx.on > 0;   /* (cut11) a level set: 9 = 7 + the typed state, not 8; (fimage) $RG_NR_IMG=1: 9 + the image on demand */
        const char *e = getenv("RG_NR_OWNLOAD"); C.load = C.on && !(e && e[0] == '0');
        e = getenv("RG_NR_OWNCOPY"); C.copy = C.on && !(e && e[0] == '0');
        e = getenv("RG_NR_OWNDRY"); C.dry = C.on && e && e[0] == '1';
        e = getenv("RG_NR_LAZYLOAD"); C.lazy = C.on && e && e[0] == '1';   /* (p5: off by default, out/cut10/RESUME.md) */
        e = getenv("RG_NR_RASCACHE"); g_c12.cache = !(e && e[0] == '0');   /* (cut12) */
        e = getenv("RG_NR_RASCACHE_MB"); if (e && *e) g_c12.cap = (uint64_t)atoi(e) << 20;
        e = getenv("RG_NR_HOLDCENSUS"); g_c12.census = C.on && e && e[0] == '1';
        e = getenv("RG_NR_COMPOSE"); g_c12.comp = C.on && C.load && !(e && e[0] == '0');
        g_c12_hold_on = C.on;
        g_c12.on = C.on;
    }
    return C.on;
}
/* the raw stored values (as gs_read_pixel returns them) of rectangle (x0, y0, w, h) of buffer (bp, bw, psm), from the
 * owners of its blocks; 0 = not every block of it has an owner in the format's planes (why: 1 stale block, 2 no owner,
 * 3 format, 4 more than 64 owners, 5 geometry) */
static int own_raster(gpu_renderer *r, uint32_t bp, uint32_t bw, int psm, int x0, int y0, int w, int h, uint32_t *out, int *why,
                      uint64_t *keyo = NULL)   /* (fimage2) keyo: the raster's key only (the cache on), nothing built */
{
    TxState &T = g_tx;
    int bwk, bhk;
    *why = 3;
    if (!blk_dims(psm, &bwk, &bhk) || !gs_psm_bpp(psm)) return 0;
    *why = 5;
    if (w <= 0 || h <= 0 || x0 < 0 || y0 < 0 || x0 + w > 2048 || y0 + h > 2048) return 0;
    if (bw == 0) bw = 1;
    const int planes = tx_planes(psm);
    static std::vector<uint32_t> owners;
    owners.clear();
    uint32_t last = 0;
    for (int by = y0 / bhk; by <= (y0 + h - 1) / bhk; by++)
        for (int bx = x0 / bwk; bx <= (x0 + w - 1) / bwk; bx++) {
            const uint32_t b = (nr_tc_addr(psm, bp, bw, (uint32_t)(bx * bwk), (uint32_t)(by * bhk), NULL) >> 8) & 16383u;
            if (T.own_ep[b] != tr_epoch(b)) { *why = 1; return 0; }
            for (int q = 0; q < 3; q++) {
                if (!((planes >> q) & 1)) continue;
                const uint32_t o = T.own[b * 4u + (uint32_t)q];
                if (!o) { *why = 2; return 0; }
                if (o == last) continue;
                last = o;
                size_t i = 0;
                for (; i < owners.size(); i++) if (owners[i] == o) break;
                if (i == owners.size()) {
                    if (owners.size() >= 64) { *why = 4; return 0; }
                    owners.push_back(o);
                }
            }
        }
    /* the owners swizzled into the scratch words in upload order (tx_decode's "from blocks"), read, zeroed again */
    for (size_t i = 1; i < owners.size(); i++)
        for (size_t j = i; j > 0 && T.src[owners[j] - 1u].seq < T.src[owners[j - 1] - 1u].seq; j--) std::swap(owners[j], owners[j - 1]);
    /* (cut12) the raster is a function of the owners' contents and geometries in upload order (oid) and the rectangle:
     * cached by that key, built once per upload content, not per load ($RG_NR_RASCACHE=0: off) */
    uint64_t rkey = 0;
    if (keyo && !g_c12.cache) { *why = 6; return 0; }   /* (fimage2) */
    if (g_c12.cache) {
        uint64_t kv[8] = { (uint64_t)psm | ((uint64_t)bp << 8) | ((uint64_t)bw << 24), (uint64_t)(uint32_t)x0 | ((uint64_t)(uint32_t)y0 << 32),
                           (uint64_t)(uint32_t)w | ((uint64_t)(uint32_t)h << 32), 0, 0, 0, 0, 0 };
        XXH64_state_t st;
        XXH64_reset(&st, 0x6375743132ull);
        XXH64_update(&st, kv, sizeof kv);
        for (uint32_t o : owners) {
            const TxSrc &s = T.src[o - 1u];
            uint64_t g[3] = { s.oid, (uint64_t)s.rc.bp | ((uint64_t)s.rc.bw << 16) | ((uint64_t)s.rc.psm << 24) | ((uint64_t)s.rc.x << 32),
                              (uint64_t)s.rc.y | ((uint64_t)s.rc.w << 16) | ((uint64_t)s.rc.h << 32) | ((uint64_t)s.planes << 48) };
            XXH64_update(&st, g, sizeof g);
        }
        rkey = XXH64_digest(&st) | 1u;
        if (keyo) { *keyo = rkey; *why = 0; return 1; }   /* (fimage2) */
        auto it = g_c12.ras.find(rkey);
        if (it != g_c12.ras.end() && it->second.px.size() == (size_t)w * (size_t)h) {
            memcpy(out, it->second.px.data(), it->second.px.size() * sizeof(uint32_t));
            it->second.tick = (uint32_t)g_filt_frame;
            g_c12.hit++;
            g_c12.hit_px += (uint64_t)w * (uint64_t)h;
            g_c10.rs_owners += owners.size();
            *why = 0;
            return 1;
        }
    }
    static std::vector<uint16_t> kl;
    static std::vector<uint8_t> kt;
    if (kt.empty()) kt.assign(16384, 0);
    BlkScratch &dm = g_bs;   /* (gsm stage B: was r->dm, a 4 MB array) */
    kl.clear();
    static int slow_us = -1;   /* (bhitch) $RG_NR_OWNSLOW=us: report raster misses slower than that (measurement) */
    if (slow_us < 0) { const char *e = getenv("RG_NR_OWNSLOW"); slow_us = e && *e ? atoi(e) : 0; }
    const double ts0 = slow_us ? now_us() : 0.0;
    uint64_t opx = 0;
    /* (bhitch) the owners swizzled into the blocks the rectangle reads only ($RG_NR_OWNFILL=0: every block of every
     * owner, as before: a 192x32 load of a 983,040-pixel upload took ~6 ms, 4-6 loads a frame at the battle results) */
    const uint8_t *nd = xfer_need_begin(psm, bp, bw, x0, y0, w, h, bwk, bhk);
    for (uint32_t o : owners) {
        if (slow_us) opx += T.src[o - 1u].npx;
        const TxSrc &s = T.src[o - 1u];
        switch (gs_psm_bpp(s.rc.psm)) {
        case 32: xfer_fill<32>(s.rc, s.rc.psm, tx_bytes(s), s.npx, dm, kt.data(), kl, nd); break;
        case 24: xfer_fill<24>(s.rc, s.rc.psm, tx_bytes(s), s.npx, dm, kt.data(), kl, nd); break;
        case 16: xfer_fill<16>(s.rc, s.rc.psm, tx_bytes(s), s.npx, dm, kt.data(), kl, nd); break;
        case 8: xfer_fill<8>(s.rc, s.rc.psm, tx_bytes(s), s.npx, dm, kt.data(), kl, nd); break;
        default: xfer_fill<4>(s.rc, s.rc.psm, tx_bytes(s), s.npx, dm, kt.data(), kl, nd); break;
        }
    }
    xfer_need_end();
    const BlkTab *bt = blk_tab(psm);
    const uint32_t msk = bt->mask;
    for (int y = y0; y < y0 + h; y++) {
        uint32_t *o = out + (size_t)(y - y0) * (size_t)w;
        const int py = y & (bhk - 1);
        int bxl = -1;
        uint32_t base = 0;
        for (int x = x0; x < x0 + w; x++) {
            const int bx = x / bwk;
            if (bx != bxl) { base = (nr_tc_addr(psm, bp, bw, (uint32_t)(bx * bwk), (uint32_t)(y & ~(bhk - 1)), NULL) >> 2) & 0xFFFC0u; bxl = bx; }
            const int px = x & (bwk - 1);
            o[x - x0] = (dm[2u * (base + bt->word[py * bwk + px])] >> bt->shift[py * bwk + px]) & msk;
        }
    }
    for (uint16_t b : kl) {
        kt[b] = 0;
        dm.zero_block(b);
    }
    if (rkey) {   /* (cut12) keep it; over the cap: the ones not used for 2 frames go, else all */
        const uint64_t nb = (uint64_t)w * (uint64_t)h * 4u;
        if (g_c12.bytes + nb > g_c12.cap) {
            const uint32_t fr = (uint32_t)g_filt_frame;
            for (auto i = g_c12.ras.begin(); i != g_c12.ras.end();)
                if (g_c12.bytes + nb > g_c12.cap / 2 && i->second.tick + 2u < fr) { g_c12.bytes -= i->second.px.size() * 4u; g_c12.evict++; i = g_c12.ras.erase(i); }
                else ++i;
            if (g_c12.bytes + nb > g_c12.cap) { g_c12.evict += g_c12.ras.size(); g_c12.ras.clear(); g_c12.bytes = 0; }
        }
        if (nb <= g_c12.cap / 4) {
            C12Ras &c = g_c12.ras[rkey];
            c.px.assign(out, out + (size_t)w * (size_t)h);
            c.tick = (uint32_t)g_filt_frame;
            g_c12.bytes += nb;
        }
        g_c12.miss++;
        g_c12.miss_px += (uint64_t)w * (uint64_t)h;
    }
    if (slow_us && now_us() - ts0 >= slow_us)
        fprintf(stderr, "OWNSLOW us=%.0f rect=%dx%d@%d,%d psm=%d bp=%u bw=%u owners=%zu owner_px=%llu cached=%d\n", now_us() - ts0, w, h,
                x0, y0, psm, bp, bw, owners.size(), (unsigned long long)opx, rkey != 0);
    g_c10.rs_n++;
    g_c10.rs_owners += owners.size();
    *why = 0;
    return 1;
}
/* (cut12, $RG_NR_HOLDCENSUS=1) a load of t's rectangle rc the owners refused: per block, a source owns it (every plane),
 * or a target's write-back wrote it last and that target is still there with the load's format (a GPU copy at the
 * internal resolution could stand for the image), or a target of another format / one gone, or something else (a
 * copy, a CLUT load, never written) */
static void c12_census(gpu_renderer *r, const Rt &t, const GpuRect &rc)
{
    C12State &K = g_c12;
    TxState &T = g_tx;
    int bwk, bhk;
    if (!blk_dims(t.psm, &bwk, &bhk) || !g_c12_hold_on) return;
    const int planes = tx_planes(t.psm);
    const uint32_t bw = t.bw ? t.bw : 1;
    uint64_t src = 0, tgt = 0, fmt = 0, gone = 0, oth = 0;
    for (int by = rc.y0 / bhk; by <= (rc.y1 - 1) / bhk; by++)
        for (int bx = rc.x0 / bwk; bx <= (rc.x1 - 1) / bwk; bx++) {
            const uint32_t b = (nr_tc_addr(t.psm, t.bp, bw, (uint32_t)(bx * bwk), (uint32_t)(by * bhk), NULL) >> 8) & 16383u;
            int owned = T.own_ep[b] == tr_epoch(b);
            for (int q = 0; q < 3 && owned; q++) if (((planes >> q) & 1) && !T.own[b * 4u + (uint32_t)q]) owned = 0;
            if (owned) { src++; continue; }
            if (const uint32_t hid = c12_hold_of(b)) {
                const Rt *x = NULL;
                for (const Rt &y : r->rts) if ((uint32_t)y.id + 1u == hid) { x = &y; break; }
                if (!x) gone++;
                else if (x->psm != t.psm || x->depth != t.depth) fmt++;
                else tgt++;
                continue;
            }
            oth++;
        }
    const uint64_t px = (uint64_t)(rc.x1 - rc.x0) * (uint64_t)(rc.y1 - rc.y0);
    K.cs_loads++;
    K.cs_px += px;
    if (!fmt && !gone && !oth) { K.cs_comp++; K.cs_comp_px += px; }
    K.cs_blk_src += src; K.cs_blk_tgt += tgt; K.cs_blk_tgt_fmt += fmt; K.cs_blk_tgt_gone += gone; K.cs_blk_other += oth;
}
/* (cut12) $RG_NR_COMPOSE: t's rectangle rc made from its blocks' holders, page by page, without the image: a page part all
 * of whose blocks one target holds -- dirty there, the block inside its dirty box (its write-back would write it), or
 * the target whose write-back wrote the block last and that has not changed since -- is copied from that target at the
 * internal resolution (rt_copy); a page part every block of which uploads own is loaded from the owners' cached raster
 * (rt_load_px).  Anything else (two dirty targets in a page, a block partly inside a dirty box, a holder of another
 * format / stale / gone, a block nobody holds, CT24 / CT16 / depth, the backend) refuses the rectangle: the image path.
 * Refusals by reason: [0] format, [1] two dirty targets, [2] partial block, [3] holder format / stale, [4] no holder,
 * [5] mixed page, [6] geometry, [7] backend copy, [8] backend load, [9] raster */
static int c12_comp() { return c10_on() && g_c12.comp; }
static int c12_try(gpu_renderer *r, Rt &t, const GpuRect &rc)
{
    C12State &K = g_c12;
    if (!c12_comp()) return 0;
    const double t0 = now_us();
    K.co_try++;
#define C12_REF(k) do { K.co_ref[k]++; K.co_us += now_us() - t0; return 0; } while (0)
    if (t.depth || t.psm != GS_PSMCT32 || (t.bp & 31)) C12_REF(0);
    int pw, ph, bwk, bhk;
    uint32_t bwp;
    page_geom(t.psm, t.bw, &pw, &ph, &bwp);
    if (!blk_dims(t.psm, &bwk, &bhk) || !bwp || rc.x1 <= rc.x0 || rc.y1 <= rc.y0) C12_REF(6);
    TxState &T = g_tx;
    struct Part { GpuRect d; int sid; int sx, sy; };   /* sid: the holder's backend id, -1 the uploads */
    static std::vector<Part> parts;
    parts.clear();
    for (int py = rc.y0 / ph; py <= (rc.y1 - 1) / ph; py++)
        for (int pc = rc.x0 / pw; pc <= (rc.x1 - 1) / pw; pc++) {
            const GpuRect pr = { std::max(rc.x0, pc * pw), std::max(rc.y0, py * ph), std::min(rc.x1, (pc + 1) * pw), std::min(rc.y1, (py + 1) * ph) };
            const uint32_t pg = (t.bp / 32u + (uint32_t)py * bwp + (uint32_t)pc) & 511u;
            const Rt *dx = NULL;
            int nd = 0;
            for (const Rt &x : r->rts) if (&x != &t && x.has_dirty && x.dirty_pages.get(pg)) { dx = &x; nd++; }
            if (nd > 1) C12_REF(1);
            int dsx = 0, dsy = 0;
            if (dx) rt_page_xy(*dx, pg, &dsx, &dsy);
            const Rt *hold = NULL;
            int src = 0, any = 0;
            for (int by = pr.y0 / bhk; by <= (pr.y1 - 1) / bhk; by++)
                for (int bx = pr.x0 / bwk; bx <= (pr.x1 - 1) / bwk; bx++) {
                    const uint32_t b = (nr_tc_addr(t.psm, t.bp, t.bw, (uint32_t)(bx * bwk), (uint32_t)(by * bhk), NULL) >> 8) & 16383u;
                    const Rt *h = NULL;
                    int s = 0;
                    if (dx) {   /* inside the dirty box (its coordinates: the same offset in the page) */
                        const int x0 = dsx + bx * bwk - pc * pw, y0 = dsy + by * bhk - py * ph;
                        const int in = x0 >= dx->dirty.x0 && y0 >= dx->dirty.y0 && x0 + bwk <= dx->dirty.x1 && y0 + bhk <= dx->dirty.y1;
                        const int out = x0 + bwk <= dx->dirty.x0 || y0 + bhk <= dx->dirty.y0 || x0 >= dx->dirty.x1 || y0 >= dx->dirty.y1;
                        if (!in && !out) C12_REF(2);
                        if (in) h = dx;
                    }
                    if (!h && g_c12_hold_on && c12_hold_of(b)) {
                        const uint32_t hid = c12_hold_of(b);
                        for (const Rt &y : r->rts) if ((uint32_t)y.id + 1u == hid) { h = &y; break; }
                        if (!h || h == &t) C12_REF(4);
                    }
                    if (!h) {
                        if (T.own_ep[b] != tr_epoch(b)) C12_REF(4);
                        for (int q = 0; q < 3; q++) if (!T.own[b * 4u + (uint32_t)q]) C12_REF(4);
                        s = 1;
                    } else if (h->psm != t.psm || h->depth || (h->bp & 31) || (h->stale && h->stale_pages.get(pg)) || h->lazy.get(pg)) {
                        C12_REF(3);
                    }
                    if (any && (s != src || h != hold)) C12_REF(5);
                    any = 1; src = s; hold = h;
                }
            Part p = { pr, -1, 0, 0 };
            if (hold) {
                int hx, hy;
                rt_page_xy(*hold, pg, &hx, &hy);
                p.sid = hold->id;
                p.sx = hx + pr.x0 - pc * pw;
                p.sy = hy + pr.y0 - py * ph;
                if (p.sx + (pr.x1 - pr.x0) > hold->w || p.sy + (pr.y1 - pr.y0) > hold->h_alloc) C12_REF(6);
            }
            /* along a row: the next page part of the same holder, contiguous in both, extends the last */
            if (!parts.empty()) {
                Part &l = parts.back();
                if (l.sid == p.sid && l.d.y0 == p.d.y0 && l.d.y1 == p.d.y1 && l.d.x1 == p.d.x0 &&
                    (p.sid < 0 || (l.sy == p.sy && l.sx + (l.d.x1 - l.d.x0) == p.sx))) { l.d.x1 = p.d.x1; continue; }
            }
            parts.push_back(p);
        }
    /* the uploads' parts first (a refusal there leaves t as it was: the image path loads all of rc), then the copies */
    static std::vector<uint32_t> px;
    for (const Part &p : parts) {
        if (p.sid >= 0) continue;
        const int w = p.d.x1 - p.d.x0, h = p.d.y1 - p.d.y0;
        int why = 0;
        px.resize((size_t)w * (size_t)h);
        if (!own_raster(r, t.bp, t.bw, t.psm, p.d.x0, p.d.y0, w, h, px.data(), &why)) C12_REF(9);
        if (!r->be->rt_load_px(t.id, p.d, px.data())) C12_REF(8);
        K.co_rasters++;
    }
    for (const Part &p : parts) {
        if (p.sid < 0) continue;
        const GpuRect sr = { p.sx, p.sy, p.sx + (p.d.x1 - p.d.x0), p.sy + (p.d.y1 - p.d.y0) };
        if (!r->be->rt_copy(t.id, p.d.x0, p.d.y0, p.sid, sr)) C12_REF(7);
        K.co_copies++;
    }
#undef C12_REF
    K.co_ok++;
    K.co_px += (uint64_t)(rc.x1 - rc.x0) * (uint64_t)(rc.y1 - rc.y0);
    K.co_us += now_us() - t0;
    return 1;
}
/* (fimage) t's rectangle rc that the holders could not compose, with other targets
 * dirty in its pages: the image's pixels (as they are: those targets not written to it), then each such target's dirty
 * box over them page part by page part (rt_copy at the internal resolution), older draws first -- what writing them to the
 * image in draw order and loading would give.  Every dirty target there must be a colour target of t's format, page
 * aligned, current in those pages (not stale, not lazy), its part inside its rows; else 0 and nothing done (the image
 * path).  Refusals: [0] t's kind, [1] a target's format / kind, [2] stale there, [3] geometry, [4] too many parts,
 * [5] backend */
static struct { uint64_t asked, done, none, copies, ref[6]; } g_fov;
static int fim_overlay(gpu_renderer *r, Rt &t, const GpuRect &rc)
{
    if (!fim_up() || !c12_comp()) return 0;
    const Pages lp = pages_of(t.bp, t.bw, t.psm, rc.x0, rc.y0, rc.x1, rc.y1);
    static std::vector<Rt *> xs;
    xs.clear();
    for (Rt &x : r->rts) if (&x != &t && rt_dirty_in(x, lp)) xs.push_back(&x);
    if (xs.empty()) return 0;   /* (nothing to save: the image path writes nothing first) */
    g_fov.asked++;
#define FOV_REF(k) do { g_fov.ref[k]++; return 0; } while (0)
    if (t.depth || (t.bp & 31) || t.psm != GS_PSMCT32) FOV_REF(0);
    std::sort(xs.begin(), xs.end(), [](const Rt *a, const Rt *b) { return a->seq < b->seq; });
    struct Cp { int sid; GpuRect s; int dx, dy; };
    static std::vector<Cp> cps;
    cps.clear();
    int pw, ph;
    uint32_t bwp;
    page_geom(t.psm, t.bw, &pw, &ph, &bwp);
    if (!bwp) FOV_REF(0);
    for (Rt *xp : xs) {
        const Rt &x = *xp;
        if (x.depth || x.psm != t.psm || (x.bp & 31)) FOV_REF(1);
        for (int py = rc.y0 / ph; py <= (rc.y1 - 1) / ph; py++)
            for (int pc = rc.x0 / pw; pc <= (rc.x1 - 1) / pw; pc++) {
                const uint32_t pg = (t.bp / 32u + (uint32_t)py * bwp + (uint32_t)pc) & 511u;
                if (!x.dirty_pages.get(pg)) continue;
                if ((x.stale && x.stale_pages.get(pg)) || x.lazy.get(pg)) FOV_REF(2);
                if (!x.pages.get(pg)) FOV_REF(3);
                int hx, hy;
                rt_page_xy(x, pg, &hx, &hy);
                /* the page part of rc in t, in x's coordinates, cut by x's dirty box */
                const int tx0 = std::max(rc.x0, pc * pw), ty0 = std::max(rc.y0, py * ph);
                const int tx1 = std::min(rc.x1, (pc + 1) * pw), ty1 = std::min(rc.y1, (py + 1) * ph);
                const int ox = hx - pc * pw, oy = hy - py * ph;   /* x coordinate = t coordinate + (ox, oy) */
                GpuRect s = { std::max(tx0 + ox, x.dirty.x0), std::max(ty0 + oy, x.dirty.y0), std::min(tx1 + ox, x.dirty.x1),
                              std::min(ty1 + oy, x.dirty.y1) };
                if (s.x1 <= s.x0 || s.y1 <= s.y0) continue;
                if (s.x1 > x.w || s.y1 > x.h_alloc || s.x0 < 0 || s.y0 < 0) FOV_REF(3);
                if (cps.size() >= 4096) FOV_REF(4);
                cps.push_back(Cp{ x.id, s, s.x0 - ox, s.y0 - oy });
            }
    }
    r->be->rt_load(t.id, t.bp, t.bw, t.psm, rc);
    fimt_add(1, t.psm, rc);
    for (const Cp &c : cps) {
        if (!r->be->rt_copy(t.id, c.dx, c.dy, c.sid, c.s)) {
            /* (cannot happen for colour targets of one format on either backend; the image path then, all of it) */
            g_fov.ref[5]++;
            for (Rt *xp : xs) { WbCause wc(WBC_LOAD); rt_writeback(r, *xp); }
            r->be->rt_load(t.id, t.bp, t.bw, t.psm, rc);
            fimt_add(1, t.psm, rc);
            return 1;
        }
        g_fov.copies++;
    }
#undef FOV_REF
    if (cps.empty()) g_fov.none++;
    g_fov.done++;
    return 1;
}
/* (cut10) target t's rectangle rc from the owners (the caller made other targets' pixels there current first); 1 = loaded */
static int c10_load(gpu_renderer *r, Rt &t, const GpuRect &rc)
{
    C10State &C = g_c10;
    if (!c10_on() || !C.load) return 0;
    double t0 = now_us();
    C.ld_n++;
    const int w = rc.x1 - rc.x0, h = rc.y1 - rc.y0;
    if (t.depth || !(t.psm == GS_PSMCT32 || t.psm == GS_PSMCT24 || psm_is16(t.psm))) { C.ld_fail[6]++; return 0; }
    static std::vector<uint32_t> px;
    px.resize((size_t)(w > 0 ? w : 0) * (size_t)(h > 0 ? h : 0));
    int why = 0;
    if (!own_raster(r, t.bp, t.bw, t.psm, rc.x0, rc.y0, w, h, px.data(), &why)) {
        C.ld_fail[why]++;
        if (g_c12.census && (why == 1 || why == 2)) c12_census(r, t, rc);   /* (cut12) */
        C.us += now_us() - t0;
        return 0;
    }
    /* PS_load_color's from_stored */
    if (t.psm == GS_PSMCT24) for (uint32_t &v : px) v &= 0xFFFFFFu;
    else if (psm_is16(t.psm))
        for (uint32_t &v : px)
            v = ((v & 31u) << 3) | (((v >> 5) & 31u) << 11) | (((v >> 10) & 31u) << 19) | ((v & 0x8000u) ? 0x80000000u : 0u);
    if (C.dry) { C.ld_own++; C.us += now_us() - t0; return 0; }
    if (!r->be->rt_load_px(t.id, rc, px.data())) { C.ld_fail[7]++; C.us += now_us() - t0; return 0; }
    C.ld_own++;
    C.ld_px += (uint64_t)w * (uint64_t)h;
    C.us += now_us() - t0;
    return 1;
}
/* (cut10) a local -> local copy s -> d of owned pixels as an upload of them to d; 1 = done */
static int c10_copy(gpu_renderer *r, const gs_mem_rect *s, const gs_mem_rect &d, const Pages &sp, const Pages &dp)
{
    C10State &C = g_c10;
    if (!c10_on() || !C.copy) return 0;
    double t0 = now_us();
    C.cp_n++;
    if (s->psm != d.psm) { C.cp_fail[6]++; return 0; }
    if (sp.overlaps(dp)) { C.cp_fail[7]++; return 0; }
    const int w = (int)s->w, h = (int)s->h, bpp = gs_psm_bpp(s->psm);
    if (d.x + d.w > 2048u || d.y + d.h > 2048u) { C.cp_fail[5]++; return 0; }
    static std::vector<uint32_t> px;
    static std::vector<uint8_t> by;
    px.resize((size_t)w * (size_t)h);
    int why = 0;
    if (!own_raster(r, s->bp, s->bw ? s->bw : 1, s->psm, (int)s->x, (int)s->y, w, h, px.data(), &why)) { C.cp_fail[why]++; C.us += now_us() - t0; return 0; }
    if (C.dry) { C.cp_own++; C.us += now_us() - t0; return 0; }
    const size_t npx = px.size();
    by.assign((npx * (size_t)bpp + 7) / 8, 0);
    for (size_t i = 0; i < npx; i++) {
        const uint32_t v = px[i];
        switch (bpp) {
        case 32: memcpy(&by[i * 4], &v, 4); break;
        case 24: by[i * 3] = (uint8_t)v; by[i * 3 + 1] = (uint8_t)(v >> 8); by[i * 3 + 2] = (uint8_t)(v >> 16); break;
        case 16: by[i * 2] = (uint8_t)v; by[i * 2 + 1] = (uint8_t)(v >> 8); break;
        case 8: by[i] = (uint8_t)v; break;
        default: by[i >> 1] |= (uint8_t)((v & 15u) << ((i & 1) * 4)); break;
        }
    }
    mem_xfer_ex(r, &d, by.data(), (uint32_t)npx, 1);
    C.cp_own++;
    C.cp_bytes += by.size();
    C.us += now_us() - t0;
    return 1;
}
static void c10_stats(FILE *f)
{
    const C10State &C = g_c10;
    if (C.on <= 0) return;
    fprintf(f, "native image on demand (cut10, RG_NR_API >= 8; load %d copy %d dry %d): target loads asked %llu, from the owners %llu (%llu px), "
               "refused: stale block %llu, no owner %llu, format %llu, owners > 64 %llu, geometry %llu, target format %llu, backend %llu; "
               "copies asked %llu, as uploads %llu (%llu KB), refused: stale block %llu, no owner %llu, format %llu, owners > 64 %llu, "
               "geometry %llu, formats differ %llu, rectangles share a page %llu; rasters %llu (%llu owners), %.1f ms\n",
            C.load, C.copy, C.dry, (unsigned long long)C.ld_n, (unsigned long long)C.ld_own, (unsigned long long)C.ld_px,
            (unsigned long long)C.ld_fail[1], (unsigned long long)C.ld_fail[2], (unsigned long long)C.ld_fail[3], (unsigned long long)C.ld_fail[4],
            (unsigned long long)C.ld_fail[5], (unsigned long long)C.ld_fail[6], (unsigned long long)C.ld_fail[7], (unsigned long long)C.cp_n,
            (unsigned long long)C.cp_own, (unsigned long long)(C.cp_bytes >> 10), (unsigned long long)C.cp_fail[1], (unsigned long long)C.cp_fail[2],
            (unsigned long long)C.cp_fail[3], (unsigned long long)C.cp_fail[4], (unsigned long long)C.cp_fail[5], (unsigned long long)C.cp_fail[6],
            (unsigned long long)C.cp_fail[7], (unsigned long long)C.rs_n, (unsigned long long)C.rs_owners, C.us / 1000.0);
    if (g_c12.on > 0) {   /* (cut12) */
        const C12State &K = g_c12;
        fprintf(f, "native image on demand (cut12): owner rasters cached (RG_NR_RASCACHE=%d, cap %llu MB): hits %llu (%llu px), built %llu "
                   "(%llu px), evicted %llu, kept %llu KB; holder census (RG_NR_HOLDCENSUS=%d): refused loads %llu (%llu px), composable "
                   "from sources + live targets of the format %llu (%llu px); blocks: source %llu, target %llu, target of another format "
                   "%llu, target gone %llu, other %llu\n",
                K.cache, (unsigned long long)(K.cap >> 20), (unsigned long long)K.hit, (unsigned long long)K.hit_px, (unsigned long long)K.miss,
                (unsigned long long)K.miss_px, (unsigned long long)K.evict, (unsigned long long)(K.bytes >> 10), K.census,
                (unsigned long long)K.cs_loads, (unsigned long long)K.cs_px, (unsigned long long)K.cs_comp, (unsigned long long)K.cs_comp_px,
                (unsigned long long)K.cs_blk_src, (unsigned long long)K.cs_blk_tgt, (unsigned long long)K.cs_blk_tgt_fmt,
                (unsigned long long)K.cs_blk_tgt_gone, (unsigned long long)K.cs_blk_other);
        fprintf(f, "native image on demand (cut12): loads composed from the holders (RG_NR_COMPOSE=%d): asked %llu, composed %llu (%llu px; "
                   "%llu copies, %llu rasters), refused: format %llu, two dirty targets %llu, partial block %llu, holder format / stale %llu, "
                   "no holder %llu, mixed page %llu, geometry %llu, backend copy %llu, backend load %llu, raster %llu; %.1f ms\n",
                K.comp, (unsigned long long)K.co_try, (unsigned long long)K.co_ok, (unsigned long long)K.co_px, (unsigned long long)K.co_copies,
                (unsigned long long)K.co_rasters, (unsigned long long)K.co_ref[0], (unsigned long long)K.co_ref[1], (unsigned long long)K.co_ref[2],
                (unsigned long long)K.co_ref[3], (unsigned long long)K.co_ref[4], (unsigned long long)K.co_ref[5], (unsigned long long)K.co_ref[6],
                (unsigned long long)K.co_ref[7], (unsigned long long)K.co_ref[8], (unsigned long long)K.co_ref[9], K.co_us / 1000.0);
    }
    fprintf(f, "native image on demand (cut10): loads on touch (RG_NR_LAZYLOAD=%d): binds that left stale pages unloaded %llu, "
               "settles %llu (whole-target %llu), %.1f ms\n", C.lazy, (unsigned long long)C.lz_binds, (unsigned long long)C.lz_settles,
            (unsigned long long)C.lz_all, C.lz_us / 1000.0);
}

/* ---- (apicut5) palettes as sources (the scheme: at TxPal above) ---- */
static const TxPal *tx_pal_q(gpu_renderer *r, uint32_t cbp, int cpsm, int csm, uint32_t csa, uint32_t n);
static const TxPal *tx_pal(gpu_renderer *r, uint32_t cbp, int cpsm, int csm, uint32_t csa, uint32_t n)
{
    const uint64_t c0 = g_txp.n_calc;
    const TxPal *e = tx_pal_q(r, cbp, cpsm, csm, csa, n);
    return e;
}
static const TxPal *tx_pal_q(gpu_renderer *r, uint32_t cbp, int cpsm, int csm, uint32_t csa, uint32_t n)
{
    TxState &T = g_tx;
    TxPalState &P = g_txp;
    const uint32_t k = (cbp & 0x3FFFu) | ((uint32_t)(cpsm & 15) << 14) | ((csa & 31u) << 18) | ((uint32_t)(n == 256u) << 23) |
                       ((uint32_t)(csm & 1) << 24);
    TxPal &e = P.memo[((k * 0x9E3779B1u) >> 13) & 255u];
    P.n_q++;
    if (e.valid && e.k == k && e.gen == T.gen) {
        /* targets holding newer pixels in the palette's pages go to the image first (as a load did): the
         * block epochs then say whether the upload still stands */
        if (upd_fast()) {   /* (updedup) the same test as below on the two pages, without the page sets */
            const uint32_t p0 = e.pg[0], p1 = e.pg[1];
            for (Rt &t : r->rts)
                if (t.has_dirty && (t.dirty_pages.get(p0) || t.dirty_pages.get(p1))) { WbCause wc(WBC_CLUT); rt_writeback(r, t); P.n_wb++; }
        } else {
        Pages pp;
        pp.clear();
        pp.set(e.pg[0]);
        pp.set(e.pg[1]);
        for (Rt &t : r->rts)
            if (rt_dirty_in(t, pp)) { WbCause wc(WBC_CLUT); rt_writeback(r, t); P.n_wb++; }
        }
        uint32_t st = std::max(tr_page_stamp(e.pg[0]), tr_page_stamp(e.pg[1]));
        if (st == e.stamp) return &e;
    }
    P.n_calc++;
    memset(&e, 0, sizeof e);
    e.k = k; e.gen = T.gen; e.valid = 1;
    const int is32 = cpsm == GS_PSMCT32 || cpsm == GS_PSMCT24, spsm = is32 ? GS_PSMCT32 : cpsm;
    const uint32_t pw = n == 256u ? 16u : 8u, ph = n == 256u ? 16u : 2u;
    auto fail = [&](int why) -> const TxPal * {
        e.why = (uint8_t)why;
        if (why < 4 && tx_pal_loadsrc(r, e, k, cbp, cpsm, csa, n)) { P.n_ld_why[why]++; return &e; }   /* (funpack2) */
        P.n_fail[why]++;
        for (int i = 0; i < 24; i++) {
            auto &a = P.d_fail[i];
            if (a.n && !(a.k == k && a.why == (uint32_t)why)) continue;
            a.k = k; a.why = (uint32_t)why; a.n++;
            break;
        }
        return &e;
    };
    int bwk, bhk;
    /* the pages first (the memo's validity), whatever comes of it */
    if (!blk_dims(spsm, &bwk, &bhk) || !(spsm == GS_PSMCT32 || spsm == GS_PSMCT16 || spsm == GS_PSMCT16S)) {
        e.pg[0] = e.pg[1] = (uint16_t)((cbp >> 5) & 511u);
        e.stamp = tr_page_stamp(e.pg[0]);
        return fail(4);
    }
    uint32_t bl[4], nb = 0;
    for (uint32_t y = 0; y < ph; y += (uint32_t)bhk)
        for (uint32_t x = 0; x < pw; x += (uint32_t)bwk)
            if (nb < 4) bl[nb++] = (nr_tc_addr(spsm, cbp, 1, x, y, NULL) >> 8) & 16383u;
    e.pg[0] = (uint16_t)(bl[0] >> 5);
    e.pg[1] = (uint16_t)(bl[nb - 1u] >> 5);
    {
        Pages pp;
        pp.clear();
        pp.set(e.pg[0]);
        pp.set(e.pg[1]);
        for (Rt &t : r->rts)
            if (rt_dirty_in(t, pp)) { WbCause wc(WBC_CLUT); rt_writeback(r, t); P.n_wb++; }
    }
    e.stamp = std::max(tr_page_stamp(e.pg[0]), tr_page_stamp(e.pg[1]));
    if (csm != 0) return fail(4);
    uint32_t o = 0;
    for (uint32_t i = 0; i < nb; i++) {
        const uint32_t b = bl[i];
        if (T.own_ep[b] != tr_epoch(b)) return fail(0);
        const uint32_t w = T.own[b * 4u + 3u];
        if (!w) return fail(1);
        if (i && w != o) return fail(2);
        o = w;
    }
    const TxSrc &s = T.src[o - 1u];
    if (s.rc.psm != spsm || s.rc.bp != cbp || s.rc.x != 0 || s.rc.y != 0 || s.rc.w < pw || s.rc.h < ph || s.rc.w > 64u ||
        s.npx != s.rc.w * s.rc.h)
        return fail(3);
    const uint8_t *sd = tx_bytes(s);
    uint32_t ent[256];
    for (uint32_t i = 0; i < n; i++) {
        uint32_t x, y, c;
        if (n == 256u) { uint32_t q = (i & 0xE7u) | ((i & 8u) << 1) | ((i & 0x10u) >> 1); x = q & 15u; y = q >> 4; }
        else { x = i & 7u; y = i >> 3; }
        const uint8_t *p = sd + ((size_t)y * s.rc.w + x) * (is32 ? 4u : 2u);
        if (is32) {
            c = (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
            const uint32_t ce = ((csa & 15u) * 16u + i) & 255u;
            e.cells[ce] = (uint16_t)c;
            e.cells[ce + 256u] = (uint16_t)(c >> 16);
        } else {
            c = (uint32_t)p[0] | ((uint32_t)p[1] << 8);
            e.cells[(csa * 16u + i) & 511u] = (uint16_t)c;
        }
        ent[i] = c;
    }
    const uint64_t h = XXH3_64bits_withSeed(ent, n * 4u, (uint64_t)k);
    e.hash = (uint32_t)h ^ (uint32_t)(h >> 32);
    e.id = (1ull << 62) | (h & 0x3FFFFFFFFFFFull);
    e.ok = 1;
    P.n_ok++;
    return &e;
}
/* (funpack2, item (5); RG_NR_UNPACK=1) a palette without a palette-sized upload as its source: the CLUT load is its
 * source -- the entries read where the load reads them (the kept transfer blocks; the targets dirty in its pages were
 * written back above, as a load did), keyed by content like an upload source.  0: not readable on the CPU (the cells
 * then, counted). */
static int tx_pal_loadsrc(gpu_renderer *r, TxPal &e, uint32_t k, uint32_t cbp, int cpsm, uint32_t csa, uint32_t n)
{
    (void)r; (void)k; (void)cbp; (void)cpsm; (void)csa; (void)n;
    if (!nr_api_fp2()) return 0;
    TxPalState &P = g_txp;
    /* (p4) not readable on the CPU: a GPU palette handle (the load through the store happens for the draw).  (gsm stage
     * B: the kept-transfer words this could read on the CPU are gone with the image; on the 5 gate routes they never
     * served a palette) */
    P.n_ld_fail++;
    e.gpu = 1;
    e.id = (1ull << 62) | (1ull << 61) | (++P.gseq & 0xFFFFFFFFFFFull);
    e.hash = (uint32_t)((e.id * 0x9E3779B97F4A7C15ull) >> 32) ^ (uint32_t)e.id;
    e.ok = 1;
    P.n_ok++;
    return 1;
}
static const TxPal *tx_pal_tex0(gpu_renderer *r, const nr_texref &tex)
{
    return tx_pal(r, tex.pal.base, (int)(nr_tf_to_game(tex.pal.fmt) & 0xFu), (int)tex.pal.layout, (uint32_t)tex.pal.offset,
                  (uint32_t)nr_tf_pal_entries(tex.fmt));
}
/* the palette's load into the CLUT cells, as a TEX0 write with CLD 1 makes it (a palette that lost its
 * source between its TEX0 write and its draw; CSM1 only: such a palette was sourced) */
static void tx_pal_cells_load(gpu_renderer *r, const nr_texref &tex)
{
    const int cpsm = (int)(nr_tf_to_game(tex.pal.fmt) & 0xFu), is32 = cpsm == GS_PSMCT32 || cpsm == GS_PSMCT24;
    const uint32_t n = (uint32_t)nr_tf_pal_entries(tex.fmt);
    gs_mem_rect rc;
    memset(&rc, 0, sizeof rc);
    rc.bp = tex.pal.base; rc.bw = 1; rc.psm = is32 ? GS_PSMCT32 : cpsm;
    rc.w = n == 256u ? 16u : 8u; rc.h = n == 256u ? 16u : 2u;
    if (!r->gs) return;
    r->gs->stats.clut_loads++;
    (void)clut_load(r, r->gs, &rc, 0, (uint32_t)tex.pal.offset, cpsm, n, 0);
}
/* make_key: the palette of the indexed TEX0 of context c: its content id (the key's clut_gen), 0 = the
 * CLUT cells (not sourced) */
static uint64_t tx_pal_key(gpu_renderer *r, const gpu_gs *gs, const nr_texref &tex, int c)
{
    TxPalState &P = g_txp;
    if (P.mode <= 0 || !tx_on(r)) return 0;
    const TxPal *p = tx_pal_tex0(r, tex);
    if (!p->ok) {
        if (gs == r->gs && P.skip[c & 1] == p->k + 1u) {
            /* its TEX0 write found a source and loaded nothing; the source is gone since: the load now */
            P.skip[c & 1] = 0;
            P.n_late++;
            tx_pal_cells_load(r, tex);
        }
        P.n_draw_cells++;
        return 0;
    }
    P.n_draw++;
    return p->id;
}
/* the draw: the cells its indexed texture reads (the source's, or the CLUT's); *pp: the sourced palette */
static const uint16_t *tx_pal_draw(gpu_renderer *r, const nr_texref &tex, uint64_t clut_gen, const TxPal **pp)
{
    *pp = NULL;
    if (!((clut_gen >> 62) & 1u)) return r->clut_copy;
    const TxPal *p = tx_pal_tex0(r, tex);
    if (p->ok) {
        *pp = p;
        if (p->gpu) {   /* (funpack2) the handle the TEX0 write resolved still the one drawn? */
            const auto &t = g_txp.t0[(p->k * 0x9E3779B1u) >> 26];
            g_txp.n_gpu_draw++;
            if (t.k == p->k + 1u && t.id != p->id) g_txp.n_gpu_moved++;
        }
        return p->cells;
    }
    /* (the palette's memory changed between the key and the draw: a target written back for the
     * texture's pages) the cells, loaded now */
    g_txp.n_lost++;
    tx_pal_cells_load(r, tex);
    if (r->gs) memcpy(r->clut_copy, r->gs->clut, sizeof r->clut_copy);
    r->clut_valid = 0;
    return r->clut_copy;
}
/* the GPU is about to decode a texture of a sourced palette from the image: the backend's CLUT buffer */
static void tx_pal_upload(gpu_renderer *r, const TxPal *p, uint64_t clut_gen)
{
    if (r->clut_valid && r->clut_uploaded_gen == clut_gen) return;
    if (p->gpu) {
        /* (funpack2) a GPU palette handle: the load from the image into the CLUT buffer (clut_load's GPU branch) */
        const uint32_t cbp = p->k & 0x3FFFu, csa = (p->k >> 18) & 31u, n = ((p->k >> 23) & 1u) ? 256u : 16u;
        const int cpsm = (int)((p->k >> 14) & 15u), is32 = cpsm == GS_PSMCT32 || cpsm == GS_PSMCT24;
        gs_mem_rect rc;
        memset(&rc, 0, sizeof rc);
        rc.bp = cbp; rc.bw = 1; rc.psm = is32 ? GS_PSMCT32 : cpsm;
        rc.w = n == 256u ? 16u : 8u; rc.h = n == 256u ? 16u : 2u;
        uint32_t u[3][4] = { { rc.bp, (uint32_t)rc.psm, 0u, csa }, { n, (uint32_t)is32, rc.bw, 0u }, { 0u, 0u, 0u, 0u } };
        if (!r->be->clut_load_gpu(u)) return;
        r->clut_uploaded_gen = clut_gen;
        r->clut_valid = 1;
        g_txp.n_gpu_load++;
        return;
    }
    if (r->clut_own_any) clut_resolve(r);   /* (cells the GPU loaded: read back before the buffer is replaced) */
    GpuClutCB c;
    memset(&c, 0, sizeof c);
    for (int i = 0; i < 256; i++) c.c[i >> 2][i & 3] = (uint32_t)p->cells[2 * i] | ((uint32_t)p->cells[2 * i + 1] << 16);
    r->be->set_clut(c);
    r->clut_uploaded_gen = clut_gen;
    r->clut_valid = 1;
    g_txp.n_up++;
}
extern "C" int gpu_nr_pal_owned(gpu_renderer *r, const gs_mem_rect *rc, int csm, uint32_t csa, int cpsm, uint32_t n, int ctx, int dry)
{
    if (g_txp.mode < 0) (void)tx_on(r);
    if (g_txp.mode <= 0 || !tx_on(r)) return -1;   /* (no sources on this device: the caller replays the CLD rule) */
    const TxPal *p = tx_pal(r, rc->bp, cpsm, csm, csa, n);
    if (!dry) g_txp.skip[ctx & 1] = p->ok ? p->k + 1u : 0u;
    if (!dry && p->ok && p->gpu) { auto &t = g_txp.t0[(p->k * 0x9E3779B1u) >> 26]; t.k = p->k + 1u; t.id = p->id; }   /* (funpack2) */
    return p->ok;
}
static void tx_pal_stats(FILE *f)
{
    const TxPalState &P = g_txp;
    if (P.mode <= 0) return;
    fprintf(f, "native device palettes by source (mode %d): queries %llu, resolved again %llu: sourced %llu, not: block written by something "
               "else %llu, no palette-sized upload last %llu, several uploads %llu, geometry %llu, format / CSM2 %llu; draw keys by source %llu, "
               "by the CLUT cells %llu (late loads %llu, lost before the draw %llu); CLUT buffer written for GPU decodes %llu; "
               "targets written back for a palette %llu\n",
            P.mode, (unsigned long long)P.n_q, (unsigned long long)P.n_calc, (unsigned long long)P.n_ok, (unsigned long long)P.n_fail[0],
            (unsigned long long)P.n_fail[1], (unsigned long long)P.n_fail[2], (unsigned long long)P.n_fail[3],
            (unsigned long long)P.n_fail[4], (unsigned long long)P.n_draw, (unsigned long long)P.n_draw_cells,
            (unsigned long long)P.n_late, (unsigned long long)P.n_lost, (unsigned long long)P.n_up, (unsigned long long)P.n_wb);
    if (nr_api_fp2())
        fprintf(f, "native device palettes by load (funpack2, RG_NR_UNPACK): palettes sourced by their CLUT load %llu (reason 0 %llu, 1 %llu, "
                   "2 %llu, 3 %llu), loads not readable on the CPU %llu (GPU palette handles: draws %llu, loads from the image %llu, "
                   "changed between the TEX0 write and the draw %llu); draw keys by the CLUT cells %llu, draws that loaded the cells %llu\n",
                (unsigned long long)P.n_ld, (unsigned long long)P.n_ld_why[0], (unsigned long long)P.n_ld_why[1],
                (unsigned long long)P.n_ld_why[2], (unsigned long long)P.n_ld_why[3], (unsigned long long)P.n_ld_fail,
                (unsigned long long)P.n_gpu_draw, (unsigned long long)P.n_gpu_load, (unsigned long long)P.n_gpu_moved,
                (unsigned long long)P.n_draw_cells, (unsigned long long)(P.n_late + P.n_lost));
    fprintf(f, "native device palettes without a source (cbp:cpsm csa n reason count; 0 block written by something else, 1 no palette-sized "
               "upload last, 2 several uploads, 3 geometry, 4 format / CSM2):");
    for (int i = 0; i < 24 && P.d_fail[i].n; i++)
        fprintf(f, " %04X:%X %u %u r%u %llu;", P.d_fail[i].k & 0x3FFFu, (P.d_fail[i].k >> 14) & 15u, (P.d_fail[i].k >> 18) & 31u,
                ((P.d_fail[i].k >> 23) & 1u) ? 256u : 16u, P.d_fail[i].why, (unsigned long long)P.d_fail[i].n);
    fprintf(f, "\n");
}
static void tx_stats(FILE *f)
{
    const TxState &T = g_tx;
    tx_pal_stats(f);
    if (T.on <= 0) return;
    static const char *const why[TXF_N] = { "target write-backs", "target loads", "local copies", "reads to the host", "CLUT loads on the GPU",
                                            "decodes from the image", "partial transfers", "display from the mirror", "whole image", "cap" };
    uint64_t ap = 0, apb = 0;
    for (int i = 0; i < TXF_N; i++) { ap += T.n_applied[i]; apb += T.n_applied_bytes[i]; }
    fprintf(f, "native device texture sources: uploads kept %llu (%llu KB), deferred %llu (%llu KB): "
               "never written %llu (%llu KB), written for a consumer %llu (%llu KB), still deferred %u; sources live %zu; "
               "%.1f ms keeping, %.1f ms writing; bytes shared with an earlier upload %llu KB (%llu uploads), copied %llu KB, buffers dropped %llu\n",
            (unsigned long long)T.n_src, (unsigned long long)(T.n_src_bytes >> 10), (unsigned long long)T.n_def,
            (unsigned long long)(T.n_def_bytes >> 10), (unsigned long long)T.n_super, (unsigned long long)(T.n_super_bytes >> 10),
            (unsigned long long)ap, (unsigned long long)(apb >> 10), T.ndef, T.src.size() - T.freel.size(), T.us_keep / 1000.0,
            T.us_apply / 1000.0, (unsigned long long)(T.n_shared_bytes >> 10), (unsigned long long)T.n_shared,
            (unsigned long long)(T.n_copied_bytes >> 10), (unsigned long long)T.n_evicted);
    fprintf(f, "native device texture sources written by consumer (uploads / KB / calls):");
    for (int i = 0; i < TXF_N; i++)
        fprintf(f, " %s %llu / %llu / %llu;", why[i], (unsigned long long)T.n_applied[i], (unsigned long long)(T.n_applied_bytes[i] >> 10),
                (unsigned long long)T.n_flush[i]);
    fprintf(f, " scans %llu\n", (unsigned long long)T.n_flush_scan);
    fprintf(f, "native device texture sources written, by consumer and destination (why bp:psm WxH uploads KB):");
    for (int i = 0; i < 40 && T.d_ap[i].n; i++)
        fprintf(f, " [%s] %04X:%02X %ux%u %llu %llu;", why[T.d_ap[i].why], T.d_ap[i].bp, T.d_ap[i].psm, T.d_ap[i].w, T.d_ap[i].h,
                (unsigned long long)T.d_ap[i].n, (unsigned long long)(T.d_ap[i].bytes >> 10));
    fprintf(f, "\nnative device texture resolve failures (tbp:psm tw.th reason count; 0 block written by something else, 1 no owner):");
    for (int i = 0; i < 40 && T.d_un[i].n; i++)
        fprintf(f, " %04X:%02X %u.%u r%u %llu;", T.d_un[i].k0 & 0x3FFFu, T.d_un[i].k0 >> 20, T.d_un[i].k6 & 15u, T.d_un[i].k6 >> 4, T.d_un[i].why,
                (unsigned long long)T.d_un[i].n);
    fprintf(f, "\nnative device texture decodes on the GPU (tbp:psm tw.th reason count; 3 more than 4 owners, 4 CLUT loaded on the GPU, 5 not owned):");
    for (int i = 0; i < 40 && T.d_gd[i].n; i++)
        fprintf(f, " %04X:%02X %u.%u r%u %llu;", T.d_gd[i].k0 & 0x3FFFu, T.d_gd[i].k0 >> 20, T.d_gd[i].k6 & 15u, T.d_gd[i].k6 >> 4, T.d_gd[i].why,
                (unsigned long long)T.d_gd[i].n);
    fprintf(f, "\n");
    fprintf(f, "native device texture sources voided by target write-backs (RG_NR_TEXVOID=%d): %llu (%llu KB), counted as never written; "
               "uploads into other bit planes than a target's: stale marks not made %llu, write-backs not made %llu; "
               "older uploads sharing a page with a written one (RG_NR_TEXCHAIN=%d): written too (a common block) %llu, left deferred %llu\n",
            T.voidw, (unsigned long long)T.n_void, (unsigned long long)(T.n_void_bytes >> 10), (unsigned long long)T.n_stale_skip,
            (unsigned long long)T.n_wb_skip, T.chain, (unsigned long long)T.n_chain_hit, (unsigned long long)T.n_chain_miss);
    fprintf(f, "native device textures owned in their first rows (RG_NR_TEXCLAMP=%d): resolved %llu, draws from the owners %llu, draws that may "
               "sample below the uploads (image path; reason 6 in the list above) %llu\n",
            T.clamp, (unsigned long long)T.n_res_part, (unsigned long long)T.n_part_draws, (unsigned long long)T.n_part_unproven);
    fprintf(f, "native device texture resolve: texture states %llu, resolved again %llu (%llu blocks, %.1f ms): by owners %llu, not: "
               "block written by something else %llu, part of a block %llu, unknown format %llu; more than 4 owners %llu; "
               "draws keyed by owners %llu; decodes on the CPU %llu linear + %llu from blocks (%llu KB of texels, %.1f ms), "
               "on the GPU from the image %llu (%llu of them owner-keyed)\n",
            (unsigned long long)T.n_res, (unsigned long long)T.n_res_calc, (unsigned long long)T.n_res_blocks, T.us_res / 1000.0,
            (unsigned long long)T.n_res_owned, (unsigned long long)T.n_unowned[0], (unsigned long long)T.n_unowned[1],
            (unsigned long long)T.n_unowned[2], (unsigned long long)T.n_unowned[3], (unsigned long long)T.n_keyed,
            (unsigned long long)T.n_cpu_lin, (unsigned long long)T.n_cpu_gen, (unsigned long long)(T.n_cpu_px >> 8), T.us_dec / 1000.0,
            (unsigned long long)T.n_gpu_dec, (unsigned long long)T.n_gpu_dec_owned);
}

/* (tgt5) the pages a transfer rewrites entirely (every bit of all their blocks): a page-aligned destination in a
 * format that writes whole words, whole page cells inside the rectangle */
static Pages xfer_full_pages(const gs_mem_rect &rc, uint32_t rows)
{
    Pages f;
    f.clear();
    if ((rc.bp & 31) || !(rc.psm == GS_PSMCT32 || rc.psm == GS_PSMCT16 || rc.psm == GS_PSMCT16S || rc.psm == GS_PSMT8 || rc.psm == GS_PSMT4))
        return f;
    int pw, ph;
    uint32_t bwp;
    page_geom(rc.psm, rc.bw ? rc.bw : 1, &pw, &ph, &bwp);
    if (!bwp) return f;
    const int x0 = (int)rc.x, y0 = (int)rc.y, x1 = (int)(rc.x + rc.w), y1 = (int)(rc.y + rows);
    if (x1 > (int)bwp * pw) return f;
    for (int cy = (y0 + ph - 1) / ph * ph; cy + ph <= y1; cy += ph)
        for (int cx = (x0 + pw - 1) / pw * pw; cx + pw <= x1; cx += pw)
            f.set((rc.bp >> 5) + (uint32_t)(cy / ph) * bwp + (uint32_t)(cx / pw));
    return f;
}

/* (apicut5) $RG_NR_TEXWIN=FRAME: the counters as they stood when EE frame FRAME began (exit line: the window) */
static struct { int on = -1; uint32_t from = 0, frame = 0; double t[5], us, up, apply, keep, sub[3]; uint64_t n, bytes, el, sup, batches, wb, loads, dec, nblk, ap[TXF_N]; } g_txw;
static void tx_window(const gpu_renderer *r)
{
    if (g_txw.on < 0) { const char *e = getenv("RG_NR_TEXWIN"); g_txw.from = e ? (uint32_t)atol(e) : 0; g_txw.on = g_txw.from != 0; }
    if (g_txw.on != 1 || g_filt_frame < g_txw.from) return;
    g_txw.on = 2;
    g_txw.frame = g_filt_frame;
    for (int i = 0; i < 5; i++) g_txw.t[i] = r->x_t[i];
    g_txw.us = r->x_us; g_txw.apply = g_tx.us_apply; g_txw.keep = g_tx.us_keep;
    for (int i = 0; i < TXF_N; i++) g_txw.ap[i] = g_tx.n_applied_bytes[i];
    g_txw.n = r->x_n; g_txw.bytes = r->x_bytes; g_txw.el = r->x_elided_bytes; g_txw.sup = g_tx.n_super_bytes;
}
/* (cut10) copy 1: a local -> local copy of owned pixels made an upload (c10_copy): no elision, the replacement module's
 * CPU copy as the copy made it, the pages stay "drawn" as after a GPU copy */
/* (fimage, $RG_NR_IMG=1) the typed operation "upload into target", planned when an upload aliases a dirty target: the
 * target takes the upload's pixels (its linear bytes, from_stored as PS_load_color, through rt_load_px at the internal
 * resolution) and stays dirty -- not written to the image so the image merges the two (write-back reason "upload"),
 * not made stale in those pages (mirror_written skips it).  Same format and buffer width, page-aligned bases, the
 * upload's pages a whole number of the target's page rows after its base, complete transfers, the target current
 * (not stale, not lazy) there.  Refusals by reason: [0] format / depth, [1] geometry, [2] partial transfer, [3] outside
 * the target, [4] target stale there, [5] too many targets, [6] backend. */
static struct { int on = -1; uint64_t asked, merged, px, ref[8], carved, tex_skip, tex_asked, uncarve; double us; } g_fim;
static int fim_up()
{
    if (g_fim.on < 0) {
        if (!c10_on()) return 0;   /* (decided once the sources are) */
        g_fim.on = 1;   /* (emufinal tex p06: $RG_NR_IMG_UPMERGE / _CARVE retired) */
    }
    return g_fim.on;
}
static inline int fim_is_clean(const Rt &t, uint32_t b) { return (t.fim_clean[(b >> 5) & 511u] >> (b & 31u)) & 1u; }
static void fim_uncarve(Rt &t, const Pages &q)
{
    if (!t.fim_nclean) return;
    for (uint32_t pg = 0; pg < 512; pg++)
        if (q.get(pg) && t.fim_clean[pg]) { t.fim_clean[pg] = 0; g_fim.uncarve++; }
    int any = 0;
    for (uint32_t i = 0; i < 512 && !any; i++) any = t.fim_clean[i] != 0;
    if (!any) t.fim_nclean = 0;
}
static void fim_clear(Rt &t)
{
    if (!t.fim_nclean) return;
    memset(t.fim_clean, 0, sizeof t.fim_clean);
    t.fim_nclean = 0;
}
static int fim_merge(gpu_renderer *r, Rt &t, const gs_mem_rect &rc, const uint8_t *data, uint32_t npx, uint32_t rows)
{
    if (!fim_up()) return 0;
    const double t0 = now_us();
    g_fim.asked++;
#define FIM_REF(k) do { g_fim.ref[k]++; g_fim.us += now_us() - t0; return 0; } while (0)
    const int psm = (int)rc.psm;
    if (t.depth || t.psm != psm || !(psm == GS_PSMCT32 || psm == GS_PSMCT24 || psm_is16(psm))) FIM_REF(0);
    if ((t.bp & 31) || (rc.bp & 31)) FIM_REF(1);
    if ((uint64_t)npx != (uint64_t)rc.w * rc.h) FIM_REF(2);
    if (g_fim_nskip >= 64) FIM_REF(5);
    /* (p6) page parts: an upload page the target holds is the same page of the target (same format: the same pixels at
     * the same places inside it), at rt_page_xy; pages the target does not hold are not its */
    int pw, ph;
    uint32_t ubwp;
    page_geom(psm, rc.bw ? rc.bw : 1, &pw, &ph, &ubwp);
    if (!ubwp || rc.x + rc.w > 2048u || rc.y + rows > 2048u) FIM_REF(1);
    struct Part { GpuRect s, d; };
    static std::vector<Part> parts;
    parts.clear();
    for (int cy = (int)rc.y / ph; cy <= (int)(rc.y + rows - 1) / ph; cy++)
        for (int cx = (int)rc.x / pw; cx <= (int)(rc.x + rc.w - 1) / pw; cx++) {
            const uint32_t pg = (rc.bp / 32u + (uint32_t)cy * ubwp + (uint32_t)cx) & 511u;
            if (!t.pages.get(pg)) continue;
            if ((t.stale && t.stale_pages.get(pg)) || t.lazy.get(pg)) FIM_REF(4);
            int tx, ty;
            rt_page_xy(t, pg, &tx, &ty);
            const GpuRect s = { std::max((int)rc.x, cx * pw), std::max((int)rc.y, cy * ph), std::min((int)(rc.x + rc.w), (cx + 1) * pw),
                                std::min((int)(rc.y + rows), (cy + 1) * ph) };
            const GpuRect d = { tx + s.x0 - cx * pw, ty + s.y0 - cy * ph, tx + s.x1 - cx * pw, ty + s.y1 - cy * ph };
            if (d.x1 > t.w || d.y1 > t.h || d.x0 < 0 || d.y0 < 0) FIM_REF(3);
            /* along a row: the next page part contiguous in both extends the last */
            if (!parts.empty()) {
                Part &l = parts.back();
                if (l.s.y0 == s.y0 && l.s.y1 == s.y1 && l.s.x1 == s.x0 && l.d.y0 == d.y0 && l.d.x1 == d.x0) { l.s.x1 = s.x1; l.d.x1 = d.x1; continue; }
            }
            parts.push_back(Part{ s, d });
        }
    if (parts.empty()) FIM_REF(3);
    static std::vector<uint32_t> px;
    size_t n = 0;
    const int bpp = psm == GS_PSMCT32 ? 4 : psm == GS_PSMCT24 ? 3 : 2;
    for (const Part &p : parts) {
        const int w = p.s.x1 - p.s.x0, h = p.s.y1 - p.s.y0;
        px.resize((size_t)w * (size_t)h);
        for (int y = 0; y < h; y++) {
            const uint8_t *row = data + ((size_t)(p.s.y0 - (int)rc.y + y) * rc.w + (size_t)(p.s.x0 - (int)rc.x)) * (size_t)bpp;
            uint32_t *o = &px[(size_t)y * (size_t)w];
            if (bpp == 4) memcpy(o, row, (size_t)w * 4u);
            else if (bpp == 3)
                for (int i = 0; i < w; i++) o[i] = (uint32_t)row[i * 3] | ((uint32_t)row[i * 3 + 1] << 8) | ((uint32_t)row[i * 3 + 2] << 16);
            else
                for (int i = 0; i < w; i++) {
                    const uint32_t v = (uint32_t)row[i * 2] | ((uint32_t)row[i * 2 + 1] << 8);   /* (PS_load_color's from_stored) */
                    o[i] = ((v & 31u) << 3) | (((v >> 5) & 31u) << 11) | (((v >> 10) & 31u) << 19) | ((v & 0x8000u) ? 0x80000000u : 0u);
                }
        }
        if (!r->be->rt_load_px(t.id, p.d, px.data())) {
            if (n) g_fim.ref[7]++;   /* (a later part refused after earlier ones went in: the target is made stale there below) */
            FIM_REF(6);
        }
        n += (size_t)w * (size_t)h;
    }
#undef FIM_REF
    t.ver = ++g_t6.ver;   /* (tgt6: copies of its pixels are stale) */
    g_fim_skip[g_fim_nskip++] = &t;
    g_fim.merged++;
    g_fim.px += (uint64_t)n;
    g_fim.us += now_us() - t0;
    return 1;
}
/* (fimage) a texture read of rectangle tr of (tbp, tbw, tpsm) needs none of t's dirt: every block of it in t's dirty pages
 * is one an upload wrote whole after t took its pixels */
static int fim_tex_clean(const Rt &t, uint32_t tbp, uint32_t tbw, int tpsm, const GpuRect &tr, const Pages &rp)
{
    if (!t.fim_nclean) return 0;
    g_fim.tex_asked++;
    int bwk, bhk;
    if (!blk_dims(tpsm, &bwk, &bhk) || tr.x1 <= tr.x0 || tr.y1 <= tr.y0 || tr.x0 < 0 || tr.y0 < 0 || tr.x1 > 2048 || tr.y1 > 2048) return 0;
    const Pages dp = t.dirty_pages.and_(rp);
    if (tbw == 0) tbw = 1;
    for (int by = tr.y0 / bhk; by <= (tr.y1 - 1) / bhk; by++)
        for (int bx = tr.x0 / bwk; bx <= (tr.x1 - 1) / bwk; bx++) {
            const uint32_t b = (gs_pixel_addr(tpsm, tbp, tbw, (uint32_t)(bx * bwk), (uint32_t)(by * bhk), NULL) >> 8) & 16383u;
            if (dp.get(b >> 5) && !fim_is_clean(t, b)) return 0;
        }
    g_fim.tex_skip++;
    return 1;
}

/* ---- (fimage2, docs/NATIVE-RENDER.md "Final cut fimage2", $RG_NR_IMG2=1) every load planned from the holder map ----
 * f2_compose: target t's rectangle rc (colour CT32, page-aligned base) made without the image: the dirty targets in its
 * pages (colour CT32, page aligned, current there) are the top layers -- their dirty boxes page part by page part, older
 * draws first, exactly what their write-backs would put in the image -- and every block not wholly under such a box gets
 * its base from its holder: the sources' bytes (every plane owned: the cached owner raster), a live target of the format
 * whose write-back wrote it last (rt_copy at the internal resolution), t itself (its write-back wrote it last and its
 * draws since have not touched the block: nothing to do), never written (zero).  Anything else refuses the rectangle
 * (the older planners, then the image path), by reason:
 * [0] t's kind, [1] a dirty target's format / kind, [2] a dirty target stale there, [3] geometry, [4] an upload's block
 * without every plane owned, [5] holder object gone, [6] holder of another format / kind, [7] holder stale there,
 * [8] t's own block under its newer draws, [9] partial upload over older content, [10] local copy / snapshot write,
 * [11] state load, [12] write-back without a holder, [13] backend, [14] parts */
static struct F2State {
    int on = -1, stale = 1;   /* stale: 0 only inside a mesh view (p10) */
    uint64_t batches;   /* (p8) */
    uint64_t merged;   /* (p7) copies saved by merging */
    uint64_t tb_asked, tb_clean;   /* (p5) */
    uint64_t mt_asked, mt_done, mt_ref;   /* (p4) mesh views composed */
    uint64_t asked, done, px, rasters, zeros, keeps, copies, overlays, parts, ref[16];
    uint64_t fv_asked, fv_done, fv_px, fv_parts, fv_ref[8];
    double us, fv_us;
} g_f2;
static int f2_on()
{
    F2State &F = g_f2;
    if (F.on < 0) {
        if (!c10_on()) return 0;   /* (decided with the sources) */
        F.on = 1;   /* (emufinal tex p06) $RG_NR_IMG2 and its sub-switches retired */
    }
    return F.on;
}
/* (fimage2) the owner rasters as GPU targets by content key ($RG_NR_IMG2_GCACHE=0 off; _MB cap of scaled bytes, default 96) */
struct F2G { int id, w, h; uint32_t tick; };
static struct { int on = -1; uint64_t cap = 96ull << 20, bytes, hits, built, evicted, fail; std::unordered_map<uint64_t, F2G> m; const gpu_renderer *owner; } g_f2g;
/* (p8) the cached raster target of rectangle d of t, or -1 (not cached / cache off) */
static int f2_ghit(gpu_renderer *r, const Rt &t, const GpuRect &d)
{
    if (g_f2g.on <= 0 || g_f2g.owner != r) return -1;
    const int w = d.x1 - d.x0, h = d.y1 - d.y0;
    int why = 0;
    uint64_t key = 0;
    if (!own_raster(r, t.bp, t.bw, t.psm, d.x0, d.y0, w, h, NULL, &why, &key) || !key) return -1;
    auto it = g_f2g.m.find(key);
    if (it == g_f2g.m.end() || it->second.w != w || it->second.h != h) return -1;
    it->second.tick = (uint32_t)g_filt_frame;
    g_f2g.hits++;
    return it->second.id;
}
/* rectangle d of t from the owners of its blocks: 1 loaded, 0 not every block owned (nothing done), -1 backend refused */
static int f2_gload(gpu_renderer *r, Rt &t, const GpuRect &d, std::vector<uint32_t> &px)
{
    if (g_f2g.on < 0) {   /* (emufinal tex p06: $RG_NR_IMG2_GCACHE retired; the cap stays) */
        g_f2g.on = 1;
        const char *e = getenv("RG_NR_IMG2_GCACHE_MB"); if (e && *e) g_f2g.cap = (uint64_t)atoi(e) << 20;
    }
    if (g_f2g.owner != r) { g_f2g.m.clear(); g_f2g.bytes = 0; g_f2g.owner = r; }   /* (another renderer: its ids are not ours) */
    const int w = d.x1 - d.x0, h = d.y1 - d.y0;
    const GpuRect all = { 0, 0, w, h };
    int why = 0;
    uint64_t key = 0;
    const uint32_t fr = (uint32_t)g_filt_frame;
    if (own_raster(r, t.bp, t.bw, t.psm, d.x0, d.y0, w, h, NULL, &why, &key) && key) {
        auto it = g_f2g.m.find(key);
        if (it != g_f2g.m.end() && it->second.w == w && it->second.h == h) {
            if (r->be->rt_copy(t.id, d.x0, d.y0, it->second.id, all)) { it->second.tick = fr; g_f2g.hits++; return 1; }
            g_f2g.fail++;
        }
    }
    px.resize((size_t)w * (size_t)h);
    if (!own_raster(r, t.bp, t.bw, t.psm, d.x0, d.y0, w, h, px.data(), &why)) return 0;
    if (key) {
        const uint64_t s = (uint64_t)(r->scale > 0 ? r->scale : 1), nb = (uint64_t)w * (uint64_t)h * 4u * s * s;
        if (g_f2g.bytes + nb > g_f2g.cap) {   /* over the cap: the ones not used for 2 frames go, then all */
            for (auto i = g_f2g.m.begin(); i != g_f2g.m.end();) {
                if (i->second.tick + 2u < fr) {
                    r->be->rt_destroy(i->second.id);
                    g_f2g.bytes -= (uint64_t)i->second.w * (uint64_t)i->second.h * 4u * s * s;
                    g_f2g.evicted++;
                    i = g_f2g.m.erase(i);
                } else ++i;
            }
            if (g_f2g.bytes + nb > g_f2g.cap) {
                for (auto &i : g_f2g.m) r->be->rt_destroy(i.second.id);
                g_f2g.evicted += g_f2g.m.size();
                g_f2g.m.clear();
                g_f2g.bytes = 0;
            }
        }
        if (nb <= g_f2g.cap / 4) {
            const int id = r->be->rt_create(0, w, h);
            if (id >= 0) {
                if (r->be->rt_load_px(id, all, px.data()) && r->be->rt_copy(t.id, d.x0, d.y0, id, all)) {
                    auto old = g_f2g.m.find(key);
                    if (old != g_f2g.m.end()) { r->be->rt_destroy(old->second.id); g_f2g.bytes -= (uint64_t)old->second.w * (uint64_t)old->second.h * 4u * s * s; }
                    g_f2g.m[key] = F2G{ id, w, h, fr };
                    g_f2g.bytes += nb;
                    g_f2g.built++;
                    return 1;
                }
                r->be->rt_destroy(id);
                g_f2g.fail++;
            }
        }
    }
    return r->be->rt_load_px(t.id, d, px.data()) ? 1 : -1;
}
/* (fimage2 p7) merge copies: rectangles d (destination) / s (source, same size) of one source with the same offset, adjacent
 * so that their union is a rectangle, become one; repeated until nothing merges.  Only within [i0, i1) */
template <class T, class GD, class GS>
static void f2_merge_rects(std::vector<T> &v, size_t i0, size_t i1, GD dr, GS sr)
{
    for (int again = 1; again;) {
        again = 0;
        for (size_t i = i0; i < i1; i++)
            for (size_t j = i + 1; j < i1; j++) {
                GpuRect &a = dr(v[i]), &b = dr(v[j]);
                const GpuRect &as = sr(v[i]), &bs = sr(v[j]);
                if (as.x0 - a.x0 != bs.x0 - b.x0 || as.y0 - a.y0 != bs.y0 - b.y0) continue;
                int ok = 0;
                if (a.y0 == b.y0 && a.y1 == b.y1 && (a.x1 == b.x0 || b.x1 == a.x0)) ok = 1;
                else if (a.x0 == b.x0 && a.x1 == b.x1 && (a.y1 == b.y0 || b.y1 == a.y0)) ok = 1;
                if (!ok) continue;
                rect_union(a, b);
                v.erase(v.begin() + (std::ptrdiff_t)j);
                i1--;
                j--;
                again = 1;
            }
    }
}
static int f2_compose(gpu_renderer *r, Rt &t, const GpuRect &rc)
{
    F2State &F = g_f2;
    if (!f2_on() || !c12_comp()) return 0;
    {   /* (gsm stage C, dev only: item 6) $RG_GSM_F2OFF=1: no load composed from the holder map (the store's words instead) */
        static int off = -1;
        if (off < 0) { const char *e = getenv("RG_GSM_F2OFF"); off = e && *e == '1'; }
        if (off) return 0;
    }
    const double t0 = now_us();
    F.asked++;
#define F2_REF(k) do { F.ref[k]++; F.us += now_us() - t0; return 0; } while (0)
    if (t.depth || t.psm != GS_PSMCT32 || (t.bp & 31)) F2_REF(0);
    int pw, ph;
    uint32_t bwp;
    page_geom(t.psm, t.bw, &pw, &ph, &bwp);
    if (!bwp || rc.x1 <= rc.x0 || rc.y1 <= rc.y0 || rc.x0 < 0 || rc.y0 < 0 || rc.x1 > t.w || rc.y1 > t.h_alloc ||
        ((rc.x0 | rc.y0 | rc.x1 | rc.y1) & 7))
        F2_REF(3);
    const int nbx = (rc.x1 - rc.x0) / 8, nby = (rc.y1 - rc.y0) / 8;
    /* the top layers: dirty targets in rc's pages, older draws first */
    const Pages lp = pages_of(t.bp, t.bw, t.psm, rc.x0, rc.y0, rc.x1, rc.y1);
    static std::vector<Rt *> xs;
    xs.clear();
    for (Rt &x : r->rts) if (&x != &t && rt_dirty_in(x, lp)) xs.push_back(&x);
    std::sort(xs.begin(), xs.end(), [](const Rt *a, const Rt *b) { return a->seq < b->seq; });
    struct Cp { int sid; GpuRect s; int dx, dy; };
    static std::vector<Cp> cps;
    cps.clear();
    static std::vector<uint8_t> cov;
    cov.assign((size_t)nbx * (size_t)nby, 0);
    for (Rt *xp : xs) {
        const Rt &x = *xp;
        if (x.depth || x.psm != t.psm || (x.bp & 31)) F2_REF(1);
        for (int py = rc.y0 / ph; py <= (rc.y1 - 1) / ph; py++)
            for (int pc = rc.x0 / pw; pc <= (rc.x1 - 1) / pw; pc++) {
                const uint32_t pg = (t.bp / 32u + (uint32_t)py * bwp + (uint32_t)pc) & 511u;
                if (!x.dirty_pages.get(pg)) continue;
                if ((!F.stale && x.stale && x.stale_pages.get(pg)) || x.lazy.get(pg)) F2_REF(2);   /* (p4) */
                if (!x.pages.get(pg)) F2_REF(3);
                int hx, hy;
                rt_page_xy(x, pg, &hx, &hy);
                const int tx0 = std::max(rc.x0, pc * pw), ty0 = std::max(rc.y0, py * ph);
                const int tx1 = std::min(rc.x1, (pc + 1) * pw), ty1 = std::min(rc.y1, (py + 1) * ph);
                const int ox = hx - pc * pw, oy = hy - py * ph;   /* x coordinate = t coordinate + (ox, oy) */
                /* what rt_writeback writes there: the page part cut by the dirty box, clipped to the target's rows */
                GpuRect s = { std::max(tx0 + ox, x.dirty.x0), std::max(ty0 + oy, x.dirty.y0), std::min(std::min(tx1 + ox, x.dirty.x1), x.w),
                              std::min(std::min(ty1 + oy, x.dirty.y1), x.h) };
                if (s.x1 <= s.x0 || s.y1 <= s.y0) continue;
                if (s.x0 < 0 || s.y0 < 0 || s.y1 > x.h_alloc) F2_REF(3);
                if (cps.size() >= 4096) F2_REF(14);
                cps.push_back(Cp{ x.id, s, s.x0 - ox, s.y0 - oy });
                /* the blocks of t wholly under it need no base */
                const int d0x = s.x0 - ox, d0y = s.y0 - oy, d1x = s.x1 - ox, d1y = s.y1 - oy;
                for (int by = (d0y - rc.y0 + 7) / 8; by < (d1y - rc.y0) / 8; by++)
                    for (int bx = (d0x - rc.x0 + 7) / 8; bx < (d1x - rc.x0) / 8; bx++)
                        if (bx >= 0 && by >= 0 && bx < nbx && by < nby) cov[(size_t)by * (size_t)nbx + (size_t)bx] = 1;
            }
    }
    /* the base: per block its holder; parts = runs of one holder along a block row (a page part of one holder: one part) */
    enum { B_COVER = 0, B_SRC, B_COPY, B_ZERO, B_KEEP };
    struct Pt { GpuRect d; int kind, sid, sx, sy; };
    static std::vector<Pt> pts;
    pts.clear();
    TxState &T = g_tx;
    static std::vector<uint8_t> bk;
    static std::vector<int> bs, bsx, bsy;
    uint32_t last_uid = 0;
    const Rt *last_x = NULL;
    for (int py = rc.y0 / ph; py <= (rc.y1 - 1) / ph; py++)
        for (int pc = rc.x0 / pw; pc <= (rc.x1 - 1) / pw; pc++) {
            const GpuRect pr = { std::max(rc.x0, pc * pw), std::max(rc.y0, py * ph), std::min(rc.x1, (pc + 1) * pw), std::min(rc.y1, (py + 1) * ph) };
            const uint32_t pg = (t.bp / 32u + (uint32_t)py * bwp + (uint32_t)pc) & 511u;
            const int pbx = (pr.x1 - pr.x0) / 8, pby = (pr.y1 - pr.y0) / 8;
            bk.assign((size_t)pbx * (size_t)pby, 0);
            bs.assign(bk.size(), -1); bsx.assign(bk.size(), 0); bsy.assign(bk.size(), 0);
            int uni = 1, k0 = -1, s0 = -2, ncov = 0;
            for (int j = 0; j < pby; j++)
                for (int i = 0; i < pbx; i++) {
                    const int X = pr.x0 + i * 8, Y = pr.y0 + j * 8;
                    const size_t ci = (size_t)((Y - rc.y0) / 8) * (size_t)nbx + (size_t)((X - rc.x0) / 8), q = (size_t)j * (size_t)pbx + (size_t)i;
                    if (cov[ci]) { bk[q] = B_COVER; ncov++; continue; }
                    const uint32_t b = (nr_tc_addr(t.psm, t.bp, t.bw, (uint32_t)X, (uint32_t)Y, NULL) >> 8) & 16383u;
                    const uint32_t e = tr_epoch(b);
                    uint32_t hold = 0;
                    const int f2k = f2_kind_of(b, &hold);   /* (gsm stage C) the registry's last write */
                    int kind;
                    if (e == 0) {
                        kind = B_ZERO;
                    } else if (T.own_ep[b] == e && T.own[b * 4u] && T.own[b * 4u + 1u] && T.own[b * 4u + 2u]) {
                        kind = B_SRC;
                    } else if (hold) {
                        const Rt *x = NULL;
                        if (hold == last_uid) x = last_x;
                        else {
                            for (const Rt &y : r->rts) if (y.f2uid == hold) { x = &y; break; }
                            last_uid = hold; last_x = x;
                        }
                        if (!x) F2_REF(5);
                        if (x == &t) {
                            if (t.has_dirty && t.dirty_pages.get(pg) && X < t.dirty.x1 && t.dirty.x0 < X + 8 && Y < t.dirty.y1 && t.dirty.y0 < Y + 8) F2_REF(8);
                            kind = B_KEEP;
                        } else {
                            if (x->depth || x->psm != t.psm || (x->bp & 31)) F2_REF(6);
                            if ((!F.stale && x->stale && x->stale_pages.get(pg)) || x->lazy.get(pg) || !x->pages.get(pg)) F2_REF(7);   /* (p4) */
                            int hx, hy;
                            rt_page_xy(*x, pg, &hx, &hy);
                            kind = B_COPY;
                            bs[q] = x->id;
                            bsx[q] = hx + X - pc * pw;
                            bsy[q] = hy + Y - py * ph;
                            if (bsx[q] + 8 > x->w || bsy[q] + 8 > x->h_alloc) F2_REF(3);
                        }
                    } else {
                        switch (f2k) {
                        case F2K_UPP: F2_REF(9);
                        case F2K_COPY: F2_REF(10);
                        case F2K_LOAD: F2_REF(11);
                        case F2K_WB: case F2K_WBP: F2_REF(12);
                        default: F2_REF(4);
                        }
                    }
                    bk[q] = (uint8_t)kind;
                    if (k0 < 0) { k0 = kind; s0 = bs[q]; }
                    else if (kind != k0 || bs[q] != s0) uni = 0;
                }
            if (k0 < 0) continue;   /* (all under the top layers) */
            if (uni && !(k0 == B_SRC && ncov)) {
                /* one holder for the page part (blocks under the top layers go with it) */
                Pt p = { pr, k0, s0, 0, 0 };
                if (k0 == B_COPY) {
                    const Rt *x = NULL;
                    for (const Rt &y : r->rts) if (y.id == s0) { x = &y; break; }
                    int hx, hy;
                    rt_page_xy(*x, pg, &hx, &hy);
                    p.sx = hx + pr.x0 - pc * pw; p.sy = hy + pr.y0 - py * ph;
                    if (p.sx + (pr.x1 - pr.x0) > x->w || p.sy + (pr.y1 - pr.y0) > x->h_alloc) F2_REF(3);
                }
                if (p.kind != B_KEEP) {
                    if (!pts.empty()) {   /* along a row: the next page part of the same holder, contiguous in both, extends the last */
                        Pt &l = pts.back();
                        if (l.kind == p.kind && l.sid == p.sid && l.d.y0 == p.d.y0 && l.d.y1 == p.d.y1 && l.d.x1 == p.d.x0 &&
                            (p.kind != B_COPY || (l.sy == p.sy && l.sx + (l.d.x1 - l.d.x0) == p.sx))) { l.d.x1 = p.d.x1; continue; }
                    }
                    pts.push_back(p);
                }
                continue;
            }
            /* mixed: runs along each block row */
            for (int j = 0; j < pby; j++)
                for (int i = 0; i < pbx;) {
                    const size_t q = (size_t)j * (size_t)pbx + (size_t)i;
                    const int kind = bk[q];
                    if (kind == B_COVER || kind == B_KEEP) { i++; continue; }
                    int n = 1;
                    while (i + n < pbx) {
                        const size_t q2 = q + (size_t)n;
                        if (bk[q2] != kind || bs[q2] != bs[q]) break;
                        if (kind == B_COPY && (bsy[q2] != bsy[q] || bsx[q2] != bsx[q] + 8 * n)) break;
                        n++;
                    }
                    const GpuRect d = { pr.x0 + i * 8, pr.y0 + j * 8, pr.x0 + (i + n) * 8, pr.y0 + j * 8 + 8 };
                    if (pts.size() >= 8192) F2_REF(14);
                    pts.push_back(Pt{ d, kind, bs[q], bsx[q], bsy[q] });
                    i += n;
                }
        }
    {   /* (p7) merged copies */
        size_t n0 = cps.size(), p0 = pts.size();
        /* top layers: per run of one target (older draws first between targets) */
        static std::vector<Cp> cv;
        cv.clear();
        struct CR { GpuRect d, s; int sid; };
        static std::vector<CR> m;
        for (size_t i = 0; i < cps.size();) {
            size_t j = i;
            m.clear();
            while (j < cps.size() && cps[j].sid == cps[i].sid) {
                const Cp &c = cps[j];
                m.push_back(CR{ GpuRect{ c.dx, c.dy, c.dx + (c.s.x1 - c.s.x0), c.dy + (c.s.y1 - c.s.y0) }, c.s, c.sid });
                j++;
            }
            f2_merge_rects(m, 0, m.size(), [](CR &x) -> GpuRect & { return x.d; }, [](CR &x) -> GpuRect & { return x.s; });
            for (const CR &x : m) cv.push_back(Cp{ x.sid, x.s, x.d.x0, x.d.y0 });
            i = j;
        }
        cps.swap(cv);
        /* base copies: all of one holder (they are disjoint) */
        static std::vector<Pt> pc;
        pc.clear();
        for (const Pt &p : pts) if (p.kind != B_COPY) pc.push_back(p);
        const size_t nb = pc.size();
        for (const Pt &p : pts) if (p.kind == B_COPY) pc.push_back(p);
        std::stable_sort(pc.begin() + (std::ptrdiff_t)nb, pc.end(), [](const Pt &a, const Pt &b) { return a.sid < b.sid; });
        static std::vector<CR> mb;
        mb.clear();
        for (size_t i = nb; i < pc.size(); i++) {
            const Pt &p = pc[i];
            mb.push_back(CR{ p.d, GpuRect{ p.sx, p.sy, p.sx + (p.d.x1 - p.d.x0), p.sy + (p.d.y1 - p.d.y0) }, p.sid });
        }
        for (size_t i = 0; i < mb.size();) {
            size_t j = i;
            while (j < mb.size() && mb[j].sid == mb[i].sid) j++;
            f2_merge_rects(mb, i, j, [](CR &x) -> GpuRect & { return x.d; }, [](CR &x) -> GpuRect & { return x.s; });
            while (j < mb.size() && mb[j].sid == mb[i].sid) j++;   /* (j moved by the erases: re-find the run end) */
            size_t k = i;
            while (k < mb.size() && mb[k].sid == mb[i].sid) k++;
            i = k;
        }
        pc.resize(nb);
        for (const CR &x : mb) pc.push_back(Pt{ x.d, B_COPY, x.sid, x.s.x0, x.s.y0 });
        pts.swap(pc);
        F.merged += (n0 - cps.size()) + (p0 - pts.size());
    }
    /* sources and zeros first (a refusal there leaves t to the next planner: it loads all of rc), then the copies */
    static std::vector<int> bat_src, bat_dx, bat_dy;   /* (p8) */
    static std::vector<GpuRect> bat_sr;
    bat_src.clear(); bat_sr.clear(); bat_dx.clear(); bat_dy.clear();
    static std::vector<uint32_t> px;
    for (const Pt &p : pts) {
        if (p.kind != B_SRC && p.kind != B_ZERO) continue;
        const int w = p.d.x1 - p.d.x0, h = p.d.y1 - p.d.y0;
        px.resize((size_t)w * (size_t)h);
        if (p.kind == B_ZERO) {
            std::fill(px.begin(), px.end(), 0u);
            if (!r->be->rt_load_px(t.id, p.d, px.data())) F2_REF(13);
        } else {
            {   /* (p8) a cached raster: copied with the base batch below */
                const int id = f2_ghit(r, t, p.d);
                if (id >= 0) { bat_src.push_back(id); bat_sr.push_back(GpuRect{ 0, 0, w, h }); bat_dx.push_back(p.d.x0); bat_dy.push_back(p.d.y0); F.rasters++; continue; }
            }
            const int g = f2_gload(r, t, p.d, px);   /* (p3) through the GPU raster cache */
            if (!g) F2_REF(4);
            if (g < 0) F2_REF(13);
        }
        if (p.kind == B_ZERO) F.zeros++; else F.rasters++;
    }
    for (const Pt &p : pts) {
        if (p.kind != B_COPY) continue;
        const GpuRect sr = { p.sx, p.sy, p.sx + (p.d.x1 - p.d.x0), p.sy + (p.d.y1 - p.d.y0) };
        bat_src.push_back(p.sid); bat_sr.push_back(sr); bat_dx.push_back(p.d.x0); bat_dy.push_back(p.d.y0); F.copies++;   /* (p8) */
    }
    if (!bat_src.empty()) {   /* (p8) the base: disjoint destinations */
        if (!r->be->rt_copy_batch(t.id, (int)bat_src.size(), bat_src.data(), bat_sr.data(), bat_dx.data(), bat_dy.data())) F2_REF(13);
        F.batches++;
    }
    for (size_t i = 0; i < cps.size();) {   /* (p8) the top layers: one batch per run of one target, in draw order */
        size_t j = i;
        bat_src.clear(); bat_sr.clear(); bat_dx.clear(); bat_dy.clear();
        while (j < cps.size() && cps[j].sid == cps[i].sid) { bat_src.push_back(cps[j].sid); bat_sr.push_back(cps[j].s); bat_dx.push_back(cps[j].dx); bat_dy.push_back(cps[j].dy); j++; }
        if (!r->be->rt_copy_batch(t.id, (int)bat_src.size(), bat_src.data(), bat_sr.data(), bat_dx.data(), bat_dy.data())) F2_REF(13);
        F.overlays += (uint64_t)(j - i);
        F.batches++;
        i = j;
    }
#undef F2_REF
    F.parts += pts.size();
    F.done++;
    F.px += (uint64_t)(rc.x1 - rc.x0) * (uint64_t)(rc.y1 - rc.y0);
    F.us += now_us() - t0;
    return 1;
}
/* (fimage2) the format view: an upload into pages a dirty colour target t (CT32, page aligned) holds, of another format or
 * a geometry fim_merge refuses: every block of the upload inside t's pages is written whole by it (a full-plane format,
 * the transfer complete), t current there -- t takes those blocks as CT32 reads the upload's bytes (the upload swizzled into
 * the scratch words, read back as CT32: the CPU swizzle) through rt_load_px, and stays dirty: no write-back (reason
 * "upload"), not made stale (mirror_written skips it, as for fim_merge).  Refusals: [0] t's kind, [1] the upload's format,
 * [2] partial transfer / geometry, [3] a block of t's pages only partly written, [4] t stale there, [5] targets,
 * [6] backend, [7] nothing of t */
/* (p6) the format view cache */
struct F2V { int id; GpuRect box; uint32_t tick; uint64_t nb; };
static struct { uint64_t hits, built, bytes; std::unordered_map<uint64_t, F2V> m; const gpu_renderer *owner; } g_f2v;
/* (lane trainstn) the GPU raster cache (g_f2g) and the format view cache (g_f2v) hold backend targets made at
 * the internal resolution in force when they were built; gpu_set_scale empties both, like the twins: a hit
 * after a live change of the scale copied an old-size target with boxes of the new scale (D3D11: invalid
 * boxes, the copy dropped and the device removed; smaller: the wrong texels), so the map's textures,
 * rastered once at map load, came out missing (play-test 1128a, Vedan station) */
static void f2_caches_free(gpu_renderer *r)
{
    if (g_f2g.owner == r) {
        for (auto &i : g_f2g.m) r->be->rt_destroy(i.second.id);
        g_f2g.evicted += g_f2g.m.size();
        g_f2g.m.clear();
        g_f2g.bytes = 0;
    }
    if (g_f2v.owner == r) {
        for (auto &i : g_f2v.m) r->be->rt_destroy(i.second.id);
        g_f2v.m.clear();
        g_f2v.bytes = 0;
    }
}
static int f2_fview(gpu_renderer *r, Rt &t, const gs_mem_rect &rc, const uint8_t *data, uint32_t npx, uint32_t rows, uint64_t hkey = 0)
{
    F2State &F = g_f2;
    if (!f2_on()) return 0;
    const double t0 = now_us();
    F.fv_asked++;
#define FV_REF(k) do { F.fv_ref[k]++; F.fv_us += now_us() - t0; return 0; } while (0)
    if (t.depth || t.psm != GS_PSMCT32 || (t.bp & 31)) FV_REF(0);
    const int psm = (int)rc.psm, bpp = gs_psm_bpp(psm);
    if (!bpp || tx_planes(psm) != 7 || !blk_tab(psm)->mask) FV_REF(1);
    if ((uint64_t)npx != (uint64_t)rc.w * rc.h || rc.x + rc.w > 2048u || rc.y + rows > 2048u || !rc.w) FV_REF(2);
    if (g_fim_nskip >= 64) FV_REF(5);
    /* the upload's blocks: those in t's pages must be written whole */
    const BlkTab *ut = blk_tab(psm);
    const uint32_t bwk = ut->bwk, bhk = ut->bhk, ubw = rc.bw ? rc.bw : 1;
    static std::vector<uint8_t> mark;
    static std::vector<uint16_t> ml;
    if (mark.empty()) mark.assign(16384, 0);
    ml.clear();
    Pages tpg;
    tpg.clear();
    int bad = 0;
    for (uint32_t yb = rc.y & ~(bhk - 1); yb < rc.y + rows && !bad; yb += bhk)
        for (uint32_t xb = rc.x & ~(bwk - 1); xb < rc.x + rc.w; xb += bwk) {
            const uint32_t b = (nr_tc_addr(psm, rc.bp, ubw, xb, yb, NULL) >> 8) & 16383u;
            if (!t.pages.get(b >> 5)) continue;
            const int geo = xb >= rc.x && xb + bwk <= rc.x + rc.w && yb >= rc.y && yb + bhk <= rc.y + rows;
            if (!geo && !(F.stale && t.stale && t.stale_pages.get(b >> 5) && !t.dirty_pages.get(b >> 5))) { bad = 3; break; }   /* (p5) */
            if (t.lazy.get(b >> 5)) { bad = 4; break; }
            if (t.stale && t.stale_pages.get(b >> 5)) {   /* (p5) stale there: reloaded at its next bind, unless its dirt is there */
                if (!F.stale || t.dirty_pages.get(b >> 5)) { bad = 4; break; }
                continue;
            }
            if (!mark[b]) { mark[b] = 1; ml.push_back((uint16_t)b); tpg.set(b >> 5); }
        }
    if (bad || ml.empty()) { for (uint16_t b : ml) mark[b] = 0; if (bad) FV_REF(bad); FV_REF(7); }
    /* t's CT32 blocks among the marked ones: page parts wholly marked as one rectangle, else runs along block rows */
    int pw, ph;
    uint32_t bwp;
    page_geom(t.psm, t.bw, &pw, &ph, &bwp);
    const BlkTab *ct = blk_tab(GS_PSMCT32);
    static std::vector<uint32_t> px;
    static std::vector<GpuRect> rs;
    rs.clear();
    for (uint32_t pg = 0; pg < 512; pg++) {
        if (!tpg.get(pg)) continue;
        int ox, oy;
        rt_page_xy(t, pg, &ox, &oy);
        if (ox + pw > t.w || oy + ph > t.h_alloc) { bad = 3; break; }
        int all = 1;
        uint8_t m[32];
        for (int j = 0; j < ph / 8; j++)
            for (int i = 0; i < pw / 8; i++) {
                const uint32_t b = (nr_tc_addr(GS_PSMCT32, t.bp, t.bw, (uint32_t)(ox + i * 8), (uint32_t)(oy + j * 8), NULL) >> 8) & 16383u;
                m[j * 8 + i] = mark[b];
                if (!mark[b]) all = 0;
            }
        if (all) { rs.push_back(GpuRect{ ox, oy, ox + pw, oy + ph }); continue; }
        for (int j = 0; j < ph / 8; j++)
            for (int i = 0; i < pw / 8;) {
                if (!m[j * 8 + i]) { i++; continue; }
                int n = 1;
                while (i + n < pw / 8 && m[j * 8 + i + n]) n++;
                rs.push_back(GpuRect{ ox + i * 8, oy + j * 8, ox + (i + n) * 8, oy + j * 8 + 8 });
                i += n;
            }
    }
    size_t n = 0;
    int ok = !bad;
    /* (p6) the cached views: key = the upload's content, t's place, the rectangles */
    if (g_f2v.owner != r) { g_f2v.m.clear(); g_f2v.bytes = 0; g_f2v.owner = r; }
    uint64_t vkey = 0;
    GpuRect box = { 1 << 30, 1 << 30, -1, -1 };
    for (const GpuRect &q : rs) rect_union(box, q);
    if (ok && hkey && !rs.empty()) {
        XXH64_state_t st;
        XXH64_reset(&st, 0x66766331ull);
        const uint64_t g[4] = { hkey, (uint64_t)t.bp | ((uint64_t)t.bw << 16) | ((uint64_t)rc.psm << 32), (uint64_t)rc.bp | ((uint64_t)rc.bw << 16) | ((uint64_t)rc.x << 32),
                                (uint64_t)rc.y | ((uint64_t)rc.w << 16) | ((uint64_t)rows << 32) };
        XXH64_update(&st, g, sizeof g);
        XXH64_update(&st, rs.data(), rs.size() * sizeof(GpuRect));
        vkey = XXH64_digest(&st) | 1u;
        auto it = g_f2v.m.find(vkey);
        if (it != g_f2v.m.end() && it->second.box.x0 == box.x0 && it->second.box.y0 == box.y0 && it->second.box.x1 == box.x1 && it->second.box.y1 == box.y1) {
            int cok = 1;
            for (const GpuRect &q : rs) {
                const GpuRect sr = { q.x0 - box.x0, q.y0 - box.y0, q.x1 - box.x0, q.y1 - box.y0 };
                if (!r->be->rt_copy(t.id, q.x0, q.y0, it->second.id, sr)) { cok = 0; break; }
                n += (size_t)(q.x1 - q.x0) * (size_t)(q.y1 - q.y0);
            }
            for (uint16_t b : ml) mark[b] = 0;
            if (!cok) FV_REF(6);
            it->second.tick = (uint32_t)g_filt_frame;
            g_f2v.hits++;
            t.ver = ++g_t6.ver;
            g_fim_skip[g_fim_nskip++] = &t;
            F.fv_done++;
            F.fv_px += (uint64_t)n;
            F.fv_parts += rs.size();
            F.fv_us += now_us() - t0;
            return 1;
        }
    }
    /* the upload swizzled into the scratch words */
    static std::vector<uint16_t> kl;
    static std::vector<uint8_t> kt;
    if (kt.empty()) kt.assign(16384, 0);
    BlkScratch &dm = g_bs;   /* (gsm stage B: was r->dm, a 4 MB array) */
    kl.clear();
    switch (bpp) {
    case 32: xfer_fill<32>(rc, psm, data, npx, dm, kt.data(), kl); break;
    case 24: xfer_fill<24>(rc, psm, data, npx, dm, kt.data(), kl); break;
    case 16: xfer_fill<16>(rc, psm, data, npx, dm, kt.data(), kl); break;
    case 8: xfer_fill<8>(rc, psm, data, npx, dm, kt.data(), kl); break;
    default: xfer_fill<4>(rc, psm, data, npx, dm, kt.data(), kl); break;
    }
    int cid = -1;   /* (p6) the cache target the rectangles go into (then copied into t) */
    uint64_t cnb = 0;
    if (ok && vkey) {
        const uint64_t sc = (uint64_t)(r->scale > 0 ? r->scale : 1);
        cnb = (uint64_t)(box.x1 - box.x0) * (uint64_t)(box.y1 - box.y0) * 4u * sc * sc;
        if (g_f2v.bytes + cnb > g_f2g.cap) {   /* (the GPU raster cache's budget) views not used for 2 frames go, then all */
            const uint32_t fr = (uint32_t)g_filt_frame;
            for (auto i = g_f2v.m.begin(); i != g_f2v.m.end();) {
                if (i->second.tick + 2u < fr || g_f2v.bytes + cnb > g_f2g.cap) { r->be->rt_destroy(i->second.id); g_f2v.bytes -= i->second.nb; g_f2g.evicted++; i = g_f2v.m.erase(i); }
                else ++i;
            }
        }
        if (cnb <= g_f2g.cap / 4) cid = r->be->rt_create(0, box.x1 - box.x0, box.y1 - box.y0);
    }
    for (size_t k = 0; k < rs.size() && ok; k++) {
        const GpuRect &d = rs[k];
        const int w = d.x1 - d.x0, h = d.y1 - d.y0;
        px.resize((size_t)w * (size_t)h);
        for (int y = d.y0; y < d.y1; y++) {
            uint32_t *o = &px[(size_t)(y - d.y0) * (size_t)w];
            int bxl = -1;
            uint32_t base = 0;
            for (int x = d.x0; x < d.x1; x++) {
                if (x / 8 != bxl) { base = (nr_tc_addr(GS_PSMCT32, t.bp, t.bw, (uint32_t)(x & ~7), (uint32_t)(y & ~7), NULL) >> 2) & 0xFFFC0u; bxl = x / 8; }
                o[x - d.x0] = dm[2u * (base + ct->word[(y & 7) * 8 + (x & 7)])];
            }
        }
        if (cid >= 0) {
            const GpuRect cr = { d.x0 - box.x0, d.y0 - box.y0, d.x1 - box.x0, d.y1 - box.y0 };
            if (!r->be->rt_load_px(cid, cr, px.data()) || !r->be->rt_copy(t.id, d.x0, d.y0, cid, cr)) { ok = 0; break; }
        } else if (!r->be->rt_load_px(t.id, d, px.data())) { ok = 0; break; }
        n += (size_t)w * (size_t)h;
    }
    for (uint16_t b : kl) { kt[b] = 0; dm.zero_block(b); }
    if (cid >= 0) {
        if (ok) {
            auto old = g_f2v.m.find(vkey);
            if (old != g_f2v.m.end()) { r->be->rt_destroy(old->second.id); g_f2v.bytes -= old->second.nb; g_f2v.m.erase(old); }
            g_f2v.m[vkey] = F2V{ cid, box, (uint32_t)g_filt_frame, cnb };
            g_f2v.bytes += cnb;
            g_f2v.built++;
        } else r->be->rt_destroy(cid);
    }
    for (uint16_t b : ml) mark[b] = 0;
    if (bad) FV_REF(3);
    if (!ok) FV_REF(6);   /* (parts already in t: it is written back and made stale as before -- the image path) */
#undef FV_REF
    t.ver = ++g_t6.ver;
    g_fim_skip[g_fim_nskip++] = &t;
    F.fv_done++;
    F.fv_px += (uint64_t)n;
    F.fv_parts += rs.size();
    F.fv_us += now_us() - t0;
    return 1;
}
/* (fimage2 p5) a texture read of rectangle tr of (tbp, tbw, tpsm) needs no write-back of t: none of its blocks lies in what
 * t's write-back would write (the dirty box, clipped to its rows, in its dirty pages) */
static int f2_tex_clean(const Rt &t, uint32_t tbp, uint32_t tbw, int tpsm, const GpuRect &tr)
{
    F2State &F = g_f2;
    if (!f2_on() || (t.bp & 31) || !t.has_dirty) return 0;
    int bwk, bhk, twk, thk;
    if (!blk_dims(tpsm, &bwk, &bhk) || !blk_dims(t.psm, &twk, &thk) || tr.x1 <= tr.x0 || tr.y1 <= tr.y0 || tr.x0 < 0 || tr.y0 < 0 ||
        tr.x1 > 2048 || tr.y1 > 2048)
        return 0;
    F.tb_asked++;
    static std::vector<uint8_t> mark;
    static std::vector<uint16_t> ml;
    if (mark.empty()) mark.assign(16384, 0);
    ml.clear();
    if (tbw == 0) tbw = 1;
    for (int by = tr.y0 / bhk; by <= (tr.y1 - 1) / bhk; by++)
        for (int bx = tr.x0 / bwk; bx <= (tr.x1 - 1) / bwk; bx++) {
            const uint32_t b = (gs_pixel_addr(tpsm, tbp, tbw, (uint32_t)(bx * bwk), (uint32_t)(by * bhk), NULL) >> 8) & 16383u;
            if (t.dirty_pages.get(b >> 5) && !mark[b]) { mark[b] = 1; ml.push_back((uint16_t)b); }
        }
    int hit = 0;
    if (!ml.empty()) {
        GpuRect d = t.dirty;
        if (d.x0 < 0) d.x0 = 0;
        if (d.y0 < 0) d.y0 = 0;
        if (d.x1 > t.w) d.x1 = t.w;
        if (d.y1 > t.h) d.y1 = t.h;
        for (int by = d.y0 / thk; by <= (d.y1 - 1) / thk && !hit && d.y1 > d.y0 && d.x1 > d.x0; by++)
            for (int bx = d.x0 / twk; bx <= (d.x1 - 1) / twk; bx++) {
                const uint32_t b = (gs_pixel_addr(t.psm, t.bp, t.bw ? t.bw : 1, (uint32_t)(bx * twk), (uint32_t)(by * thk), NULL) >> 8) & 16383u;
                if (mark[b] && t.dirty_pages.get(b >> 5)) { hit = 1; break; }
            }
    }
    for (uint16_t b : ml) mark[b] = 0;
    if (!hit) F.tb_clean++;
    return !hit;
}
static void f2_stats(FILE *f)
{
    const F2State &F = g_f2;
    if (F.on <= 0) return;
    fprintf(f, "native image (fimage2): loads planned from the holder map: asked %llu, done %llu "
               "(%llu px; %llu parts: %llu rasters, %llu zero, %llu copies; %llu top-layer copies), refused: kind %llu, top format %llu, "
               "top stale %llu, geometry %llu, source planes %llu, holder gone %llu, holder format %llu, holder stale %llu, own newer draws %llu, "
               "partial upload %llu, local copy %llu, state load %llu, write-back no holder %llu, backend %llu, parts %llu; %.1f ms\n",
            (unsigned long long)F.asked, (unsigned long long)F.done, (unsigned long long)F.px, (unsigned long long)F.parts,
            (unsigned long long)F.rasters, (unsigned long long)F.zeros, (unsigned long long)F.copies, (unsigned long long)F.overlays,
            (unsigned long long)F.ref[0], (unsigned long long)F.ref[1], (unsigned long long)F.ref[2], (unsigned long long)F.ref[3],
            (unsigned long long)F.ref[4], (unsigned long long)F.ref[5], (unsigned long long)F.ref[6], (unsigned long long)F.ref[7],
            (unsigned long long)F.ref[8], (unsigned long long)F.ref[9], (unsigned long long)F.ref[10], (unsigned long long)F.ref[11],
            (unsigned long long)F.ref[12], (unsigned long long)F.ref[13], (unsigned long long)F.ref[14], F.us / 1000.0);
    fprintf(f, "native image (fimage2): copies merged %llu; copy batches %llu\n", (unsigned long long)F.merged,
            (unsigned long long)F.batches);
    fprintf(f, "native image (fimage2): GPU raster cache (cap %llu MB): hits %llu, built %llu, evicted %llu, failed %llu, kept %llu KB\n",
            (unsigned long long)(g_f2g.cap >> 20), (unsigned long long)g_f2g.hits, (unsigned long long)g_f2g.built,
            (unsigned long long)g_f2g.evicted, (unsigned long long)g_f2g.fail, (unsigned long long)(g_f2g.bytes >> 10));
    fprintf(f, "native image (fimage2 texture): mesh views composed asked %llu, done %llu, refused %llu; texture reads "
               "per block asked %llu, no write-back %llu\n",
            (unsigned long long)F.mt_asked, (unsigned long long)F.mt_done, (unsigned long long)F.mt_ref, (unsigned long long)F.tb_asked,
            (unsigned long long)F.tb_clean);
    fprintf(f, "native image (fimage2): format view cache: hits %llu, built %llu, kept %zu\n",
            (unsigned long long)g_f2v.hits, (unsigned long long)g_f2v.built, g_f2v.m.size());
    fprintf(f, "native image (fimage2): format views asked %llu, done %llu (%llu px, %llu parts), refused: kind %llu, upload format %llu, "
               "partial / geometry %llu, partly written block %llu, stale there %llu, targets %llu, backend %llu, nothing of t %llu; %.1f ms\n",
            (unsigned long long)F.fv_asked, (unsigned long long)F.fv_done, (unsigned long long)F.fv_px, (unsigned long long)F.fv_parts,
            (unsigned long long)F.fv_ref[0], (unsigned long long)F.fv_ref[1], (unsigned long long)F.fv_ref[2], (unsigned long long)F.fv_ref[3],
            (unsigned long long)F.fv_ref[4], (unsigned long long)F.fv_ref[5], (unsigned long long)F.fv_ref[6], (unsigned long long)F.fv_ref[7],
            F.fv_us / 1000.0);
}
static void fim_stats(FILE *f)
{
    {   /* (fimage) every level */
        const uint32_t fr = g_fimt.f1 > g_fimt.f0 ? g_fimt.f1 - g_fimt.f0 : 1u;
        const uint64_t w = g_fimt.bytes[0] + g_fimt.bytes[3] + g_fimt.bytes[4], rd = g_fimt.bytes[1] + g_fimt.bytes[2];
        fprintf(f, "native image traffic (fimage): EE frames %u; written: upload batches %llu (%llu KB), target write-backs %llu (%llu KB), "
                   "local copies %llu (%llu KB); read into targets: loads %llu (%llu KB), reinterpretations %llu (%llu KB); per frame: "
                   "written %.1f KB, read %.1f KB\n", fr, (unsigned long long)g_fimt.n[3], (unsigned long long)(g_fimt.bytes[3] >> 10),
                (unsigned long long)g_fimt.n[0], (unsigned long long)(g_fimt.bytes[0] >> 10), (unsigned long long)g_fimt.n[4],
                (unsigned long long)(g_fimt.bytes[4] >> 10), (unsigned long long)g_fimt.n[1], (unsigned long long)(g_fimt.bytes[1] >> 10),
                (unsigned long long)g_fimt.n[2], (unsigned long long)(g_fimt.bytes[2] >> 10), (double)w / 1024.0 / fr, (double)rd / 1024.0 / fr);
    }
    f2_stats(f);   /* (fimage2) */
    if (g_fim.on <= 0) return;
    fprintf(f, "native image (fimage, RG_NR_IMG=1): uploads into dirty targets asked %llu, taken by the target %llu (%llu px), refused: "
               "format %llu, geometry %llu, partial %llu, outside %llu, stale there %llu, targets %llu, backend %llu; blocks carved %llu "
               ", uncarved pages %llu, texture reads asked %llu, without the write-back %llu; %.1f ms\n",
            (unsigned long long)g_fim.asked, (unsigned long long)g_fim.merged, (unsigned long long)g_fim.px, (unsigned long long)g_fim.ref[0],
            (unsigned long long)g_fim.ref[1], (unsigned long long)g_fim.ref[2], (unsigned long long)g_fim.ref[3], (unsigned long long)g_fim.ref[4],
            (unsigned long long)g_fim.ref[5], (unsigned long long)g_fim.ref[6], (unsigned long long)g_fim.carved,
            (unsigned long long)g_fim.uncarve, (unsigned long long)g_fim.tex_asked, (unsigned long long)g_fim.tex_skip, g_fim.us / 1000.0);
    fprintf(f, "native image (fimage): loads under dirty targets asked %llu, done %llu (no part in a box %llu; "
               "copies %llu), refused: kind %llu, target format %llu, stale there %llu, geometry %llu, parts %llu, backend %llu\n",
            (unsigned long long)g_fov.asked, (unsigned long long)g_fov.done, (unsigned long long)g_fov.none,
            (unsigned long long)g_fov.copies, (unsigned long long)g_fov.ref[0], (unsigned long long)g_fov.ref[1], (unsigned long long)g_fov.ref[2],
            (unsigned long long)g_fov.ref[3], (unsigned long long)g_fov.ref[4], (unsigned long long)g_fov.ref[5]);
}
/* (lane updedup) $RG_UPD_CENSUS=1, measurement only: every host->local transfer classified against the ones before it
 * (exit lines "native device upload census"): elided by the same-rectangle check; the same bytes as the last transfer
 * into the same rectangle but refused (a block written since / a target dirty there); bytes this rectangle held before
 * but not last (a rectangle cycling between contents); bytes last uploaded at another rectangle; new bytes; partial
 * transfers and copies.  Per class: count, bytes, the shapes (format, width x height) with the most bytes. */
enum { UPD_ELIDED = 0, UPD_SAME_EPOCH, UPD_SAME_DIRTY, UPD_CYCLE, UPD_MOVED, UPD_NEW, UPD_PART, UPD_N };
struct UpdCls { uint64_t n, b; };
static struct UpdCensus {
    int on = -1;
    UpdCls c[UPD_N];
    std::unordered_map<uint64_t, uint64_t> where;              /* content hash -> key hash of its last transfer */
    std::unordered_map<uint64_t, std::vector<uint64_t>> hist;  /* key hash -> its last 16 content hashes */
    std::map<std::tuple<int, int, int, int>, UpdCls> shape;    /* (class, psm, w, h) */
    uint64_t cyc_dist[6];                                      /* UPD_CYCLE: how far back (1, 2, 3-4, 5-8, 9-16) */
} g_upd;
static int upd_on()
{
    if (g_upd.on < 0) { const char *e = getenv("RG_UPD_CENSUS"); g_upd.on = e && *e && *e != '0'; }
    return g_upd.on;
}
/* cls: UPD_ELIDED / UPD_SAME_* / UPD_PART as the caller knows it, -1: classify by history */
static void upd_note(int cls, uint64_t kh, uint64_t ch, const gs_mem_rect &rc, uint32_t bytes)
{
    std::vector<uint64_t> &hv = g_upd.hist[kh];
    if (cls < 0) {
        int at = -1;
        for (int i = (int)hv.size() - 1, k = 0; i >= 0; i--, k++)
            if (hv[i] == ch) { at = k; break; }
        if (at >= 0) {
            cls = UPD_CYCLE;
            g_upd.cyc_dist[at < 1 ? 0 : at < 2 ? 1 : at < 4 ? 2 : at < 8 ? 3 : 4]++;
        } else
            cls = g_upd.where.count(ch) ? UPD_MOVED : UPD_NEW;
    }
    g_upd.c[cls].n++;
    g_upd.c[cls].b += bytes;
    UpdCls &s = g_upd.shape[std::make_tuple(cls, rc.psm, (int)rc.w, (int)rc.h)];
    s.n++;
    s.b += bytes;
    if (cls != UPD_PART) {
        if (hv.empty() || hv.back() != ch) {
            hv.push_back(ch);
            if (hv.size() > 16) hv.erase(hv.begin());
        }
        g_upd.where[ch] = kh;
    }
}
static void upd_print(FILE *f)
{
    if (!upd_on()) return;
    static const char *const nm[UPD_N] = { "elided", "same as last there, a block written since", "same as last there, a target dirty there",
                                           "held there before (not last)", "last uploaded at another rectangle", "new bytes", "partial / copy" };
    uint64_t tn = 0, tb = 0;
    for (int i = 0; i < UPD_N; i++) { tn += g_upd.c[i].n; tb += g_upd.c[i].b; }
    fprintf(f, "native device upload census (RG_UPD_CENSUS): %llu transfers, %llu KB; rectangles %zu, distinct contents %zu\n",
            (unsigned long long)tn, (unsigned long long)(tb >> 10), g_upd.hist.size(), g_upd.where.size());
    for (int i = 0; i < UPD_N; i++) {
        fprintf(f, "native device upload census:   %-44s %8llu (%5.1f%%) %9llu KB (%5.1f%%)", nm[i], (unsigned long long)g_upd.c[i].n,
                tn ? 100.0 * g_upd.c[i].n / tn : 0.0, (unsigned long long)(g_upd.c[i].b >> 10), tb ? 100.0 * g_upd.c[i].b / tb : 0.0);
        std::vector<std::pair<uint64_t, std::tuple<int, int, int, int>>> v;
        for (const auto &e : g_upd.shape)
            if (std::get<0>(e.first) == i) v.push_back({ e.second.b, e.first });
        std::sort(v.begin(), v.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
        fprintf(f, "  top:");
        for (size_t k = 0; k < v.size() && k < 8; k++) {
            const UpdCls &s = g_upd.shape[v[k].second];
            fprintf(f, " psm%d %dx%d %llux %lluKB;", std::get<1>(v[k].second), std::get<2>(v[k].second), std::get<3>(v[k].second),
                    (unsigned long long)s.n, (unsigned long long)(s.b >> 10));
        }
        fprintf(f, "\n");
    }
    fprintf(f, "native device upload census: held there before, transfers back: 1 %llu, 2 %llu, 3-4 %llu, 5-8 %llu, 9-16 %llu\n",
            (unsigned long long)g_upd.cyc_dist[0], (unsigned long long)g_upd.cyc_dist[1], (unsigned long long)g_upd.cyc_dist[2],
            (unsigned long long)g_upd.cyc_dist[3], (unsigned long long)g_upd.cyc_dist[4]);
}
static void mem_xfer(gpu_renderer *r, const gs_mem_rect *rc0, const uint8_t *data, uint32_t npx) { mem_xfer_ex(r, rc0, data, npx, 0); }
static void mem_xfer_ex(gpu_renderer *r, const gs_mem_rect *rc0, const uint8_t *data, uint32_t npx, int copy)
{
    TrProf tp_(TRP_XFER);
    tx_window(r);
    gs_mem_rect rc = *rc0;
    int psm = rc.psm, bpp = gs_psm_bpp(psm);
    if (!bpp || !npx || !rc.w || !rc.h) return;
    if (rc.bw == 0) rc.bw = 1;
    uint64_t total = (uint64_t)rc.w * rc.h;
    if (npx > total) npx = (uint32_t)total;
    double t0 = now_us();
    uint32_t bytes = (uint32_t)(((uint64_t)npx * (uint32_t)bpp + 7) / 8);
    uint32_t rows = (npx + rc.w - 1) / rc.w;
    Pages tp = xfer_pages(rc, rows);
    uint32_t key[7] = { rc.bp, rc.bw, (uint32_t)psm, rc.x, rc.y, rc.w, rc.h };
    uint64_t kh = fnv64((const uint8_t *)key, sizeof key);
    uint32_t slot = (uint32_t)(kh % 4096u);
    if (r->elide.empty()) r->elide.resize(4096);
    /* (the bytes' hash is also the blocks' content key: always) */
    int seen = r->elide[slot].used && !memcmp(r->elide[slot].key, key, sizeof key);
    /* ((apicut4) with sources on: XXH3, several times fnv64's speed; the value is a key only) */
    /* ((updedup) the producer's value for these very bytes, else the same value from the AVX2 kernel when the CPU has
     * it: nr_xxh.c) */
    uint64_t h0;
    if (!tx_on(r)) h0 = fnv64(data, bytes);
    else if (upd_fast() && g_upre.p == data && g_upre.n == bytes) {
        h0 = g_upre.h;
        g_upre.used++;
        if (upd_fast() == 2) { g_upre.checked++; if (gpu_upd_xxh3(data, bytes) != h0) g_upre.bad++; }
    } else h0 = upd_fast() ? gpu_upd_xxh3(data, bytes) : (uint64_t)XXH3_64bits(data, bytes);
    g_upre.p = NULL;
    uint64_t h = h0 ^ (kh * 31u);
    r->x_n++;
    r->x_bytes += bytes;
    int ucls = -1;   /* (updedup census) */
    if (!copy && npx == total && seen && r->elide[slot].hash == h) {
        /* the same bytes into the same rectangle, none of its blocks written since and no target
         * holding newer pixels there: the mirror already holds exactly these bytes */
        Elide &e = r->elide[slot];
        bool ok = true;
        for (uint16_t b : e.blocks)
            if (tr_epoch(b) != e.epoch) { ok = false; ucls = UPD_SAME_EPOCH; break; }
        if (ok)
            for (const Rt &t : r->rts)
                if (rt_dirty_in(t, tp)) { ok = false; ucls = UPD_SAME_DIRTY; break; }
        if (ok && upd_on()) upd_note(UPD_ELIDED, kh, h ^ (kh * 31u), rc, bytes);
        if (ok) {
            r->x_elided++;
            r->x_elided_bytes += bytes;
            r->x_us += now_us() - t0;
            /* (tgt6) an upload leaves the same state whether or not its bytes were already there: the pages hold
             * uploaded data again (below: drawn.sub).  Without it "a texture the GPU drew" (the As > 0x80 rule of
             * gpu_nr_im_submit_swap, tex_pages_ordinary) depended on whether some reader had written the target
             * back before the upload came: the System screen's cursor arrow (out/tgt6/mt1).  $RG_NR_ELIDE_DRAWN:
             * default on at RG_NR_TGT >= 3 only (level 0 keeps its picture) */
            if (tp.overlaps(r->drawn)) { r->drawn.sub(tp); g_t6.elide_drawn++; }
            return;
        }
    }
    if (upd_on()) upd_note(copy || npx != total ? UPD_PART : ucls, kh, h ^ (kh * 31u), rc, bytes);
    double tB = now_us(); r->x_t[0] += tB - t0;
    if (nr_texrep_on() && !copy) nr_texrep_xfer(&rc, data, npx);   /* texture dump / replacement: the CPU copy (docs/TEXTURES.md) */
    /* targets holding newer pixels there go to the mirror first (the transfer's bits then land
     * over them) */
    Pages full;
    full.clear();
    if ((uint64_t)npx == total) full = xfer_full_pages(rc, rows);
    for (Rt &t : r->rts)
        if (rt_dirty_in(t, tp)) {
            if (t.dirty_pages.overlaps(full)) {
                /* (tgt5) the transfer rewrites those pages whole: what the target drew there needs no write */
                t.dirty_pages.sub(full);
                g_t3.voided++;
                if (!t.dirty_pages.any()) t.has_dirty = 0;
            }
            if (rt_dirty_in(t, tp)) {
                /* (apicut5) the transfer and the target write different bit planes: no order between them */
                if (g_tx.on > 0 && g_tx.voidw && !(tx_planes(t.psm) & tx_planes(psm))) { g_tx.n_wb_skip++; continue; }
                if (fim_merge(r, t, rc, data, npx, rows)) continue;   /* (fimage) the target takes the upload's pixels */
                if (f2_fview(r, t, rc, data, npx, rows, h)) continue;    /* (fimage2) ... as its own format reads them */
                WbCause wc(WBC_UPLOAD); rt_writeback(r, t);
            }
        }
    double tC = now_us(); r->x_t[1] += tC - tB;
    /* the blocks of the rectangle (its formats' block grid) and whether the transfer writes every
     * bit of each (the content key: a whole block is the transfer's alone) */
    static std::vector<uint8_t> btouch;
    static std::vector<uint16_t> blist;
    static std::vector<uint8_t> bfull;
    if (btouch.empty()) btouch.assign(16384, 0);
    blist.clear();
    bfull.clear();
    const BlkTab *bt = blk_tab(psm);
    const uint32_t bwk = bt->bwk, bhk = bt->bhk, full_rows = npx / rc.w;
    const int fullfmt = !(psm == GS_PSMCT24 || psm == GS_PSMZ24 || psm == GS_PSMT8H || psm == GS_PSMT4HL || psm == GS_PSMT4HH);
    /* (apicut5, $RG_NR_XBLK; on at RG_NR_API >= 4) a complete upload at (0, 0) of a page-aligned buffer: a page cell
     * inside the rectangle is its 32 blocks, whatever the format arranges inside it -- no address function per
     * block, and the tables below are walked in address order; cells the rectangle cuts: block by block */
    static int xblk = -1;
    if (xblk < 0) { const char *e = getenv("RG_NR_XBLK"); xblk = e && *e ? e[0] != '0' : nr_imm_on(); }
    int pgw = 64, pgh = 32;
    uint32_t bwp = 0;
    if (xblk) page_geom(psm, rc.bw, &pgw, &pgh, &bwp);
    if (xblk && bwp && rc.x == 0 && rc.y == 0 && !(rc.bp & 31u) && npx == total && rc.w <= bwp * (uint32_t)pgw &&
        ((rc.w + (uint32_t)pgw - 1u) / (uint32_t)pgw) * ((rows + (uint32_t)pgh - 1u) / (uint32_t)pgh) <= 512u) {
        const uint32_t ncx = (rc.w + (uint32_t)pgw - 1u) / (uint32_t)pgw, ncy = (rows + (uint32_t)pgh - 1u) / (uint32_t)pgh;
        const uint8_t fv = (uint8_t)(fullfmt | 2);
        for (uint32_t cy = 0; cy < ncy; cy++)
            for (uint32_t cx = 0; cx < ncx; cx++) {
                if ((cx + 1u) * (uint32_t)pgw <= rc.w && (cy + 1u) * (uint32_t)pgh <= rows) {
                    const uint32_t b0 = (((rc.bp >> 5) + cy * bwp + cx) * 32u) & 16383u;
                    const size_t at = blist.size();
                    blist.resize(at + 32u);
                    bfull.resize(at + 32u, fv);
                    for (uint32_t i = 0; i < 32u; i++) blist[at + i] = (uint16_t)(b0 + i);
                    continue;
                }
                const uint32_t xe = (cx + 1u) * (uint32_t)pgw < rc.w ? (cx + 1u) * (uint32_t)pgw : rc.w;
                const uint32_t ye = (cy + 1u) * (uint32_t)pgh < rows ? (cy + 1u) * (uint32_t)pgh : rows;
                for (uint32_t yb = cy * (uint32_t)pgh; yb < ye; yb += bhk)
                    for (uint32_t xb = cx * (uint32_t)pgw; xb < xe; xb += bwk) {
                        uint32_t b = (nr_tc_addr(psm, rc.bp, rc.bw, xb, yb, NULL) >> 8) & 16383u;
                        int geo = xb + bwk <= rc.w && yb + bhk <= full_rows;
                        blist.push_back((uint16_t)b);
                        bfull.push_back((uint8_t)((fullfmt && geo) | (geo << 1)));
                    }
            }
    } else
    for (uint32_t yb = rc.y & ~(bhk - 1); yb < rc.y + rows; yb += bhk)
        for (uint32_t xb = rc.x & ~(bwk - 1); xb < rc.x + rc.w; xb += bwk) {
            uint32_t b = (nr_tc_addr(psm, rc.bp, rc.bw, xb & 2047u, yb & 2047u, NULL) >> 8) & 16383u;
            int geo = xb >= rc.x && xb + bwk <= rc.x + rc.w && yb >= rc.y && yb + bhk <= rc.y + full_rows;
            int full = fullfmt && geo;
            if (btouch[b]) continue;   /* (a rectangle that wraps at 2048) */
            btouch[b] = 1;
            blist.push_back((uint16_t)b);
            bfull.push_back((uint8_t)(full | (geo << 1)));   /* (bit 1: every pixel of the block, whatever the format's bits) */
        }
    /* (apicut4) the transfer as a source; its bytes into the mirror now (xfer_gpu: what stood here),
     * or when a consumer needs them (deferred) */
    /* (apicut4) the transfer as a source (CPU consumers: tx_decode, palettes, owner rasters); (gsm stage B) its
     * texels the store's writer (tr_upload, below) -- nothing is deferred: there is no image to land in */
    const int txon = tx_on(r), txp = tx_planes(psm);
    uint32_t txi = 0;
    if (txon && npx == total && rc.x + rc.w <= 2048u && rc.y + rows <= 2048u && bytes <= (8u << 20))
        txi = tx_keep(rc, data, bytes, npx, rows, h, tp, txp, blist) + 1u;
    double tD = now_us(); r->x_t[2] += tD - tC;
    /* (gsm stage C) the upload's operation key is the registry's next writer key: the source owners first (they read
     * the epochs the blocks have before the upload), then the store's writer (tr_upload: epochs, content keys, the
     * holder map's kind, page stamps) */
    const uint32_t ep = tr_next_key();
    double tS1 = g_txw.on > 0 ? now_us() : 0.0;
    if (txon) tx_xfer_blocks(r, blist, bfull, ep, txp, txi, 0);   /* (apicut4; before the epochs change) */
    tr_upload(psm, rc.bp, rc.bw, rc.x, rc.y, rc.w, npx, data, copy, h);   /* (gsm stage B) the store's writer */
    double tS2 = g_txw.on > 0 ? now_us() : 0.0;
    for (size_t i = 0; i < blist.size(); i++) btouch[blist[i]] = 0;
    double tS3 = g_txw.on > 0 ? now_us() : 0.0;
    if (g_txw.on == 2) { g_txw.sub[0] += tS1 - tD; g_txw.sub[1] += tS2 - tS1; g_txw.sub[2] += tS3 - tS2; g_txw.nblk += blist.size(); }
    if (txi) {   /* (apicut4) */
        TxSrc &ts = g_tx.src[txi - 1u];
        ts.deferred = 0;
        if (!ts.owned) tx_src_free(txi - 1u);
    }
    if (npx == total && !copy) {
        Elide &e = r->elide[slot];
        memcpy(e.key, key, sizeof key);
        e.hash = h;
        e.epoch = ep;
        e.blocks = blist;
        e.used = 1;
    }
    double tE = now_us(); r->x_t[3] += tE - tD;
    if (g_fim_nskip)   /* (fimage) the blocks the upload wrote whole: the upload's, not the merged targets' dirt */
        for (int k = 0; k < g_fim_nskip; k++) {
            Rt &mt = *g_fim_skip[k];
            for (size_t i = 0; i < blist.size(); i++)
                if (bfull[i] & 2) { mt.fim_clean[(blist[i] >> 5) & 511u] |= 1u << (blist[i] & 31u); g_fim.carved++; mt.fim_nclean = 1; }
        }
    store_written(r, tp, g_tx.on > 0 && g_tx.voidw ? txp : 7);
    g_fim_nskip = 0;   /* (fimage) */
    if (!copy) r->drawn.sub(tp);   /* uploaded data (item 8, tex_pages_ordinary); (cut10) not a copy's */
    r->stats.upload_bytes += bytes;
    r->x_t[4] += now_us() - tE;
    r->x_us += now_us() - t0;
}

/* the CLUT cell values a load would write (gs_tex.c gs_tex0_written's arithmetic) from the
 * words of the kept transfers that were the last write of every block the palette lies in;
 * 0 when one of them is not CPU-known */
/* (gfxperf) CSM1 palettes (16 x 16 or 8 x 2 pixels, one page at BW 1): each cell's word as block
 * offset from CBP + word in the block, bit shift and mask (nr_tc_word at CBP 0); the word at
 * CBP bp is then ((bp + blk) & 0x3FFF) * 64 + wib, as nr_tc_word computes it.  $RG_NR_CLUTTAB=0:
 * nr_tc_word per cell */


static int clut_load(gpu_renderer *r, gpu_gs *gs, const gs_mem_rect *rc, int csm, uint32_t csa, int cpsm, uint32_t n,
                     int dry)
{
    Pages p = pages_of_rect(rc);
    /* targets with newer pixels in the palette's pages first (the block epochs then say whether
     * a kept transfer still holds the palette) */
    for (Rt &t : r->rts)
        if (rt_dirty_in(t, p)) { WbCause wc(WBC_CLUT); rt_writeback(r, t); }
    uint16_t cells[512];
    memcpy(cells, gs->clut, sizeof cells);
    if (dry) { r->clut_dry_gpu++; return 2; }
    int is32 = cpsm == GS_PSMCT32 || cpsm == GS_PSMCT24;
    uint32_t u[3][4] = { { rc->bp, (uint32_t)rc->psm, (uint32_t)csm, csa },
                         { n, (uint32_t)is32, rc->bw, rc->x / 16u },
                         { rc->y, 0, 0, 0 } };
    if (!r->be->clut_load_gpu(u)) return 0;
    clut_words(csm, csa, cpsm, n, r->clut_own, 1);
    r->clut_own_any = 1;
    r->clut_seen_loads = gs->stats.clut_loads;   /* gs->clut did not change: the generation by hand */
    r->clut_gen_id++;
    r->clut_uploaded_gen = r->clut_gen_id;       /* the buffer holds it */
    r->clut_valid = 1;
    r->clut_gpu_n++;
    r->stats.clut_gpu++;
    return 2;
}

/* Probe lag (gpu_config.probe_lag; docs/NATIVE-THREADS.md "3h").  A probe group = the reads
 * between two writes to local memory (GfxEndFrame's four 8x8 Z reads of one frame).  Each read
 * takes a copy of its rectangle's page neighbourhood (12 px around it: at most 2 x 2 pages) for
 * the NEXT group, and is served from the previous group's copy when one holds all its pages
 * (else from its own copy, waiting: exact).  Probe reads never become HotRead entries (their
 * per-batch early copies would recycle the staging slots under the kept copies).
 * Deterministic (a function of the draw stream); the copy is a frame old when mapped, so the
 * map does not wait for the frame being drawn. */
static uint64_t lag_gen(const gpu_renderer *r) { return r->stats.batches + r->x_n + r->l2l_n + 1; }

static bool pages_within(const Pages &a, const Pages &b)
{
    for (int i = 0; i < 16; i++) if (a.w[i] & ~b.w[i]) return false;
    return true;
}

static int lag_serve(gpu_renderer *r, const LagRead &e, std::vector<uint8_t> &mem, int16_t *off)
{
    double t0 = now_us();
    const uint8_t *m = r->be->snap_map(e.slot);
    if (m) {
        int n = 0;
        for (uint32_t pg = 0; pg < 512; pg++) off[pg] = e.pages.get(pg) ? (int16_t)n++ : (int16_t)-1;
        mem.resize((size_t)n * 8192u);
        memcpy(mem.data(), m, (size_t)n * 8192u);
        r->be->snap_unmap(e.slot);
    }
    r->stats.download_us += (uint64_t)(now_us() - t0);
    return m != NULL;
}

static bool lag_live(const gpu_renderer *r, const LagRead &e)
{
    return e.used && e.slot >= 0 && e.slot < GpuBackend::SNAP_SLOTS && r->snap_slot_serial[e.slot] == e.serial;
}

static int lag_read(gpu_renderer *r, const gs_mem_rect *rc, const Pages &p, std::vector<uint8_t> &mem, int16_t *off)
{
    uint64_t g = lag_gen(r);
    if (g != r->lag_cur) { r->lag_prev = r->lag_cur; r->lag_cur = g; }
    int served = 0;
    for (LagRead &e : r->lag)
        if (e.gen == r->lag_prev && lag_live(r, e) && pages_within(p, e.pages)) {
            served = lag_serve(r, e, mem, off);
            break;
        }
    if (served) r->lag_hits++;
    /* the copy for the next group (also this read's, when the previous group had none) */
    int x0 = (int)rc->x - 12, y0 = (int)rc->y - 12;
    Pages pe = pages_of(rc->bp, rc->bw, rc->psm, x0 < 0 ? 0 : x0, y0 < 0 ? 0 : y0, (int)(rc->x + rc->w) + 12,
                        (int)(rc->y + rc->h) + 12);
    int npe = 0;
    for (int i = 0; i < 16; i++) for (uint32_t m = pe.w[i]; m; m &= m - 1) npe++;
    if (npe > 4 || !pages_within(p, pe)) pe = p;
    LagRead *cur = NULL;
    for (LagRead &e : r->lag)
        if (e.gen == g && lag_live(r, e) && pages_within(pe, e.pages)) { cur = &e; break; }
    if (!cur) {
        LagRead *v = NULL;
        for (LagRead &e : r->lag) {
            if (!e.used) { v = &e; break; }
            if (e.gen == g) continue;
            if (!v || e.gen < v->gen) v = &e;
        }
        if (v) {
            HotRead h = {};
            h.pages = pe;
            h.slot = -1;
            hot_snapshot(r, h);   /* write-backs of the targets on those pages + the copy (no wait) */
            v->used = h.state == 1;
            v->pages = pe;
            v->slot = h.slot;
            v->serial = h.slot >= 0 && h.slot < GpuBackend::SNAP_SLOTS ? r->snap_slot_serial[h.slot] : 0;
            v->gen = g;
            if (v->used) { r->lag_copies++; cur = v; }
        }
    }
    if (!served && cur) {
        /* no copy from the previous group: this group's copy, now (waits, exact) */
        served = lag_serve(r, *cur, mem, off);
        if (served) r->lag_misses++;
    }
    return served;
}

/* local->host: rc's pixels from an early copy of its pages when one is valid (the pages
 * unchanged since), else written back and copied now (waits for the GPU) */
static void mem_read_pack(const gs_mem_rect *rc, const uint8_t *src, const int16_t *off, uint8_t *out, uint32_t cap);
static int mem_read(gpu_renderer *r, const gs_mem_rect *rc, uint8_t *out, uint32_t cap)
{
    g_lmc.mem_read++;
    Pages p = pages_of_rect(rc);
    int np = 0;
    for (int i = 0; i < 16; i++) for (uint32_t m = p.w[i]; m; m &= m - 1) np++;
    static std::vector<uint8_t> mem;   /* the pages read, in page order */
    static int16_t off[512];
    const uint8_t *src = NULL;
    if (r->probe_lag && np <= 4 && (rc->psm & 0x30) == 0x30 && rc->w <= 16 && rc->h <= 16 &&
        lag_read(r, rc, p, mem, off))
        src = mem.data();
    if (!src && np <= 4) {
        HotRead *h = NULL;
        for (HotRead &x : r->hot)
            if (x.used && x.rc.bp == rc->bp && x.rc.bw == rc->bw && x.rc.psm == rc->psm && x.rc.x == rc->x &&
                x.rc.y == rc->y && x.rc.w == rc->w && x.rc.h == rc->h) { h = &x; break; }
        if (!h) {
            HotRead *v = &r->hot[0];
            for (HotRead &x : r->hot) if (!x.used || x.last < v->last) { v = &x; if (!x.used) break; }
            v->used = 1;
            v->rc = *rc;
            v->pages = p;
            v->state = 0;
            v->slot = -1;
            h = v;
        }
        h->last = ++r->hot_tick;
        if (h->state != 1 || r->no_early) hot_snapshot(r, *h);
        double t0 = now_us();
        const uint8_t *m = h->state == 1 ? r->be->snap_map(h->slot) : NULL;
        if (m) {
            mem.resize((size_t)np * 8192u);
            memcpy(mem.data(), m, (size_t)np * 8192u);
            r->be->snap_unmap(h->slot);
            r->stats.early_reads++;
            int k = 0;
            for (uint32_t pg = 0; pg < 512; pg++) off[pg] = p.get(pg) ? (int16_t)k++ : (int16_t)-1;
            src = mem.data();
        }
        r->stats.download_us += (uint64_t)(now_us() - t0);
        if (r->no_early) h->state = 0;
    }
    if (!src) {
        /* larger regions: written back and read back (no reader in the game so far) */
        for (Rt &t : r->rts)
            if (rt_dirty_in(t, p)) { WbCause wc(WBC_READ); rt_writeback(r, t); }
        /* (gsm stage C) the pages' words straight into the packed copy (no 4 MB buffer) */
        mem.resize((size_t)np * 8192u);
        double t0 = now_us();
        int k = 0;
        for (uint32_t pg = 0; pg < 512; pg++) off[pg] = -1;
        for (uint32_t pg = 0; pg < 512;) {
            if (!p.get(pg)) { pg++; continue; }
            uint32_t e = pg;
            while (e < 512 && p.get(e)) { off[e] = (int16_t)(k + (int)(e - pg)); e++; }
            r->be->store_read(pg * 2048u, (e - pg) * 2048u, (uint32_t *)(mem.data() + (size_t)k * 8192u));
            k += (int)(e - pg);
            pg = e;
        }
        r->stats.download_us += (uint64_t)(now_us() - t0);
        r->stats.downloads++;
        src = mem.data();
    }
    mem_read_pack(rc, src, off, out, cap);
    r->l2h_n++;
    return 0;
}
static void mem_read_pack(const gs_mem_rect *rc, const uint8_t *src, const int16_t *off, uint8_t *out, uint32_t cap)
{
    int bpp = gs_psm_bpp(rc->psm);
    uint32_t at = 0, nib_acc = 0, nib_n = 0;
    uint32_t bw = rc->bw ? rc->bw : 1;
    auto push = [&](uint8_t b) { if (at < cap) out[at] = b; at++; };
    static int fast_on = -1;
    if (fast_on < 0) { const char *e = getenv("RG_NR_READFAST"); fast_on = e && *e ? atoi(e) : 1; }
    if (fast_on && (rc->psm == GS_PSMCT32 || rc->psm == GS_PSMZ32 || rc->psm == GS_PSMCT24 || rc->psm == GS_PSMZ24)) {
        /* (bprewarm) the 32-bit-word formats: the address of a pixel differs from that of the first pixel of its
         * 8-pixel column group only in the column word bits (x & 7, y & 1; nr_texconv.c addr32), so the swizzle is
         * done once per group, not per pixel (a whole-frame capture, ScreenFadeCaptureFrame: ~4 ms -> <1 ms on the
         * game thread); the same words, in the same order, as the general loop below.  RG_NR_READFAST=0: off */
        const uint32_t m = bpp == 32 ? 0xFFFFFFFFu : 0x00FFFFFFu, nb = bpp == 32 ? 4u : 3u;
        for (uint32_t j = 0; j < rc->h; j++) {
            const uint32_t y = (rc->y + j) & 2047u, cw0 = (y & 1u) << 1;
            uint32_t gx = 0xFFFFFFFFu, gw = 0;
            for (uint32_t i = 0; i < rc->w; i++) {
                const uint32_t x = (rc->x + i) & 2047u;
                if ((x & ~7u) != gx) {
                    uint32_t w0, m0, sh0;
                    gx = x & ~7u;
                    nr_tc_word(rc->psm, rc->bp, bw, gx, y, &w0, &m0, &sh0);
                    gw = w0 - cw0;
                }
                const uint32_t w = gw + ((x & 1u) | cw0 | ((x & 6u) << 1)), pg = w >> 11;
                uint32_t word = 0;
                if (off[pg] >= 0) memcpy(&word, src + (size_t)off[pg] * 8192u + (w & 2047u) * 4u, 4);
                word &= m;
                if (at + nb <= cap) { memcpy(out + at, &word, nb); at += nb; }   /* little-endian: push()'s bytes */
                else for (uint32_t b = 0; b < nb; b++) push((uint8_t)(word >> (8 * b)));
            }
        }
        while (at < cap) out[at++] = 0;
        if (fast_on == 2) {   /* self-check (measurement): the general loop's bytes must be the same */
            static std::vector<uint8_t> chk;
            chk.assign(cap, 0);
            fast_on = 0;
            mem_read_pack(rc, src, off, chk.data(), cap);
            fast_on = 2;
            fprintf(stderr, "nr: READFAST check psm %d %ux%u: %s\n", rc->psm, rc->w, rc->h,
                    memcmp(chk.data(), out, cap) ? "MISMATCH" : "same");
        }
        return;
    }
    for (uint32_t j = 0; j < rc->h; j++)
        for (uint32_t i = 0; i < rc->w; i++) {
            uint32_t w, m, sh;
            nr_tc_word(rc->psm, rc->bp, bw, (rc->x + i) & 2047u, (rc->y + j) & 2047u, &w, &m, &sh);
            uint32_t pg = w >> 11, word = 0;
            if (off[pg] >= 0) memcpy(&word, src + (size_t)off[pg] * 8192u + (w & 2047u) * 4u, 4);
            uint32_t v = (word & m) >> sh;
            switch (bpp) {
            case 32: push((uint8_t)v); push((uint8_t)(v >> 8)); push((uint8_t)(v >> 16)); push((uint8_t)(v >> 24)); break;
            case 24: push((uint8_t)v); push((uint8_t)(v >> 8)); push((uint8_t)(v >> 16)); break;
            case 16: push((uint8_t)v); push((uint8_t)(v >> 8)); break;
            case 8: push((uint8_t)v); break;
            case 4:
                nib_acc |= (v & 15u) << (nib_n * 4);
                if (++nib_n == 2) { push((uint8_t)nib_acc); nib_acc = 0; nib_n = 0; }
                break;
            default: break;
            }
        }
    if (nib_n) push((uint8_t)nib_acc);
    while (at < cap) out[at++] = 0;   /* (the FIFO hands out whole quadwords) */
}

static void mem_copy(gpu_renderer *r, const gs_mem_rect *s, uint32_t dbp, uint32_t dbw, int dpsm, uint32_t dx, uint32_t dy)
{
    g_lmc.mem_copy++;
    gs_mem_rect d;
    d.bp = dbp; d.bw = dbw ? dbw : 1; d.psm = dpsm; d.x = dx; d.y = dy; d.w = s->w; d.h = s->h;
    Pages sp = xfer_pages(*s, s->h), dp = xfer_pages(d, d.h), both = sp;
    both.add(dp);
    for (Rt &t : r->rts)
        if (rt_dirty_in(t, both)) { WbCause wc(WBC_COPY); rt_writeback(r, t); }
    uint32_t u[3][4] = { { s->bp, s->bw ? s->bw : 1, (uint32_t)s->psm, s->x }, { s->y, s->w, s->h, dbp },
                         { d.bw, (uint32_t)dpsm, dx, dy } };
    if (c10_copy(r, s, d, sp, dp)) {   /* (cut10) a copy of owned pixels: an upload of them to the destination */
        if (nr_texrep_on() && !nr_texrep_copy(s, dbp, d.bw, dpsm, dx, dy))   /* (the replacement module as blk_write_gpu told it) */
            nr_texrep_gpu_write(dbp, d.bw, dpsm, (int)dx, (int)dy, (int)(dx + s->w), (int)(dy + s->h), 1);
        r->l2l_n++;
        return;
    }
    { const GpuRect cr = { 0, 0, (int)s->w, (int)s->h }; fimt_add(4, s->psm, cr); }   /* (fimage) */
    dev_copy_store(r, u);   /* (gsm stage B) the copy as the store's writer */
    GpuRect dr = { (int)dx, (int)dy, (int)(dx + s->w), (int)(dy + s->h) };
    /* texture dump / replacement: the copy on the CPU copy of local memory too (docs/TEXTURES.md) */
    int cpu = nr_texrep_on() ? (nr_texrep_copy(s, dbp, d.bw, dpsm, dx, dy) ? 1 : 2) : 0;
    blk_write_gpu(r, dbp, d.bw, dpsm, dr, cpu);
    store_written(r, dp);
    r->l2l_n++;
}

/* ============================================================ public */
extern "C" {


void gpu_config_default(gpu_config *c)
{
    memset(c, 0, sizeof *c);
    c->scale = 1;
}

gpu_renderer *gpu_create(const gpu_config *cfg, char *err, size_t errcap)
{
    gpu_config c;
    if (cfg) c = *cfg;
    else gpu_config_default(&c);
    if (c.scale < 1) c.scale = 1;
    if (c.scale > 8) c.scale = 8;
    {
        const char *nr = getenv("RG_GPU_NO_ROV");
        if (nr && nr[0] == '1') c.no_rov = 1;
        const char *nd = getenv("RG_GPU_NO_DECODE");
        if (nd && nd[0] == '1') c.no_tex_decode = 1;
        const char *rl = getenv("RG_GPU_READBACK_LAG");
        if (rl && rl[0] == '1') c.readback_lag = 1;
        const char *pl = getenv("RG_GPU_PROBE_LAG");
        if (pl && (pl[0] == '0' || pl[0] == '1')) c.probe_lag = pl[0] == '1';
        const char *nz = getenv("RG_GPU_NO_ZROV");
        if (nz && nz[0] == '1') c.no_zrov = 1;
        const char *rt = getenv("RG_RT");   /* graphics.raytracing (docs/RAYTRACING.md) */
        if (rt && rt[0] >= '0' && rt[0] <= '4') c.raytracing = rt[0] - '0';   /* (3: shadows + AO; 4: + reflections, rt5) */
    }
    if (c.no_rov) c.no_zrov = 1;
    GpuBackend *be = NULL;
    RG_X64_VA_FENCE(1);
#ifdef RG_HAVE_VULKAN
    {
        /* the Vulkan backend (docs/NATIVE-VULKAN.md): display.backend (gpu_config.api) or
         * $RG_GPU_API=vulkan; without a usable Vulkan 1.3 device the run continues on D3D11
         * (Windows; elsewhere Vulkan is the only backend) */
        const char *api = getenv("RG_GPU_API");
        if (api && *api) c.api = !strcmp(api, "vulkan") || !strcmp(api, "vk") ? 1 : 0;
#if !defined(_WIN32)
        c.api = 1;
#endif
        /* (rt14q, docs/RAYTRACING.md "RT14q") ray tracing asked for with Direct3D 11 (display.backend = d3d11, no $RG_GPU_API)
         * in the 64-bit exe: $RG_RT_AUTOVK=1 runs this session on Vulkan instead (both backends are at parity; the setting
         * itself is not changed).  Proposal, off by default until the USER decides */
        if (c.raytracing && c.api == 0 && !(api && *api) && sizeof(void *) == 8) {
            const char *av = getenv("RG_RT_AUTOVK");
            if (av && av[0] == '1') {
                c.api = 1;
                snprintf(g_be_notice, sizeof g_be_notice, "Ray tracing: using Vulkan for this session (Graphics API is Direct3D 11)");
                fprintf(stderr, "rg gpu: %s ($RG_RT_AUTOVK=1)\n", g_be_notice);
            }
        }
        if (c.api == 1) {
            be = gpu_backend_vulkan_create(&c, c.scale, err, errcap);
            if (be) fprintf(stderr, "rg gpu: %s\n", be->name());
#if defined(_WIN32)
            else fprintf(stderr, "rg gpu: Vulkan backend unavailable (%s); using Direct3D 11\n", err);
#endif
        }
    }
#endif
#if !defined(RG_HAVE_VULKAN)
    {
        /* (rt4, lane integ2's find) an exe built without the Vulkan backend (no dxc at configure
         * time) used to run Direct3D 11 silently when Vulkan or ray tracing was asked for: say so
         * once on stderr and in the settings overlay (gpu_nr_backend_notice) */
        const char *api = getenv("RG_GPU_API");
        int want_vk = c.api == 1 || (api && (!strcmp(api, "vulkan") || !strcmp(api, "vk")));
        if ((want_vk || c.raytracing) && !g_be_notice[0]) {
            snprintf(g_be_notice, sizeof g_be_notice, "Vulkan backend not built into this exe; using Direct3D 11%s",
                     c.raytracing ? " (ray tracing off)" : "");
            fprintf(stderr, "rg gpu: %s\n", g_be_notice);
        }
    }
#endif
#if defined(_WIN32)
    if (!be) {
        if (c.raytracing) {
            fprintf(stderr, "rg gpu: ray tracing needs the Vulkan backend (display.backend=vulkan); off\n");
            /* (rt14q) the settings overlay says it too (it was stderr only: the menu row looked on and nothing changed) */
            if (!g_be_notice[0])
                snprintf(g_be_notice, sizeof g_be_notice, "Ray tracing is off: it needs Graphics API = Vulkan%s (restart after changing it)",
                         sizeof(void *) == 8 ? "" : " and the 64-bit exe (play-x64)");
        }
        c.raytracing = 0;
        be = gpu_backend_d3d11_create(&c, c.scale, err, errcap);
    }
#endif
    RG_X64_VA_FENCE(0);
    if (!be) return NULL;
    gpu_renderer *r = new gpu_renderer();
    r->cfg = c;
    r->scale = c.scale;
    r->be = be;
    st_attach(r);   /* (gsm stage B) the store */
    r->gs = NULL;
    memset(&r->stats, 0, sizeof r->stats);
    r->clut_valid = 0;
    r->clut_uploaded_gen = 0;
    r->clut_seen_loads = ~0ull;
    r->clut_gen_id = 1;
    memset(r->clut_copy, 0, sizeof r->clut_copy);
    memset(&r->enh, 0, sizeof r->enh);
    {
        /* measurement ($RG_GPU_ANISO=N): anisotropic taps from the start, for
         * renderer-only replays; a program's gpu_set_enhance replaces it */
        const char *an = getenv("RG_GPU_ANISO");
        if (an) r->enh.aniso = atoi(an);
    }
    r->kick_px = 0.0;
    r->kick_at = 262144.0;
    {
        const char *kp = getenv("RG_GPU_KICK_PX");   /* measurement: 0 = never */
        if (kp) r->kick_at = atof(kp);
        const char *ncc = getenv("RG_NR_CPUCLUT");     /* control: 0 = every CLUT load on the GPU */
        r->no_cpu_clut = ncc && ncc[0] == '0';
        const char *fc = getenv("RG_NR_IMFB_CENSUS");
        r->fb_census = fc && fc[0] == '1';
        const char *as = getenv("RG_NR_ASAT");
        r->no_asat = as && as[0] == '0';
        const char *di = getenv("RG_NR_DIRECT");
        r->direct_env = di && (di[0] == '0' || di[0] == '1') ? di[0] - '0' : -1;
        const char *dk = getenv("RG_NR_DIRECT_KEEP");
        r->direct_keep = dk ? (int)strtol(dk, NULL, 0) : NR_DIRECT_KEEP_DEFAULT;
        const char *dh = getenv("RG_NR_DIRECT_HI");
        r->direct_hi = dh ? atoi(dh) : 2;
        const char *sy = getenv("RG_NR_STICKY");
        r->nr_sticky = sy ? atoi(sy) : 0;
        const char *fr = getenv("RG_NR_FBRECT");
        r->no_fbrect = fr && fr[0] == '0';
        const char *gl = getenv("RG_NR_GSLIN");
        r->no_gslin = gl && gl[0] == '0';
        const char *ne = getenv("RG_GPU_NO_EARLY_READ");
        r->no_early = (ne && ne[0] == '1') || r->cfg.fault == 15;
        const char *tr = getenv("RG_GPU_TRACE");     /* measurement: every batch and memory op */
        r->trace = tr && tr[0] ? fopen(tr, "w") : NULL;
        if (r->trace) setvbuf(r->trace, NULL, _IONBF, 0);
        const char *rl2 = getenv("RG_GPU_RT_LOG");   /* measurement: target creates / drops */
        r->rt_log = rl2 && rl2[0] ? fopen(rl2, "w") : NULL;
        const char *flg = getenv("RG_NR_FILTLOG");    /* measurement: per native draw filter choice */
        r->filt_log = flg && flg[0] ? fopen(flg, "w") : NULL;
    }
    r->probe_lag = c.probe_lag && !r->no_early;
    r->rov = be->rov();
    r->zrov = r->rov && be->zrov();
    r->direct_ok = be->nr_direct_ok();   /* (D3D11; Vulkan has no direct shaders yet: its mode stays exact) */
    snprintf(r->name, sizeof r->name, "%s (native device)", be->name());
    return r;
}

void gpu_destroy(gpu_renderer *r)
{
    if (!r) return;
    tr_stats(stderr);   /* (gsm stage B) */
    f2_check_print(stderr);
    tr_attach(NULL);
    if (r->fb_census) {
        std::vector<std::pair<uint64_t, std::tuple<int, uint64_t, uint64_t>>> v;
        for (auto &e : r->fbc) v.push_back(std::make_pair(e.second, e.first));
        std::sort(v.begin(), v.end(), [](const std::pair<uint64_t, std::tuple<int, uint64_t, uint64_t>> &a,
                                         const std::pair<uint64_t, std::tuple<int, uint64_t, uint64_t>> &b) { return a.first > b.first; });
        for (size_t i = 0; i < v.size() && i < 40; i++)
            fprintf(stderr, "nr im fallback census: %llu prims why %d FRAME %016llX TEX0 %016llX\n", (unsigned long long)v[i].first,
                    std::get<0>(v[i].second), (unsigned long long)std::get<1>(v[i].second), (unsigned long long)std::get<2>(v[i].second));
    }
    gpu_mem_stats(r, stderr);
    nr_texrep_stats(stderr);   /* (also when turned off mid-game: stops its threads; silent if never on) */
    nr_texrep_set_reader(NULL, NULL);
    if (r->trace) fclose(r->trace);
    if (r->rt_log) fclose(r->rt_log);
    if (r->filt_log) fclose(r->filt_log);
    twins_free(r);
    for (Rt &t : r->rts) r->be->rt_destroy(t.id);
    delete r->be;
    delete r;
}

void gpu_mem_stats(const gpu_renderer *r, FILE *f)
{
    if (!r || !f) return;
    nr_texstore_stats(f);   /* (emurt tex) E1: the store's game-facing side */
    if (g_tx.owner == r) { tx_stats(f); c10_stats(f); fim_stats(f); }   /* (cut10); (fimage) */
    if (g_txw.on == 2)
        fprintf(f, "native device transfer window, written for consumers KB: target write-backs %llu, target loads %llu, local copies %llu, "
                   "reads to the host %llu, CLUT loads on the GPU %llu, decodes from the image %llu, partial transfers %llu, display %llu, "
                   "whole image %llu, cap %llu\n",
                (unsigned long long)((g_tx.n_applied_bytes[0] - g_txw.ap[0]) >> 10), (unsigned long long)((g_tx.n_applied_bytes[1] - g_txw.ap[1]) >> 10),
                (unsigned long long)((g_tx.n_applied_bytes[2] - g_txw.ap[2]) >> 10), (unsigned long long)((g_tx.n_applied_bytes[3] - g_txw.ap[3]) >> 10),
                (unsigned long long)((g_tx.n_applied_bytes[4] - g_txw.ap[4]) >> 10), (unsigned long long)((g_tx.n_applied_bytes[5] - g_txw.ap[5]) >> 10),
                (unsigned long long)((g_tx.n_applied_bytes[6] - g_txw.ap[6]) >> 10), (unsigned long long)((g_tx.n_applied_bytes[7] - g_txw.ap[7]) >> 10),
                (unsigned long long)((g_tx.n_applied_bytes[8] - g_txw.ap[8]) >> 10), (unsigned long long)((g_tx.n_applied_bytes[9] - g_txw.ap[9]) >> 10));
    if (g_txw.on == 2)
        fprintf(f, "native device transfer window, the blocks section: kept words %.1f ms, owners %.1f ms, epochs + keys %.1f ms; blocks %llu\n",
                g_txw.sub[0] / 1000.0, g_txw.sub[1] / 1000.0, g_txw.sub[2] / 1000.0, (unsigned long long)g_txw.nblk);
    if (g_txw.on == 2)
        fprintf(f, "native device transfer window: from frame %u to %u: sections ms: setup %.1f writeback %.1f fill %.1f blocks %.1f tail %.1f; "
                   "all %.1f ms, writes for consumers %.1f ms, GPU batches %.1f ms (%llu); transfers %llu (%llu KB), elided %llu KB, never written %llu KB\n",
                g_txw.frame, (unsigned)g_filt_frame, (r->x_t[0] - g_txw.t[0]) / 1000.0, (r->x_t[1] - g_txw.t[1]) / 1000.0,
                (r->x_t[2] - g_txw.t[2]) / 1000.0, (r->x_t[3] - g_txw.t[3]) / 1000.0, (r->x_t[4] - g_txw.t[4]) / 1000.0,
                (r->x_us - g_txw.us) / 1000.0, (g_tx.us_apply - g_txw.apply) / 1000.0, 0.0,
                0ull, (unsigned long long)(r->x_n - g_txw.n),
                (unsigned long long)((r->x_bytes - g_txw.bytes) >> 10), (unsigned long long)((r->x_elided_bytes - g_txw.el) >> 10),
                (unsigned long long)((g_tx.n_super_bytes - g_txw.sup) >> 10));
    for (auto &e : g_shcount)
        fprintf(f, "native device shadow-map census: %s: %llu draws, frames %u..%u\n", e.first.c_str(), (unsigned long long)e.second.n,
                e.second.first, e.second.last);
    fprintf(f, "native device memory: transfers %llu (%llu KB), elided %llu (%llu KB), %.1f ms; "
               "CLUT loads from transfer bytes %llu, on the GPU %llu (dry %llu); local->local %llu, local->host %llu "
               "(early %llu, read-backs %llu, %.1f ms wait)\n",
            (unsigned long long)r->x_n, (unsigned long long)(r->x_bytes >> 10), (unsigned long long)r->x_elided,
            (unsigned long long)(r->x_elided_bytes >> 10), r->x_us / 1000.0, (unsigned long long)r->clut_cpu,
            (unsigned long long)r->clut_gpu_n, (unsigned long long)r->clut_dry_gpu, (unsigned long long)r->l2l_n,
            (unsigned long long)r->l2h_n, (unsigned long long)r->stats.early_reads, (unsigned long long)r->stats.downloads,
            r->stats.download_us / 1000.0);
    upd_print(f);   /* (updedup) */
    if (upd_fast())
        fprintf(f, "native device upload hashes (RG_NR_UPDEDUP=%d): from the producer %llu (checked %llu, disagreeing %llu); AVX2 kernel %d\n",
                upd_fast(), (unsigned long long)g_upre.used, (unsigned long long)g_upre.checked, (unsigned long long)g_upre.bad, nr_xxh3_avx2_ok());
    tgc_print(r, f);
    fprintf(f, "native targets: whole-target overwrites seen %llu, target loads not made %llu (of %llu + %llu made)\n",
                (unsigned long long)r->tgt_ov_seen, (unsigned long long)r->tgt_ov_loads, (unsigned long long)r->tgt_ov_loads,
                (unsigned long long)r->stats.rt_loads);
    {
        static const char *const wn[WBC_N] = { "bind over it", "load", "order", "drop", "early read", "upload", "palette", "read", "copy", "flush all", "display", "texture", "shared" };
        fprintf(f, "native target write-backs by reason (of parked targets):");
        for (int i = 0; i < WBC_N; i++) fprintf(f, " %s %llu (%llu)", wn[i], (unsigned long long)g_wbc[i], (unsigned long long)g_wbc_parked[i]);
        fprintf(f, "\n");
        for (const auto &e : g_wbtex) fprintf(f, "  wbtex %llu : %s\n", (unsigned long long)e.second, e.first.c_str());
    }
    {
        int np = 0;
        for (const Rt &t : r->rts) np += t.parked;
        fprintf(f, "native targets by id: parked %llu, resumed without a load %llu, ordered write-backs %llu, dropped unused %llu; "
                   "ids: from the draw state %llu, last bound at the place %llu, registry by place %llu, none %llu; objects %d (%d parked); "
                   "write-backs of touched pages only %llu (%llu rects), dirty pages voided by whole-page transfers %llu, binds with stale pages not loaded %llu; stale marks by draws %llu, resumed under a whole overwrite %llu\n",
                (unsigned long long)g_t3.parks, (unsigned long long)g_t3.resumes, (unsigned long long)g_t3.ordered, (unsigned long long)g_t3.lru,
                (unsigned long long)g_t3.tagged, (unsigned long long)g_t3.by_last, (unsigned long long)g_t3.by_place, (unsigned long long)g_t3.anon,
                (int)r->rts.size(), np, (unsigned long long)g_t3.partial, (unsigned long long)g_t3.partial_rects, (unsigned long long)g_t3.voided, (unsigned long long)g_t3.stale_kept, (unsigned long long)g_t3.flow_marks, (unsigned long long)g_t3.ov_resume);
    }
    fprintf(f, "native target operations (tgt6, level %d): partial write-back rectangles %llu (page runs merged into them %llu); elided uploads "
                   "that cleared drawn pages %llu; channel shuffles as one operation %llu (refused: %llu); textures sampled from a live work "
                   "buffer by meshes %llu (refused: %llu; copies made %llu)\n", 4, (unsigned long long)g_t6.wb_rects_out,
                (unsigned long long)g_t6.wb_rects_merged, (unsigned long long)g_t6.elide_drawn, (unsigned long long)g_t6.ops_shuf,
                (unsigned long long)g_t6.ops_shuf_refused, (unsigned long long)g_t6.tex_live, (unsigned long long)g_t6.tex_live_refused,
                (unsigned long long)g_t6.tex_live_copies);
    fprintf(f, "native device local memory consumers: texture decode-cache lookups %llu, decodes from the image %llu; CLUT loads from "
               "transfer bytes %llu, from the image on the GPU %llu; target loads from the image: rows %llu, stale pages %llu; target "
               "write-backs %llu; reads to the host %llu; local->local copies %llu; texture replacement reads %llu; state save %llu, "
               "load %llu\n",
            (unsigned long long)r->be->n_nr_tex_look, (unsigned long long)r->be->n_nr_tex, (unsigned long long)r->clut_cpu,
            (unsigned long long)r->clut_gpu_n, (unsigned long long)g_lmc.rt_load_rows, (unsigned long long)g_lmc.rt_load_stale,
            (unsigned long long)g_lmc.rt_writeback, (unsigned long long)g_lmc.mem_read, (unsigned long long)g_lmc.mem_copy,
            (unsigned long long)g_lmc.texrep_read, (unsigned long long)g_lmc.mem_save, (unsigned long long)g_lmc.mem_load);
    if (r->probe_lag)
        fprintf(f, "native device probe lag: %llu reads served a group late, %llu read exactly (no previous copy), %llu copies\n",
                (unsigned long long)r->lag_hits, (unsigned long long)r->lag_misses, (unsigned long long)r->lag_copies);
    fprintf(f, "native device transfer sections ms: setup %.0f writeback %.0f fill %.0f blocks %.0f tail %.0f\n", r->x_t[0] / 1000.0,
            r->x_t[1] / 1000.0, r->x_t[2] / 1000.0, r->x_t[3] / 1000.0, r->x_t[4] / 1000.0);
    fprintf(f, "native device draws: meshes pre-warmed %llu, uploaded on the worker %llu; immediate primitives through the ordered "
               "colour view %llu (As > 0x80: %llu, of them texel alpha %llu); drawn natively where the oracle uses the GS draw path:",
            (unsigned long long)r->be->n_nr_mesh_pre, (unsigned long long)r->be->n_nr_mesh,
            (unsigned long long)r->im_crov_prims, (unsigned long long)r->im_asat_prims, (unsigned long long)r->im_asat_tex_prims);
    if (r->nr_sticky)
        fprintf(f, " [immediate draws kept in the colour view (RG_NR_STICKY) %llu]", (unsigned long long)r->im_sticky_draws);
    static const char *nm[12] = { "CT16 frame", "dest. alpha test", "partial FBMSK", "AFAIL", "blend C=Ad",
                                  "COLCLAMP/PABE/SCANMSK", "frame-Z alias", "texture feedback", "mipmaps",
                                  "region clamp", "depth texture", "backend" };
    for (int k = 0; k < 12; k++)
        if (r->im_approx[k]) fprintf(f, " %s %llu", nm[k], (unsigned long long)r->im_approx[k]);
    fprintf(f, " (feedback primitives one by one %llu)\n", (unsigned long long)r->im_fb_split);
    if (r->fbx_st[0] || r->fbx_st[5] || r->fbx_st[6] || r->fbx_st[7])
        fprintf(f, "native device feedback strips (RG_NR_FBX): runs in two passes %llu (split draws %llu -> pass A %llu + pass B %llu, snapshots %llu; with pass A2 %llu); left as split: shape %llu, pass B reads %llu, first draw not a snapshot %llu; off-plan draws %llu\n",
                (unsigned long long)r->fbx_st[0], (unsigned long long)r->fbx_st[1], (unsigned long long)r->fbx_st[2],
                (unsigned long long)r->fbx_st[3], (unsigned long long)r->fbx_st[4], (unsigned long long)r->fbx_st[10], (unsigned long long)r->fbx_st[5],
                (unsigned long long)r->fbx_st[6], (unsigned long long)r->fbx_st[7], (unsigned long long)r->fbx_st[8]);
    if (clut_time_on > 0)
        fprintf(f, "native device CLUT loads (RG_NR_CLUTTIME): %llu, %.1f ms\n", (unsigned long long)clut_time_n, clut_time_us / 1000.0);
    if (fbc_on > 0)
        fprintf(f, "native device feedback census: own-target snapshots same-buffer runs %llu, one-by-one %llu, other %llu; "
                   "same-buffer splits %llu (exact boxes meet %llu, 1:1 mapping %llu) in %llu submissions of %llu primitives\n",
                (unsigned long long)fbc[0], (unsigned long long)fbc[1], (unsigned long long)fbc[2], (unsigned long long)fbc[3],
                (unsigned long long)fbc[4], (unsigned long long)fbc[5], (unsigned long long)fbc[6], (unsigned long long)fbc[7]);
    if (r->im_direct_draws || nr_direct(r))
        fprintf(f, "native device direct pipeline: %llu immediate draws (%llu left to the plain output merger: swapped runs); "
                   "primitives the exact mode draws through the ordered view: CT16 frame %llu, dest. alpha test %llu, partial FBMSK %llu, "
                   "AFAIL %llu, blend C=Ad %llu, COLCLAMP/PABE/SCANMSK %llu; same-buffer strip splits not made %llu; keep mask %d\n",
                (unsigned long long)r->im_direct_draws, (unsigned long long)r->im_direct_legacy,
                (unsigned long long)r->im_direct_prims[0], (unsigned long long)r->im_direct_prims[1],
                (unsigned long long)r->im_direct_prims[2], (unsigned long long)r->im_direct_prims[3],
                (unsigned long long)r->im_direct_prims[4], (unsigned long long)r->im_direct_prims[5],
                (unsigned long long)r->im_direct_nosplit, r->direct_keep);
    if (r->im_direct_hi) fprintf(f, "native device direct pipeline: draws with a second draw for As > 0x80: %llu\n", (unsigned long long)r->im_direct_hi);
    for (auto &e : g_nr_census)
        fprintf(f, "nr census: %s | draws %llu prims %llu first %u\n", e.first.c_str(), (unsigned long long)e.second.draws,
                (unsigned long long)e.second.prims, e.second.first);
    if (reint_on())
        fprintf(f, "native device reinterpretations: views sampled %llu, targets bound over another format %llu, "
                   "reads 3-4 texels past a target %llu, refused %llu\n",
                (unsigned long long)g_reint.views, (unsigned long long)g_reint.binds, (unsigned long long)g_reint.margin,
                (unsigned long long)g_reint.refused);
}

const char *gpu_device_name(const gpu_renderer *r) { return r->name; }

int gpu_exact_triangles(const gpu_renderer *r) { (void)r; return 0; }

int gpu_ordered_blend(const gpu_renderer *r) { return r->rov; }
int gpu_ordered_depth(const gpu_renderer *r) { return r->zrov; }

/* the native state block the device works with (its registers, CLUT cells, display registers) */
void gpu_attach(gpu_renderer *r, gpu_gs *gs)
{
    r->gs = gs;
    twins_free(r);
    for (Rt &t : r->rts) r->be->rt_destroy(t.id);
    r->rts.clear();
    r->clut_valid = 0;
    r->clut_seen_loads = ~0ull;
    r->clut_gen_id++;
    memset(r->clut_own, 0, sizeof r->clut_own);   /* gs->clut is the truth again */
    r->clut_own_any = 0;
}

void gpu_detach(gpu_renderer *r) { r->gs = NULL; }

gpu_gs *gpu_attached_state(const gpu_renderer *r) { return r->gs; }

void gpu_flush(gpu_renderer *r) { (void)r; }

/* every target written back into the mirror (the CPU never holds local memory natively) */
void gpu_sync(gpu_renderer *r)
{
    clut_resolve(r);
    { WbCause wc(WBC_ALL); for (Rt &t : r->rts) rt_writeback(r, t); }
}

void gpu_mem_written(gpu_renderer *r, const gs_mem_rect *rc) { (void)r; (void)rc; }

void gpu_mem_xfer(gpu_renderer *r, const gs_mem_rect *rc, const uint8_t *data, uint32_t npx) { mem_xfer(r, rc, data, npx); }

void gpu_mem_copy(gpu_renderer *r, const gs_mem_rect *src, uint32_t dbp, uint32_t dbw, int dpsm, uint32_t dx, uint32_t dy)
{
    mem_copy(r, src, dbp, dbw, dpsm, dx, dy);
}

int gpu_mem_read(gpu_renderer *r, const gs_mem_rect *rc, uint8_t *out, uint32_t bytes) { return mem_read(r, rc, out, bytes); }
int gpu_probe_lag_on(const gpu_renderer *r) { return r && r->probe_lag; }   /* (nr_scene.c: probe reads off the EE's wait) */

int gpu_clut_load(gpu_renderer *r, gpu_gs *gs, const gs_mem_rect *rc, int csm, uint32_t csa, int cpsm, uint32_t n, int dry)
{
    if (clut_time_on < 0) { const char *e = getenv("RG_NR_CLUTTIME"); clut_time_on = e && e[0] == '1'; }
    if (!clut_time_on) return clut_load(r, gs, rc, csm, csa, cpsm, n, dry);
    double t0 = now_us();
    int rc_ = clut_load(r, gs, rc, csm, csa, cpsm, n, dry);
    clut_time_us += now_us() - t0;
    clut_time_n++;
    return rc_;
}

int gpu_state_save(gpu_renderer *r, uint8_t **out, size_t *n)
{
    g_lmc.mem_save++;
    *out = NULL;
    *n = 0;
    gpu_sync(r);   /* (every target's pixels a writer of the store) */
    std::vector<uint8_t> v;
    if (tr_save(v) != 0) return -1;   /* (gsm stage C) the store's writers, not an image of local memory */
    r->stats.downloads++;
    if (v.empty()) return 0;
    *out = (uint8_t *)malloc(v.size());
    if (!*out) return -1;
    memcpy(*out, v.data(), v.size());
    *n = v.size();
    return 0;
}

int gpu_state_load(gpu_renderer *r, const uint8_t *in, size_t n)
{
    g_lmc.mem_load++;
    twins_free(r);
    for (Rt &t : r->rts) r->be->rt_destroy(t.id);
    r->rts.clear();
    const int rc = tr_restore(in, n);   /* (gsm stage C) the saved writers as the store */
    if (tx_on(r)) tx_reset(r);   /* (apicut4) no upload describes the loaded store */
    if (nr_texrep_on()) nr_texrep_reload();   /* (gsm stage C) its blocks from the loaded store when needed */
    for (Elide &e : r->elide) e.used = 0;
    for (HotRead &h : r->hot) h.state = 0;
    for (LagRead &l : r->lag) l.used = 0;   /* (probe lag: copies of the memory replaced) */
    r->drawn.clear();
    r->clut_valid = 0;
    r->clut_seen_loads = ~0ull;
    r->clut_gen_id++;
    memset(r->clut_own, 0, sizeof r->clut_own);
    r->clut_own_any = 0;
    return rc;
}

const gpu_stats *gpu_get_stats(const gpu_renderer *r)
{
    ((gpu_renderer *)r)->stats.rt_pool_hits = r->be->n_rt_pool_hits;   /* (gpu_core.cpp does the same) */
    return &r->stats;
}

int gpu_get_scale(const gpu_renderer *r) { return r->scale; }
void gpu_set_im_xfree(gpu_renderer *r, int on) { if (r) r->im_xfree = on & 1 ? on & 3 : 0; }
void gpu_set_im_box(gpu_renderer *r, int on) { if (r) r->im_box = on > 0 ? on : 0; }   /* (2: dof_boxk, p6left) */
void gpu_set_im_focus(gpu_renderer *r, int on) { if (r) r->im_focus = on > 0 ? on : 0; }
void gpu_set_im_hires(gpu_renderer *r, int mode, float sx, float sy, float box, uint32_t frame)
{
    if (!r) return;
    r->im_hires = (mode == 1 || mode == 2) && sx >= 1.0f && sy >= 1.0f && sx <= 16.0f && sy <= 16.0f;
    r->im_hmode = mode;
    r->im_hsx = sx;
    r->im_hsy = sy;
    r->im_hbox = box > 0.0f && box < 16.0f ? box : 0.0f;
    r->im_hframe = frame;
}
static void twins_free(gpu_renderer *r)
{
    for (Twin &t : r->twins) r->be->rt_destroy(t.id);
    r->twins.clear();
    for (MeshView &m : r->mviews) r->be->rt_destroy(m.id);   /* (tgt6) */
    r->mviews.clear();
}
void gpu_set_im_line_xs(gpu_renderer *r, float xs) { if (r) r->im_line_xs = xs > 0.0f && xs < 1.0f ? xs : 0.0f; }

int gpu_read_target(gpu_renderer *r, uint32_t bp, uint32_t bw, int psm, int x, int y, int w,
                    int h, uint32_t *out)
{
    if (!r->gs) return -1;
    for (Rt &t : r->rts)
        if (!t.depth && !t.parked && t.bp == bp && t.bw == bw && t.psm == psm) {
            if (t.lazy.any()) rt_settle_all(r, t);   /* (cut10) */
            if (t.stale || x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > t.w || y + h > t.h)
                return -1;
            GpuRect rc = { x, y, x + w, y + h };
            return r->be->rt_read(t.id, rc, out);
        }
    return -1;
}

int gpu_targets(gpu_renderer *r, gpu_target_info *out, int cap)
{
    int n = 0;
    for (const Rt &t : r->rts) {
        if (n < cap) {
            out[n].bp = t.bp; out[n].bw = t.bw; out[n].psm = t.psm;
            out[n].w = (uint32_t)t.w; out[n].h = (uint32_t)t.h;
        }
        n++;
    }
    return n;
}

/* ---- display: same geometry as src/ps2/gs/gs_display.c ---- */
/* the PCRTC registers display reads use: a snapshot (gpu_set_display_regs) or the GS's */
static const uint64_t *disp_preg(const gpu_renderer *r) { return r->disp_preg ? r->disp_preg : nr_display_block(); }

static void circ_get(const uint64_t *preg, int i, int en, int frame_lines, GpuCircuit *c)
{
    uint64_t fb = preg[7 + 2 * i], dp = preg[8 + 2 * i];
    c->en = en;
    c->fbp = BITS(fb, 0, 9) * 32u;
    c->fbw = BITS(fb, 9, 6);
    c->psm = (int)BITS(fb, 15, 5);
    c->dbx = BITS(fb, 32, 11);
    c->dby = BITS(fb, 43, 11);
    int dx = (int)BITS(dp, 0, 12), dy = (int)BITS(dp, 12, 11);
    int magh = (int)BITS(dp, 23, 4) + 1, magv = (int)BITS(dp, 27, 2) + 1;
    int dw = (int)BITS(dp, 32, 12) + 1, dh = (int)BITS(dp, 44, 11) + 1;
    int vu = magv * frame_lines;
    c->w = dw / magh;
    c->h = dh / vu;
    c->ox = dx / magh;
    c->oy = dy / vu;
    c->rt = -1;
    c->rt_scale = 1;
    c->af_hr = 0;
}

/* (tgt4) what the display is made from: the present description (RG_NR_TGT >= 1: nr_target.h, written by
 * the game's display set-up) or, as before, the PCRTC register words */
struct DispSrc { int en[2], inter, ffmd, mmod, slbg, described; uint32_t alp, bg; GpuCircuit c[2]; };
static void disp_src(const uint64_t *preg, DispSrc &s)
{
    memset(&s, 0, sizeof s);
    if (nr_present_valid(preg)) {
        const nr_present_desc *d = (const nr_present_desc *)(const void *)preg;
        s.described = 1;
        s.inter = d->interlace; s.ffmd = d->frame_mode; s.mmod = d->blend_mode; s.slbg = d->blend_bg;
        s.alp = d->alpha; s.bg = d->bg;
        for (int i = 0; i < 2; i++) {
            const nr_present_layer &l = d->layer[i];
            GpuCircuit &c = s.c[i];
            s.en[i] = c.en = l.en;
            c.fbp = (uint32_t)l.bp_blk * 32u; c.fbw = l.bw; c.psm = l.psm;
            c.dbx = (uint32_t)l.sx; c.dby = (uint32_t)l.sy;
            c.w = l.w; c.h = l.h; c.ox = l.ox; c.oy = l.oy;
            c.rt = -1; c.rt_scale = 1; c.af_hr = 0;
        }
        return;
    }
    uint64_t pmode = preg[0], smode2 = preg[2];
    s.en[0] = (int)BITS(pmode, 0, 1); s.en[1] = (int)BITS(pmode, 1, 1);
    s.inter = (int)BITS(smode2, 0, 1); s.ffmd = (int)BITS(smode2, 1, 1);
    int frame_lines = (s.inter && s.ffmd) ? 2 : 1;
    circ_get(preg, 0, s.en[0], frame_lines, &s.c[0]);
    circ_get(preg, 1, s.en[1], frame_lines, &s.c[1]);
    s.mmod = (int)BITS(pmode, 5, 1);
    s.slbg = (int)BITS(pmode, 7, 1);
    s.alp = BITS(pmode, 8, 8);
    s.bg = BITS(preg[14], 0, 24);
}

/* Native display size of field `field` (the geometry of build_display). */
static int gpu_display_size_field(gpu_renderer *r, int field, uint32_t *w, uint32_t *h)
{
    *w = *h = 0;
    gpu_gs *gs = r->gs;
    if (!gs) return -1;
    DispSrc ds;
    disp_src(disp_preg(r), ds);
    const int en1 = ds.en[0], en2 = ds.en[1], inter = ds.inter, ffmd = ds.ffmd;
    if (!en1 && !en2) return -1;
    GpuCircuit c[2] = { ds.c[0], ds.c[1] };
    int x0 = 1 << 30, y0 = 1 << 30, x1 = -(1 << 30), y1 = -(1 << 30);
    for (int i = 0; i < 2; i++) {
        if (!c[i].en) continue;
        if (c[i].ox < x0) x0 = c[i].ox;
        if (c[i].oy < y0) y0 = c[i].oy;
        if (c[i].ox + c[i].w > x1) x1 = c[i].ox + c[i].w;
        if (c[i].oy + c[i].h > y1) y1 = c[i].oy + c[i].h;
    }
    int W = x1 - x0, H = y1 - y0;
    if (W <= 0 || H <= 0) return -1;
    int fsel = (field >= 0 && inter && !ffmd);
    int OH = fsel ? (H - (field & 1) + 1) / 2 : H;
    *w = (uint32_t)W;
    *h = (uint32_t)OH;
    return 0;
}

/* The PCRTC set-up of field `field` (GS_READ_FRAME or 0/1), as d.  Native
 * size W x OH; returns -1 when nothing is displayed.  Flushes, and makes
 * the circuits' sources current (a live target or the mirror). */
static int build_display(gpu_renderer *r, int field, GpuDisplay &d, int *Wo, int *Ho)
{
    gpu_gs *gs = r->gs;
    if (!gs) return -1;
    DispSrc ds;
    disp_src(disp_preg(r), ds);
    const int en1 = ds.en[0], en2 = ds.en[1], inter = ds.inter, ffmd = ds.ffmd;
    memset(&d, 0, sizeof d);
    d.c[0] = ds.c[0];
    d.c[1] = ds.c[1];
    if (!en1 && !en2) return -1;
    if (ds.described) g_tgc.presents_described++; else g_tgc.presents_regs++;
    int x0 = 1 << 30, y0 = 1 << 30, x1 = -(1 << 30), y1 = -(1 << 30);
    for (int i = 0; i < 2; i++) {
        GpuCircuit &c = d.c[i];
        if (!c.en) continue;
        if (c.ox < x0) x0 = c.ox;
        if (c.oy < y0) y0 = c.oy;
        if (c.ox + c.w > x1) x1 = c.ox + c.w;
        if (c.oy + c.h > y1) y1 = c.oy + c.h;
    }
    int W = x1 - x0, H = y1 - y0;
    if (W <= 0 || H <= 0) return -1;
    int fsel = (field >= 0 && inter && !ffmd);
    int OH = fsel ? (H - (field & 1) + 1) / 2 : H;
    int s = r->scale;
    *Wo = W;
    *Ho = OH;
    d.out_w = W; d.out_h = OH; d.scale = s; d.x0 = x0; d.y0 = y0;
    d.field_sel = fsel; d.field = field & 1;
    d.mmod = ds.mmod;
    d.slbg = ds.slbg;
    d.alp = ds.alp;
    d.bg = ds.bg;
    for (int i = 0; i < 2; i++) {
        GpuCircuit &c = d.c[i];
        if (!c.en || c.w <= 0 || c.h <= 0) continue;
        uint32_t bw = c.fbw ? c.fbw : 1;
        int need_y1 = (int)c.dby + c.h, need_x1 = (int)c.dbx + c.w;
        Rt *t = NULL;
        for (Rt &x : r->rts)
            if (!x.depth && !x.parked && x.bp == c.fbp && x.bw == bw && x.psm == c.psm) { t = &x; break; }
        if (t && t->lazy.any()) rt_settle_all(r, *t);   /* (cut10) */
        if (t && !t->stale && need_y1 <= t->h && need_x1 <= t->w) {
            c.rt = t->id;
            c.rt_scale = s;
        } else {
            Pages p = pages_of(c.fbp, bw, c.psm, (int)c.dbx, (int)c.dby, need_x1, need_y1);
            for (Rt &x : r->rts)
                if (rt_dirty_in(x, p)) { WbCause wc(WBC_DISPLAY); rt_writeback(r, x); }
            c.rt = -1;
        }
        if (r->rt_log || r->filt_log)
            fprintf(r->filt_log ? r->filt_log : r->rt_log, "S circuit %d fbp %u bw %u psm %02x db %u,%u %dx%d from %s\n", i,
                    c.fbp, bw, c.psm, c.dbx, c.dby, c.w, c.h, c.rt >= 0 ? "target" : "mirror");
    }
    /* Anti-flicker merge (both circuits on the same buffer, one of them a
     * buffer row lower: PMODE 0x7F23 in this game).  At scale 1 that averages
     * rows y and y+1.  At scale > 1, offsetting by a whole native row (s
     * internal rows) shows every upscaled detail twice, s rows apart (thin
     * stars became vertical pairs); the lower circuit is offset by one
     * internal row instead, the same filter at the internal resolution.
     * Scale 1 and the mirror path are unchanged. */
    if (s > 1 && !r->cfg.native_af && d.c[0].en && d.c[1].en && d.c[0].rt >= 0 && d.c[0].rt == d.c[1].rt &&
        d.c[0].dbx == d.c[1].dbx && d.c[0].ox == d.c[1].ox && d.c[0].oy == d.c[1].oy &&
        (d.c[0].dby == d.c[1].dby + 1 || d.c[1].dby == d.c[0].dby + 1)) {
        d.c[d.c[0].dby > d.c[1].dby ? 0 : 1].af_hr = 1;
        r->stats.display_af_hr++;
    }
    return 0;
}

int gpu_read_display(gpu_renderer *r, int field, uint32_t *out, uint32_t out_cap_px,
                     uint32_t *w, uint32_t *h)
{
    *w = *h = 0;
    if (!r->gs) return -1;
    if (r->trace) fprintf(r->trace, "D\n");
    if (r->rt_log) fprintf(r->rt_log, "D\n");
    /* the size first (no coherence work when the buffer is too small) */
    uint32_t nw = 0, nh = 0;
    if (gpu_display_size_field(r, field, &nw, &nh) != 0) return -1;
    int s = r->scale;
    *w = nw * (uint32_t)s;
    *h = nh * (uint32_t)s;
    if ((uint64_t)*w * *h > out_cap_px) return -1;
    GpuDisplay d;
    int W = 0, OH = 0;
    if (build_display(r, field, d, &W, &OH) != 0) return -1;
    r->stats.display_frames++;
    return r->be->display(d, out);
}

/* the native size build_display would produce (no side effects) */
void gpu_set_display_regs(gpu_renderer *r, const uint64_t *preg) { r->disp_preg = preg; }

int gpu_display_size(gpu_renderer *r, uint32_t *w, uint32_t *h)
{
    return gpu_display_size_field(r, GS_READ_FRAME, w, h);
}

void gpu_post_default(gpu_post *p)
{
    memset(p, 0, sizeof *p);
    p->ssaa = 1;
    p->downsample = GPU_RS_BOX;
    p->gamma = 1.0f;
    p->brightness = 1.0f;
    p->upscale = GPU_RS_BILINEAR;
}

int gpu_post_identity(const gpu_post *p)
{
    return !p || (p->ssaa <= 1 && !p->fxaa && p->sharpen <= 0.0f && p->gamma == 1.0f &&
                  p->brightness == 1.0f && p->output_filter == GPU_OUTF_OFF && p->out_w <= 0);
}

int gpu_present_shared(gpu_renderer *r, int field, const gpu_post *p, void **handle, uint32_t *w,
                       uint32_t *h)
{
    *handle = NULL;
    int rc = gpu_read_output(r, field, p, NULL, 0xFFFFFFFFu, w, h);
    if (rc != 0) return rc;
    *handle = r->be->shared_out();
    return *handle ? 0 : -1;
}

int gpu_vk_present_device(gpu_renderer *r, gpu_vk_device *out)
{
    if (!r || !r->be || !out) return -1;
    memset(out, 0, sizeof *out);
    return r->be->vk_present_device(out) ? 0 : -1;
}

int gpu_read_output(gpu_renderer *r, int field, const gpu_post *p, uint32_t *out,
                    uint32_t out_cap_px, uint32_t *w, uint32_t *h)
{
    if (gpu_post_identity(p)) return gpu_read_display(r, field, out, out_cap_px, w, h);
    *w = *h = 0;
    if (!r->gs) return -1;
    uint32_t nw = 0, nh = 0;
    if (gpu_display_size_field(r, field, &nw, &nh) != 0) return -1;
    int s = r->scale;
    GpuPost pp;
    memset(&pp, 0, sizeof pp);
    int ssaa = p->ssaa < 1 ? 1 : (p->ssaa > 8 ? 8 : p->ssaa);
    /* after supersampling: the display at scale / ssaa (rounded, >= native) */
    int fw = (int)nw * s, fh = (int)nh * s;
    if (ssaa > 1) {
        fw = ((int)nw * s + ssaa / 2) / ssaa;
        fh = ((int)nh * s + ssaa / 2) / ssaa;
        if (fw < (int)nw) fw = (int)nw;
        if (fh < (int)nh) fh = (int)nh;
    }
    pp.ssaa_w = fw; pp.ssaa_h = fh;
    pp.fxaa = p->fxaa;
    pp.sharpen = p->sharpen < 0.0f ? 0.0f : (p->sharpen > 1.0f ? 1.0f : p->sharpen);
    pp.gamma = p->gamma;
    pp.brightness = p->brightness;
    pp.downsample = p->downsample;
    pp.upscale = p->upscale;
    pp.output_filter = p->output_filter;
    pp.src_lines = (int)nh;
    /* to the window rectangle: when the frame is larger (a good minifying
     * filter instead of the presenter's bilinear) or an output filter has
     * to work on the final pixel grid; otherwise the presenter scales */
    pp.final_w = fw; pp.final_h = fh;
    if (p->out_w > 0 && p->out_h > 0 &&
        (fw > p->out_w || fh > p->out_h || p->output_filter != GPU_OUTF_OFF)) {
        pp.final_w = p->out_w;
        pp.final_h = p->out_h;
    }
    *w = (uint32_t)pp.final_w;
    *h = (uint32_t)pp.final_h;
    if ((uint64_t)*w * *h > out_cap_px) return -1;
    GpuDisplay d;
    int W = 0, OH = 0;
    if (build_display(r, field, d, &W, &OH) != 0) return -1;
    r->stats.display_frames++;
    return r->be->display_post(d, pp, out);
}

int gpu_set_scale(gpu_renderer *r, int scale)
{
    if (scale < 1) scale = 1;
    if (scale > 8) scale = 8;
    if (scale == r->scale) return r->scale;
    twins_free(r);
    if (!getenv("RG_NR_SCALE_KEEPCACHE")) f2_caches_free(r);   /* (lane trainstn) $RG_NR_SCALE_KEEPCACHE=1: 1128a behaviour */
    if (r->gs) {
        /* every target back to the mirror, then gone: they reload from local
         * memory at the new scale on their next use */
        while (!r->rts.empty()) rt_drop(r, r->rts.size() - 1);
    } else {
        for (Rt &t : r->rts) r->be->rt_destroy(t.id);
        r->rts.clear();
    }
    r->be->set_scale(scale);
    r->scale = scale;
    r->cfg.scale = scale;
    return r->scale;
}

/* (emufinal tex) graphics.pipeline's default: direct (gpu.h gpu_enhance.direct) */
void gpu_enhance_default(gpu_enhance *e) { memset(e, 0, sizeof *e); e->direct = 1; }

/* nr_texrep's read of local memory (nr_texrep_set_reader): the runs' bytes as the store's writers make them, packed */
static int texrep_read(void *user, const uint32_t *runs, int nruns, uint8_t *out)
{
    g_lmc.texrep_read++;
    gpu_renderer *r = (gpu_renderer *)user;
    static std::vector<uint32_t> w;
    for (int i = 0; i < nruns; i++) {
        const uint32_t a = runs[2 * i], n = runs[2 * i + 1];   /* (whole blocks: word-aligned) */
        w.resize(n / 4u);
        if (n && !r->be->store_read(a / 4u, n / 4u, w.data())) return 0;
        memcpy(out, w.data(), n);
        out += n;
    }
    return 1;
}

void gpu_set_enhance(gpu_renderer *r, const gpu_enhance *e)
{
    gpu_enhance n;
    if (e) n = *e;
    else gpu_enhance_default(&n);
    if (memcmp(&n, &r->enh, sizeof n) == 0) return;
    if (r->gs) {
    }
    if (n.tex_dump != r->enh.tex_dump || n.tex_replace != r->enh.tex_replace) {
        /* texture dump / replacement (nr_texrep.h): a new CPU copy of local memory starts as the
         * mirror holds it now */
        if (!n.tex_replace && r->enh.tex_replace) r->be->nr_rep_clear();   /* (the GPU copies of the replacements) */
        nr_texrep_set_reader(texrep_read, r);
        if (nr_texrep_config(n.tex_dump, n.tex_replace))
            nr_texrep_reload();   /* (gsm stage C) local memory as the store holds it, read when needed (no snapshot) */
    }
    r->enh = n;
}

void gpu_get_enhance(const gpu_renderer *r, gpu_enhance *e) { *e = r->enh; }

/* ======================================================== native draws
 * docs/NATIVE-RENDER.md: a mesh drawn by the native pipeline at the marker's
 * place in the GS stream.  Targets, coherence and the texture follow the same
 * rules as a batch (flush_batch); the state is the GS registers in force. */
extern "C" const char *gpu_nr_backend_notice(void) { return g_be_notice; }
/* (rt14q) a backend's own fallback notice (nr_vulkan.cpp: ray tracing unavailable on this device / driver); the first one stands */
extern "C" void gpu_nr_backend_notice_set(const char *s)
{
    if (s && *s && !g_be_notice[0]) snprintf(g_be_notice, sizeof g_be_notice, "%s", s);
}
/* (rt14q) graphics.rt_char_shadows as last applied (nr_vulkan.cpp rt_cb: drop mode keeps the characters' ray-traced shadow
 * indoors); updated by gpu_nr_rt_chars_shadow, which the plane-shadow draws ask every frame they draw */
static int g_rt_csmode = 0;
extern "C" int gpu_nr_rt_csmode_cur(void) { return g_rt_csmode; }
extern "C" int gpu_nr_rt_prepose_on(gpu_renderer *r) { return r && r->be ? r->be->rt_prepose_on() : 0; }
extern "C" void gpu_nr_rt_prepose(gpu_renderer *r, const struct gpu_nr_draw *d) { if (r && r->be && d) r->be->rt_prepose(d); }
extern "C" int gpu_nr_rt_chars_shadow(gpu_renderer *r)
{
    static int keep = -1;
    if (keep < 0) { const char *e = getenv("RG_RT_BLOB"); keep = e && e[0] == '1'; }
    if (keep || !r || !r->be) return 0;
    /* (rtnext) graphics.rt_char_shadows (gpu_enhance.rt_char_shadows): 0 replace (rt4: where the ray-traced character
     * shadows show), 1 keep (the game's always drawn), 2 drop (never drawn while ray tracing runs: also indoors / at night,
     * where the ray-traced ones are faded out).  The backend: bit 0 rt4's condition, bit 1 ray tracing on with a TLAS */
    const int v = r->be->rt_chars_shadow(), m = r->enh.rt_char_shadows;
    g_rt_csmode = m;   /* (rt14q) */
    return m == 1 ? 0 : m == 2 ? (v >> 1) & 1 : v & 1;
}
void gpu_nr_prims_begin(gpu_renderer *r) { (void)r; }   /* (no GS draw path natively) */
void gpu_nr_prims_alpha_swap(gpu_renderer *r, int on) { (void)r; (void)on; }
void gpu_nr_prims_end(gpu_renderer *r) { (void)r; }

void gpu_set_native_handler(gpu_renderer *r, gpu_native_fn fn, void *user)
{
    r->nat_fn = fn;
    r->nat_user = user;
}

const gpu_nr_stats *gpu_nr_get_stats(const gpu_renderer *r)
{
    gpu_nr_stats *s = (gpu_nr_stats *)&r->nrs;
    s->tex_decodes = r->be->n_nr_tex;
    s->mesh_uploads = r->be->n_nr_mesh;
    s->blend_approx = r->be->n_nr_blend_approx;
    return &r->nrs;
}

/* The GpuNrDraw of a native draw from the GS state (k, d of context ctx with
 * XYOFFSET xy) into colour / depth targets ct / zt (zt NULL: none): pipeline
 * state, constant rows 10.z, 11, 23, culling and the texture's registers
 * (level-0 rect, decode constants, filter, wrap).  The texture's content key
 * (dec_key[3..5]) is the caller's. */
static void nr_fill(gpu_renderer *r, const Key &k, const Derived &d, const nr_offset &xy, const gpu_nr_draw *nd,
                    int ct_id, int ct_w, int ct_h, int ct_halloc, int zt_id, GpuNrDraw &g)
{
    memset(&g, 0, sizeof g);
    g.direct_mode = nr_direct(r);   /* (lane vkdirect) every draw of a direct-mode frame: gpu_internal.h GpuNrDraw.direct_mode */
    g.tex_rt = -1;
    g.color_rt = ct_id;
    g.depth_rt = zt_id;
    g.rt_w = ct_w;
    g.rt_h = ct_halloc;
    g.vp_w = 1; while (g.vp_w < g.rt_w) g.vp_w <<= 1;
    g.vp_h = 1; while (g.vp_h < g.rt_h) g.vp_h <<= 1;
    g.scissor.x0 = d.scx0; g.scissor.y0 = d.scy0;
    g.scissor.x1 = d.scx1 < ct_w ? d.scx1 : ct_w;
    g.scissor.y1 = d.scy1 < ct_h ? d.scy1 : ct_h;
    g.zfunc = zt_id >= 0 ? d.zfunc : GZ_OFF;
    g.zwrite = zt_id >= 0 ? d.pass[0].zwrite : 0;
    g.cmask = d.pass[0].cmask;
    g.abe = d.abe;
    g.alpha_abcd = d.cb.d[2][0];
    g.d = nd;
    memcpy(g.cb, nd->cb, sizeof g.cb);
    /* row 11: GS window -> target NDC (as VS_main: (x + 0.5) * kx - 1) */
    {
        float ofx = (float)xy.x / 16.0f, ofy = (float)xy.y / 16.0f;
        g.cb[11][0] = ofx - 0.5f;
        g.cb[11][1] = ofy - 0.5f;
        g.cb[11][2] = 2.0f / (float)g.vp_w;
        g.cb[11][3] = 2.0f / (float)g.vp_h;
    }
    /* row 10.z: the depth format's largest Z */
    g.cb[10][2] = d.zpsm == GS_PSMZ24 ? 16777215.0f
                : (d.zpsm == GS_PSMZ16 || d.zpsm == GS_PSMZ16S) ? 65535.0f : 4294967295.0f;
    /* row 23: pixel state (nr_draw.hlsl PS_FLAGS / PS_ATEST / PS_FOGCOL) */
    {
        uint32_t fl = 0, at = 0;
        int C = (int)k.blend.c;
        if (d.tme) fl |= 1u;
        if (d.fge) fl |= 2u;
        if (d.ate) fl |= 4u;
        if (k.blend.alpha_fix) fl |= 8u;
        if (d.tme && (uint32_t)k.smp.use_alpha) fl |= 16u;
        if (d.abe) fl |= 32u;
        if (C == 2) fl |= 64u;
        if (C == 1) { fl |= 128u; if (d.abe) r->be->n_nr_blend_approx++; }
        if (r->cfg.fault == 7) fl |= 0x100u;
        at = (uint32_t)d.atst | ((uint32_t)k.atest.ref << 8) | (d.tme ? (uint32_t)k.smp.fn << 16 : 0u) |
             ((uint32_t)k.blend.fixed << 24);
        memcpy(&g.cb[23][0], &fl, 4);
        memcpy(&g.cb[23][1], &at, 4);
        uint32_t fc = fogcol_rgb(k.fog);
        memcpy(&g.cb[23][2], &fc, 4);
    }
    /* cull: the program culls triangles whose screen area * hand > 0 (area of
     * the even-strip winding, GS y down); GS y down maps to target y down, so
     * area > 0 is clockwise = D3D11 front (FrontCounterClockwise FALSE) */
    g.cull = nd->cull ? (nd->cull_sign > 0 ? 1 : 2) : 0;
    if (d.tme) {
        int tw0 = (int)key_tw(k), th0 = (int)key_th(k);
        if (tw0 > 10) tw0 = 10;
        if (th0 > 10) th0 = 10;
        int wms = (int)k.smp.wrap_u, wmt = (int)k.smp.wrap_v;
        GpuRect tr = { 0, 0, 1 << tw0, 1 << th0 };
        g.tme = 1;
        g.dec_rect = tr;
        g.dec_key[0] = d.tbp | (d.tbw << 14) | ((uint32_t)d.tpsm << 20);
        g.dec_key[1] = d.cb.d[4][2];
        g.dec_key[2] = d.cb.d[6][1] | (d.cb.d[6][2] << 8) | (d.cb.d[6][3] << 16);
        g.dec_key[6] = (uint32_t)tw0 | ((uint32_t)th0 << 4);
        g.dec_cb = d.cb;
        int mmag = (int)k.smp.mag, mmin = (int)k.smp.min;
        g.lin = mmag || mmin == 1 || mmin == 4 || mmin == 5;
        if (r->enh.tex_filter == GPU_TEXF_BILINEAR) g.lin = 1;
        else if (r->enh.tex_filter == GPU_TEXF_NEAREST) g.lin = 0;
        g.clamp_u = wms == 1 || wms == 2;
        g.clamp_v = wmt == 1 || wmt == 2;
    }
}


/* The draw of a native mesh (iv NULL) or of immediate primitives (iv: a triangle
 * list of niv vertices) with the state k / d derived from the GS registers:
 * targets, pipeline, texture (decoded once, content key), the backend draw
 * and the coherence bookkeeping. */
/* the texture override of gpu_enhance applies: no live render target in the pages the
 * state can sample (the emulated path's "ordinary" texture) */
static int nr_tex_ordinary(const gpu_renderer *r, const Derived &d)
{
    if (!d.tme) return 1;
    return tex_pages_ordinary(r, d.tex_pages, NULL);
}
/* ---- format-changing views at the internal resolution (checkpoint 12) -------------------
 * The effect passes read a colour target through a view of another format (a CT32 view of a
 * CT16 target the pass drew: the CT16 trick's way back); the view's texels were decoded from
 * the 1x mirror.  RG_NR_REINT=2: a temporary target in the view's format is filled from the
 * live target at the internal resolution (backend rt_reinterpret: sub-sample by sub-sample
 * through a scratch copy of local memory, the GS's own address arithmetic) and sampled
 * directly. */
/* d's texture read rect tr as a view of a live colour target of another format at its base:
 * a temporary target (id returned, *out its geometry) holding the view at the internal
 * resolution; -1 none */
static int reint_view(gpu_renderer *r, const Derived &d, const GpuRect &tr, const Rt *ct, Rt *out)
{
    if (!reint_fmt(d.tpsm) || (d.tbp & 31) || tr.x0 < 0 || tr.y0 < 0 || tr.x1 <= tr.x0 || tr.y1 <= tr.y0) return -1;
    const Rt *t = NULL;
    for (const Rt &x : r->rts)
        if (!x.depth && !x.parked && x.bp == d.tbp && x.bw == d.tbw && x.psm != d.tpsm && reint_fmt(x.psm)) { t = &x; break; }
    if (!t || t == ct) return -1;   /* (a draw into the target it reads as another format: the mirror path) */
    int w = (int)d.tbw * 64, ph = page_h(d.tpsm);
    int vh = t->h / page_h(t->psm) * ph;   /* (the target's page rows in the view's format) */
    int x1 = tr.x1 > w && tr.x1 <= w + 4 ? w : tr.x1;
    int y1 = tr.y1 > vh && tr.y1 <= vh + 4 ? vh : tr.y1;
    int rows = (y1 + ph - 1) / ph * ph;
    if (x1 > w || rows > 2048) { g_reint.refused++; return -1; }
    /* the view's pages inside the target, current there; no other target over them */
    Pages vp = pages_of(d.tbp, d.tbw, d.tpsm, 0, 0, w, rows);
    Pages out_of = vp;
    out_of.sub(t->pages);
    if (out_of.any() || !rt_current_in(r, *t, vp)) { g_reint.refused++; return -1; }
    for (const Rt &x : r->rts)
        if (&x != t && !x.parked && x.pages.overlaps(vp)) { g_reint.refused++; return -1; }
    int id = r->be->rt_create(0, w, rows);
    if (id < 0) return -1;
    GpuRect dr = { 0, 0, w, rows }, sr = { 0, 0, t->w, t->h };
    fimt_add(2, d.tpsm, dr);   /* (fimage) */
    if (!false /* (gsm stage B: the reinterpretation through an image scratch is gone; refused: the 1x load from the store stands) */) {
        r->be->rt_destroy(id);
        g_reint.refused++;
        return -1;
    }
    memset(out, 0, sizeof *out);
    out->id = id;
    out->bp = d.tbp;
    out->bw = d.tbw;
    out->psm = d.tpsm;
    out->w = w;
    out->h = rows;
    out->h_alloc = rows;
    out->h_vp = rows;
    out->pages = vp;
    g_reint.last_src = t->id;
    g_reint.views++;
    return id;
}

/* ---- screen-effect chains at the internal resolution (gpu_set_im_hires, nr_sfx.c "enhanced") --
 * The game's bloom passes work in 192x192 buffers (glare, chest glow: the frame minified 2.67 x
 * 2.33 by point samples, a bright pass, streaks, the result magnified over the frame).  With the
 * chain marked (nr_sfx.c), every draw into such a work buffer is drawn as the game asks (local
 * memory and the work buffer stay exactly as they were) and drawn again into the buffer's twin:
 * a target of the frame's size at the internal resolution, coordinates scaled by (sx, sy) (row
 * 11), reading the frame at the internal resolution or the twins of the work buffers it reads,
 * bilinear (the GS's own taps and snaps off).  The pass's draw over the frame then reads the
 * twin: the effect of the full-resolution picture, no point-sample flicker, no magnified texels.
 * A twin counts only in the EE frame its chain drew it, and only while every draw into its
 * work buffer that frame could be reproduced (otherwise the frame draw reads the work buffer). */
static Twin *twin_find(gpu_renderer *r, uint32_t bp, uint32_t bw, int psm)
{
    for (Twin &x : r->twins)
        if (x.bp == bp && x.bw == bw && x.psm == psm) return &x;
    return NULL;
}
static Twin *twin_get(gpu_renderer *r, const Rt *t, float sx, float sy)
{
    int w = (int)ceilf((float)t->w * sx - 0.01f), h = (int)ceilf((float)t->h_alloc * sy - 0.01f);
    for (size_t i = 0; i < r->twins.size(); i++) {
        Twin &x = r->twins[i];
        if (x.bp != t->bp || x.bw != t->bw || x.psm != t->psm) continue;
        if (x.w == w && x.h == h && x.sx == sx && x.sy == sy) return &x;
        r->be->rt_destroy(x.id);
        r->twins.erase(r->twins.begin() + (std::ptrdiff_t)i);
        break;
    }
    if (w < 1 || h < 1 || w > 2048 || h > 2048 || r->twins.size() >= 8) return NULL;
    int id = r->be->rt_create(0, w, h);
    if (id < 0) return NULL;
    Twin x;
    x.id = id; x.bp = t->bp; x.bw = t->bw; x.psm = t->psm; x.w = w; x.h = h; x.sx = sx; x.sy = sy;
    x.frame = 0xFFFFFFFFu; x.valid = 0; x.shuf = 0xFFFFFFFFu;
    r->twins.push_back(x);
    r->nrs.hires_twins++;
    return &r->twins.back();
}
/* g reads a work buffer directly: read its twin instead (normalised coordinates: the same) */
static void twin_tex(GpuNrDraw &g, const Twin &tw, const Key &k)
{
    int tw0 = (int)key_tw(k), th0 = (int)key_th(k);
    if (tw0 > 10) tw0 = 10;
    if (th0 > 10) th0 = 10;
    g.tex_rt = tw.id;
    g.cb[12][0] = (float)(1 << tw0) / ((float)tw.w / tw.sx);
    g.cb[12][1] = (float)(1 << th0) / ((float)tw.h / tw.sy);
    g.cb[13][0] = (float)tw.w;
    g.cb[13][1] = (float)tw.h;
    GpuRect &tr = g.tex_rect;
    tr.x0 = std::max(0, (int)floorf((float)tr.x0 * tw.sx) - 1);
    tr.y0 = std::max(0, (int)floorf((float)tr.y0 * tw.sy) - 1);
    tr.x1 = std::min(tw.w, (int)ceilf((float)tr.x1 * tw.sx) + 1);
    tr.y1 = std::min(tw.h, (int)ceilf((float)tr.y1 * tw.sy) + 1);
}
/* a twin draw's texture read: the hardware bilinear filter at the internal resolution (none of
 * the GS's snaps / taps, the GS's point / bilinear choice kept); box > 0 (bilinear reads without an
 * alpha test only): a box `box` work pixels wide (bx, by: source texels per work
 * pixel), colour and alpha averaged apart as the GS's own minifying taps average them (the
 * bright pass Cs * As of the averages: the PS2's strength; nr_draw.hlsl PF_BOX, R[22].z /
 * -R[13].w) */
static void twin_filter(GpuNrDraw &g, float box, float bx, float by)
{
    uint32_t fl;
    memcpy(&fl, &g.cb[23][0], 4);
    fl &= ~(0x400u | 0x800u | 0x1000u | 0x4000u | 0x8000u | 0x10000u | 0x2000000u | 0x4000000u);
    g.cb[22][2] = 0.0f;
    g.cb[13][3] = 0.0f;
    /* (the GS's own filter choice is kept: a point-sampled copy at the twin's resolution reads each
     * texel whole; a box or bilinear read would mix alpha across edges, and the chest glow's copy
     * alpha-tests it: edge pixels would pass that never pass on the GS) */
    if (box > 0.0f && g.lin && !(fl & 4u)) {
        fl |= 0x4000000u;
        g.cb[22][2] = box * bx;
        g.cb[13][3] = -box * by;   /* (negative: colour and alpha averaged apart, as the GS's taps do) */
    }
    memcpy(&g.cb[23][0], &fl, 4);
    g.clamp_u = g.clamp_v = 1;
}
/* g: the draw into ct as built.  Returns 1 when g2 (into ct's twin) is to be drawn after g;
 * g itself may have been redirected to read a twin (a draw into the frame) */
/* (p6left) depth of field "enhanced" (gpu_set_im_box mode 2, nr_sfx.c NR_SFX_BOX2): each blurred copy
 * of the DOF chain (a 2:1, then 1.5:1 minify, magnified back over the frame) is at the internal
 * resolution already, so its blur is 1/scale of the PS2's in screen units.  The copy averages a box
 * of f x its footprint instead: f = s sqrt(3 - 2 / s^2) gives the PS2's variance in native pixels
 * (box of the footprint + the bilinear magnification's tent, which shrinks by 1/s): f(1) = 1, f(2)
 * = 3.2, f(3) = 4.9.  $RG_NR_SFX_DOFK=k (> 0): a fixed factor (investigation) */
static float dof_boxk(int s)
{
    static float k = -2.0f;
    if (k == -2.0f) { const char *e = getenv("RG_NR_SFX_DOFK"); k = e && e[0] ? (float)atof(e) : -1.0f; }
    if (k > 0.0f) return k;
    float f = (float)s;
    return f * sqrtf(3.0f - 2.0f / (f * f));
}

/* (ptbugs3) the event focus blur (FocusFilterDrawMaybe_17c000, nr_sfx.c NR_SFX_FOCUSLP): its composite
 * lerps the blurred 192x192 buffer over the frame by a soft depth mask, so (1 - mask) of the frame
 * itself stays in the result.  On the PS2 that frame is 512x448; at an internal scale s > 1 it carries
 * s x the detail, a sharp copy showing through the blur.  Before the composite the frame is softened
 * to the PS2's resolution where the pass marked it (the depth bands' frame alpha > 0, written by the
 * pass's first sprites and kept by the composite, FBMSK FF000000): one draw over the composite's
 * rectangle that reads a snapshot of the frame (tex_snap) and writes RGB only, no blend; the shader
 * (nr_draw.hlsl PF_FOCLP) averages a box of k x s target pixels (k native pixels, im_focus / 100)
 * where the centre texel's alpha is > 0, else keeps the texel.  Returns 1 when drawn. */
static uint64_t g_focus_lp;   /* pre-filter draws (exit line: nr_sfx_stats) */
extern "C" uint64_t gpu_focus_lp_count(void) { return g_focus_lp; }
static int focus_prefilter(gpu_renderer *r, const Rt *ct, const GpuNrDraw &g)
{
    if (!r->im_focus || r->scale <= 1 || ct->depth || ct->w < 512 || !g.tme) return 0;
    GpuNrDraw gp = g;
    gp.abe = 0;
    gp.cmask = g.cmask & 7u;
    if (!gp.cmask) return 0;
    gp.zwrite = 0;
    gp.crov = 0;
    gp.direct = 0;   /* (a plain copy: the direct pipeline's blend terms are the composite's, not this draw's) */
    gp.d_pass2 = gp.d_twice = gp.d_pass3 = 0;
    gp.rep = NULL;
    gp.aniso = 0;
    gp.tex_rt = ct->id;
    gp.tex_snap = 1;
    gp.tex_rect.x0 = 0;
    gp.tex_rect.y0 = 0;
    gp.tex_rect.x1 = ct->w;
    gp.tex_rect.y1 = ct->h;
    gp.lin = 1;
    gp.clamp_u = gp.clamp_v = 1;
    gp.runs = NULL;
    gp.nruns = 0;
    uint32_t fl = 1u | 16u | 0x4000000u | 0x10000000u;   /* PF_TME PF_TCC PF_BOX PF_FOCLP */
    memcpy(&gp.cb[23][0], &fl, 4);
    uint32_t at = 0;   /* PS_ATEST: no alpha test, TFX 0 (modulate by the sprite's 0x80 grey) */
    memcpy(&gp.cb[23][1], &at, 4);
    gp.cb[22][2] = (float)r->im_focus / 100.0f * (float)r->scale;
    gp.cb[13][3] = gp.cb[22][2];
    return r->be->nr_draw(gp) ? 1 : 0;
}

/* (ptbugs3) the focus composite's read of its blurred buffer (the 192x192 work buffer, a live
 * target at the internal resolution): on the PS2 the buffer holds 192 samples of the frame and is
 * magnified bilinearly (a tent one work pixel wide each side); at scale s it holds s x the samples,
 * so the blur shows s x the PS2's detail (the larger part of "a sharp copy through the blur",
 * tools/p6/focuscmp.py).  Read through a box of dof_boxk(s) internal texels (the PS2's variance:
 * the work pixel's box + the tent), colour and alpha averaged apart as the GS's taps do.
 * im_focus_ratio = the draw's texels per pixel (GS units, nr_sfx.c); $RG_NR_SFX_FOCUSB=0: off */
static float g_focus_ratio;
extern "C" void gpu_set_im_focus_ratio(gpu_renderer *r, float ratio) { (void)r; g_focus_ratio = ratio; }
static void focus_blur_read(gpu_renderer *r, GpuNrDraw &g)
{
    static int on = -1;
    if (on < 0) { const char *e = getenv("RG_NR_SFX_FOCUSB"); on = !(e && e[0] == '0'); }
    if (!on || r->scale <= 1 || !g.tme || g.tex_rt < 0 || !(g_focus_ratio > 0.01f && g_focus_ratio < 1.0f)) return;
    uint32_t fl;
    memcpy(&fl, &g.cb[23][0], 4);
    fl = (fl & ~(0x400u | 0x800u | 0x1000u | 0x4000u)) | 0x4000000u;   /* PF_BOX (no snap / native taps / GS taps) */
    memcpy(&g.cb[23][0], &fl, 4);
    float m = dof_boxk(r->scale) / g_focus_ratio;   /* footprint multiplier: dof_boxk texels per pixel */
    g.cb[22][2] = m;
    g.cb[13][3] = -m;
    g.lin = 1;
}

static int hires_draw(gpu_renderer *r, const Key &k, const Derived &d, const Rt *ct, const Rt *zt, int reint_tmp, GpuNrDraw &g,
                      GpuNrDraw &g2)
{
    const Rt *src = NULL;
    if (g.tex_rt >= 0 && reint_tmp < 0) src = rt_find_id(r, g.tex_rt);
    int ct_work = !ct->depth && ct->w < 512;
    if (ct_work && r->t6_op == NR_TOP_SHUF) {
        /* (tgt6) the shuffle as an operation on the CT32 buffer (below: the CT16 view's strips): the twin is an
         * image, the move is applied where the twin is read; the work buffer itself gets the operation */
        Twin *t32 = twin_find(r, ct->bp, ct->bw, GS_PSMCT32);
        if (t32 && t32->valid && t32->frame == r->im_hframe) t32->shuf = r->im_hframe;
        return 0;
    }
    if (!ct_work) {
        /* the pass's draw over the frame */
        Twin *tw = NULL;
        if (src && src->w < 512) tw = twin_find(r, src->bp, src->bw, src->psm);
        if (!tw && (!src || src->w < 512) && d.tme)
            tw = twin_find(r, d.tbp, d.tbw, d.tpsm);   /* (p6left: a buffer last bound as another format, read
                                                         * through a reinterpreted view or decoded from memory: the
                                                         * shadow after its shuffle) */
        if (!tw) return 0;
        if (!tw->valid || tw->frame != r->im_hframe) { r->nrs.hires_refused++; return 0; }
        twin_tex(g, *tw, k);
        g.tex_snap = 0;
        twin_filter(g, 0.0f, 1.0f, 1.0f);
        if (tw->shuf == r->im_hframe) {
            /* (p6left) the buffer's CT16 shuffle this frame (below): alpha from the twin's green.  The
             * PS2 magnifies its 192x192 buffer bilinearly (a tent one work pixel wide each side): the
             * twin is read through a box of the same variance, sqrt(2) work pixels wide, so the shadow
             * keeps the PS2's softness without the magnified texels ($RG_NR_SFX_SHADOW_BOX=k work
             * pixels; 0: plain bilinear) */
            static float sb = -1.0f;
            if (sb < 0.0f) { const char *e = getenv("RG_NR_SFX_SHADOW_BOX"); sb = e && e[0] ? (float)atof(e) : 1.41421f; }
            if (sb > 0.0f && sb < 8.0f && tw->w > 0) {
                float kx = (float)tw->w / 512.0f, ky = kx;   /* (twin pixels per frame pixel: the cap factor) */
                twin_filter(g, sb, tw->sx * (float)r->scale / kx, tw->sy * (float)r->scale / ky);
                g.cb[22][2] = -g.cb[22][2];   /* (taps up to 2 texels apart: nr_draw.hlsl PF_BOX) */
            }
            uint32_t fl;
            memcpy(&fl, &g.cb[23][0], 4);
            fl |= 0x8000000u;   /* PF_SHUF16 */
            memcpy(&g.cb[23][0], &fl, 4);
        }
        r->nrs.hires_reads++;
        return 0;
    }
    if (ct->psm == GS_PSMCT16 || ct->psm == GS_PSMCT16S) {
        /* (p6left, graphics.shadow_res) the classic CT16 channel shuffle of a twinned CT32 buffer
         * (DrawListEndPlaneShadowPass_146cc0: the buffer viewed as CT16, its own low halves drawn
         * over the high halves with FBMSK 0000FFFF: B5 / A1 of each high half = bits 2-7 of the
         * texel's green into its alpha).  A twin is an image, not memory: the move is applied where
         * the twin is read (PF_SHUF16); the work buffer itself is drawn as the game asks */
        Twin *t32 = twin_find(r, ct->bp, ct->bw, GS_PSMCT32);
        if (t32 && t32->valid && t32->frame == r->im_hframe && d.tme && d.tbp == ct->bp) {
            t32->shuf = r->im_hframe;
            return 0;
        }
    }
    /* the twin's resolution: the frame's internal resolution up to 3x ($RG_NR_SFX_HIRES_CAP=N: up
     * to Nx; at 5x the full-size chain cost 4.1 ms GPU per frame, 1.8 ms at 3x, p6fx2) */
    static float cap = -1.0f;
    if (cap < 0.0f) { const char *e = getenv("RG_NR_SFX_HIRES_CAP"); cap = e && atof(e) >= 1.0 ? (float)atof(e) : 3.0f; }
    /* (p6left) the soft shadow's twin: up to 2x ($RG_NR_SFX_SHADOW_CAP=N): 1x, 2x and 3x look the same
     * after its blur (out/p6left/shadow_caps.png), 3x cost +1.3 ms GPU a frame at 3x, 2x +0.5, 1x +0.4 */
    static float scap = -1.0f;
    if (scap < 0.0f) { const char *e = getenv("RG_NR_SFX_SHADOW_CAP"); scap = e && atof(e) >= 1.0 ? (float)atof(e) : 2.0f; }
    float cp = r->im_hmode == 2 ? scap : cap;
    float kc = (float)r->scale > cp ? cp / (float)r->scale : 1.0f;
    float kmin = 1.0f / std::min(r->im_hsx, r->im_hsy);   /* (never coarser than the work buffer itself) */
    if (kc < kmin) kc = kmin;
    Twin *dt = twin_get(r, ct, r->im_hsx * kc, r->im_hsy * kc);
    if (!dt) return 0;
    if (dt->frame != r->im_hframe) { dt->frame = r->im_hframe; dt->valid = 1; }
    if (zt || (g.tex_rt >= 0 && !src) || !dt->valid) {
        static int lg = -1;
        if (lg < 0) { const char *e = getenv("RG_NR_HIRES_LOG"); lg = e ? atoi(e) : 0; }
        if (lg > 0) {
            lg--;
            fprintf(stderr, "nr hires: refused into %u/%u: zt %d crov %d tex_rt %d src %d valid %d tme %d\n", ct->bp, ct->bw,
                    zt != NULL, g.crov, g.tex_rt, src != NULL, dt->valid, g.tme);
        }
        dt->valid = 0;
        r->nrs.hires_refused++;
        return 0;
    }
    const Twin *stw = NULL;
    if (src && src->w < 512) {
        stw = twin_find(r, src->bp, src->bw, src->psm);
        if (!stw || !stw->valid || stw->frame != r->im_hframe) { dt->valid = 0; r->nrs.hires_refused++; return 0; }
    }
    float sx = dt->sx, sy = dt->sy;
    g2 = g;
    g2.color_rt = dt->id;
    g2.depth_rt = -1;
    g2.zfunc = GZ_OFF;
    g2.zwrite = 0;
    {
        static int nc = -1;
        if (nc < 0) { const char *e = getenv("RG_NR_HIRES_NOCROV"); nc = e && e[0] == '1'; }
        if (nc && g2.crov) { g2.crov = 0; g2.cmask = d.pass[0].cmask; }
    }
    g2.rt_w = dt->w;
    g2.rt_h = dt->h;
    g2.vp_w = 1; while (g2.vp_w < g2.rt_w) g2.vp_w <<= 1;
    g2.vp_h = 1; while (g2.vp_h < g2.rt_h) g2.vp_h <<= 1;
    g2.scissor.x0 = (int)floorf((float)g.scissor.x0 * sx);
    g2.scissor.y0 = (int)floorf((float)g.scissor.y0 * sy);
    g2.scissor.x1 = std::min(dt->w, (int)ceilf((float)g.scissor.x1 * sx - 0.01f));
    g2.scissor.y1 = std::min(dt->h, (int)ceilf((float)g.scissor.y1 * sy - 0.01f));
    /* row 11: (x - OFX) * sx + 1/2 twin pixels (the half native pixel of the GS's sampling
     * point, at the twin's pixel size) */
    float ofx = g.cb[11][0] + 0.5f, ofy = g.cb[11][1] + 0.5f;
    g2.cb[11][0] = ofx - 0.5f / sx;
    g2.cb[11][1] = ofy - 0.5f / sy;
    g2.cb[11][2] = 2.0f * sx / (float)g2.vp_w;
    g2.cb[11][3] = 2.0f * sy / (float)g2.vp_h;
    if (src) {
        if (stw) {
            twin_tex(g2, *stw, k);
            g2.tex_snap = stw == dt;
            twin_filter(g2, 0.0f, 1.0f, 1.0f);
        } else {
            g2.tex_snap = 0;   /* (the frame at the internal resolution) */
            /* (box: the footprint of one work pixel in the frame's internal-resolution texels) */
            twin_filter(g2, r->im_hbox, r->im_hsx * (float)r->scale, r->im_hsy * (float)r->scale);
        }
    }
    r->nrs.hires_draws++;
    return 1;
}

/* graphics.pipeline = direct: an immediate draw's state for the conventional pipeline (gpu_internal.h
 * GpuNrDraw.direct; nr_draw.hlsl NR_DIRECT, row 1.x).  Left alone (the plain output-merger path the
 * backends had before): runs with A / B swapped whose two blends need different shader terms */
static void direct_fill(gpu_renderer *r, const Key &k, const Derived &d, int have_z, int amax, GpuNrDraw &g)
{
    const int A = (int)k.blend.a, B = (int)k.blend.b, D = (int)k.blend.d;
    int C = (int)k.blend.c;
    const int f16 = psm_is16(d.fpsm);
    uint32_t fl = 1u;
    int hi = 0, add2 = 0;
    uint32_t fix = (uint32_t)k.blend.fixed;
    if (d.abe && C == 1 && d.fpsm == GS_PSMCT24) {
        /* a CT24 frame has no stored alpha: Ad reads 0x80, the factor is 1 (as FIX = 0x80; row 23: PF_FIXF) */
        uint32_t f23, at23;
        memcpy(&f23, &g.cb[23][0], 4);
        memcpy(&at23, &g.cb[23][1], 4);
        f23 = (f23 | 64u) & ~128u;
        at23 = (at23 & 0x00FFFFFFu) | 0x80000000u;
        fix = 0x80;
        memcpy(&g.cb[23][0], &f23, 4);
        memcpy(&g.cb[23][1], &at23, 4);
        C = 2;
    }
    if (d.abe) {
        const DBlend b = direct_blend(A, B, C, D), bs = direct_blend(B, A, C, D);
        if (g.nruns > 0 && (b.sm != bs.sm || b.src != bs.src || b.twice || bs.twice)) { r->im_direct_legacy++; return; }
        fl |= (uint32_t)b.sm << 4;
        g.d_dst = b.dst; g.d_op = b.op; g.d_src = b.src; g.d_twice = b.twice == 1;
        add2 = b.twice == 2 && d.npass == 1 && g.nruns <= 0;
        g.d_dst_sw = bs.dst; g.d_op_sw = bs.op;
        if ((k.pabe) && (b.dst == 2 || b.dst == 3)) fl |= 0x200u | (b.dst == 3 ? 0x400u : 0u);
        /* the factor above 1 (As or FIX > 0x80) in the alpha blend (Cs - Cd) * F + Cd = Cs * F - Cd * (F - 1):
         * FIX: the whole draw; As (a vertex alpha above 0x80): the pixels with As > 0x80 in a second draw */
        if (A == 0 && B == 1 && D == 1 && C != 1 && g.nruns <= 0 && !(k.pabe)) {
            if (C == 2 && fix > 0x80) { fl |= 0x8000u; g.d_op = 2; g.d_dst = 2; }
            else if (C == 0 && amax && d.npass == 1) hi = 1;
        }
    }
    if (f16) fl |= 0x800u;
    if ((k.scanmask) >= 2) fl |= 0x1000u | ((k.scanmask & 1) ? 0x2000u : 0u);
    /* FBMSK with bits of a channel protected: the channel is written when any of its bits is */
    uint32_t cm = 15u;
    if (d.merge) {
        cm = 0;
        if (f16) {
            const uint32_t m = to_stored16(d.fbmsk);
            const uint32_t fld[4] = { m & 31u, (m >> 5) & 31u, (m >> 10) & 31u, (m >> 15) & 1u }, full[4] = { 31, 31, 31, 1 };
            for (int i = 0; i < 4; i++)
                if (fld[i] != full[i]) cm |= 1u << i;
        } else {
            for (int i = 0; i < 4; i++)
                if (((d.fbmsk >> (8 * i)) & 255u) != 255u) cm |= 1u << i;
        }
    }
    g.cmask = d.pass[0].cmask & cm;
    if (d.pass[0].failpass) fl |= 0x100u;
    if (d.npass == 2 && g.nruns <= 0) {
        /* AFAIL: the failing pixels in a second draw (FB_ONLY: colour, no depth; ZB_ONLY: depth only;
         * RGB_ONLY: colour without alpha, no depth) */
        g.d_zwrite2 = have_z ? d.pass[1].zwrite : 0;
        g.d_cmask2 = d.pass[1].cmask & cm;
        g.d_pass2 = g.d_zwrite2 || g.d_cmask2;
        g.d_fl2 = fl | 0x100u;
        g.d_dst2 = g.d_dst; g.d_op2 = g.d_op;
    } else if (add2) {
        /* Cs * Ad / 128 with nothing of Cd: the first draw leaves the stored alpha (the factor) alone */
        g.d_pass2 = 1;
        g.d_zwrite2 = g.zwrite;
        g.d_cmask2 = g.cmask;
        g.d_fl2 = fl;
        g.d_dst2 = 1; g.d_op2 = 0;
        g.cmask &= 7u;
    } else if (hi) {
        g.d_pass2 = 1;
        g.d_zwrite2 = g.zwrite;
        g.d_cmask2 = g.cmask;
        g.d_fl2 = fl | 0x8000u | 0x10000u;   /* DR_HI | DR_HIONLY */
        g.d_dst2 = 2; g.d_op2 = 2;           /* S - Cd * (F - 1) */
        /* the output merger clamps S = Cs * F to 1 before the blend: where Cs * F > 1 the second draw leaves
         * 1 - Cd * (F - 1) (>= 0, so nothing was cut at 0), and a third draw adds max(Cs * F - 1, 0): the
         * GS result clamped at 255.  (Without it a white flash at As ~0xFF drew 255 - Cd: the colours of
         * what lies under it inverted -- the Revelation board's filled-slot flash, play-test 11-22.) */
        g.d_pass3 = 1;
        g.d_fl3 = (fl & ~0x8000u) | 0x10000u | 0x20000u;   /* DR_HIONLY | DR_HIADD (not DR_HI) */
        g.d_cmask3 = g.cmask & 7u;                          /* colour only: the alpha is the second draw's */
        fl |= 0x4000u;                       /* DR_LO */
        r->im_direct_hi++;
    }
    memcpy(&g.cb[1][0], &fl, 4);
    g.cb[2][2] = (float)r->scale;
    g.direct = 1;
    r->im_direct_draws++;
}

/* (tgt6, RG_NR_TGT >= 4) a mesh whose texture state names a live work buffer (the transporter's 64 x 64 buffers,
 * the map's 128 x 128: a CT32 colour target at the texture's base and width, the texture's 2^TW x 2^TH inside it)
 * samples the buffer: its pixels are copied target -> target at the internal resolution into a view of the
 * texture's size (MeshView; again only when the buffer was bound for a draw since) and the draw reads the view.
 * No write-back to the image, no decode.  Exact conditions (else the image path as before, counted): the buffer
 * holds the newest pixels of every page read -- it is not stale there (with RG_NR_TGT_FLOW a draw or an upload
 * into shared pages marks it stale, parked or not) and no other target holds unwritten pixels there.
 * At an internal scale > 1 the view carries the buffer's internal resolution (the image path read it at 1x). */
static void mesh_live_tex(gpu_renderer *r, const Derived &d, const Rt *ct, GpuNrDraw &g)
{
    Rt *src = NULL;
    for (Rt &t : r->rts)
        if (!t.depth && t.bp == d.tbp && t.bw == d.tbw && t.psm == GS_PSMCT32) { src = &t; break; }
    if (!src || src == ct || src->h <= 0) return;   /* (not a work buffer: an ordinary texture) */
    const GpuRect tr = g.dec_rect;
    if (tr.x0 != 0 || tr.y0 != 0 || tr.x1 > src->w || tr.y1 > src->h || tr.x1 > 1024 || tr.y1 > 1024) { g_t6.tex_live_refused++; return; }
    const Pages rp = pages_of(d.tbp, d.tbw, d.tpsm, tr.x0, tr.y0, tr.x1, tr.y1);
    /* (fimage2 p4) src stale there or another target dirty there: the view composed from the holder map */
    const int f2m = f2_on() && !((tr.x1 | tr.y1) & 7);
    int f2c = 0;
    if (!rt_current_in(r, *src, rp)) { g_t6.tex_live_refused++; return; }   /* (p10: also with the composition) */
    for (const Rt &x : r->rts)
        if (&x != src && x.has_dirty && x.dirty_pages.overlaps(rp)) { if (!f2m) { g_t6.tex_live_refused++; return; } f2c = 1; }
    MeshView *mv = NULL;
    for (size_t i = 0; i < r->mviews.size();) {
        MeshView &m = r->mviews[i];
        if (m.src_id == src->id && m.w == tr.x1 && m.h == tr.y1) { mv = &m; i++; continue; }
        if (m.src_id == src->id || !rt_find_id(r, m.src_id)) {   /* (another size of this buffer, or its buffer is gone) */
            r->be->rt_destroy(m.id);
            r->mviews.erase(r->mviews.begin() + (std::ptrdiff_t)i);
            mv = NULL;
            for (MeshView &q : r->mviews) if (q.src_id == src->id && q.w == tr.x1 && q.h == tr.y1) mv = &q;
            continue;
        }
        i++;
    }
    if (!mv) {
        if (r->mviews.size() >= 16) { g_t6.tex_live_refused++; return; }
        MeshView m;
        m.id = r->be->rt_create(0, tr.x1, tr.y1);
        if (m.id < 0) { g_t6.tex_live_refused++; return; }
        m.src_id = src->id; m.w = tr.x1; m.h = tr.y1; m.ver = 0;
        r->mviews.push_back(m);
        mv = &r->mviews.back();
    }
    if (f2c) {   /* (fimage2 p4) the view as a target at the buffer's place: composed, not copied */
        Rt v;
        memset(&v, 0, sizeof v);
        v.id = mv->id; v.bp = d.tbp; v.bw = d.tbw; v.psm = GS_PSMCT32; v.w = tr.x1; v.h = v.h_alloc = v.h_vp = tr.y1;
        g_f2.mt_asked++;
        mv->ver = 0;   /* (its pixels are not a copy of one version of src) */
        const int st = g_f2.stale;
        g_f2.stale = 0;   /* (p10) no staleness relaxation for the view */
        const int ok = f2_compose(r, v, tr);
        g_f2.stale = st;
        if (!ok) { g_f2.mt_ref++; g_t6.tex_live_refused++; return; }
        g_f2.mt_done++;
    } else
    if (mv->ver != src->ver) {
        if (!r->be->rt_copy(mv->id, 0, 0, src->id, tr)) { mv->ver = 0; g_t6.tex_live_refused++; return; }
        mv->ver = src->ver;
        g_t6.tex_live_copies++;
    }
    g.tex_rt = mv->id;
    g.tex_snap = 0;
    g.tex_rect = tr;
    g_t6.tex_live++;
    r->stats.direct_samples++;
    if (tgc_on()) { TgtCount &c = tgc_t(*src); c.sampled++; tgc_task().sampled++; }
}
static int nr_draw_resolved(gpu_renderer *r, const Key &k, const Derived &d, const gpu_nr_draw *nd,
                            const GpuImVtx *iv, uint32_t niv, int keep_gs_filter, const GpuRect *im_read)
{
    gpu_gs *gs = r->gs;
    {
        /* RG_NR_DBGSKIP=K:F:T[:A] (investigation): native draws of kind K (m mesh, i immediate,
         * * any) into FBP F with TBP T (-1: any) [and ALPHA bits 0-7 = A, hex] are not drawn */
        static int sk = -2, sf, st, sa = -1;
        static char skk;
        if (sk == -2) {
            const char *e = getenv("RG_NR_DBGSKIP");
            sk = -1;
            if (e && sscanf(e, "%c:%d:%d:%x", &skk, &sf, &st, &sa) >= 3) sk = 1;
        }
        if (sk == 1 && (skk == '*' || (skk == 'm') == (iv == NULL)) && (sf < 0 || (uint32_t)sf == d.fbp) &&
            (st < 0 || (d.tme && (uint32_t)st == (uint32_t)k.tex.base)) &&
            (sa < 0 || (d.abe && (int)blend_abcd(k.blend) == sa)))
            return 1;
    }
    {
        /* RG_NR_DRAWLOG=FRAME[:A] (investigation, lane floorx2): from EE frame FRAME on, one
         * stderr line per textured native mesh draw [with ALPHA bits 0-7 = A, hex]: registers,
         * CLUT generation / hash / a few CT32 entries (as the GS model holds them) */
        static long dl = -2;
        static int dla = -1;
        if (dl == -2) {
            const char *e = getenv("RG_NR_DRAWLOG");
            dl = -1;
            if (e) { dl = atol(e); const char *c = strchr(e, ':'); if (c) dla = (int)strtol(c + 1, NULL, 16); }
        }
        if (dl >= 0 && g_filt_frame >= (uint32_t)dl && !iv && d.tme && (dla < 0 || (int)blend_abcd(k.blend) == dla)) {
            uint32_t h = 2166136261u;
            for (int i = 0; i < 512; i++) h = (h ^ r->clut_copy[i]) * 16777619u;
            const uint16_t *cl = r->gs ? r->gs->clut : r->clut_copy;
            fprintf(stderr, "nr drawlog %u: mesh %u fbp %u ALPHA %llX TEX0 %016llX (reg %016llX) TEX1 %llX TEXA %llX FOGCOL %06llX gen %llu hash %08x own %d c0 %08X c64 %08X c128 %08X c200 %08X c255 %08X\n",
                    (unsigned)g_filt_frame, nd ? nd->mesh.id : 0u, d.fbp, (unsigned long long)key_h(&k.blend, sizeof k.blend), (unsigned long long)key_h(&k.tex, sizeof k.tex),
                    r->gs ? (unsigned long long)key_h(&nr_draw_cur()->c[d.ctx].tex, sizeof(nr_texref)) : 0ull, (unsigned long long)key_h(&k.smp, sizeof k.smp),
                    (unsigned long long)key_h(&k.texa, sizeof k.texa), (unsigned long long)key_h(&k.fog, sizeof k.fog), (unsigned long long)k.clut_gen, h, r->clut_own_any,
                    cl[0] | ((uint32_t)cl[256] << 16), cl[64] | ((uint32_t)cl[320] << 16), cl[128] | ((uint32_t)cl[384] << 16),
                    cl[200] | ((uint32_t)cl[456] << 16), cl[255] | ((uint32_t)cl[511] << 16));
        }
    }
    {
        /* RG_NR_SHLOG=FRAME (investigation, lane rt4: which draw is the game's soft character
         * shadow): EE frames FRAME, FRAME + 1: one stderr line per textured native draw into a
         * target 512+ wide that samples a narrow buffer (TBW <= 4) */
        static long sl = -2;
        if (sl == -2) { const char *e = getenv("RG_NR_SHLOG"); sl = e ? atol(e) : -1; }
        if (sl >= 0 && g_filt_frame >= (uint32_t)sl && g_filt_frame <= (uint32_t)sl + 1 && d.tme && d.fbw >= 8 &&
            (uint32_t)key_tbw(k) <= 4)
            fprintf(stderr, "nr shlog %u: %s mesh %u fbp %u tbp %u tbw %u psm %u tw %u th %u ALPHA %02X abe %d n %u\n",
                    (unsigned)g_filt_frame, iv ? "im" : "mesh", nd ? nd->mesh.id : 0u, d.fbp, (unsigned)k.tex.base,
                    (unsigned)key_tbw(k), (unsigned)key_tpsm(k), 1u << (uint32_t)key_tw(k), 1u << (uint32_t)key_th(k),
                    (unsigned)blend_abcd(k.blend), (int)d.abe, (unsigned)niv);
    }
    int fbw = (int)(d.fbw ? d.fbw : 1);
    int need_h = d.scy1;
    const int nid = t3_resolve(d.nid, d.fbp, (uint32_t)fbw, d.fpsm, 0);   /* (tgt5) */
    Rt *ct = rt_bind(r, 0, d.fbp, (uint32_t)fbw, d.fpsm, need_h, -1, nid);
    r->tgt_ov = 0;   /* (one bind) */
    Rt *zt = NULL;
    if (ct && d.need_depth) {
        int cid = ct->id;
        zt = rt_bind(r, 1, d.zbp, (uint32_t)fbw, d.zpsm, need_h, cid, t3_resolve(0, d.zbp, (uint32_t)fbw, d.zpsm, 1));
        ct = rt_find_id(r, cid);
        if (!ct) zt = NULL;
    }
    if (!ct) { r->nrs.skipped++; return 1; }
    if (c10_lazy()) {
        /* (cut10) loads on touch: the pages this draw can write, and any target its texture may read (whole) */
        if (d.tme)
            for (size_t i = 0; i < r->rts.size(); i++) {
                Rt &x = r->rts[i];
                if (x.lazy.any() && !x.parked && x.pages.overlaps(d.tex_pages)) rt_settle_all(r, x);
            }
        if (ct->lazy.any() && d.scx1 > d.scx0 && d.scy1 > d.scy0) {
            GpuRect wb = { d.scx0, d.scy0, d.scx1, d.scy1 };
            c10_vbox(gs, d, nd, iv, niv, wb);
            if (wb.x0 < 0) wb.x0 = 0;
            if (wb.y0 < 0) wb.y0 = 0;
            if (wb.x1 > ct->w) wb.x1 = ct->w;
            if (wb.y1 > ct->h) wb.y1 = ct->h;
            if (wb.x1 > wb.x0 && wb.y1 > wb.y0) rt_settle(r, *ct, pages_of(ct->bp, ct->bw, ct->psm, wb.x0, wb.y0, wb.x1, wb.y1));
        }
    }
    if (tgc_on()) {   /* (tgt4 census) */
        const uint64_t tk = tgc_key(*ct);
        TaskCount &tc = tgc_task();
        tgc_t(*ct).draws++;
        tc.draws++; tc.tgt[tk]++;
        g_tgc.draws++;
        if (tk != g_tgc.last_key) { g_tgc.switches++; tc.switches++; g_tgc.last_key = tk; }
        tgc_prof(r);
        const uint32_t fr = (uint32_t)g_filt_frame;
        if (fr) { if (!g_tgc.frame0) g_tgc.frame0 = fr; if (fr > g_tgc.frame1) g_tgc.frame1 = fr; }
    }
    if (zt && zt->h_vp != ct->h_vp) {
        Rt *small = zt->h_vp < ct->h_vp ? zt : ct;
        small->h_vp = 2048;
    }
    if (zt && zt->h_alloc != ct->h_alloc) {   /* (colour and depth targets of one size) */
        Rt *small = zt->h_alloc < ct->h_alloc ? zt : ct;
        small->h_alloc = zt->h_alloc < ct->h_alloc ? ct->h_alloc : zt->h_alloc;
        r->be->rt_resize(small->id, small->w, small->h_alloc);
    }
    GpuNrDraw g;
    nr_fill(r, k, d, nr_draw_cur()->c[d.ctx].offset, nd, ct->id, ct->w, ct->h, ct->h_vp, zt ? zt->id : -1, g);
    g.im = iv;
    g.nim = niv;
    g.ovd_task = g_ovd_task;   /* (lane imovd) */
    g.ovd_cls = g_ovd_cls;
    if (iv && r->im_nruns > 0) { g.runs = r->im_runs; g.nruns = r->im_nruns; }
    if (iv && !r->im_crov && r->nr_sticky && r->im_crov_ok && ct->crov_sticky) {
        r->im_crov = 1;   /* (RG_NR_STICKY) */
        r->im_sticky_draws++;
    }
    if (iv && r->im_crov) {
        /* the GS pixel back end in the shader (nr_draw.hlsl NR_CROV): rows 1-2 */
        uint32_t fl = 0, fbm = (uint32_t)k.color.write_mask, az;
        if (d.date) fl |= 1u;
        if (d.datm) fl |= 2u;
        if (k.pabe) fl |= 4u;
        if (k.colclamp) fl |= 8u;
        if (k.dither) fl |= 16u;
        if ((k.scanmask) >= 2) fl |= 32u | ((k.scanmask & 1) ? 64u : 0u);
        if (d.ate) fl |= (uint32_t)(d.afail & 3) << 8;
        if (d.abe) fl |= 0x800u;
        az = blend_abcd(k.blend) | ((uint32_t)k.blend.fixed << 8) | ((uint32_t)d.fpsm << 16);
        uint32_t dx0 = (uint32_t)dimx_cb(k.dimx), dx1 = (uint32_t)(dimx_cb(k.dimx) >> 32);
        memcpy(&g.cb[1][0], &fl, 4);
        memcpy(&g.cb[1][1], &fbm, 4);
        memcpy(&g.cb[1][2], &az, 4);
        memcpy(&g.cb[2][0], &dx0, 4);
        memcpy(&g.cb[2][1], &dx1, 4);
        g.cb[2][2] = (float)r->scale;
        g.crov = 1;
        g.cmask = 15;   /* (FBMSK is merged in the shader) */
    }
    if (iv && !g.crov && nr_direct(r)) direct_fill(r, k, d, zt != NULL, r->im_amax, g);
    if (keep_gs_filter && r->scale > 1) {
        /* sprites upscaled: texture coordinates at the native pixel's centre
         * (nr_draw.hlsl PF_SNAP) */
        uint32_t fl;
        memcpy(&fl, &g.cb[23][0], 4);
        fl |= 0x400u;
        /* RG_NR_UV16=0 (control, tools/shadow/shadowcheck.py): the snap without the GS's
         * 1/16-texel rounding (nr_draw.hlsl gs_uv16, shadow bands 2026-10-26) */
        static int uv16 = -1;
        if (uv16 < 0) { const char *e = getenv("RG_NR_UV16"); uv16 = !(e && e[0] == '0'); }
        if (!uv16) fl |= 0x2000000u;
        memcpy(&g.cb[23][0], &fl, 4);
        g.cb[22][1] = (float)r->scale;
    }
    if (d.tme && (keep_gs_filter || !nr_tex_ordinary(r, d))) {
        /* sprites (2D) and textures in live render targets (post passes, CLUT tricks) keep
         * the GS filter, as on the emulated path (gpu.h gpu_enhance) */
        int mmag = (int)k.smp.mag, mmin = (int)k.smp.min;
        g.lin = mmag || mmin == 1 || mmin == 4 || mmin == 5;
    }
    if (r->filt_log && d.tme) {
        /* $RG_NR_FILTLOG: one line per textured native draw (tools/native/filtlog.py sums it):
         * F frame kind tbp tbw psm WxH keep ord old lin enh [rt bp bw psm h drawn n]
         * ord = this rule, old = page overlap alone, enh = filter override applied (-1: GS TEX1) */
        const Rt *why = NULL, *ov = NULL;
        int ord = tex_pages_ordinary(r, d.tex_pages, &why);
        for (const Rt &t : r->rts)
            if (t.pages.overlaps(d.tex_pages)) { ov = &t; break; }
        if (why) ov = why;
        fprintf(r->filt_log, "F %llu %s tbp %u tbw %u psm %02x %ux%u keep %d ord %d old %d lin %d enh %d",
                (unsigned long long)g_filt_frame, iv ? "im" : "mesh", (unsigned)k.tex.base,
                (unsigned)key_tbw(k), (unsigned)key_tpsm(k), 1u << (uint32_t)key_tw(k),
                1u << (uint32_t)key_th(k), keep_gs_filter, ord, ov ? 0 : 1, g.lin,
                (keep_gs_filter || !ord) ? -1 : (int)r->enh.tex_filter);
        if (ov) {
            Pages dp = ov->pages.and_(d.tex_pages).and_(r->drawn);
            int n = 0;
            for (uint32_t pg = 0; pg < 512; pg++) n += dp.get(pg);
            fprintf(r->filt_log, " rt %u bw %u psm %02x h %d drawn %d", ov->bp, ov->bw, ov->psm, ov->h, n);
        }
        /* (the line ends after the direct-sampling decision: " fb FBP dir D [read x0,y0-x1,y1]") */
    }
    if (d.ate && d.afail != 0) r->nrs.unsupported_state++;   /* AFAIL modes: drawn as KEEP */
    if (d.date || d.merge) r->nrs.unsupported_state++;
    {
        /* RG_NR_UNSUP_LOG=N (investigation): the first N native draws with an unsupported
         * pixel state, one stderr line each (which state, frame / texture base) */
        static long ul = -2;
        if (ul == -2) { const char *e = getenv("RG_NR_UNSUP_LOG"); ul = e ? atol(e) : -1; }
        if (ul > 0 && ((d.ate && d.afail != 0) || d.date || d.merge)) {
            ul--;
            fprintf(stderr, "nr unsupported: %s afail %d atst %d aref %u date %d merge %d fbp %u tbp %u abe %d alpha %llx\n",
                    nd ? "mesh" : "im", d.ate ? d.afail : -1, d.atst, (unsigned)k.atest.ref, d.date, d.merge,
                    d.fbp, d.tme ? (unsigned)k.tex.base : 0u, d.abe, (unsigned long long)key_h(&k.blend, sizeof k.blend));
        }
    }
    if (keep_gs_filter && r->scale > 1 && d.tme && g.lin) {
        /* RG_NR_SNAPLIN=0 (experiment): bilinear sprites' coordinates per sub-sample instead
         * of at the native pixel centre (no gain measured: 8,280 x3 unchanged, save2 x3 -0.3 dB) */
        static int sl = -1;
        if (sl < 0) { const char *e = getenv("RG_NR_SNAPLIN"); sl = !(e && e[0] == '0'); }
        if (!sl) {
            uint32_t fl;
            memcpy(&fl, &g.cb[23][0], 4);
            fl &= ~0x400u;
            memcpy(&g.cb[23][0], &fl, 4);
        }
    }
    /* immediate primitives reading a live colour target (screen-effect passes,
     * docs/NATIVE-RENDER.md "Immediate packets"): sampled directly at the
     * internal resolution, no write-back and no decode; the target drawn into
     * is read through a copy of the texels taken before the draw */
    int dir_why = -1;   /* $RG_NR_FILTLOG */
    GpuRect dir_rd = {0, 0, 0, 0};
    int reint_tmp = -1;   /* a temporary target the draw samples (reint_view), destroyed after it */
    static int nodirect = -1;
    if (nodirect < 0) { const char *e = getenv("RG_NR_NODIRECT"); nodirect = e && e[0] == '1'; }
    if (d.tme && iv && im_read && !d.indexed && d.tex_lvl0 && d.tbw && !r->cfg.rtt_native && !nodirect &&
        (d.tpsm == GS_PSMCT32 || d.tpsm == GS_PSMCT24 ||
         (psm_is16(d.tpsm) && !(uint32_t)k.smp.mag && (uint32_t)k.smp.min != 1 && (uint32_t)k.smp.min != 4 && (uint32_t)k.smp.min != 5))) {
        /* (16-bit targets point-sampled only: the stored alpha bit is expanded after the fetch) */
        Rt *src = NULL;
        for (Rt &t : r->rts)
            if (!t.depth && !t.parked && t.bp == d.tbp && t.bw == d.tbw && (t.psm == d.tpsm || (t.psm == GS_PSMCT32 && d.tpsm == GS_PSMCT24))) {
                src = &t;
                break;
            }
        /* (the read rect carries a 2-texel bilinear margin past the last texel:
         * clipped to the target; RG_NR_REINT >= 1: up to 4, the effect passes' 64x64 work targets
         * read 3 past (checkpoint 12)) */
        GpuRect tr = *im_read;
        int marg = reint_on() ? 4 : 2;
        if (src) {
            if (tr.x1 > src->w && tr.x1 <= src->w + marg) { if (tr.x1 > src->w + 2) g_reint.margin++; tr.x1 = src->w; }
            if (tr.y1 > src->h && tr.y1 <= src->h + marg) { if (tr.y1 > src->h + 2) g_reint.margin++; tr.y1 = src->h; }
        }
        /* RG_NR_DIRECT_LOG=N (measurement): the first N immediates with a target at the
         * texture's base that are not sampled directly, and why */
        static int dlg = -1, dln;
        if (dlg < 0) { const char *e = getenv("RG_NR_DIRECT_LOG"); dlg = e ? atoi(e) : 0; }
        int why_nd = 0;
        if (!src) why_nd = 4;
        Rt reint_rt;   /* (a temporary target: a live colour target read as another format) */
        if (!src && reint_level() >= 2 && (reint_tmp = reint_view(r, d, tr, ct, &reint_rt)) >= 0) {
            src = &reint_rt;
            if (tr.x1 > src->w && tr.x1 <= src->w + 4) tr.x1 = src->w;
            if (tr.y1 > src->h && tr.y1 <= src->h + 4) tr.y1 = src->h;
        }
        dir_rd = tr;
        if (!src && dln < dlg) {
            Pages rp0 = pages_of(d.tbp, d.tbw, d.tpsm, tr.x0, tr.y0, tr.x1, tr.y1);
            for (const Rt &t : r->rts)
                if (t.pages.overlaps(rp0)) {
                    dln++;
                    fprintf(stderr, "nr direct: tex %u/%u %02x read %d,%d-%d,%d: no target at the base; target %u/%u %02x%s %dx%d covers it\n",
                            d.tbp, d.tbw, d.tpsm, tr.x0, tr.y0, tr.x1, tr.y1, t.bp, t.bw, t.psm, t.depth ? " (Z)" : "", t.w, t.h);
                    break;
                }
        }
        if (src && tr.x0 >= 0 && tr.y0 >= 0 && tr.x1 <= src->w && tr.y1 <= src->h &&
            rt_current_in(r, *src, pages_of(d.tbp, d.tbw, d.tpsm, tr.x0, tr.y0, tr.x1, tr.y1))) {
            Pages rp = pages_of(d.tbp, d.tbw, d.tpsm, tr.x0, tr.y0, tr.x1, tr.y1);
            for (const Rt &t : r->rts)
                if (&t != src && !t.parked && !(reint_tmp >= 0 && t.id == g_reint.last_src) && t.pages.overlaps(rp)) {
                    if (dln < dlg) {
                        dln++;
                        fprintf(stderr, "nr direct: tex %u/%u %02x read %d,%d-%d,%d: other target %u/%u %02x%s h %d overlaps\n",
                                d.tbp, d.tbw, d.tpsm, tr.x0, tr.y0, tr.x1, tr.y1, t.bp, t.bw, t.psm, t.depth ? " (Z)" : "", t.h);
                    }
                    src = NULL;
                    why_nd = 3;
                    break;
                }
        } else {
            if (src) why_nd = (tr.x0 >= 0 && tr.y0 >= 0 && tr.x1 <= src->w && tr.y1 <= src->h) ? 1 : 2;
            if (src && dln < dlg) {
                dln++;
                fprintf(stderr, "nr direct: tex %u/%u %02x read %d,%d-%d,%d: %s (target %dx%d)\n", d.tbp, d.tbw, d.tpsm, tr.x0,
                        tr.y0, tr.x1, tr.y1, why_nd == 1 ? "target stale" : "read outside the target", src->w, src->h);
            }
            src = NULL;
        }
        if (src) {
            int tw0 = (int)key_tw(k), th0 = (int)key_th(k);
            if (tw0 > 10) tw0 = 10;
            if (th0 > 10) th0 = 10;
            g.tex_rt = src->id;
            g.tex_snap = src == ct;
            g.tex_rect = tr;
            g.clamp_u = g.clamp_v = 1;
            g.cb[12][0] = (float)(1 << tw0) / (float)src->w;      /* GS-normalised -> target-normalised */
            g.cb[12][1] = (float)(1 << th0) / (float)src->h_alloc;
            g.cb[13][0] = (float)src->w;                           /* the target's native size (PF_NATTAP) */
            g.cb[13][1] = (float)src->h_alloc;
            if (d.tpsm == GS_PSMCT24 && (uint32_t)k.smp.use_alpha) {
                uint32_t fl;
                memcpy(&fl, &g.cb[23][0], 4);
                fl |= 0x200u | ((uint32_t)k.texa.alpha0 << 16) | ((uint32_t)k.texa.black_clear << 24);   /* PF_CT24: alpha TA0 (AEM) */
                memcpy(&g.cb[23][0], &fl, 4);
            }
            if (psm_is16(d.tpsm)) {
                /* PF_CT16: the target holds the stored bit as alpha 0x80 / 0: TEXA TA1 / TA0 (AEM) */
                uint32_t fl;
                memcpy(&fl, &g.cb[23][0], 4);
                fl |= 0x2000u | ((uint32_t)k.texa.alpha0 << 16) | ((uint32_t)k.texa.black_clear << 24);
                memcpy(&g.cb[23][0], &fl, 4);
                g.cb[13][2] = (float)k.texa.alpha1;
            }
            r->stats.direct_samples++;
            if (g.tex_snap) { r->stats.tex_copies++; if (fbc_on > 0) fbc[fbc_cat]++; }
            if (tgc_on()) { TgtCount &c = tgc_t(*src); c.sampled++; tgc_task().sampled++; if (g.tex_snap) { c.snaps++; tgc_task().snaps++; } }
        }
        dir_why = src ? (reint_tmp >= 0 ? 5 : 0) : why_nd;
        if (!src && reint_tmp >= 0) { r->be->rt_destroy(reint_tmp); reint_tmp = -1; }
    }
    if (!iv && d.tme && g.tex_rt < 0 && !d.indexed && d.tex_lvl0 && d.tbw && d.tpsm == GS_PSMCT32 && !(d.tbp & 31) && !nodirect &&
        !r->cfg.rtt_native) {
        mesh_live_tex(r, d, ct, g);   /* (tgt6, RG_NR_TGT >= 4) */
        if (g.tex_rt >= 0) dir_why = 6;
    }
    if (r->filt_log && d.tme) {
        /* dir: -1 not eligible for direct sampling (mesh, indexed, ...), 0 sampled from the live
         * target, 1 target stale where read, 2 read outside the target, 3 another target overlaps,
         * 4 no target at the texture's base (1-4: decoded from the 1x mirror), 5 sampled from a
         * live target of another format, reinterpreted at the internal resolution (RG_NR_REINT=2) */
        fprintf(r->filt_log, " fb %u dir %d", d.fbp, dir_why);
        if (dir_why >= 0) fprintf(r->filt_log, " read %d,%d-%d,%d", dir_rd.x0, dir_rd.y0, dir_rd.x1, dir_rd.y1);
        fputc('\n', r->filt_log);
    }
    if (g.tex_rt >= 0 && r->scale > 1) {
        /* an upscaled target as the texture: the GS picks (point) or blends
         * (bilinear: the game's half-pixel blur passes) native texels; the
         * shader does that in native texel units and reads each tap's
         * sub-texel at the destination pixel's sub-sample phase, so a 1:1
         * copy keeps the upscaled detail (nr_draw.hlsl PF_NATTAP / PF_SUBPH) */
        uint32_t fl;
        memcpy(&fl, &g.cb[23][0], 4);
        /* bilinear: taps a native texel apart (PF_NATTAP, checkpoint 6; GS weights since
         * checkpoint 9); RG_NR_NATTAP=0: the emulated path's sample_direct (upscaled texels,
         * PF_GSLIN below): better for the composite draw-back on save2 x3 (36.8 vs 33.1 dB),
         * worse on the route's 8,280 cutscene x3 (30.3 / SSIM 0.92 vs 33.5 / 0.958) */
        static int nat = -1;
        /* (default 0 since checkpoint 10: with the composite draw-back native at every scale the
         * upscaled-texel taps win everywhere measured: x3 route 0 failing (8,150 30.76 / 8,280 44.14 dB
         * vs 29.61 / 30.78 FAIL with native taps), save2 close-up x3 38.2 vs 32.2 dB; RG_NR_NATTAP=1:
         * native-texel taps) */
        if (nat < 0) { const char *e = getenv("RG_NR_NATTAP"); nat = e && e[0] == '1'; }
        if (!g.lin || nat || r->no_gslin) fl |= g.lin ? 0x800u : 0x1000u;
        else fl &= ~0x400u;   /* (no PF_SNAP: sample_direct evaluates bilinear coordinates per sub-sample) */
        memcpy(&g.cb[23][0], &fl, 4);
        g.cb[22][1] = (float)r->scale;
    }
    if (iv && r->t6_op == NR_TOP_SHUF) {
        /* (tgt6, RG_NR_TGT >= 4) the channel shuffle as one operation on the CT32 buffer: the sprite reads the
         * buffer's own pixels 1:1 through the snapshot taken for it and writes alpha only; the move itself (alpha
         * bits 2-7 = green bits 2-7) is the read's PF_SHUF16.  No CT16 view, no strips, nothing through the image */
        if (g.tex_rt == ct->id && g.tex_snap && !ct->depth && ct->psm == GS_PSMCT32 && !g.abe && (g.cmask & 7u) == 0) {
            uint32_t fl;
            memcpy(&fl, &g.cb[23][0], 4);
            fl |= 0x8000000u;   /* PF_SHUF16 */
            memcpy(&g.cb[23][0], &fl, 4);
            g_t6.ops_shuf++;
            {
                /* (tgt7) CONTROL ONLY, $RG_NR_TOP_FAULT=1 (tools/shadow/shadowcheck.py --control at RG_NR_TGT >= 4):
                 * the operation reads its buffer stretched by 10 % in U, so a pixel's alpha no longer comes from its
                 * own green.  The old control (RG_NR_UV16=0: the upscaled snap without the 1/16 rounding) cannot arm
                 * here: the strips sampled ON texel boundaries (U = 16 * x), the operation samples texel centres */
                static int tf = -1;
                if (tf < 0) { const char *e = getenv("RG_NR_TOP_FAULT"); tf = e && e[0] == '1'; }
                if (tf) g.cb[12][0] *= 0.9f;
            }
        } else {
            g_t6.ops_shuf_refused++;
        }
    }
    uint32_t fl23;
    memcpy(&fl23, &g.cb[23][0], 4);
    if (iv && d.tme && g.lin && !(fl23 & 0x800u) && !r->no_gslin) {
        /* immediate primitives: the GS's bilinear weights (nr_draw.hlsl PF_GSLIN); the
         * decoded texture is power-of-two sized (repeat = mask), a target is clamped */
        uint32_t fl, cl = (g.clamp_u ? 1u : 0u) | (g.clamp_v ? 2u : 0u);
        if (g.tex_rt >= 0) cl = 3u;
        memcpy(&fl, &g.cb[23][0], 4);
        fl |= 0x4000u;
        memcpy(&g.cb[23][0], &fl, 4);
        memcpy(&g.cb[13][3], &cl, 4);
    }
    if (iv && d.tme && !g.lin && g.cb[22][3] != 0.0f && !(fl23 & 0x1800u)) {
        /* squeezed 2D (gpu_set_im_xfree), point-sampled: sharp-bilinear in X (nr_draw.hlsl
         * PF_SHARPX), so a 0.75x glyph keeps every texel column at any internal res */
        uint32_t fl;
        memcpy(&fl, &g.cb[23][0], 4);
        fl |= 0x8000u;
        if (g.cb[22][3] >= 2.0f) fl |= 0x10000u;   /* scaled in Y too (UI scale): PF_SHARPY */
        memcpy(&g.cb[23][0], &fl, 4);
    }
    if (r->enh.aniso > 1 && d.tme && (g.tex_rt < 0 || dir_why == 6) && g.lin && !keep_gs_filter && nr_tex_ordinary(r, d)) {
        /* ((tgt7) dir_why 6: a mesh reading a live work buffer's copy takes the sampler its decoded texture took:
         * the missing anisotropic taps were the whole x1 difference of RG_NR_TGT_MESHTEX, 64.8 dB on boot:save2) */
        /* graphics.anisotropic: 3D textures the GS (or the texture-filter override) filters
         * bilinearly, from ordinary memory, sampled by the shader's plain Sample path (none of
         * PF_NATTAP / PF_SUBPH / PF_GSLIN / PF_SHARPX, which tap texels themselves): the
         * backend's anisotropic sampler.  Off / Original: the plain samplers, unchanged */
        uint32_t fl;
        memcpy(&fl, &g.cb[23][0], 4);
        if (!(fl & (0x800u | 0x1000u | 0x4000u | 0x8000u))) g.aniso = r->enh.aniso > 16 ? 16 : r->enh.aniso;
    }
    if (r->im_box && iv && d.tme && g.tex_rt >= 0) {
        /* screen effects "enhanced" (gpu_set_im_box, nr_sfx.c): the pass minifies the frame into its
         * reduced work buffer; every internal-resolution texel under the footprint is averaged
         * (PF_BOX) instead of the GS's taps (PF_SNAP / PF_NATTAP / PF_SUBPH / PF_GSLIN off) */
        uint32_t fl;
        memcpy(&fl, &g.cb[23][0], 4);
        fl = (fl & ~(0x400u | 0x800u | 0x1000u | 0x4000u)) | 0x4000000u;
        memcpy(&g.cb[23][0], &fl, 4);
        if (r->im_box == 2 && r->scale > 1) {
            /* (p6left) depth of field "enhanced": the footprint x dof_boxk (the PS2's blur at the
             * internal resolution; nr_draw.hlsl PF_BOX R[22].z / R[13].w: up to 12 x 12 bilinear taps) */
            float f = dof_boxk(r->scale);
            g.cb[22][2] = f;
            g.cb[13][3] = f;
        }
        r->nrs.im_box++;
    }
    /* texture: the level-0 wrap rect, decoded once (key: registers, CLUT
     * content, content of the pages read) */
    if (d.tme && g.tex_rt < 0) {
        int wms = (int)k.smp.wrap_u, wmt = (int)k.smp.wrap_v;
        const GpuRect &tr = g.dec_rect;
        if (wms >= 2 || wmt >= 2) r->nrs.unsupported_state++;   /* region modes: sampled as clamp/repeat */
        Pages rp = pages_of(d.tbp, d.tbw ? d.tbw : 1, d.tpsm, tr.x0, tr.y0, tr.x1, tr.y1);
        for (Rt &t : r->rts)
            if (rt_dirty_in(t, rp) && !(d.hbyte_tex && (t.psm == GS_PSMCT24 || t.psm == GS_PSMZ24)) &&
                !fim_tex_clean(t, d.tbp, d.tbw, d.tpsm, tr, rp) &&   /* (fimage) carved blocks only: the upload's */
                !f2_tex_clean(t, d.tbp, d.tbw, d.tpsm, tr)) {         /* (fimage2 p5) none of its blocks in what t would write */
                WbCause wc(WBC_TEX);
                if (tgc_on()) {   /* (tgt5 census) which texture reads still go through the image */
                    char key[160];
                    snprintf(key, sizeof key, "%s | tex %04X/%u/%02X | target %04X/%u/%02X%s | %s", g_tgc.task ? g_tgc.task : "(none)", d.tbp, d.tbw,
                             d.tpsm, t.bp, t.bw, t.psm, t.parked ? " parked" : "", iv ? "im" : "mesh");
                    g_wbtex[key]++;
                }
                rt_writeback(r, t);
            }
        /* (apicut5) the palette of a sourced texture state: its entries (txpal), not the CLUT cells; the
         * backend's CLUT buffer only when the GPU decodes (below) */
        const TxPal *txpal = NULL;
        const uint16_t *pal_cells = d.indexed ? tx_pal_draw(r, k.tex, k.clut_gen, &txpal) : r->clut_copy;
        if (d.indexed && !txpal && (!r->clut_valid || r->clut_uploaded_gen != k.clut_gen)) {
            GpuClutCB c;
            memset(&c, 0, sizeof c);
            for (int i = 0; i < 256; i++)
                c.c[i >> 2][i & 3] = (uint32_t)r->clut_copy[2 * i] | ((uint32_t)r->clut_copy[2 * i + 1] << 16);
            if (r->clut_own_any) r->be->set_clut_part(c, r->clut_own);
            else r->be->set_clut(c);
            r->clut_uploaded_gen = k.clut_gen;
            r->clut_valid = 1;
        }
        /* content key of the pages read: the content keys of their blocks (the transfers that
         * wrote them, by bytes and geometry; GPU writes unique), cached by the page's stamp */
        uint32_t newest = 2166136261u, tx_smax = 0;
        for (uint32_t pg = 0; pg < 512; pg++) {
            if (!rp.get(pg)) continue;
            const uint32_t pst = tr_page_stamp(pg);   /* (gsm stage C) the registry's stamp and block keys */
            if (pst > tx_smax) tx_smax = pst;
            if (r->page_hash_stamp[pg] != pst || r->page_hash_stamp[pg] == 0) {
                uint32_t h = 2166136261u;
                for (uint32_t b = 0; b < 32; b++) h = mix32(h, tr_key(pg * 32u + b));
                r->page_hash[pg] = h;
                r->page_hash_stamp[pg] = pst;
            }
            newest = (newest ^ r->page_hash[pg] ^ pg) * 16777619u;
        }
        /* the CLUT by content too (generations count changes: A, B, A is
         * three generations) */
        uint64_t cg = 0;
        if (d.indexed && txpal) {
            cg = (uint64_t)txpal->hash | (2ull << 32);   /* (apicut5) the palette's content */
        } else if (d.indexed) {
            if (r->nr_clut_hash_gen != k.clut_gen) {
                uint32_t h = 2166136261u;
                for (int i = 0; i < 512; i++) h = (h ^ r->clut_copy[i]) * 16777619u;
                r->nr_clut_hash = h;
                r->nr_clut_hash_gen = k.clut_gen;
            }
            cg = (uint64_t)r->nr_clut_hash | (1ull << 32);
            if (clut_tex_gpu(r, k)) cg ^= (uint64_t)(uint32_t)(k.clut_gen * 2654435761u);   /* GPU-loaded words */
        }
        g.dec_key[3] = (uint32_t)cg;
        g.dec_key[4] = (uint32_t)(cg >> 32);
        g.dec_key[5] = newest;
        /* (apicut4) the texture by its uploads: keyed by its owners' content instead of its pages' */
        const TxRes *txr = NULL;
        if (tx_on(r)) {
            txr = tx_resolve(r, d.tbp, d.tbw, d.tpsm, (int)(g.dec_key[6] & 15u), (int)(g.dec_key[6] >> 4), tx_smax);
            if (txr->owned == 2 && !tx_rows_proven(iv, niv, g.lin, g.clamp_v, (int)txr->hrows, 1 << (int)(g.dec_key[6] >> 4))) {
                g_tx.n_part_unproven++;   /* (apicut5) owned in its first rows, and the draw may sample below them */
                tx_diag(g_tx.d_gd, g.dec_key[0], g.dec_key[6], 6u);
                txr = NULL;
            } else if (txr->owned) {
                g.dec_key[5] = txr->key_lo; g.dec_key[7] = txr->key_hi | 1u; g_tx.n_keyed++;
                g_tx.n_part_draws += (uint64_t)(txr->owned == 2);
            }
            else txr = NULL;
        }
        memcpy(r->nr_last_key, g.dec_key, sizeof r->nr_last_key);
        if ((r->enh.tex_dump || r->enh.tex_replace) && nr_tex_ordinary(r, d)) {
            /* texture dump / HD replacement (nr_texrep.h, docs/TEXTURES.md): named from the CPU
             * copy of local memory once per content key; a loaded replacement is drawn through the
             * plain sampler path (its own texels, mips: no GS-exact taps, no native-pixel snap) */
            g.rep = nr_texrep_draw(g.dec_key, &k.tex, &k.texa, d.indexed ? pal_cells : NULL,
                                   d.indexed && !txpal ? !clut_tex_gpu(r, k) : !(txpal && txpal->gpu));   /* (funpack2) */
            if (g.rep) {
                uint32_t fl;
                memcpy(&fl, &g.cb[23][0], 4);
                fl &= ~(0x400u | 0x4000u | 0x8000u | 0x10000u);   /* PF_SNAP PF_GSLIN PF_SHARPX PF_SHARPY */
                memcpy(&g.cb[23][0], &fl, 4);
            }
        }
        if (tx_on(r) && !r->be->nr_tex_cached(g.dec_key, g.dec_rect)) {
            /* (apicut4) the texture is made now: from its owners' bytes on the CPU (the backend gets
             * the texels: dec_rgba), else on the GPU from the image, the deferred uploads of its
             * pages written first */
            const uint32_t *px = NULL;
            if (txr && !(d.indexed && !txpal && clut_tex_gpu(r, k)) && !(txpal && txpal->gpu))   /* (funpack2) GPU handle */
                px = tx_decode(r, g, *txr, d, pal_cells);
            if (txpal && !px) tx_pal_upload(r, txpal, k.clut_gen);   /* (apicut5) the GPU decodes */
            if (px) g.dec_rgba = px;
            else {
                g_tx.n_gpu_dec++;
                tx_diag(g_tx.d_gd, g.dec_key[0], g.dec_key[6], !txr ? 5u : txr->nown > 4 ? 3u : (d.indexed && !txpal && clut_tex_gpu(r, k)) ? 4u : 5u);
                if (txr) g_tx.n_gpu_dec_owned++;
            }
        }
    }
    /* screen-effect chains at the internal resolution (gpu_set_im_hires): a work buffer drawn by
     * anything else no longer matches its twin */
    GpuNrDraw g2;
    int twin2 = 0;
    if (!r->twins.empty() && !(iv && r->im_hires))
        for (Twin &t : r->twins)
            if (t.bp == ct->bp && t.bw == ct->bw && t.psm == ct->psm) t.valid = 0;
    if (iv && r->im_hires) twin2 = hires_draw(r, k, d, ct, zt, reint_tmp, g, g2);
    {
        /* (rt5) $RG_NR_SHCOUNT=1 (tools/rt/rt_census.sh): draws into a frame-wide target (512+)
         * that sample a small live render target (narrower than 512: the shadow map's 192-wide
         * buffer, TaskDrawShadowMap_1f70f0), counted per kind over the run; exit lines
         * "native device shadow-map census" (gpu_mem_stats) */
        static int sc = -1;
        if (sc < 0) { const char *e = getenv("RG_NR_SHCOUNT"); sc = e && e[0] == '1'; }
        if (sc && !iv && ct->w < 512) {   /* (mesh draws into a small target: the shadow map's own render, ShadowMapRender_146680) */
            char key[96];
            snprintf(key, sizeof key, "mesh into %dx%d fbp %u", ct->w, ct->h, d.fbp);
            ShCount &c = g_shcount[key];
            if (!c.n) c.first = g_filt_frame;
            c.n++;
            c.last = g_filt_frame;
        }
        if (sc && g.tex_rt >= 0 && ct->w >= 512) {
            const Rt *src = rt_find_id(r, g.tex_rt);
            if (src && src->w < 512) {
                char key[128];
                snprintf(key, sizeof key, "%s src %dx%d fbp %u tbp %u ALPHA %02X abe %d", iv ? "im" : "mesh", src->w, src->h,
                         d.fbp, src->bp, (unsigned)blend_abcd(k.blend), (int)d.abe);
                ShCount &c = g_shcount[key];
                if (!c.n) c.first = g_filt_frame;
                c.n++;
                c.last = g_filt_frame;
            }
        }
        bool drawn;
        if (r->fbx_mode) {
            /* (gfxperf3, RG_NR_FBX) a pass of a same-buffer feedback run: the own-target snapshot
             * taken once per pass (mode 1) or reused (2), the backend draw clipped to the pass's
             * columns; everything else (coherence below) as the GS scissor has it */
            int ok = !twin2 && reint_tmp < 0 && g.tme && g.tex_snap == 1 && g.tex_rt == ct->id &&
                     ct->id == r->fbx_ct && ct->w == r->fbx_w && ct->h == r->fbx_h;
            if (ok && r->fbx_copy && !r->be->rt_copy(r->fbx_scr, r->fbx_crect.x0, r->fbx_crect.y0, ct->id, r->fbx_crect)) ok = 0;
            r->fbx_ok = ok;
            if (!ok && r->fbx_mode == 1 && r->fbx_st[9] == 0) {
                if (reint_tmp >= 0) r->be->rt_destroy(reint_tmp);
                return 1;   /* (the run's first draw: nothing drawn yet, the caller draws the run as before) */
            }
            GpuNrDraw gb = g;
            if (ok) {
                if (r->fbx_mode == 5) { gb.tex_rt = r->fbx_scr; gb.tex_snap = 0; }
                else gb.tex_snap = r->fbx_mode;
                if (r->fbx_sc.x0 > gb.scissor.x0) gb.scissor.x0 = r->fbx_sc.x0;
                if (r->fbx_sc.y0 > gb.scissor.y0) gb.scissor.y0 = r->fbx_sc.y0;
                if (r->fbx_sc.x1 < gb.scissor.x1) gb.scissor.x1 = r->fbx_sc.x1;
                if (r->fbx_sc.y1 < gb.scissor.y1) gb.scissor.y1 = r->fbx_sc.y1;
                if (gb.scissor.x1 < gb.scissor.x0) gb.scissor.x1 = gb.scissor.x0;
                if (gb.scissor.y1 < gb.scissor.y0) gb.scissor.y1 = gb.scissor.y0;
            } else {
                r->fbx_st[8]++;   /* (a later draw of a run not as planned: counted, the identity campaign wants 0) */
            }
            r->fbx_st[9]++;
            drawn = r->be->nr_draw(gb);
        } else {
            if (r->im_focus && iv) {
                /* (ptbugs3) the focus composite: the frame under it at the PS2's resolution, and its
                 * read of the blurred buffer as the PS2's (focus_blur_read) */
                g_focus_lp += (uint64_t)focus_prefilter(r, ct, g);
                focus_blur_read(r, g);
            }
            drawn = r->be->nr_draw(g);
        }
        if (drawn) ct->crov_sticky = g.crov != 0;
        if (drawn && twin2 && !r->be->nr_draw(g2))
            if (Twin *t = twin_find(r, ct->bp, ct->bw, ct->psm)) t->valid = 0;   /* (the twin no longer matches) */
        if (drawn && twin2) {
            /* RG_NR_HIRES_DUMP=FRAME:DIR (investigation): after each twin draw of EE frame FRAME, the
             * twin as DIR/tw_SEQ_fbFBP.pam (RGBA at the internal resolution) */
            static int hd = -2, hn;
            static unsigned hf;
            static char hdir[260];
            if (hd == -2) { const char *e = getenv("RG_NR_HIRES_DUMP"); hd = e && sscanf(e, "%u:%259s", &hf, hdir) == 2 ? 0 : -1; }
            if (hd == 0 && r->im_hframe == hf && hn < 64) {
                const Twin *t = twin_find(r, ct->bp, ct->bw, ct->psm);
                int s = r->scale > 0 ? r->scale : 1;
                if (t) {
                    std::vector<uint32_t> px((size_t)t->w * s * t->h * s);
                    GpuRect fr = { 0, 0, t->w, t->h };
                    if (r->be->rt_read(t->id, fr, px.data()) >= 0) {
                        char fn[400];
                        snprintf(fn, sizeof fn, "%s/tw_%04d_fb%u_a%02x_t%d.pam", hdir, hn, ct->bp, (unsigned)blend_abcd(k.blend), g2.tex_rt);
                        FILE *f = fopen(fn, "wb");
                        if (f) {
                            fprintf(f, "P7\nWIDTH %d\nHEIGHT %d\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n", t->w * s, t->h * s);
                            fwrite(px.data(), 4, px.size(), f);
                            fclose(f);
                        }
                    }
                }
                hn++;
            }
        }
        if (reint_tmp >= 0) r->be->rt_destroy(reint_tmp);
        if (!drawn) { r->nrs.skipped++; return -1; }
    }
    {
        /* RG_NR_RTDUMP=FBP:FRAME:N:DIR (investigation, shadow-bands lane 2026-10-26): after each
         * native draw into FBP from EE frame FRAME on, the whole target at the internal resolution
         * as DIR/rt_FRAME_SEQ_fbFBP_psmP.pam (RGBA, at most N files; tools/shadow/pam2png.py) */
        static int rd = -2, rdn;
        static unsigned rdf, rdfr;
        static char rdd[260];
        if (rd == -2) {
            const char *e = getenv("RG_NR_RTDUMP");
            rd = -1;
            if (e && sscanf(e, "%u:%u:%d:%259s", &rdf, &rdfr, &rdn, rdd) == 4) rd = 0;
        }
        static int rdt = -2;   /* RG_NR_RTDUMP_TBP=T: only draws texturing from TBP T (+ their state on stderr) */
        if (rdt == -2) { const char *e = getenv("RG_NR_RTDUMP_TBP"); rdt = e ? atoi(e) : -1; }
        if (rd >= 0 && rd < rdn && d.fbp == rdf && g_filt_frame >= rdfr && (rdt < 0 || (d.tme && d.tbp == (uint32_t)rdt))) {
            fprintf(stderr, "nr rtdump %d: frame %u FRAME %016llX TEX0 %016llX TEX1 %016llX ALPHA %016llX TEST %016llX tex_rt %d fl %08X nim %u\n",
                    rd, (unsigned)g_filt_frame, (unsigned long long)key_h(&k.color, sizeof k.color), (unsigned long long)key_h(&k.tex, sizeof k.tex),
                    (unsigned long long)key_h(&k.smp, sizeof k.smp), (unsigned long long)key_h(&k.blend, sizeof k.blend), (unsigned long long)key_h(&k.atest, sizeof k.atest), g.tex_rt,
                    *(const uint32_t *)&g.cb[23][0], niv);
            if (r->gs) {
                int amA = 0, amB = 0, nA = 0, nB = 0;
                for (int e = 0; e < 256; e++) {
                    int aA = r->gs->clut[e + 256] >> 8, aB = r->gs->clut[2 * e + 1] >> 8;
                    if (aA > amA) amA = aA;
                    if (aB > amB) amB = aB;
                    nA += aA > 0x80;
                    nB += aB > 0x80;
                }
                fprintf(stderr, "  clut alpha max %02X (%d > 0x80) / interleaved %02X (%d) | var %08X r7 %g %g %g %g r9 %g %g %g %g r21 %g %g %g %g FOGCOL %06llX\n",
                        amA, nA, amB, nB, *(const uint32_t *)&g.cb[22][0], g.cb[7][0], g.cb[7][1], g.cb[7][2], g.cb[7][3],
                        g.cb[9][0], g.cb[9][1], g.cb[9][2], g.cb[9][3], g.cb[21][0], g.cb[21][1], g.cb[21][2], g.cb[21][3],
                        (unsigned long long)key_h(&k.fog, sizeof k.fog));
            }
            for (uint32_t q = 0; iv && q < niv && q < 12; q++)
                fprintf(stderr, "  v%u %.3f %.3f s %.6f t %.6f q %.6f\n", q, iv[q].x, iv[q].y, iv[q].s, iv[q].t, iv[q].q);
            if (rdt >= 0) {
                char fn[400];
                /* (emufinal fix r4) a draw texturing from a target (g.tex_rt): that target as the GPU holds it, at the
                 * internal resolution, as DIR/rt_..._tex.pam (tools/shadow/shadowcheck.py reads it; the local-memory dump
                 * beside it is gone, emurt tex) */
                if (g.tex_rt >= 0) {
                    const Rt *tt = rt_find_id(r, g.tex_rt);
                    int ts = r->scale > 0 ? r->scale : 1;
                    GpuRect tr = { 0, 0, tt ? tt->w : 0, tt ? tt->h : 0 };
                    std::vector<uint32_t> tp((size_t)tr.x1 * ts * tr.y1 * ts);
                    if (tt && !tp.empty() && r->be->rt_read(tt->id, tr, tp.data()) >= 0) {
                        snprintf(fn, sizeof fn, "%s/rt_%05u_%04d_tex.pam", rdd, (unsigned)g_filt_frame, rd);
                        FILE *tf = fopen(fn, "wb");
                        if (tf) {
                            fprintf(tf, "P7\nWIDTH %d\nHEIGHT %d\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n", tr.x1 * ts, tr.y1 * ts);
                            fwrite(tp.data(), 4, tp.size(), tf);
                            fclose(tf);
                        }
                    }
                }
            }
            Rt *t = rt_find_id(r, ct->id);
            GpuRect fr = { 0, 0, t ? t->w : 0, t ? t->h : 0 };
            int s = r->scale > 0 ? r->scale : 1;
            std::vector<uint32_t> px((size_t)fr.x1 * s * fr.y1 * s);
            if (t && !px.empty() && r->be->rt_read(t->id, fr, px.data()) >= 0) {
                char fn[400];
                snprintf(fn, sizeof fn, "%s/rt_%05u_%04d_fb%u_psm%02x.pam", rdd, (unsigned)g_filt_frame, rd, d.fbp, d.fpsm);
                FILE *f = fopen(fn, "wb");
                if (f) {
                    fprintf(f, "P7\nWIDTH %d\nHEIGHT %d\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n", fr.x1 * s, fr.y1 * s);
                    fwrite(px.data(), 4, px.size(), f);
                    fclose(f);
                }
            }
            rd++;
        }
    }
    {
        /* (tgt7) RG_NR_PIXLOG=FBP:X:Y:FILE[:FROM[:TO]] (investigation): after each native draw into FBP (EE frames
         * FROM..TO) the target's pixel (X, Y) in 1x pixels is read back; a line per draw that CHANGED it (draw
         * state, texture target, flags, operation, first vertices) + a count of draws per frame.  The census of
         * the draws covering one pixel: python tools/native/tgt_pixlog.py A.txt B.txt */
        static int pl = -2;
        static unsigned plf, plx, ply, pl0, pl1 = 0xFFFFFFFFu, plseq, plfr = 0xFFFFFFFFu;
        static uint32_t pllast;
        static FILE *plo;
        if (pl == -2) {
            const char *e = getenv("RG_NR_PIXLOG");
            char fn[260];
            pl = -1;
            if (e && sscanf(e, "%u:%u:%u:%259[^:]:%u:%u", &plf, &plx, &ply, fn, &pl0, &pl1) >= 4) {
                if (fn[0] && fn[1] == 0 && strlen(e) > 2) {   /* "C:/..." : a drive letter was cut at its colon */
                    const char *q = strstr(e, fn);
                    char rest[260];
                    unsigned a = 0, b = 0xFFFFFFFFu;
                    if (q && sscanf(q + 2, "%259[^:]:%u:%u", rest, &a, &b) >= 1) { snprintf(fn, sizeof fn, "%c:%s", q[0], rest); pl0 = a; pl1 = b; }
                }
                plo = fopen(fn, "w");
                if (plo) pl = 0;
            }
        }
        if (pl >= 0 && d.fbp == plf && g_filt_frame >= pl0 && g_filt_frame <= pl1) {
            Rt *t = rt_find_id(r, ct->id);
            int s = r->scale > 0 ? r->scale : 1;
            if (plfr != (unsigned)g_filt_frame) { plfr = (unsigned)g_filt_frame; plseq = 0; }
            if (t && (int)plx < t->w && (int)ply < t->h) {
                GpuRect fr = { (int)plx, (int)ply, (int)plx + 1, (int)ply + 1 };
                std::vector<uint32_t> px((size_t)s * s);
                static int plall = -1;   /* RG_NR_PIXLOG_ALL=1: every draw into FBP, changed or not */
                if (plall < 0) { const char *e = getenv("RG_NR_PIXLOG_ALL"); plall = e && e[0] == '1'; }
                if (r->be->rt_read(t->id, fr, px.data()) >= 0 && (px[0] != pllast || plall)) {
                    fprintf(plo, "frame %u seq %u px %08X <- %08X psm %02X FRAME %016llX TEX0 %016llX TEX1 %016llX ALPHA %016llX TEST %016llX TEXA %016llX CLAMP %016llX tex_rt %d snap %d fl %08X op %d lin %d aniso %d cl %d%d nim %u",
                            (unsigned)g_filt_frame, plseq, px[0], pllast, d.fpsm, (unsigned long long)key_h(&k.color, sizeof k.color), (unsigned long long)key_h(&k.tex, sizeof k.tex),
                            (unsigned long long)key_h(&k.smp, sizeof k.smp), (unsigned long long)key_h(&k.blend, sizeof k.blend), (unsigned long long)key_h(&k.atest, sizeof k.atest), (unsigned long long)key_h(&k.texa, sizeof k.texa), (unsigned long long)key_h(&k.smp, sizeof k.smp),
                            g.tex_rt, g.tex_snap, *(const uint32_t *)&g.cb[23][0], r->t6_op, g.lin, g.aniso, g.clamp_u, g.clamp_v, niv);
                    for (uint32_t q = 0; iv && q < niv && q < 6; q++) fprintf(plo, " | %.3f %.3f s %.5f t %.5f q %.5f", iv[q].x, iv[q].y, iv[q].s, iv[q].t, iv[q].q);
                    fputc('\n', plo);
                    fflush(plo);
                    pllast = px[0];
                }
            }
            plseq++;
        }
    }
    if (iv) { r->nrs.im_draws++; r->nrs.im_prims += niv / 3; } else r->nrs.draws++;
    if (r->trace)
        fprintf(r->trace, "N %llu mesh %u f %u/%u %02x z %u %02x zf %d zw %d tex %u/%u %02x sc %d,%d-%d,%d rt %d/%d h %d cw %x abe %d\n",
                (unsigned long long)r->nrs.draws, nd->mesh.id, d.fbp, d.fbw, d.fpsm, zt ? d.zbp : 0u, d.zpsm,
                (int)g.zfunc, g.zwrite, d.tme ? d.tbp : 0u, d.tbw, d.tpsm, g.scissor.x0, g.scissor.y0, g.scissor.x1,
                g.scissor.y1, g.color_rt, g.depth_rt, ct->h, g.cmask, g.abe);
    r->nrs.tris += iv ? niv / 3 : nd->mesh.nidx / 3;
    r->stats.batches++;
    /* coherence: the scissor rect is what the draw can have written (or the
     * scene side's screen box of the mesh, when it gives one) */
    GpuRect wb = g.scissor;
    if (nd->has_box) {
        const nr_offset xy = nr_draw_cur()->c[d.ctx].offset;
        float ofx = (float)xy.x / 16.0f, ofy = (float)xy.y / 16.0f;
        float fx0 = nd->box[0] - ofx, fy0 = nd->box[1] - ofy, fx1 = nd->box[2] - ofx, fy1 = nd->box[3] - ofy;
        if (fx0 > -1e6f && fy0 > -1e6f && fx1 < 1e6f && fy1 < 1e6f) {
            int bx0 = (int)floorf(fx0) - 1, by0 = (int)floorf(fy0) - 1;
            int bx1 = (int)ceilf(fx1) + 2, by1 = (int)ceilf(fy1) + 2;
            if (bx0 > wb.x0) wb.x0 = bx0;
            if (by0 > wb.y0) wb.y0 = by0;
            if (bx1 < wb.x1) wb.x1 = bx1;
            if (by1 < wb.y1) wb.y1 = by1;
            r->nrs.boxed++;
        }
    }
    GpuRect wc = wb;   /* (cut10) the colour target's: with loads on touch, the immediate vertices' box too */
    if (c10_lazy() && iv && niv) c10_vbox(gs, d, nd, iv, niv, wc);
    if (wb.x1 > wb.x0 && wb.y1 > wb.y0) {
        if (g.cmask) {
          if (wc.x1 > wc.x0 && wc.y1 > wc.y0) {   /* (cut10: an empty vertex box draws nothing into the target) */
            ct->seq = ++g_t3.seq;   /* (tgt5) */
            if (ct->has_dirty) rect_union(ct->dirty, wc);
            else { ct->dirty = wc; ct->has_dirty = 1; ct->dirty_pages.clear(); }
            ct->dirty_pages.add(pages_of(ct->bp, ct->bw, ct->psm, wc.x0, wc.y0, wc.x1, wc.y1));
            if (ct->fim_nclean) fim_uncarve(*ct, pages_of(ct->bp, ct->bw, ct->psm, wc.x0, wc.y0, wc.x1, wc.y1));   /* (fimage) */
            {
                /* (tgt5) the pages this draw touched are newer than what the other buffers owning them hold */
                const Pages q = pages_of(ct->bp, ct->bw, ct->psm, wc.x0, wc.y0, wc.x1, wc.y1);
                for (Rt &x : r->rts)
                    if (&x != ct && !x.depth && !(x.bp == ct->bp && x.bw == ct->bw) && x.pages.overlaps(q)) {
                        x.stale = 1;
                        x.stale_pages.add(q);
                        g_t3.flow_marks++;
                    }
            }
          }
            r->drawn.add(pages_of(ct->bp, ct->bw, ct->psm, wb.x0, wb.y0, wb.x1, wb.y1));
        }
        if (zt && g.zwrite) {
            zt->seq = ++g_t3.seq;   /* (tgt5) */
            if (zt->has_dirty) rect_union(zt->dirty, wb);
            else { zt->dirty = wb; zt->has_dirty = 1; zt->dirty_pages.clear(); }
            zt->dirty_pages.add(pages_of(zt->bp, zt->bw, zt->psm, wb.x0, wb.y0, wb.x1, wb.y1));
            r->drawn.add(pages_of(zt->bp, zt->bw, zt->psm, wb.x0, wb.y0, wb.x1, wb.y1));
        }
    }
    if (zt && ct->pages.overlaps(zt->pages) && r->cfg.fault != 10) {
        { WbCause wc(WBC_SHARED); rt_writeback(r, *ct); rt_writeback(r, *zt); }
        ct->stale = 1;
        zt->stale = 1;
        ct->stale_pages.all();
        zt->stale_pages.all();
        r->stats.shared_rt_batches++;
    }
    if (!r->no_early) {
        Pages wpg;
        wpg.clear();
        if (wb.x1 > wb.x0 && wb.y1 > wb.y0) {
            if (g.cmask) wpg.add(pages_of(ct->bp, ct->bw, ct->psm, wb.x0, wb.y0, wb.x1, wb.y1));
            if (zt && g.zwrite) wpg.add(pages_of(zt->bp, zt->bw, zt->psm, wb.x0, wb.y0, wb.x1, wb.y1));
        }
        if (!r->fbx_mode) hot_after_batch(r, wpg);
        else if (r->fbx_gfirst && r->fbx_g >= 0 && r->fbx_g < (int)r->fbx_hot.size()) {
            r->fbx_hot[(size_t)r->fbx_g] = wpg;   /* (RG_NR_FBX: replayed per group after the passes) */
            r->fbx_hot_have[(size_t)r->fbx_g] = 1;
        }
    }
    if (!r->fbx_mode || r->fbx_gfirst) r->kick_px += (double)(wb.x1 - wb.x0) * (double)(wb.y1 - wb.y0) * 0.25;
    if (r->kick_at > 0.0 && r->kick_px >= r->kick_at) {
        double t0 = now_us();
        r->be->kick();
        r->stats.kick_us += (uint64_t)(now_us() - t0);
        r->stats.kicks++;
        r->kick_px = 0.0;
    }
    return 0;
}


void gpu_nr_mesh_prewarm(gpu_renderer *r, const gpu_nr_mesh *m)
{
    if (r && m) r->be->nr_mesh_prewarm(*m);
}

/* (cut3d4) */
void gpu_nr_mesh_release(gpu_renderer *r, uint32_t id)
{
    if (r) r->be->nr_mesh_release(id);
}
void gpu_nr_mesh_gpu_bytes(const gpu_renderer *r, uint64_t out[3])
{
    out[0] = r ? r->be->n_nr_mesh_live : 0;
    out[1] = r ? r->be->n_nr_mesh_live_bytes : 0;
    out[2] = r ? r->be->n_nr_mesh_rel : 0;
}

int gpu_nr_submit(gpu_renderer *r, const gpu_nr_draw *nd)
{
    gpu_gs *gs = r->gs;
    if (!gs) return -1;
    g_tgc.task = "(mesh)";   /* (tgt4 census) */
    r->tgt_ov = 0;
    memset(r->nr_last_key, 0, sizeof r->nr_last_key);
    Key k;
    Derived d;
    make_key(r, gs, nr_draw_cur(), &k);
    derive(r, gs, k, &d);
    if (d.skip || d.alias) {
        if (d.alias) r->nrs.unsupported_state++;
        r->nrs.skipped++;
        return 1;
    }
    if (nr_census_on < 0) { const char *e = getenv("RG_NR_CENSUS"); nr_census_on = e && e[0] == '1'; }
    if (nr_census_on) nr_census_add(k, d, 0, 0, (int)(nd->mesh.nidx / 3), 0, 0, -1, (uint32_t)g_filt_frame);
    return nr_draw_resolved(r, k, d, nd, NULL, 0, 0, NULL);
}

/* Immediate primitives (gpu.h gpu_nr_im_submit, docs/NATIVE-RENDER.md "Immediate
 * packets"): the state in force must be one the native pipeline draws as the GS
 * would (within the level-4 tolerances); everything else is left to the GS
 * draw path by returning -1 before anything is drawn. */
enum { NRV_IM_BIT = 2048 };   /* nr_draw.hlsl NRV_IM */
/* (apicut3, nr_im.c "batches across records") 1: under the state in force, immediate batches drawn one after the other
 * and the same primitives drawn as one batch give the same picture as far as the state decides: nothing is skipped
 * and the texture cannot be memory the draw writes (feedback: those draws are split by what their primitives cover).
 * The per-draw decisions made from the vertices (alpha classes) are the caller's. */
extern "C" int gpu_nr_im_mergeable(gpu_renderer *r)
{
    gpu_gs *gs = r->gs;
    if (!gs) return 0;
    Key k;
    Derived d;
    make_key(r, gs, nr_draw_cur(), &k);
    derive(r, gs, k, &d);
    if (d.skip || (d.tme && d.feedback)) return 0;   /* (feedback: the texture pages meet the pages the draw writes) */
    /* what gpu_nr_im_submit_swap decides per draw from the vertices (both pipelines: only with ABE and C = As):
     * bit 1 a vertex alpha above 0x80, bit 2 a vertex alpha of at least 0x80 (a texture the GPU drew, with TCC) */
    int m = 1;
    if (d.abe && (uint32_t)k.blend.c == 0) {
        m |= 2;
        if (d.tme && (uint32_t)k.smp.use_alpha && d.tex_pages.overlaps(r->drawn)) m |= 4;
    }
    return m;
}
int gpu_nr_im_submit(gpu_renderer *r, const gs_vertex *v, int nprim, int type)
{
    return gpu_nr_im_submit_swap(r, v, nprim, type, NULL);
}
/* (tgt4, RG_NR_TGT >= 2: the first explicit target operation) rows > 0: this batch of sprites overwrites every pixel
 * of its colour target's rows [0, rows) whatever they held -- no blend, test, mask or depth, the texture is not
 * the target's own memory, the scissor is the whole target and the sprites' coverage (the GS rule: pixels p with
 * ceil(lo) <= p < ceil(hi)) tiles it without a gap.  A target created for such a batch is not loaded (rt_bind). */
static int tgt_overwrite(gpu_renderer *r, const gpu_gs *gs, const Key &k, const Derived &d, const gs_vertex *v, int nprim, int type)
{
    if (type != GS_PRIM_SPRITE || nprim > 64) return 0;
    if (d.abe || d.date || d.fbmsk || d.fpsm != GS_PSMCT32 || d.need_depth || d.alias || (d.ate && d.atst != 1) ||
        (d.zte && d.ztst != 1) || (k.scanmask) || (d.tme && d.feedback))
        return 0;
    const int w = (int)(d.fbw ? d.fbw : 1) * 64, ph = page_h(d.fpsm);
    if (d.scx0 > 0 || d.scy0 > 0 || d.scx1 < w || d.scy1 <= 0 || d.scy1 % ph) return 0;
    for (const Rt &t : r->rts)   /* (only a target that does not exist yet is created, and loaded) */
        if (!t.depth && t.bp == d.fbp && t.bw == (uint32_t)(w / 64) && t.psm == d.fpsm && !t.stale) return 0;
    const nr_offset fxy = nr_draw_cur()->c[d.ctx].offset;
    const int ofx = (int)fxy.x, ofy = (int)fxy.y;
    auto ceil16 = [](int a) { return (a + 15) >> 4; };   /* (12.4 -> the first pixel at or after it; floor division) */
    int iv[64][2], ni = 0;
    for (int i = 0; i < nprim; i++) {
        const gs_vertex &a = v[i * 3], &b = v[i * 3 + 1];
        const int xa = (int)a.x - ofx, xb = (int)b.x - ofx, ya = (int)a.y - ofy, yb = (int)b.y - ofy;
        const int x0 = ceil16(std::min(xa, xb)), x1 = ceil16(std::max(xa, xb));
        const int y0 = ceil16(std::min(ya, yb)), y1 = ceil16(std::max(ya, yb));
        if (y0 > 0 || y1 < d.scy1) continue;   /* (not all rows: it adds nothing to the proof) */
        iv[ni][0] = x0; iv[ni][1] = x1; ni++;
    }
    int reach = 0;   /* columns [0, reach) covered */
    for (int pass = 0; pass < ni && reach < w; pass++) {
        int grew = 0;
        for (int i = 0; i < ni; i++)
            if (iv[i][0] <= reach && iv[i][1] > reach) { reach = iv[i][1]; grew = 1; }
        if (!grew) break;
    }
    if (reach < w) return 0;
    r->tgt_ov_seen++;
    return d.scy1;
}

int gpu_nr_im_submit_swap(gpu_renderer *r, const gs_vertex *v, int nprim, int type, const uint8_t *swap)
{
    gpu_gs *gs = r->gs;
    if (!gs || nprim <= 0 || (type != GS_PRIM_TRIANGLE && type != GS_PRIM_SPRITE && type != GS_PRIM_LINE && type != GS_PRIM_POINT))
        return -1;
    Key k;
    Derived d;
    const nr_draw_state *ds_ = nr_draw_cur();   /* (the typed state, read once per submission) */
    make_key(r, gs, ds_, &k);
    derive(r, gs, k, &d);
    if (d.skip) { r->nrs.im_skipped++; return 1; }
    r->tgt_nid = t3_resolve(d.nid, d.fbp, d.fbw ? d.fbw : 1, d.fpsm, 0);   /* (tgt5) */
    r->t6_op = (int)k.texa.target_op;   /* (tgt6) the operation the game's effect code named (nr_target.h) */
    r->tgt_ov = tgt_overwrite(r, gs, k, d, v, nprim, type);
    int C = (int)k.blend.c;
    /* reading the buffer drawn into (glare / streak accumulation passes): each
     * primitive reads memory as it was when it started (docs/GPU.md
     * "Checkpoint 4"), so primitives that read what an earlier one of the
     * batch drew start a new draw; only when texels and pixels share one
     * coordinate space (same base, width and a 32/24-bit format) */
    int same_buf = d.tme && d.tbp == d.fbp && d.tbw == d.fbw &&
                   (((d.tpsm == GS_PSMCT32 || d.tpsm == GS_PSMCT24) && (d.fpsm == GS_PSMCT32 || d.fpsm == GS_PSMCT24)) ||
                    (d.tpsm == d.fpsm && psm_is16(d.fpsm) && r->rov)) && !d.zb_feedback;
    int why = psm_is16(d.fpsm) ? 0 : d.date ? 1 : d.merge ? 2 : (d.ate && d.afail != 0) ? 3 : (d.abe && C == 1) ? 4
            : (!k.colclamp || k.pabe || k.scanmask) ? 5 : d.alias ? 6 : -1;
    const int why0 = why;   /* (the census: before the ordered view takes it) */
    int crov = 0;
    /* graphics.pipeline = direct: no ordered view (states in $RG_NR_DIRECT_KEEP stay exact) */
    const int direct = nr_direct(r);
    const int dset = (psm_is16(d.fpsm) ? 1 : 0) | (d.date ? 2 : 0) | (d.merge ? 4 : 0) | ((d.ate && d.afail != 0) ? 8 : 0) |
                     ((d.abe && C == 1) ? 16 : 0) | ((!k.colclamp || k.pabe || k.scanmask) ? 32 : 0);
    const int dno = direct && !(dset & r->direct_keep);   /* this state is drawn directly */
    r->im_amax = 0;
    if (dno && d.abe && C == 0) {
        /* (the exact mode's rule below: a vertex alpha above 0x80, or a texture the GPU drew with TCC) */
        int nv = type == GS_PRIM_TRIANGLE ? 3 : type == GS_PRIM_POINT ? 1 : 2;
        const int tx = d.tme && (uint32_t)k.smp.use_alpha && d.tex_pages.overlaps(r->drawn), tfx = (int)k.smp.fn;
        for (int i = 0; i < nprim && !r->im_amax; i++)
            for (int j = 0; j < nv; j++)
                if ((r->direct_hi >= 1 && v[i * 3 + j].a > 0x80) || (r->direct_hi >= 2 && tx && (tfx != 0 || v[i * 3 + j].a >= 0x80))) { r->im_amax = 1; break; }
    }
    /* (direct, factor above 1: the passes run over the whole batch, so primitives of one batch that overlap see each
     * other's passes out of order -- e.g. the Revelation flash's sword badge comes out paler.  Routing or splitting
     * such batches was measured 2026-11-23: these batches overlap nearly everywhere (text, HUD: ~1 run a primitive),
     * and the ordered view cost Direct 10-14 % (Linux perfab), so they stay in the passes.) */
    if (why < 0 && d.abe && C == 0 && r->rov && (!d.need_depth || r->zrov) && !r->no_asat && !(dno && !(r->direct_keep & 64))) {
        /* blend factor As above 0x80 (vertex alpha 0xFF: the main menu's caption font, the card
         * screens' text): the GS multiplies by As / 128 > 1 ((Cs - Cd) * 255 >> 7 + Cd, brighter
         * than Cs); the dual-source factor saturates at 1.  The ordered-view back end computes it
         * as the GS does.  (Texel alpha above 0x80 is not looked at.)  RG_NR_ASAT=0: off */
        int nv = type == GS_PRIM_TRIANGLE ? 3 : type == GS_PRIM_POINT ? 1 : 2;
        for (int i = 0; i < nprim && !crov; i++)
            for (int j = 0; j < nv; j++)
                if (v[i * 3 + j].a > 0x80) { crov = 1; break; }
        if (!crov && d.tme && (uint32_t)k.smp.use_alpha && d.tex_pages.overlaps(r->drawn)) {
            /* texel alpha above 0x80 (TCC): a texture the GPU drew (a frame copy: the ch09 glow
             * pass Cs * As >> 7 doubles where the copy's alpha is 0xFF) can hold any alpha; the
             * vertex alpha scales it by Av / 128 (TFX modulate) */
            int tfx = (int)k.smp.fn;
            for (int i = 0; i < nprim && !crov; i++)
                for (int j = 0; j < nv; j++)
                    if (tfx != 0 || v[i * 3 + j].a >= 0x80) { crov = 1; break; }
            if (crov) r->im_asat_tex_prims += (uint64_t)nprim;
        }
        if (crov) r->im_asat_prims += (uint64_t)nprim;
    }
    if (why >= 0 && why <= 5 && dno) {
        /* (direct: the conventional pipeline's nearest form, nr_draw_resolved direct_fill) */
        r->im_direct_prims[why] += (uint64_t)nprim;
        why = -1;
    } else
    if (why >= 0 && why <= 5 && r->rov && (!d.need_depth || r->zrov) && !(k.scanmask) == !(k.scanmask & 2)) {
        /* states of the pixel back end the output merger cannot express: the GS back end in
         * the shader, through the colour target's ordered view (nr_draw.hlsl NR_CROV) */
        crov = 1;
        why = -1;
    }
    const int crov_ok = crov || (why < 0 && !dno && r->rov && (!d.need_depth || r->zrov));   /* (RG_NR_STICKY) */
    /* direct: a run of strips reading the buffer they draw into (shimmer / heat-haze columns) reads one
     * snapshot taken before the run, not one per strip (the chain along the row is not reproduced) */
    const int dnosplit = dno && type == GS_PRIM_SPRITE && !(r->direct_keep & 128);
    if (nr_census_on < 0) { const char *e = getenv("RG_NR_CENSUS"); nr_census_on = e && e[0] == '1'; }
    if (nr_census_on) {
        int nv = type == GS_PRIM_TRIANGLE ? 3 : type == GS_PRIM_POINT ? 1 : 2, amax = 0;
        for (int i = 0; i < nprim && !amax; i++)
            for (int j = 0; j < nv; j++)
                if (v[i * 3 + j].a > 0x80) { amax = 1; break; }
        nr_census_add(k, d, 1, type, nprim, amax, crov, why0, (uint32_t)g_filt_frame);
    }
    int fbk = d.feedback && !same_buf;
    if (fbc_on < 0) { const char *e = getenv("RG_NR_FBCENSUS"); fbc_on = e ? atoi(e) : 0; }
    if (why < 0 && d.tme && fbk && !r->no_fbrect) {
        /* the state can sample memory it draws into (page level, whole texture vs the frame
         * over the scissor): with the texels these primitives read and the pixels they cover
         * it often cannot (an effect pass reading the frame's first rows, drawing into the
         * buffer after it); then no primitive reads what another draws */
        const nr_offset fxy = ds_->c[d.ctx].offset;
        const float fox = (float)fxy.x / 16.0f, foy = (float)fxy.y / 16.0f;
        float tw_ = (float)(1 << std::min(10, (int)key_tw(k))), th_ = (float)(1 << std::min(10, (int)key_th(k)));
        float u0 = 1e30f, v0 = 1e30f, u1 = -1e30f, v1 = -1e30f, x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
        int nv = type == GS_PRIM_TRIANGLE ? 3 : type == GS_PRIM_POINT ? 1 : 2;
        for (int i = 0; i < nprim; i++)
            for (int j = 0; j < nv; j++) {
                const gs_vertex &c = v[i * 3 + j];
                float U, V;
                if (d.fst) { U = (float)c.u / 16.0f; V = (float)c.v / 16.0f; }
                else { float iq = c.q != 0.0f ? 1.0f / c.q : 0.0f; U = c.s * iq * tw_; V = c.t * iq * th_; }
                float X = (float)c.x / 16.0f - fox, Y = (float)c.y / 16.0f - foy;
                u0 = std::min(u0, U); u1 = std::max(u1, U); v0 = std::min(v0, V); v1 = std::max(v1, V);
                x0 = std::min(x0, X); x1 = std::max(x1, X); y0 = std::min(y0, Y); y1 = std::max(y1, Y);
            }
        if (u0 > -1e6f && u1 < 1e6f && v0 > -1e6f && v1 < 1e6f) {
            /* (texels [floor(u0), ceil(u1)): a bilinear tap past the last coordinate has weight 0
             * at a 1:1 mapping, which is what these passes use) */
            static int mg = -1;
            if (mg < 0) { const char *e = getenv("RG_NR_FBMARGIN"); mg = e ? atoi(e) : 1; }
            /* (direct: a point-sampled texture reads no tap past its coordinates: the frame copies in 16-pixel
             * column strips are one draw, not one per strip) */
            const int mmin1 = (int)k.smp.min;
            const int mg1 = dno && !(uint32_t)k.smp.mag && mmin1 != 1 && mmin1 != 4 && mmin1 != 5 ? 0 : mg;
            int ra = std::max(0, (int)floorf(u0) - mg1), rb = std::max(0, (int)floorf(v0) - mg1);
            int rc_ = std::min((int)tw_, (int)ceilf(u1) + mg1), rd_ = std::min((int)th_, (int)ceilf(v1) + mg1);
            int wa = std::max(d.scx0, (int)floorf(x0) - 1), wb = std::max(d.scy0, (int)floorf(y0) - 1);
            int wc = std::min(d.scx1, (int)ceilf(x1) + 2), wd = std::min(d.scy1, (int)ceilf(y1) + 2);
            Pages rp = pages_of(d.tbp, d.tbw ? d.tbw : 1, d.tpsm, ra, rb, rc_, rd_), wp;
            wp.clear();
            uint32_t fw = d.fbw ? d.fbw : 1;
            if (d.fb_feedback) wp.add(pages_of(d.fbp, fw, d.fpsm, wa, wb, wc, wd));
            if (d.zb_feedback) wp.add(pages_of(d.zbp, fw, d.zpsm, wa, wb, wc, wd));
            if (!rp.overlaps(wp)) fbk = 0;
        }
    }
    if (why < 0 && d.tme) {
        int wms = (int)k.smp.wrap_u, wmt = (int)k.smp.wrap_v;
        why = fbk ? 7 : !d.tex_lvl0 ? 8 : (wms >= 2 || wmt >= 2) ? 9 : (d.tpsm & 0x30) == 0x30 ? 10 : -1;
    }
    if (why == 7 && nprim > 1) {
        /* texture feedback the texel / pixel rectangles cannot rule out: one primitive at a
         * time, each decoded after the previous one's pixels reached the mirror (what the GS
         * does: a primitive reads memory as it was when it started) */
        int rc = 1;
        r->im_fb_split += (uint64_t)nprim;
        const int cat0 = fbc_cat;
        fbc_cat = 1;
        for (int i = 0; i < nprim; i++) {
            int c = gpu_nr_im_submit_swap(r, v + 3 * i, 1, type, swap ? swap + i : NULL);
            if (c == 0) rc = 0;
            else if (c < 0 && rc != 0) rc = -1;
        }
        fbc_cat = cat0;
        return rc;
    }
    if (why >= 0) {
        /* (the oracle twin draws these through its GS draw path; natively they are drawn with the
         * nearest native state: no ordered view -> output merger, level 0 of mipmaps, region
         * clamps as clamp, frame-Z alias as two targets; counted) */
        r->im_approx[why] += (uint64_t)nprim;
        if (r->fb_census) r->fbc[std::make_tuple(why, key_h(&k.color, sizeof k.color), d.tme ? key_h(&k.tex, sizeof k.tex) : 0ull)] += (uint64_t)nprim;
        static int fbl = -1, fbn;
        if (fbl < 0) { const char *e = getenv("RG_NR_IMFB_LOG"); fbl = e ? atoi(e) : 0; }
        if (fbn < fbl) {
            fbn++;
            fprintf(stderr, "nr im approximated %d: why %d type %d n %d FRAME %016llX ZBUF %016llX TEST %016llX ALPHA %016llX "
                            "TEX0 %016llX TEX1 %016llX CLAMP %016llX attr %03llX v0 %u,%u v1 %u,%u uv %u,%u-%u,%u\n",
                    fbn, why, type, nprim, (unsigned long long)key_h(&k.color, sizeof k.color), (unsigned long long)key_h(&k.depth, sizeof k.depth), (unsigned long long)key_h(&k.atest, sizeof k.atest),
                    (unsigned long long)key_h(&k.blend, sizeof k.blend), (unsigned long long)key_h(&k.tex, sizeof k.tex), (unsigned long long)key_h(&k.smp, sizeof k.smp),
                    (unsigned long long)key_h(&k.smp, sizeof k.smp), (unsigned long long)key_h(&k.attr, sizeof k.attr), v[0].x, v[0].y, v[1].x, v[1].y, v[0].u, v[0].v,
                    v[1].u, v[1].v);
        }
    }
    /* vertices: a triangle list in GS primitive coordinates (pixels) */
    static std::vector<GpuImVtx> iv;
    iv.resize((size_t)nprim * 6);
    int tw0 = 0, th0 = 0;
    float tw = 1.0f, th = 1.0f;
    if (d.tme) {
        tw0 = (int)key_tw(k); th0 = (int)key_th(k);
        if (tw0 > 10) tw0 = 10;
        if (th0 > 10) th0 = 10;
        tw = (float)(1 << tw0);
        th = (float)(1 << th0);
    }
    const float ku = 1.0f / (16.0f * tw), kv = 1.0f / (16.0f * th);
    /* point sampling: the GS computes texel coordinates in fixed point, so 1:1
     * mappings land exactly on texel boundaries, where float interpolation may
     * fall either side; a 1/512 texel bias picks the GS's texel */
    float eu = 0.0f, ev = 0.0f;
    if (d.tme) {
        int mmag = (int)k.smp.mag;
        int ovr = type != GS_PRIM_SPRITE && nr_tex_ordinary(r, d);   /* (as nr_draw_resolved decides) */
        bool lin = mmag || (ovr && r->enh.tex_filter == GPU_TEXF_BILINEAR);
        if (ovr && r->enh.tex_filter == GPU_TEXF_NEAREST) lin = false;
        if (!lin) { eu = 1.0f / (512.0f * tw); ev = 1.0f / (512.0f * th); }
    }
    const nr_offset xy = ds_->c[d.ctx].offset;
    const float ofx = (float)xy.x / 16.0f, ofy = (float)xy.y / 16.0f;
    float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;     /* the run's box (coherence) */
    float px0, py0, px1, py1, tu0, tv0, tu1, tv1;               /* one primitive's box, texels read */
    auto put = [&](GpuImVtx &o, const gs_vertex &c, float px, float py, const gs_vertex &tc) {
        o.x = px;
        o.y = py;
        o.z = c.z;
        o.rgba = (uint32_t)c.r | ((uint32_t)c.g << 8) | ((uint32_t)c.b << 16) | ((uint32_t)c.a << 24);
        float U, V;
        if (d.fst) {
            o.s = (float)tc.u * ku + eu; o.t = (float)tc.v * kv + ev; o.q = 1.0f;
            U = (float)tc.u / 16.0f; V = (float)tc.v / 16.0f;
        } else {
            o.s = tc.s + eu * tc.q; o.t = tc.t + ev * tc.q; o.q = tc.q;
            float iq = tc.q != 0.0f ? 1.0f / tc.q : 0.0f;
            U = tc.s * iq * tw; V = tc.t * iq * th;
        }
        o.fog = c.f;
        if (px < px0) px0 = px;
        if (px > px1) px1 = px;
        if (py < py0) py0 = py;
        if (py > py1) py1 = py;
        if (U < tu0) tu0 = U;
        if (U > tu1) tu1 = U;
        if (V < tv0) tv0 = V;
        if (V > tv1) tv1 = V;
    };
    gpu_nr_draw nd;
    memset(&nd, 0, sizeof nd);
    uint32_t var = NRV_IM_BIT;
    memcpy(&nd.cb[22][0], &var, 4);
    /* PF_SNAP: Y only (1); 2: neither (scaled in Y by the UI scale) */
    nd.cb[22][3] = r->im_xfree && type == GS_PRIM_SPRITE ? (r->im_xfree & 2 ? 2.0f : 1.0f) : 0.0f;
    nd.cb[12][0] = nd.cb[12][1] = 1.0f;   /* texture coordinate scale (direct target sampling) */
    nd.has_box = 1;
    memset(r->nr_last_key, 0, sizeof r->nr_last_key);
    uint32_t n = 0, nstart = 0;
    GpuRect rd = { 1 << 30, 1 << 30, -(1 << 30), -(1 << 30) };   /* texels the run reads */
    GpuRect wr = { 0, 0, 0, 0 };                                 /* pixels the run writes (same_buf) */
    int have_wr = 0, rc = 1, drawn = 0;
    static std::vector<uint32_t> runs;   /* (end vertex, swap) of the pending draw's runs */
    runs.clear();
    auto submit = [&]() -> int {
        if (n == nstart) return 1;
        if (swap) {
            for (size_t q = 0; q < runs.size(); q += 2) runs[q] -= nstart;
            r->im_runs = runs.data();
            r->im_nruns = (int)(runs.size() / 2);
        }
        nd.box[0] = x0; nd.box[1] = y0; nd.box[2] = x1; nd.box[3] = y1;
        GpuRect rr = rd;
        if (rr.x0 < 0) rr.x0 = 0;
        if (rr.y0 < 0) rr.y0 = 0;
        if (rr.x1 <= rr.x0) rr.x1 = rr.x0 + 1;
        if (rr.y1 <= rr.y0) rr.y1 = rr.y0 + 1;
        r->im_crov = crov;
        r->im_crov_ok = crov_ok;
        const int cat1 = fbc_cat;
        if (same_buf && fbc_cat == 2) fbc_cat = 0;
        int c = nr_draw_resolved(r, k, d, &nd, iv.data() + nstart, n - nstart, type == GS_PRIM_SPRITE, d.tme ? &rr : NULL);
        r->im_crov = 0;
        fbc_cat = cat1;
        if (c == 0 && crov) r->im_crov_prims += (n - nstart) / 3;
        r->im_runs = NULL;
        r->im_nruns = 0;
        runs.clear();
        nstart = n;
        x0 = y0 = 1e30f; x1 = y1 = -1e30f;
        rd.x0 = rd.y0 = 1 << 30; rd.x1 = rd.y1 = -(1 << 30);
        have_wr = 0;
        return c;
    };
    /* one primitive's vertices at iv[n..] (n advanced) and its boxes px* / tu* (false: nothing to draw) */
    auto emit = [&](int i) -> bool {
        const gs_vertex *pv = &v[i * 3];
        px0 = py0 = tu0 = tv0 = 1e30f;
        px1 = py1 = tu1 = tv1 = -1e30f;
        if (type == GS_PRIM_TRIANGLE) {
            for (int j = 0; j < 3; j++)
                put(iv[n++], pv[j], (float)pv[j].x / 16.0f, (float)pv[j].y / 16.0f, pv[j]);
        } else if (type == GS_PRIM_POINT) {
            /* a point: the pixel whose centre is nearest, as a one-pixel quad */
            const gs_vertex &a = pv[0];
            float ax = (float)a.x / 16.0f, ay = (float)a.y / 16.0f;
            GpuImVtx c0, c1, c2, c3;
            put(c0, a, ax - 0.5f, ay - 0.5f, a);
            put(c1, a, ax + 0.5f, ay - 0.5f, a);
            put(c2, a, ax - 0.5f, ay + 0.5f, a);
            put(c3, a, ax + 0.5f, ay + 0.5f, a);
            iv[n++] = c0; iv[n++] = c1; iv[n++] = c2;
            iv[n++] = c1; iv[n++] = c3; iv[n++] = c2;
        } else if (type == GS_PRIM_LINE) {
            /* a line as a quad one pixel across the minor axis, centred on it: the GS's
             * minor pixel floor(b + 1/2) is the pixel centre in [b - 1/2, b + 1/2), the
             * major extent [ceil(lo), ceil(hi)) the quad's ends (hardware fill rule);
             * flat lines take the second vertex's colour and fog */
            gs_vertex a = pv[0], b = pv[1];
            if (!(ds_->prim_attr_from_prim ? ds_->prim : ds_->prim_attr).gouraud) { a.r = b.r; a.g = b.g; a.b = b.b; a.a = b.a; a.f = b.f; }
            float ax = (float)a.x / 16.0f, ay = (float)a.y / 16.0f, bx = (float)b.x / 16.0f, by = (float)b.y / 16.0f;
            float ddx = bx - ax, ddy = by - ay;
            if (ddx == 0.0f && ddy == 0.0f) return false;
            int xmaj = fabsf(ddx) >= fabsf(ddy);
            float hx = xmaj ? 0.0f : 0.5f, hy = xmaj ? 0.5f : 0.0f;
            if (!xmaj && r->im_line_xs > 0.0f && r->scale > 1)   /* gpu_set_im_line_xs: >= one upscaled pixel */
                hx = fmaxf(0.5f * r->im_line_xs, 0.5f / (float)r->scale);
            GpuImVtx c0, c1, c2, c3;
            put(c0, a, ax - hx, ay - hy, a);
            put(c1, b, bx - hx, by - hy, b);
            put(c2, a, ax + hx, ay + hy, a);
            put(c3, b, bx + hx, by + hy, b);
            iv[n++] = c0; iv[n++] = c1; iv[n++] = c2;
            iv[n++] = c1; iv[n++] = c3; iv[n++] = c2;
        } else {
            /* sprite: colour, Z and fog of the second vertex; texture
             * coordinates interpolated between the corners */
            const gs_vertex &a = pv[0], &b = pv[1];
            float ax = (float)a.x / 16.0f, ay = (float)a.y / 16.0f, bx = (float)b.x / 16.0f, by = (float)b.y / 16.0f;
            gs_vertex t01 = a, t10 = a, t00 = a;
            const gs_vertex &t11 = b;
            t01.u = b.u; t01.s = b.s;          /* (b.x, a.y): u of b, v of a */
            t10.v = b.v; t10.t = b.t;          /* (a.x, b.y): u of a, v of b */
            t00.q = t01.q = t10.q = b.q;
            GpuImVtx c00, c10, c01, c11;
            put(c00, b, ax, ay, t00);
            put(c10, b, bx, ay, t01);
            put(c01, b, ax, by, t10);
            put(c11, b, bx, by, t11);
            if (r->scale > 1) {
                /* upscaled: the GS's pixel coverage (ceil(x0) <= p < ceil(x1))
                 * as whole s x s blocks, like the emulated path; the texture
                 * coordinates follow their linear function to the moved edges,
                 * and the shader evaluates them at the native pixel's centre
                 * (PF_SNAP), so every sub-sample of a pixel reads the GS's texel */
                auto snap = [](float x, float of) { return ceilf(x - of) - 0.5f + of; };
                float sax = snap(ax, ofx), sbx = snap(bx, ofx), say = snap(ay, ofy), sby = snap(by, ofy);
                if (r->im_xfree) { sax = ax; sbx = bx; }   /* squeezed 2D: X at the upscaled pixel */
                if (r->im_xfree & 2) { say = ay; sby = by; }   /* UI-scaled 2D: Y too */
                float kx = bx != ax ? 1.0f / (bx - ax) : 0.0f, ky = by != ay ? 1.0f / (by - ay) : 0.0f;
                float fa = (sax - ax) * kx, fb = (sbx - ax) * kx, ga = (say - ay) * ky, gb = (sby - ay) * ky;
                float s0 = c00.s, s1 = c10.s, t0 = c00.t, t1 = c01.t;
                float ns0 = s0 + (s1 - s0) * fa, ns1 = s0 + (s1 - s0) * fb;
                float nt0 = t0 + (t1 - t0) * ga, nt1 = t0 + (t1 - t0) * gb;
                c00.x = c01.x = sax; c10.x = c11.x = sbx; c00.y = c10.y = say; c01.y = c11.y = sby;
                c00.s = c01.s = ns0; c10.s = c11.s = ns1; c00.t = c10.t = nt0; c01.t = c11.t = nt1;
            }
            iv[n++] = c00; iv[n++] = c10; iv[n++] = c01;
            iv[n++] = c10; iv[n++] = c11; iv[n++] = c01;
        }
        return true;
    };
    /* (gfxperf3) $RG_NR_FBX (1 = on; 0 = one draw + one own-target snapshot per split, as before):
     * a same-buffer run the loop below would split into G >= 3 draws (the screen-shimmer passes:
     * column strips, each reading its own column shifted 0.4-1.8 px, so strip i reads what strip i-1
     * wrote) drawn in two passes per layer with one snapshot each.  The loop's own split rule gives
     * the groups (group g reads the target as groups < g left it).  Per strip: its pixel box (the
     * rasterizer's coverage, ceil(lo) <= p < ceil(hi)) and, per pixel column, the texels its taps can
     * reach ([floor(U - h), floor(U + h)] at the pixel centre, h = 1/2 + the sub-sample spread at x2+
     * + 1/8); a column is "dirty" when that reaches a box of an earlier group of its layer.  A layer
     * = consecutive strips with disjoint boxes (a strip overlapping one of the layer starts the next
     * layer; inside a group only when its taps miss the group's strips of the layers before).  Pass A: every clean column of the layer's strips, in order, from
     * one snapshot of the layer's read rect taken before it: it reads the same texels as the split
     * draw did (no earlier group wrote them).  Pass B: the dirty columns from one snapshot taken
     * after pass A, provided no dirty column reads a clean column of its own or a later group (pass A
     * wrote those; the split draws had not) nor a dirty column of an earlier group (pass B draws
     * those after the snapshot): then every tap reads what the split draw read.  Every pixel of a
     * layer is drawn once, by the same triangles (the backend draw clipped to the columns by the
     * scissor), so the picture is the same bit for bit.  Any condition unmet, or the first draw not
     * a plain own-target snapshot: the loop as before.  docs/NATIVE-RENDER.md "Feedback strips" */
    static int fbx_on = -1;
    if (fbx_on < 0) { const char *e = getenv("RG_NR_FBX"); fbx_on = e ? atoi(e) : FBX_DEFAULT; }
    if (fbx_on > 0 && same_buf && d.tme && type == GS_PRIM_SPRITE && nprim >= 3 && nprim <= 256 && !r->im_xfree && !r->im_hires &&
        !r->im_box && !d.need_depth && fbc_on == 0 && !dnosplit) {
        struct FP {
            uint32_t n0;
            int g, lay;
            GpuRect pr, cov;          /* the loop's read box; the pixels it can cover (exclusive) */
            int ty0, ty1;             /* texel rows its taps can reach (inclusive) */
            int tx0, tx1;             /* texel columns of all its taps (inclusive) */
            int dx0, dx1;             /* texel columns of its dirty columns' taps (dx1 < dx0: none) */
            int ni;                   /* column intervals [ix0, ix1), idt 1 = dirty */
            int ix0[8], ix1[8], idt[8];   /* (idt 0 pass A1, 1 dirty: pass B, 2 pass A2) */
        };
        static std::vector<FP> P;
        static std::vector<float> gbx;
        static std::vector<int> lay0;   /* first primitive of each layer (+ nprim) */
        P.resize((size_t)nprim);
        gbx.clear();
        lay0.clear();
        int ok = 1, G = 0, why = 5, sub = 9;
        GpuRect wr2 = { 0, 0, 0, 0 };
        int hw2 = 0;
        n = 0;
        for (int i = 0; i < nprim && ok; i++) {
            FP &q = P[(size_t)i];
            q.n0 = n;
            if (!emit(i) || n - q.n0 != 6) { ok = 0; sub = 1; break; }
            GpuRect pw = { (int)floorf(px0 - ofx) - 1, (int)floorf(py0 - ofy) - 1, (int)ceilf(px1 - ofx) + 1, (int)ceilf(py1 - ofy) + 1 };
            GpuRect pr = { (int)floorf(tu0) - 1, (int)floorf(tv0) - 1, (int)ceilf(tu1) + 2, (int)ceilf(tv1) + 2 };
            if (!(tu0 > -1e6f && tu1 < 1e6f && tv0 > -1e6f && tv1 < 1e6f)) { ok = 0; sub = 2; break; }
            if (hw2 && rect_overlap(pr, wr2)) { G++; wr2 = pw; }
            else if (hw2) rect_union(wr2, pw);
            else { wr2 = pw; hw2 = 1; }
            if ((int)gbx.size() < 4 * (G + 1)) { gbx.push_back(px0); gbx.push_back(py0); gbx.push_back(px1); gbx.push_back(py1); }
            else {
                float *b = &gbx[(size_t)G * 4];
                b[0] = std::min(b[0], px0); b[1] = std::min(b[1], py0); b[2] = std::max(b[2], px1); b[3] = std::max(b[3], py1);
            }
            q.g = G;
            q.pr = pr;
            const GpuImVtx &a = iv[q.n0], &b = iv[q.n0 + 1], &c = iv[q.n0 + 2];
            double xa = a.x, xb = b.x, ya = a.y, yc = c.y;
            q.cov.x0 = (int)ceil(std::min(xa, xb) - ofx); q.cov.x1 = (int)ceil(std::max(xa, xb) - ofx);
            q.cov.y0 = (int)ceil(std::min(ya, yc) - ofy); q.cov.y1 = (int)ceil(std::max(ya, yc) - ofy);
            if (q.cov.x1 <= q.cov.x0 || q.cov.y1 <= q.cov.y0) q.cov.x1 = q.cov.x0;   /* (no pixels) */
            /* layers: a strip overlapping one of the current layer starts the next one, at a group start */
            int ov = 0;
            if (q.cov.x1 > q.cov.x0 && !lay0.empty())
                for (int j = lay0.back(); j < i && !ov; j++)
                    if (P[(size_t)j].cov.x1 > P[(size_t)j].cov.x0 && rect_overlap(P[(size_t)j].cov, q.cov)) ov = 1;
            if (lay0.empty() || ov) {
                lay0.push_back(i);
            }
            q.lay = (int)lay0.size() - 1;
        }
        G++;
        lay0.push_back(nprim);
        const Rt *tt = NULL;
        for (int pass = 0; pass < 2 && ok && G >= 3 && !tt; pass++) {
            if (pass == 1) {
                /* (not bound yet: the split loop's first draw binds it the same way, rt_bind as nr_draw_resolved) */
                if (!rt_bind(r, 0, d.fbp, (uint32_t)(d.fbw ? d.fbw : 1), d.fpsm, d.scy1, -1, t3_resolve(d.nid, d.fbp, (uint32_t)(d.fbw ? d.fbw : 1), d.fpsm, 0))) break;
            }
            for (const Rt &t : r->rts)
                if (!t.depth && !t.parked && t.bp == d.tbp && t.bw == d.tbw && (t.psm == d.tpsm || (t.psm == GS_PSMCT32 && d.tpsm == GS_PSMCT24))) {
                    tt = &t;
                    break;
                }
        }
        if (ok && G >= 3 && tt) {
            const int W = tt->w, H = tt->h, HA = tt->h_alloc, marg = reint_on() ? 4 : 2;
            const double s = r->scale > 1 ? (double)r->scale : 1.0, dl = 0.125;
            /* the split draws' read rects must be sampled directly (else they decode from memory) */
            {
                GpuRect gr = { 1 << 30, 1 << 30, -(1 << 30), -(1 << 30) };
                for (int i = 0; i <= nprim && ok; i++) {
                    if (i == nprim || (i > 0 && P[(size_t)i].g != P[(size_t)i - 1].g)) {
                        if (gr.x0 < 0) gr.x0 = 0;
                        if (gr.y0 < 0) gr.y0 = 0;
                        if (gr.x1 > W + marg || gr.y1 > H + marg) { ok = 0; sub = 3; }
                        gr.x0 = gr.y0 = 1 << 30; gr.x1 = gr.y1 = -(1 << 30);
                    }
                    if (i < nprim) rect_union(gr, P[(size_t)i].pr);
                }
            }
            long cols = 0;
            for (int i = 0; i < nprim && ok; i++) {
                FP &q = P[(size_t)i];
                const GpuImVtx &a = iv[q.n0], &b = iv[q.n0 + 1], &c = iv[q.n0 + 2];
                double xa = a.x, xb = b.x, ya = a.y, yc = c.y;
                q.ni = 0;
                q.dx0 = 1 << 30; q.dx1 = -(1 << 30);
                if (q.cov.x1 <= q.cov.x0) { q.tx0 = 0; q.tx1 = -1; q.ty0 = 0; q.ty1 = -1; continue; }
                if (a.q == 0.0f || b.q == 0.0f || c.q == 0.0f || xb == xa || yc == ya) { ok = 0; sub = 4; break; }
                double ua = (double)a.s / a.q * tw, ub = (double)b.s / b.q * tw, va = (double)a.t / a.q * th, vc = (double)c.t / c.q * th;
                double ku = (ub - ua) / (xb - xa), kv = (vc - va) / (yc - ya);
                double hu = std::max(0.5, 0.5 * fabs(ku) * (s - 1.0) / s + 0.5 / s) + dl;
                double hv = std::max(0.5, 0.5 * fabs(kv) * (s - 1.0) / s + 0.5 / s) + dl;
                auto U = [&](int p) { return ua + ((double)p + ofx - xa) * ku; };
                auto V = [&](int p) { return va + ((double)p + ofy - ya) * kv; };
                auto clampi = [](double x, int hi) { int t = (int)floor(x); return t < 0 ? 0 : t > hi ? hi : t; };
                double v0 = V(q.cov.y0), v1 = V(q.cov.y1 - 1);
                q.ty0 = clampi(std::min(v0, v1) - hv, HA - 1); q.ty1 = clampi(std::max(v0, v1) + hv, HA - 1);
                double u0 = U(q.cov.x0), u1 = U(q.cov.x1 - 1);
                q.tx0 = clampi(std::min(u0, u1) - hu, W - 1); q.tx1 = clampi(std::max(u0, u1) + hu, W - 1);
                cols += q.cov.x1 - q.cov.x0;
                if (cols > 16384) { ok = 0; sub = 5; break; }
                {
                    /* a layer starting inside a group: its strips of that group read the target as the
                     * group found it, without the group's strips of the layers before (taps away from them) */
                    GpuRect tb = { q.tx0, q.ty0, q.tx1 + 1, q.ty1 + 1 };
                    for (int j = lay0[(size_t)q.lay] - 1; j >= 0 && P[(size_t)j].g == q.g && ok; j--)
                        if (P[(size_t)j].cov.x1 > P[(size_t)j].cov.x0 && rect_overlap(tb, P[(size_t)j].cov)) { ok = 0; sub = 7; }
                    if (!ok) break;
                }
                /* earlier groups' boxes of its layer in reach of its rows */
                int pj[256], np = 0;
                for (int j = lay0[(size_t)q.lay]; j < i; j++) {
                    const FP &o = P[(size_t)j];
                    if (o.g < q.g && o.cov.x1 > o.cov.x0 && o.cov.y0 <= q.ty1 && q.ty0 < o.cov.y1) pj[np++] = j;
                }
                int cur = -1;
                for (int p = q.cov.x0; p < q.cov.x1 && ok; p++) {
                    double up = U(p);
                    int a0 = clampi(up - hu, W - 1), a1 = clampi(up + hu, W - 1), dt = 0;
                    for (int m = 0; m < np && !dt; m++) {
                        const GpuRect &oc = P[(size_t)pj[m]].cov;
                        if (a0 < oc.x1 && oc.x0 <= a1) dt = 1;
                    }
                    if (dt) { q.dx0 = std::min(q.dx0, a0); q.dx1 = std::max(q.dx1, a1); }
                    if (dt != cur) {
                        if (q.ni == 4) { ok = 0; sub = 6; break; }
                        q.ix0[q.ni] = p; q.ix1[q.ni] = p + 1; q.idt[q.ni] = dt; q.ni++;
                        cur = dt;
                    } else {
                        q.ix1[q.ni - 1] = p + 1;
                    }
                }
            }
            /* clean columns a dirty column of their own or an earlier group reads: drawn after pass B
             * (pass A2), from a copy of the layer's start, so that pass B's snapshot still holds them old */
            for (int i = 0; i < nprim && ok; i++) {
                FP &q = P[(size_t)i];
                if (!q.ni) continue;
                int nx0[8], nx1[8], ndt[8], nn = 0;
                for (int m = 0; m < q.ni && ok; m++) {
                    for (int p = q.ix0[m]; p < q.ix1[m]; p++) {
                        int dt = q.idt[m];
                        if (dt == 0)
                            for (int j = lay0[(size_t)q.lay]; j < lay0[(size_t)q.lay + 1] && dt == 0; j++) {
                                const FP &o = P[(size_t)j];
                                if (o.g <= q.g && o.dx1 >= o.dx0 && o.dx0 <= p && p <= o.dx1 && o.ty0 < q.cov.y1 && q.cov.y0 <= o.ty1) dt = 2;
                            }
                        if (nn && ndt[nn - 1] == dt && nx1[nn - 1] == p) nx1[nn - 1] = p + 1;
                        else {
                            if (nn == 8) { ok = 0; sub = 6; break; }
                            nx0[nn] = p; nx1[nn] = p + 1; ndt[nn] = dt; nn++;
                        }
                    }
                }
                if (!ok) break;
                q.ni = nn;
                for (int m = 0; m < nn; m++) { q.ix0[m] = nx0[m]; q.ix1[m] = nx1[m]; q.idt[m] = ndt[m]; }
            }
            /* pass B reads what the split draws read: no column of its own or a later group drawn in
             * pass A1 (in pass B's snapshot, not yet drawn by the split draws), none of an earlier group
             * drawn in pass B or A2 (not in the snapshot) */
            if (ok) why = 6;
            for (int i = 0; i < nprim && ok; i++) {
                const FP &q = P[(size_t)i];
                if (q.dx1 < q.dx0) continue;
                GpuRect dbx = { q.dx0, q.ty0, q.dx1 + 1, q.ty1 + 1 };
                for (int j = lay0[(size_t)q.lay]; j < lay0[(size_t)q.lay + 1] && ok; j++) {
                    const FP &o = P[(size_t)j];
                    for (int m = 0; m < o.ni && ok; m++) {
                        if (o.g >= q.g ? o.idt[m] != 0 : o.idt[m] == 0) continue;
                        GpuRect ob = { o.ix0[m], o.cov.y0, o.ix1[m], o.cov.y1 };
                        if (rect_overlap(dbx, ob)) { ok = 0; sub = 8; }
                    }
                }
            }
            if (ok) {
                const int NL = (int)lay0.size() - 1;
                static std::vector<GpuRect> lra, lrb;
                static std::vector<int> lnb, ln2;
                lra.assign((size_t)NL, GpuRect{ 1 << 30, 1 << 30, -(1 << 30), -(1 << 30) });
                lrb = lra;
                lnb.assign((size_t)NL, 0);
                ln2.assign((size_t)NL, 0);
                int any2 = 0;
                for (int i = 0; i < nprim; i++) {
                    const FP &q = P[(size_t)i];
                    GpuRect &ra = lra[(size_t)q.lay], &rbx = lrb[(size_t)q.lay];
                    GpuRect pr = q.pr;
                    if (pr.x0 < 0) pr.x0 = 0;
                    if (pr.y0 < 0) pr.y0 = 0;
                    rect_union(ra, pr);
                    if (q.tx1 >= q.tx0) { GpuRect tb = { q.tx0, q.ty0, q.tx1 + 1, q.ty1 + 1 }; rect_union(ra, tb); }
                    if (q.dx1 >= q.dx0) { GpuRect db = { q.dx0, q.ty0, q.dx1 + 1, q.ty1 + 1 }; rect_union(rbx, db); lnb[(size_t)q.lay]++; }
                    for (int m = 0; m < q.ni; m++)
                        if (q.idt[m] == 2) { ln2[(size_t)q.lay]++; any2 = 1; }
                }
                for (int l = 0; l < NL; l++) {
                    GpuRect &ra = lra[(size_t)l], &rbx = lrb[(size_t)l];
                    if (ra.x1 > W) ra.x1 = W;
                    if (ra.y1 > H) ra.y1 = H;
                    if (rbx.x1 > W) rbx.x1 = W;
                    if (rbx.y1 > H) rbx.y1 = H;
                }
                /* the passes */
                r->fbx_ct = tt->id; r->fbx_w = W; r->fbx_h = H;
                r->fbx_st[9] = 0;
                r->fbx_hot.assign((size_t)G, Pages());
                r->fbx_hot_have.assign((size_t)G, 0);
                static std::vector<char> gseen;
                gseen.assign((size_t)G, 0);
                int first = 1, refused = 0, nd_a = 0, nd_b = 0, nsn = 0;
                rc = 1;
                drawn = 0;
                /* (pass A2's copy of the layer's start: a scratch target of the target's size, made for the run) */
                r->fbx_scr = any2 ? r->be->rt_create(0, W, HA) : -1;
                if (any2 && r->fbx_scr < 0) refused = 1;
                for (int l = 0; l < NL && rc >= 0 && !refused; l++)
                for (int pass = 0; pass < 3 && rc >= 0 && !refused; pass++) {
                    if (pass == 1 && lnb[(size_t)l] == 0) continue;
                    if (pass == 2 && ln2[(size_t)l] == 0) continue;
                    int pfirst = 1;
                    if (pass < 2) nsn++;
                    for (int i = lay0[(size_t)l]; i < lay0[(size_t)l + 1] && rc >= 0 && !refused; i++) {
                        const FP &q = P[(size_t)i];
                        const float *gb = &gbx[(size_t)q.g * 4];
                        const int ni = q.ni, nm = ni ? ni : (pass == 0 ? 1 : 0);   /* (no pixels: drawn once, for the coherence) */
                        for (int m = 0; m < nm && rc >= 0 && !refused; m++) {
                            GpuRect sc = { -(1 << 20), -(1 << 20), 1 << 20, 1 << 20 };
                            if (ni) {
                                if (q.idt[m] != pass) continue;
                                sc.x0 = q.ix0[m]; sc.x1 = q.ix1[m];
                            }
                            nd.box[0] = gb[0]; nd.box[1] = gb[1]; nd.box[2] = gb[2]; nd.box[3] = gb[3];
                            uint32_t run1[2] = { 6u, swap && swap[i] ? 1u : 0u };
                            if (swap) { r->im_runs = run1; r->im_nruns = 1; }
                            r->im_crov = crov;
                            r->im_crov_ok = crov_ok;
                            r->fbx_mode = pass == 2 ? 5 : pfirst ? 1 : 2;
                            r->fbx_copy = pass == 0 && pfirst && ln2[(size_t)l] ? 1 : 0;
                            r->fbx_crect = lra[(size_t)l];
                            r->fbx_sc = sc;
                            r->fbx_ok = -1;
                            r->fbx_g = q.g;
                            r->fbx_gfirst = !gseen[(size_t)q.g];
                            gseen[(size_t)q.g] = 1;
                            int cc = nr_draw_resolved(r, k, d, &nd, iv.data() + q.n0, 6, 1, pass == 1 ? &lrb[(size_t)l] : &lra[(size_t)l]);
                            r->fbx_mode = 0;
                            r->fbx_copy = 0;
                            r->im_crov = 0;
                            r->im_runs = NULL;
                            r->im_nruns = 0;
                            if (first && r->fbx_ok != 1) { refused = 1; break; }
                            if (r->fbx_ok == -1) r->fbx_st[8]++;
                            first = 0;
                            pfirst = 0;
                            if (pass == 1) nd_b++; else nd_a++;
                            if (cc == 0) { drawn = 1; if (crov && pass == 0) r->im_crov_prims += 2; }
                            else if (cc < 0) rc = -1;
                        }
                    }
                }
                if (r->fbx_scr >= 0) r->be->rt_destroy(r->fbx_scr);
                r->fbx_scr = -1;
                if (!refused) {
                    if (any2) r->fbx_st[10]++;
                    if (!r->no_early)
                        for (int g = 0; g < G; g++)
                            if (r->fbx_hot_have[(size_t)g]) hot_after_batch(r, r->fbx_hot[(size_t)g]);
                    r->fbx_st[0]++;
                    r->fbx_st[1] += (uint64_t)G;
                    r->fbx_st[2] += (uint64_t)nd_a;
                    r->fbx_st[3] += (uint64_t)nd_b;
                    r->fbx_st[4] += (uint64_t)nsn;
                    if (rc < 0) {
                        r->nrs.im_fallback++;
                        r->nrs.im_why[11] += (uint64_t)nprim;
                        return drawn ? 0 : -1;
                    }
                    return drawn ? 0 : 1;
                }
                r->fbx_st[7]++;
                why = -1;
            }
        }
        if (why > 0 && G >= 3) r->fbx_st[why]++;
        {
            /* RG_NR_FBX_LOG=N (investigation): the first N runs left as split, why (5 shape / 6 pass B
             * reads; sub: the condition) and, for the first few "pass B reads", every strip's boxes */
            static int fl = -1, fn;
            if (fl < 0) { const char *e = getenv("RG_NR_FBX_LOG"); fl = e ? atoi(e) : 0; }
            if (why > 0 && G >= 3 && fn < fl) {
                fn++;
                fprintf(stderr, "fbx: left split: why %d sub %d n %d G %d layers %d FRAME %016llX TEX0 %016llX scale %d\n",
                        why, ok ? 0 : sub, nprim, G, (int)lay0.size() - 1, (unsigned long long)key_h(&k.color, sizeof k.color), (unsigned long long)key_h(&k.tex, sizeof k.tex), r->scale);
                if (fn <= 4)
                    for (int i = 0; i < nprim; i++) {
                        const FP &q = P[(size_t)i];
                        fprintf(stderr, "fbx:   prim %d g %d layer %d cov %d,%d-%d,%d taps x %d-%d y %d-%d dirty taps %d-%d intervals", i, q.g,
                                q.lay, q.cov.x0, q.cov.y0, q.cov.x1, q.cov.y1, q.tx0, q.tx1, q.ty0, q.ty1, q.dx0, q.dx1);
                        for (int m = 0; m < q.ni && m < 8; m++) fprintf(stderr, " %d-%d%s", q.ix0[m], q.ix1[m], q.idt[m] == 1 ? "d" : q.idt[m] == 2 ? "l" : "");
                        fprintf(stderr, "\n");
                    }
            }
        }
        /* (the loop below draws the run as before, from the start) */
        n = 0;
        rc = 1;
        drawn = 0;
        x0 = y0 = 1e30f; x1 = y1 = -1e30f;
    }
    for (int i = 0; i < nprim; i++) {
        uint32_t n0 = n;
        if (!emit(i)) continue;
        /* this primitive's window box and texel rect (bilinear margin) */
        GpuRect pw = { (int)floorf(px0 - ofx) - 1, (int)floorf(py0 - ofy) - 1, (int)ceilf(px1 - ofx) + 1, (int)ceilf(py1 - ofy) + 1 };
        GpuRect pr = { (int)floorf(tu0) - 1, (int)floorf(tv0) - 1, (int)ceilf(tu1) + 2, (int)ceilf(tv1) + 2 };
        if (!(tu0 > -1e6f && tu1 < 1e6f && tv0 > -1e6f && tv1 < 1e6f)) { pr.x0 = pr.y0 = 0; pr.x1 = 1 << 20; pr.y1 = 1 << 20; }
        if (fbc_on > 0 && same_buf) {
            GpuRect ew = { (int)floorf(px0 - ofx), (int)floorf(py0 - ofy), (int)ceilf(px1 - ofx), (int)ceilf(py1 - ofy) };
            GpuRect er = { (int)floorf(tu0), (int)floorf(tv0), (int)ceilf(tu1), (int)ceilf(tv1) };
            if (i == 0) { fbc[6]++; fbc[7] += (uint64_t)nprim; }
            if (have_wr && rect_overlap(pr, wr)) {
                fbc[3]++;
                if (rect_overlap(er, fbc_ew)) fbc[4]++;
                if (tu0 == px0 - ofx && tu1 == px1 - ofx && tv0 == py0 - ofy && tv1 == py1 - ofy)
                    fbc[5]++;
                if (fbc_on > 1 && fbc_logn < 200) {
                    fbc_logn++;
                    fprintf(stderr, "fbcensus: type %d n %d i %d FRAME %016llX TEX0 %016llX lin %d scale %d write %.2f,%.2f-%.2f,%.2f "
                                    "read %.2f,%.2f-%.2f,%.2f run writes %d,%d-%d,%d\n", type, nprim, i, (unsigned long long)key_h(&k.color, sizeof k.color),
                            (unsigned long long)key_h(&k.tex, sizeof k.tex), eu == 0.0f, r->scale, px0 - ofx, py0 - ofy, px1 - ofx, py1 - ofy, tu0, tv0, tu1, tv1,
                            fbc_ew.x0, fbc_ew.y0, fbc_ew.x1, fbc_ew.y1);
                }
                fbc_ew = ew;
            } else if (have_wr) rect_union(fbc_ew, ew);
            else fbc_ew = ew;
        }
        if (same_buf && have_wr && rect_overlap(pr, wr) && dnosplit) r->im_direct_nosplit++;
        if (same_buf && have_wr && rect_overlap(pr, wr) && fbc_on != 9 && !dnosplit) {   /* (RG_NR_FBCENSUS=9: MEASUREMENT ONLY, never split: a wrong picture) */
            /* reads what this run drew: draw the run first, then this one from a new copy */
            uint32_t keep = n - n0;
            n = n0;
            int c = submit();
            if (c == 0) drawn = 1;
            else if (c < 0) rc = -1;
            memmove(&iv[nstart], &iv[n0], keep * sizeof(GpuImVtx));
            n = nstart + keep;
        }
        if (rc < 0) break;
        if (swap) {
            uint32_t f = swap[i] ? 1u : 0u;
            if (!runs.empty() && runs.back() == f) runs[runs.size() - 2] = n;
            else { runs.push_back(n); runs.push_back(f); }
        }
        if (px0 < x0) x0 = px0;
        if (py0 < y0) y0 = py0;
        if (px1 > x1) x1 = px1;
        if (py1 > y1) y1 = py1;
        if (pr.x0 < rd.x0) rd.x0 = pr.x0;
        if (pr.y0 < rd.y0) rd.y0 = pr.y0;
        if (pr.x1 > rd.x1) rd.x1 = pr.x1;
        if (pr.y1 > rd.y1) rd.y1 = pr.y1;
        if (same_buf) {
            if (have_wr) rect_union(wr, pw);
            else { wr = pw; have_wr = 1; }
        }
    }
    if (rc >= 0) {
        int c = submit();
        if (c == 0) drawn = 1;
        else if (c < 0) rc = -1;
    }
    if (rc < 0) {
        /* the backend refused a draw (missing pipeline: then nothing was drawn,
         * and the caller's GS draw path draws everything) */
        r->nrs.im_fallback++;
        r->nrs.im_why[11] += (uint64_t)nprim;
        return drawn ? 0 : -1;
    }
    return drawn ? 0 : 1;
}

/* ---- the last native draw's decoded-texture key (gpu.h) ---- */
void gpu_nr_last_texkey(const gpu_renderer *r, uint32_t key[8]) { memcpy(key, r->nr_last_key, sizeof r->nr_last_key); }

} /* extern "C" */

/* interpolated presentation (nr_iprec.cpp): the backend pointer the recorder wraps */
GpuBackend **gpu_ip_backend(gpu_renderer *r) { return &r->be; }

#endif /* RG_NATIVE_ONLY */
