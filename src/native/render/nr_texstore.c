/* SPDX-License-Identifier: CC0-1.0 */
/* E1 nr_texstore.h: the texture / palette / render-target store's game-facing side.
 *
 * Uploads, copies and read-backs of the game's texels, by nr_texref; palettes loaded by their source at the place
 * the game data's load rule (nr_pal_rule) loads them; render targets named as store objects.  Producer calls queue
 * one worker call each (nr_q: stream order with the draws, exactly where the transfer they replace stood); the
 * stream-side calls act at once on the device (src/native/render/nr_dev.cpp, the store of device images).
 *
 * Builds with the GS model (the oracle twin) keep the library image transfers for uploads and read-backs, so the
 * model sees the same texels; copies and palettes there return "not taken" (the caller keeps its own path).
 */
#include "nr_texstore.h"

#include <stdlib.h>
#include <string.h>

#define NTS_MAGIC 0x31535458u   /* "XTS1": section nr_texstore, layout 1 (palette sets) */
#define TSR_WORDS 20   /* the 32-bit words the game's cursor advances over one native upload record */

static struct {
    uint64_t up, up_bytes, up_bad, up_end, run_up, copies, run_copies, copy_none, reads, read_bytes, read_none;
    uint64_t pal_calls, pal_src, pal_src_noload, pal_loads, pal_forced, pal_dry, targets;
} g_ts;
static uint32_t g_set[2];   /* palette sets A / B: the source each rule remembered (NR_PAL_LOAD_SET_* / _IF_*) */

/* rows of fmt for w texels, rounded up to whole bytes */
static inline __attribute__((unused)) uint32_t row_bytes(uint32_t fmt, int w) { return (uint32_t)(((uint64_t)(uint32_t)w * (uint32_t)nr_tf_bpp(fmt) + 7u) / 8u); }

/* packed copy of a strided rectangle (NULL: failed).  *own = 1 when the caller frees it */
static inline __attribute__((unused)) const uint8_t *packed(const void *texels, int stride, uint32_t rb, int h, int *own)
{
    uint8_t *t;
    int r;
    *own = 0;
    if (!stride || (uint32_t)stride == rb) return (const uint8_t *)texels;
    t = (uint8_t *)malloc((size_t)rb * (size_t)h);
    if (!t) return NULL;
    for (r = 0; r < h; r++) memcpy(t + (size_t)r * rb, (const uint8_t *)texels + (size_t)r * (size_t)stride, rb);
    *own = 1;
    return t;
}

/* the rule: does it load, and the sets after it */
static inline int rule_loads(const nr_palref *p, uint32_t set[2])
{
    switch (p->rule) {
    case NR_PAL_LOAD: return 1;
    case NR_PAL_LOAD_SET_A: set[0] = p->base; return 1;
    case NR_PAL_LOAD_SET_B: set[1] = p->base; return 1;
    case NR_PAL_LOAD_IF_A: { int l = p->base != set[0]; set[0] = p->base; return l; }
    case NR_PAL_LOAD_IF_B: { int l = p->base != set[1]; set[1] = p->base; return l; }
    default: return 0;
    }
}
/* the read-back door the runtime set (the device's store read, with the lens-flare probe's asynchronous reads) */
int (*nr_readback_hook)(const nr_readback *q, void *dst);
#if defined(RG_NATIVE_ONLY) && RG_NATIVE_ONLY && defined(RG_HAVE_GPU)
/* ================================================================================================ native device */
#include "gpu.h"
#include "nr_gs.h"
#include "nr_interp.h"
#include "nr_mem.h"
#include "nr_cmd.h"
#include "rg_texpatch.h"
int nr_imm_on(void);   /* (emurt integ) gsin E3 switch (old level / flag queries) */

/* the device's store entry points (nr_dev.cpp) */
void gpu_mem_xfer(gpu_renderer *r, const gs_mem_rect *rc, const uint8_t *data, uint32_t npx);
void gpu_mem_copy(gpu_renderer *r, const gs_mem_rect *src, uint32_t dbp, uint32_t dbw, int dpsm, uint32_t dx, uint32_t dy);
int gpu_mem_read(gpu_renderer *r, const gs_mem_rect *rc, uint8_t *out, uint32_t bytes);
int gpu_clut_load(gpu_renderer *r, gpu_gs *gs, const gs_mem_rect *rc, int csm, uint32_t csa, int cpsm, uint32_t n, int dry);
int gpu_nr_pal_owned(gpu_renderer *r, const gs_mem_rect *rc, int csm, uint32_t csa, int cpsm, uint32_t n, int ctx, int dry);


static void area_rect(gs_mem_rect *rc, const nr_texref *a, int x, int y, int w, int h)
{
    rc->bp = a->base;
    rc->bw = (uint32_t)a->stride >> 6;
    rc->psm = (int)nr_tf_to_game(a->fmt);
    rc->x = (uint32_t)x;
    rc->y = (uint32_t)y;
    rc->w = (uint32_t)w;
    rc->h = (uint32_t)h;
}

/* $RG_TEXPATCH_XLOG=path: each distinct upload once (bytes, format number, rectangle, FNV-1a 64), the runtime side
 * of tools/p6/texcensus.py (which textures reach the device) */
static void xlog(const gs_mem_rect *rc, const uint8_t *d, uint32_t bytes)
{
    static int on = -1;
    static FILE *xf;
    static unsigned n;
    static uint64_t seen[1 << 16];
    uint64_t hsh;
    uint32_t k;
    if (on < 0) {
        const char *e = getenv("RG_TEXPATCH_XLOG");
        on = e && *e && (xf = fopen(e, "w")) != NULL;
    }
    if (!on || n >= 40000u || bytes == 1024u) return;   /* (palettes: tens of thousands per run) */
    hsh = rg_tp_fnv64(d, bytes) | 1u;
    k = (uint32_t)(hsh >> 48);
    while (seen[k] && seen[k] != hsh) k = (k + 1) & 0xFFFF;
    if (seen[k]) return;
    seen[k] = hsh;
    n++;
    fprintf(xf, "%u %d %u %u %u %u %016llx\n", bytes, rc->psm, rc->bp, rc->bw, rc->w, rc->h, (unsigned long long)rg_tp_fnv64(d, bytes));
    fflush(xf);
}

/* worker: one upload (header + texels) */
typedef struct { nr_texref a; int32_t x, y, w, h; uint32_t bytes; uint32_t has_hash; uint64_t hash; } UpHdr;
/* (lane updedup, $RG_NR_UPDEDUP=1) the upload bytes' content key (XXH3-64, nr_dev.cpp mem_xfer_ex) computed by the
 * producer on the queue's copy of the bytes right after copying them (in cache then; the AVX2 kernel when the CPU has
 * it), carried in the header: the worker does not read the bytes for it (they came from memory there: most of the cost) */
int gpu_upd_fast(void);
uint64_t gpu_upd_xxh3(const void *p, size_t n);
void gpu_upd_prehash(const uint8_t *data, uint32_t bytes, uint64_t h);
static void up_post_hash(uint8_t *payload, uint32_t bytes)
{
    UpHdr hd;
    memcpy(&hd, payload, sizeof hd);
    if (bytes < sizeof hd || bytes - (uint32_t)sizeof hd != hd.bytes) return;
    hd.hash = gpu_upd_xxh3(payload + sizeof hd, hd.bytes);
    hd.has_hash = 1;
    memcpy(payload, &hd, sizeof hd);
}
static void up_now_h(const nr_texref *a, int x, int y, int w, int h, const uint8_t *d, uint32_t bytes, const uint64_t *pre)
{
    gpu_renderer *gr = nr_gs_device();
    gs_mem_rect rc;
    const uint8_t *r;
    nr_ip_w_image(NULL, 0);   /* interpolated presentation: the frame's log */
    if (!gr) return;
    area_rect(&rc, a, x, y, w, h);
    xlog(&rc, d, bytes);
    r = rg_texpatch_xfer(d, bytes);   /* texture patches: replacement bytes of the same size, or NULL */
    if (pre && !r) gpu_upd_prehash(d, bytes, *pre);   /* (updedup) the hash of exactly these bytes */
    gpu_mem_xfer(gr, &rc, r ? r : d, (uint32_t)w * (uint32_t)h);
    if (pre) gpu_upd_prehash(NULL, 0, 0);   /* (whatever path the transfer took: never a stale buffer) */
}
static void up_now(const nr_texref *a, int x, int y, int w, int h, const uint8_t *d, uint32_t bytes)
{
    up_now_h(a, x, y, w, h, d, bytes, NULL);
}
static void w_upload(void *user, const void *data)
{
    UpHdr hd;
    (void)user;
    memcpy(&hd, data, sizeof hd);
    up_now_h(&hd.a, hd.x, hd.y, hd.w, hd.h, (const uint8_t *)data + sizeof hd, hd.bytes, hd.has_hash ? &hd.hash : NULL);
}
static int up_check(const nr_texref *a, int x, int y, int w, int h)
{
    return a && nr_tf_bpp(a->fmt) && w > 0 && h > 0 && w <= 2048 && h <= 2048 && x >= 0 && y >= 0 && x < 2048 && y < 2048;
}
static int up_queue(const nr_texref *a, int x, int y, int w, int h, const uint8_t *d, uint32_t bytes)
{
    UpHdr hd;
    memset(&hd, 0, sizeof hd);
    hd.a = *a; hd.x = x; hd.y = y; hd.w = w; hd.h = h; hd.bytes = bytes;
    nr_q_call2_post(w_upload, NULL, &hd, sizeof hd, d, bytes, gpu_upd_fast() ? up_post_hash : NULL);
    g_ts.up++;
    g_ts.up_bytes += bytes;
    return 1;
}

int nr_texstore_upload(const nr_texref *area, int x, int y, int w, int h, const void *texels, int stride)
{
    uint32_t rb;
    const uint8_t *d;
    int own, r;
    if (!up_check(area, x, y, w, h) || !texels || !nr_gs_device()) { g_ts.up_bad++; return 0; }
    rb = row_bytes(area->fmt, w);
    d = packed(texels, stride, rb, h, &own);
    if (!d) { g_ts.up_bad++; return 0; }
    r = up_queue(area, x, y, w, h, d, (uint32_t)(((uint64_t)(uint32_t)w * (uint32_t)h * (uint32_t)nr_tf_bpp(area->fmt) + 7u) / 8u));
    if (own) free((void *)d);
    return r;
}
int nr_texstore_upload_game(const nr_texref *area, int x, int y, int w, int h, uint32_t game_addr)
{
    uint32_t bytes;
    const uint8_t *s;
    if (!up_check(area, x, y, w, h) || !nr_gs_device()) { g_ts.up_bad++; return 0; }
    bytes = (uint32_t)(((uint64_t)(uint32_t)w * (uint32_t)h * (uint32_t)nr_tf_bpp(area->fmt) + 7u) / 8u);
    s = nr_game_ptr(game_addr, bytes);
    if (!s) { g_ts.up_bad++; return 1; }   /* (a source the game cannot read uploads nothing: the transfer's bus error) */
    return up_queue(area, x, y, w, h, s, bytes);
}
void nr_texstore_run_upload(const nr_texref *area, int x, int y, int w, int h, const void *texels, int stride)
{
    uint32_t rb;
    const uint8_t *d;
    int own;
    if (!up_check(area, x, y, w, h) || !texels) { g_ts.up_bad++; return; }
    rb = row_bytes(area->fmt, w);
    d = packed(texels, stride, rb, h, &own);
    if (!d) return;
    g_ts.run_up++;
    up_now(area, x, y, w, h, d, (uint32_t)(((uint64_t)(uint32_t)w * (uint32_t)h * (uint32_t)nr_tf_bpp(area->fmt) + 7u) / 8u));
    if (own) free((void *)d);
}

/* ---- typed upload records (nr_tsr_upload) ---- */
#include "../../../include/port/rg_fl.h"   /* the frame list (E2): rg_fl_put (emurt integ) */
static struct { uint64_t at, at_now, at_bad, run, run_bad, run_short, run_badsrc; } g_tr;
#define NTR(f) g_tr.f
/* one upload of game texels the reference covers: the whole rectangle, or (a reference shorter than the rectangle)
 * the texels it covers in row order: whole rows, then the start of the next row (counted: short) */
static void up_covered(const nr_texref *a, int x, int y, int w, int h, uint32_t src, uint32_t avail)
{
    uint32_t bpp = (uint32_t)nr_tf_bpp(a->fmt);
    uint64_t want = ((uint64_t)(uint32_t)w * (uint32_t)h * bpp + 7u) / 8u, px, rows, rem;
    const uint8_t *s;
    if (want <= avail) {
        s = nr_game_ptr(src, (uint32_t)want);
        if (!s) { g_tr.run_badsrc++; return; }   /* (unreadable memory: nothing uploaded, as the transfer's bus error) */
        (void)up_queue(a, x, y, w, h, s, (uint32_t)want);
        return;
    }
    g_tr.run_short++;
    px = (uint64_t)avail * 8u / bpp;
    rows = px / (uint32_t)w;
    rem = px % (uint32_t)w;
    if (rows) {
        uint32_t b = (uint32_t)((rows * (uint32_t)w * bpp + 7u) / 8u);
        if ((s = nr_game_ptr(src, b)) != NULL) (void)up_queue(a, x, y, w, (int)rows, s, b);
        else g_tr.run_badsrc++;
    }
    if (rem && (rows * (uint32_t)w * bpp) % 8u == 0) {
        uint32_t off = (uint32_t)(rows * (uint32_t)w * bpp / 8u), b = (uint32_t)((rem * bpp + 7u) / 8u);
        if ((s = nr_game_ptr(src + off, b)) != NULL) (void)up_queue(a, x, y + (int)rows, (int)rem, 1, s, b);
        else g_tr.run_badsrc++;
    }
}
int nr_texstore_upload_at(void *place, int in_list, const nr_texref *area, int x, int y, int w, int h, uint32_t src,
                          uint32_t avail_bytes)
{
    nr_cmd c;
    nr_tsr_upload u;
    if (!area || !nr_tf_bpp(area->fmt) || w <= 0 || h <= 0 || !avail_bytes || w > 2048 || h > 2048 || (uint32_t)x > 2047u ||
        (uint32_t)y > 2047u) {
        g_tr.at_bad++;   /* (a rectangle no image holds: nothing uploaded) */
        return TSR_WORDS;
    }
    if (!in_list || !nr_imm_on() || !nr_cmd_typed() || !place) {
        /* (the game's immediate chain, or no frame list to hold the record: none on the gated routes) the upload now */
        g_tr.at_now++;
        if (nr_gs_device()) up_covered(area, x, y, w, h, src, avail_bytes);
        return TSR_WORDS;
    }
    memset(&u, 0, sizeof u);
    u.area = *area; u.x = (int16_t)x; u.y = (int16_t)y; u.w = (int16_t)w; u.h = (int16_t)h;
    u.src = src; u.avail = avail_bytes; u.magic = NR_TSR_MAGIC;
    memset(&c, 0, sizeof c);
    c.kind = NR_CMD_UPLOAD;   /* (E2) the upload at this position; the executor runs nr_texstore_run_cmd */
    c.n = (uint32_t)sizeof u;
    memcpy(c.u.raw, &u, sizeof u);
    rg_fl_put(rg_fl_list_of(place), &c);
    g_tr.at++;
    return TSR_WORDS;
}
int nr_texstore_run_cmd(const void *payload, uint32_t payload_size)
{
    nr_tsr_upload u;
    if (!payload || !payload_size) return 0;
    memcpy(&u, payload, sizeof u);
    if (u.magic != NR_TSR_MAGIC) { g_tr.run_bad++; return 0; }
    g_tr.run++;
    if (u.w > 0 && u.h > 0 && nr_tf_bpp(u.area.fmt)) up_covered(&u.area, u.x, u.y, u.w, u.h, u.src, u.avail);
    return 1;
}

/* ---- copies ---- */
typedef struct { nr_texref s, d; int32_t sx, sy, dx, dy, w, h; } CpHdr;
static void cp_now(const CpHdr *c)
{
    gpu_renderer *gr = nr_gs_device();
    gs_mem_rect rc;
    if (!gr) return;
    area_rect(&rc, &c->s, c->sx, c->sy, c->w, c->h);
    gpu_mem_copy(gr, &rc, c->d.base, (uint32_t)c->d.stride >> 6, (int)nr_tf_to_game(c->d.fmt), (uint32_t)c->dx, (uint32_t)c->dy);
}
static void w_copy(void *user, const void *data)
{
    CpHdr c;
    (void)user;
    memcpy(&c, data, sizeof c);
    cp_now(&c);
}
static int cp_make(CpHdr *c, const nr_texref *src, int sx, int sy, const nr_texref *dst, int dx, int dy, int w, int h)
{
    if (!src || !dst || w <= 0 || h <= 0 || !nr_tf_bpp(src->fmt) || !nr_tf_bpp(dst->fmt)) return 0;
    memset(c, 0, sizeof *c);
    c->s = *src; c->d = *dst; c->sx = sx; c->sy = sy; c->dx = dx; c->dy = dy; c->w = w; c->h = h;
    return 1;
}
int nr_texstore_copy(const nr_texref *src, int sx, int sy, const nr_texref *dst, int dx, int dy, int w, int h)
{
    CpHdr c;
    if (!nr_gs_device()) return 0;
    if (!cp_make(&c, src, sx, sy, dst, dx, dy, w, h)) { g_ts.copy_none++; return 1; }
    nr_q_call(w_copy, NULL, &c, sizeof c);
    g_ts.copies++;
    return 1;
}
void nr_texstore_run_copy(const nr_texref *src, int sx, int sy, const nr_texref *dst, int dx, int dy, int w, int h)
{
    CpHdr c;
    if (!cp_make(&c, src, sx, sy, dst, dx, dy, w, h)) { g_ts.copy_none++; return; }
    g_ts.run_copies++;
    cp_now(&c);
}

/* ---- read-back ---- */
int nr_texstore_read(const nr_texref *src, int x, int y, int w, int h, void *out, int stride)
{
    /* the retail read's sizes: the packed rows, the height padded to the format's block when the size is not whole
     * 16-byte units (what the read moved) */
    int32_t ww = w & 0xFFF, hh0 = h & 0xFFF, hh = hh0, bytes, total;
    uint32_t bpp = src ? (uint32_t)nr_tf_bpp(src->fmt) : 0u, rb;
    uint8_t *tmp;
    int r;
    g_ts.reads++;
    if (!bpp || ww <= 0 || hh0 <= 0) return 0;
    bytes = (int32_t)(((uint64_t)(uint32_t)ww * (uint32_t)hh0 * bpp) / 8u);
    switch (bpp) {
    case 32: hh = (hh0 + 3) & 0x1FFC; total = (ww * hh) >> 2; break;
    case 24: hh = (hh0 + 15) & 0x1FF0; total = (ww * hh * 3) >> 4; break;
    case 16: hh = (hh0 + 7) & ~7; total = (ww * hh) >> 3; break;
    case 8: hh = (hh0 + 7) & ~7; total = (ww * hh) >> 4; break;
    default: hh = (hh0 + 7) & ~7; total = (ww * hh) >> 5; break;
    }
    if (bytes <= 0) return 0;
    rb = row_bytes(src->fmt, ww);
    tmp = (stride && (uint32_t)stride != rb) ? (uint8_t *)malloc((size_t)bytes) : (uint8_t *)out;
    if (!tmp) return -1;
    {
        nr_readback q;
        memset(&q, 0, sizeof q);
        q.src = *src;
        q.x = x & 0x7FF;
        q.y = y & 0x7FF;
        q.w = ww;
        q.h = (bytes & 0xF) ? hh : hh0;   /* (the retail read's height: padded when the size is not whole quadwords) */
        q.bytes = bytes;
        q.fifo_bytes = total * 16;
        r = (!nr_readback_hook || nr_readback_hook(&q, tmp) != 0) ? -1 : 0;
    }
    if (r) { memset(tmp, 0, (size_t)bytes); g_ts.read_none++; }
    else g_ts.read_bytes += (uint64_t)bytes;
    if (tmp != out) {
        int i;
        for (i = 0; i < hh0; i++) memcpy((uint8_t *)out + (size_t)i * (size_t)stride, tmp + (size_t)i * rb, rb);
        free(tmp);
    }
    return r;
}

/* ---- palettes ---- */
/* the palette's source rectangle (its entries as the colour format stores them) */
static int pal_rect(const nr_palref *p, uint32_t tex_fmt, gs_mem_rect *r, uint32_t *n)
{
    if (!nr_tf_indexed(tex_fmt)) return 0;
    *n = (uint32_t)nr_tf_pal_entries(tex_fmt);
    r->bp = p->base;
    r->psm = (p->fmt == NR_TF_RGBA32 || p->fmt == NR_TF_RGB24) ? 0x00 : (int)nr_tf_to_game(p->fmt);
    if (p->layout == NR_PAL_GRID) { r->bw = 1; r->x = 0; r->y = 0; r->w = *n == 256 ? 16 : 8; r->h = *n == 256 ? 16 : 2; }
    else { r->bw = (uint32_t)p->line_w >> 6; r->x = p->line_x; r->y = p->line_y; r->w = *n; r->h = 1; }
    return 1;
}
static int by_source(void)   /* palettes by their source (the device keeps the sources) */
{
    static int m = -1;
    if (m < 0) m = nr_imm_on();
    return m;
}
static int csm_of(const nr_palref *p) { return p->layout == NR_PAL_LINE; }
static int cfmt_of(const nr_palref *p) { return (int)nr_tf_to_game(p->fmt); }

int nr_texstore_palette_would_load(const nr_palref *p, int ctx, uint32_t tex_fmt)
{
    gpu_renderer *gr = nr_gs_device();
    gs_mem_rect r;
    uint32_t n, set[2];
    if (!gr || !p || !pal_rect(p, tex_fmt, &r, &n)) return 0;
    if (by_source()) {
        int o = gpu_nr_pal_owned(gr, &r, csm_of(p), p->offset, cfmt_of(p), n, ctx, 1);
        if (o > 0) { g_ts.pal_dry++; return 0; }   /* (the same source: the same palette) */
        if (o == 0) return gpu_clut_load(gr, nr_gs_state(), &r, csm_of(p), p->offset, cfmt_of(p), n, 1) != 0;
    }
    set[0] = g_set[0]; set[1] = g_set[1];
    if (!rule_loads(p, set)) return 0;
    return gpu_clut_load(gr, nr_gs_state(), &r, csm_of(p), p->offset, cfmt_of(p), n, 1) != 0;
}

void nr_texstore_palette(const nr_palref *p, int ctx, uint32_t tex_fmt)
{
    gpu_renderer *gr = nr_gs_device();
    gs_mem_rect r;
    uint32_t n;
    int ld;
    g_ts.pal_calls++;
    if (!p || !pal_rect(p, tex_fmt, &r, &n)) return;
    ld = rule_loads(p, g_set);
    if (!gr) return;
    if (by_source()) {
        /* the palette by its source: nothing is loaded when the device holds its source; a palette without one
         * (memory a target, a copy or several partial uploads made; the row layout) loads at every texture state,
         * whatever the rule says (counted: forced) */
        int o = gpu_nr_pal_owned(gr, &r, csm_of(p), p->offset, cfmt_of(p), n, ctx, 0);
        if (o > 0) { g_ts.pal_src++; g_ts.pal_src_noload += (uint64_t)!ld; return; }
        if (o == 0) {
            g_ts.pal_forced += (uint64_t)!ld;
            g_ts.pal_loads++;
            (void)gpu_clut_load(gr, nr_gs_state(), &r, csm_of(p), p->offset, cfmt_of(p), n, 0);
            return;
        }
    }
    if (!ld) return;
    g_ts.pal_loads++;
    (void)gpu_clut_load(gr, nr_gs_state(), &r, csm_of(p), p->offset, cfmt_of(p), n, 0);
}

#else
/* ================================================================================================ other builds */
#if !(defined(RG_NATIVE_ONLY) && RG_NATIVE_ONLY)
/* the GS model's builds (the oracle twin): library image transfers, as the game's own uploads had */
int sceGsSetDefLoadImage(void *lp, short dbp, short dbw, short dpsm, short x, short y, short w, short h);
int sceGsExecLoadImage(void *lp, const void *srcaddr);
int sceGsSetDefStoreImage(void *sp, short sbp, short sbw, short spsm, short x, short y, short w, short h);
int sceGsExecStoreImage(void *sp, void *dstaddr);
int sceGsSyncPath(int mode, unsigned short timeout);
void FlushCache(int mode);
#include "nr_cmd.h"   /* (lane orc) the upload's typed record */
#include "../../../include/port/rg_fl.h"
#define NTS_LIB 1
#else
#define NTS_LIB 0
#endif
int nr_texstore_upload(const nr_texref *area, int x, int y, int w, int h, const void *texels, int stride)
{
#if NTS_LIB
    uint8_t li[0x60] __attribute__((aligned(16)));
    int own;
    const uint8_t *d;
    if (!area || !texels || !nr_tf_bpp(area->fmt) || w <= 0 || h <= 0) return 0;
    d = packed(texels, stride, row_bytes(area->fmt, w), h, &own);
    if (!d) return 0;
    g_ts.up++;
    sceGsSetDefLoadImage(li, (short)area->base, (short)(area->stride >> 6), (short)nr_tf_to_game(area->fmt), (short)x, (short)y,
                         (short)w, (short)h);
    FlushCache(0);
    sceGsExecLoadImage(li, d);
    sceGsSyncPath(0, 0);
    if (own) free((void *)d);
    return 1;
#else
    (void)area; (void)x; (void)y; (void)w; (void)h; (void)texels; (void)stride;
    return 0;
#endif
}
int nr_texstore_upload_game(const nr_texref *area, int x, int y, int w, int h, uint32_t game_addr)
{
    return nr_texstore_upload(area, x, y, w, h, (const void *)(uintptr_t)game_addr, 0);
}
void nr_texstore_run_upload(const nr_texref *area, int x, int y, int w, int h, const void *texels, int stride)
{
    (void)area; (void)x; (void)y; (void)w; (void)h; (void)texels; (void)stride;
}
int nr_texstore_copy(const nr_texref *src, int sx, int sy, const nr_texref *dst, int dx, int dy, int w, int h)
{
    (void)src; (void)sx; (void)sy; (void)dst; (void)dx; (void)dy; (void)w; (void)h;
    return 0;
}
void nr_texstore_run_copy(const nr_texref *src, int sx, int sy, const nr_texref *dst, int dx, int dy, int w, int h)
{
    (void)src; (void)sx; (void)sy; (void)dst; (void)dx; (void)dy; (void)w; (void)h;
}
int nr_texstore_read(const nr_texref *src, int x, int y, int w, int h, void *out, int stride)
{
#if NTS_LIB
    uint8_t si[0x70] __attribute__((aligned(16)));
    int r;
    (void)stride;
    if (!src) return -1;
    g_ts.reads++;
    sceGsSetDefStoreImage(si, (short)src->base, (short)(src->stride >> 6), (short)nr_tf_to_game(src->fmt), (short)x, (short)y, (short)w,
                          (short)h);
    FlushCache(0);
    r = sceGsExecStoreImage(si, out);
    sceGsSyncPath(0, 0);
    return r;
#else
    (void)src; (void)x; (void)y; (void)w; (void)h; (void)out; (void)stride;
    return -1;
#endif
}
void nr_texstore_palette(const nr_palref *p, int ctx, uint32_t tex_fmt) { (void)ctx; (void)tex_fmt; if (p) (void)rule_loads(p, g_set); }
#if NTS_LIB
/* the GS model's builds (the oracle twin): the game's own transfer record at `place`, word for word as the retail
 * builders wrote it (GsBuildImageUploadPkt_1581b0: in_list 0; GsBuildImageUploadRefPkt_158390: in_list 1); the model
 * reads it from the game's list */
static uint32_t lib_rec_head(uint32_t *p, int in_list, const nr_texref *a, int x, int y, int w, int h)
{
    uint64_t dst = ((uint64_t)a->base << 32) | ((uint64_t)(a->stride >> 6) << 48) | ((uint64_t)nr_tf_to_game(a->fmt) << 56);
    uint64_t pos = ((uint64_t)(uint32_t)x << 32) | ((uint64_t)(uint32_t)y << 48);
    uint64_t rc = (uint64_t)(uint32_t)w | ((uint64_t)(uint32_t)h << 32);
    p[0] = 0x10000006; p[1] = 0; p[2] = 0; p[3] = in_list ? 0x50000006u : 0u;
    p[4] = 5; p[5] = 0x10000000; p[6] = 0xE; p[7] = 0;
    p[8] = 0; p[9] = 0; p[10] = 0x3F; p[11] = 0;
    p[12] = (uint32_t)dst; p[13] = (uint32_t)(dst >> 32); p[14] = 0x50; p[15] = 0;
    p[16] = (uint32_t)pos; p[17] = (uint32_t)(pos >> 32); p[18] = 0x51; p[19] = 0;
    p[20] = (uint32_t)rc; p[21] = (uint32_t)(rc >> 32); p[22] = 0x52; p[23] = 0;
    p[24] = 0; p[25] = 0; p[26] = 0x53; p[27] = 0;
    return 28;
}
static uint32_t lib_rec_data(uint32_t *p, int in_list, uint32_t n, uint32_t src)
{
    p[0] = 0x10000001; p[1] = 0; p[2] = 0; p[3] = in_list ? 0x50000001u : 0u;
    p[4] = n | 0x8000u; p[5] = 0x08000000; p[6] = 0; p[7] = 0;
    p[8] = n | 0x30000000u; p[9] = src; p[10] = 0; p[11] = in_list ? (n | 0x50000000u) : 0u;
    return 12;
}
#endif
int nr_texstore_upload_at(void *place, int in_list, const nr_texref *area, int x, int y, int w, int h, uint32_t src,
                          uint32_t avail_bytes)
{
#if NTS_LIB
    uint32_t *p = (uint32_t *)place, *p0 = p, src0 = src;   /* (lane orc: src0) */
    int32_t n16 = (int32_t)(avail_bytes / 16u), n;
    if (!p || !area) return 0;
    p += lib_rec_head(p, in_list, area, x, y, w, h);
    if (in_list && (src & 0x7Fu) != 0x10u) {
        n = (int32_t)(0x90u - (src & 0x7Fu)) / 16;
        p += lib_rec_data(p, 1, (uint32_t)n, src);
        n16 -= n;
        src += (uint32_t)n * 16u;
    }
    for (; n16 > 0; n16 -= 0x7FF0) {
        n = n16 < 0x7FF0 ? n16 : 0x7FF0;
        p += lib_rec_data(p, in_list, (uint32_t)n, src);
        src += (uint32_t)n * 16u;
    }
    if (in_list && nr_cmd_typed()) {   /* (lane orc) the typed list holds the upload at its place: the oracle's adapter runs it */
        nr_cmd c;
        nr_tsr_upload u;
        memset(&u, 0, sizeof u);
        u.area = *area; u.x = (int16_t)x; u.y = (int16_t)y; u.w = (int16_t)w; u.h = (int16_t)h;
        u.src = src0; u.avail = avail_bytes; u.magic = NR_TSR_MAGIC;
        memset(&c, 0, sizeof c);
        c.kind = NR_CMD_UPLOAD;
        c.n = (uint32_t)sizeof u;
        memcpy(c.u.raw, &u, sizeof u);
        rg_fl_put(rg_fl_list_of(place), &c);
    }
    return (int)(p - p0);
#else
    (void)place; (void)in_list; (void)area; (void)x; (void)y; (void)w; (void)h; (void)src; (void)avail_bytes;
    return TSR_WORDS;   /* (renderless builds: nothing to upload to) */
#endif
}
int nr_texstore_run_cmd(const void *payload, uint32_t payload_size) { (void)payload; (void)payload_size; return 0; }
#define NTR(f) 0
int nr_texstore_palette_would_load(const nr_palref *p, int ctx, uint32_t tex_fmt) { (void)p; (void)ctx; (void)tex_fmt; return 0; }
#endif


/* ================================================================================================ C4 handles (nr_tex.h)
 * A handle is a store object: its texture reference (a native area of the store: NR_TEX_AREA_BASE, the movie frame's
 * area the game reserves for it) and its size / format; an update is one upload of linear rows, stream-ordered. */
#include "nr_tex.h"
enum { NT_MAX = 64 };
static struct NtEnt {
    int used, w, h, fmt;
    nr_texref ref;
    char name[24];
} g_nt[NT_MAX];
static uint64_t g_nt_updates, g_nt_refused;
static struct NtEnt *nt_get(uint32_t h) { return h >= 1u && h <= NT_MAX && g_nt[h - 1u].used ? &g_nt[h - 1u] : NULL; }
static uint8_t nt_tf(int fmt) { return fmt == NR_TEX_RGBX8 ? NR_TF_RGB24 : fmt == NR_TEX_RGBA5551 ? NR_TF_RGBA16 : NR_TF_RGBA32; }
static int nt_bpp(int fmt) { return fmt == NR_TEX_RGBA5551 ? 2 : 4; }
uint32_t nr_tex_create(int w, int h, int fmt, const char *name)
{
    uint32_t i;
    if (w <= 0 || h <= 0 || w > 2048 || h > 2048 || fmt < NR_TEX_RGBA8 || fmt > NR_TEX_RGBA5551) return 0;
    for (i = 0; i < NT_MAX; i++)
        if (!g_nt[i].used) {
            struct NtEnt *e = &g_nt[i];
            memset(e, 0, sizeof *e);
            e->used = 1; e->w = w; e->h = h; e->fmt = fmt;
            e->ref.base = NR_TEX_AREA_BASE;
            e->ref.stride = (uint16_t)(((w + 63) / 64) * 64);
            e->ref.fmt = nt_tf(fmt);
            e->ref.w = (uint16_t)w;
            e->ref.h = (uint16_t)h;
            if (name) {
                size_t n = strlen(name);
                memcpy(e->name, name, n < sizeof e->name - 1 ? n : sizeof e->name - 1);
            }
            return i + 1u;
        }
    return 0;
}
void nr_tex_update(uint32_t h, const void *pixels, int stride, int x, int y, int w, int hgt)
{
    struct NtEnt *e = nt_get(h);
    if (!e || !pixels || w <= 0 || hgt <= 0 || x < 0 || y < 0 || x + w > e->w || y + hgt > e->h) return;
    g_nt_updates++;
#if !(defined(RG_NATIVE_ONLY) && RG_NATIVE_ONLY)
    {   /* (lane orc) the oracle twin: the frame straight into its GS model at the area the retail VoBuf upload used
         * (page 336), as that channel-2 transfer was (nr_oracle_gs.c) */
        int nr_orc_upload_px(uint32_t base, uint32_t stride, uint32_t fmt, int x, int y, int w, int h, const void *px, int row_bytes);
        if (!nr_orc_upload_px(e->ref.base, e->ref.stride, e->ref.fmt, x, y, w, hgt, pixels, stride ? stride : w * nt_bpp(e->fmt)))
            g_nt_refused++;
        return;
    }
#elif !defined(RG_HAVE_GPU)
    g_nt_refused++;   /* (the GS model's builds take no handle updates: the oracle twin keeps its own picture) */
    return;
#endif
    if (!nr_texstore_upload(&e->ref, x, y, w, hgt, pixels, stride ? stride : w * nt_bpp(e->fmt))) g_nt_refused++;
}
void nr_tex_release(uint32_t h)
{
    struct NtEnt *e = nt_get(h);
    if (e) e->used = 0;
}
int nr_tex_info(uint32_t h, int *w, int *hgt, int *fmt)
{
    const struct NtEnt *e = nt_get(h);
    if (!e) return 0;
    if (w) *w = e->w;
    if (hgt) *hgt = e->h;
    if (fmt) *fmt = e->fmt;
    return 1;
}
int nr_tex_ref(uint32_t h, nr_texref *out)
{
    const struct NtEnt *e = nt_get(h);
    if (!e) return 0;
    if (out) {
        *out = e->ref;
        /* (the texture's size as a draw names it: the powers of two covering the picture) */
        out->w = 1; while (out->w < (uint16_t)e->w && out->w < 1024) out->w = (uint16_t)(out->w << 1);
        out->h = 1; while (out->h < (uint16_t)e->h && out->h < 1024) out->h = (uint16_t)(out->h << 1);
    }
    return 1;
}

void nr_texstore_upload_end(void) { g_ts.up_end++; }

uint32_t nr_texstore_target(const nr_targetref *t)
{
    /* the object's identity: its first block, row width and format (the device keeps one object per identity) */
    if (!t || !t->stride) return 0;
    g_ts.targets++;
    return ((t->base & 0x3FFFu) | ((uint32_t)(t->stride >> 6) << 14) | ((uint32_t)t->fmt << 20)) + 1u;
}

void nr_texstore_reset(void) { g_set[0] = g_set[1] = 0; }

size_t nr_texstore_ss_size(void) { return 4u + sizeof g_set; }
int nr_texstore_ss_save(void *buf, size_t cap)
{
    uint32_t m = NTS_MAGIC;
    if (cap < nr_texstore_ss_size()) return -1;
    memcpy(buf, &m, 4);
    memcpy((uint8_t *)buf + 4, g_set, sizeof g_set);
    return (int)nr_texstore_ss_size();
}
int nr_texstore_ss_load(const void *buf, size_t n)
{
    uint32_t m = 0;
    if (n >= 4) memcpy(&m, buf, 4);
    if (n != nr_texstore_ss_size() || m != NTS_MAGIC) {
        fprintf(stderr, "savestate: the texture store section is from another build (layout %08x, this build writes %08x): refused\n",
                (unsigned)m, (unsigned)NTS_MAGIC);
        return -1;
    }
    memcpy(g_set, (const uint8_t *)buf + 4, sizeof g_set);
    return 0;
}

void nr_texstore_stats(FILE *f)
{
    if (!f) return;
    fprintf(f, "native texture store (E1): uploads %llu (%llu KB) + %llu in stream, refused %llu, transfer ends %llu; copies %llu + %llu in "
               "stream (empty %llu); reads %llu (%llu KB, nothing to read %llu); palettes %llu: by source %llu (rule would have loaded "
               "nothing %llu), loads %llu (forced %llu), dry by source %llu; targets named %llu\n",
            (unsigned long long)g_ts.up, (unsigned long long)(g_ts.up_bytes >> 10), (unsigned long long)g_ts.run_up,
            (unsigned long long)g_ts.up_bad, (unsigned long long)g_ts.up_end, (unsigned long long)g_ts.copies,
            (unsigned long long)g_ts.run_copies, (unsigned long long)g_ts.copy_none, (unsigned long long)g_ts.reads,
            (unsigned long long)(g_ts.read_bytes >> 10), (unsigned long long)g_ts.read_none, (unsigned long long)g_ts.pal_calls,
            (unsigned long long)g_ts.pal_src, (unsigned long long)g_ts.pal_src_noload, (unsigned long long)g_ts.pal_loads,
            (unsigned long long)g_ts.pal_forced, (unsigned long long)g_ts.pal_dry, (unsigned long long)g_ts.targets);
    fprintf(f, "native texture store (E1): handles: updates %llu (refused %llu); upload records %llu (uploaded at once "
               "%llu, empty rectangles %llu), run %llu (not records %llu, short references %llu, unreadable source %llu)\n",
            (unsigned long long)g_nt_updates, (unsigned long long)g_nt_refused, (unsigned long long)NTR(at),
            (unsigned long long)NTR(at_now), (unsigned long long)NTR(at_bad), (unsigned long long)NTR(run),
            (unsigned long long)NTR(run_bad), (unsigned long long)NTR(run_short), (unsigned long long)NTR(run_badsrc));
}
