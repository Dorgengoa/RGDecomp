/* SPDX-License-Identifier: CC0-1.0 */
/* Render targets, the display description and the vertical-sync read-outs as renderer objects
 * (nr_target.h; docs/NATIVE-RENDER.md "Targets (2026-11-14, tgt4)"). */
#include "nr_target.h"

#include <stdlib.h>
#include <string.h>

#if defined(RG_NATIVE_ONLY) && RG_NATIVE_ONLY && defined(RG_HAVE_GPU)
#define TGT_ON 1
#include "nr_q.h"
#include "nr_display.h"   /* the description's storage and the field parity */
#else
#define TGT_ON 0
#endif

#define BITS(v, lo, n) ((uint32_t)(((uint64_t)(v) >> (lo)) & ((1ull << (n)) - 1ull)))
#define NRT_MAX 96

int nr_tgt_level(void)
{
    static int lv = -1;
    if (lv < 0) {
        /* (integ9 2026-11-15) top level 4 in the native-only exe.  (emufinal tex p07) $RG_NR_TGT retired: no lower levels */
        lv = NR_TGT_LEVEL_MAX;
#if !TGT_ON
        lv = 0;
#endif
    }
    return lv;
}

/* ---- registry: the EE's table and the worker's mirror ---- */
static nr_target_info g_t[NRT_MAX + 1], g_w[NRT_MAX + 1];
static int g_n, g_wn;
static uint64_t g_cnt[8];
static uint64_t g_creates, g_places, g_full;
uint64_t *nr_target_counters(void) { return g_cnt; }

#if TGT_ON
typedef struct w_reg { uint32_t id; nr_target_info info; } w_reg;
static void w_set(void *user, const void *data)
{
    const w_reg *m = (const w_reg *)data;
    (void)user;
    if (m->id == 0) { g_wn = 0; return; }
    if (m->id <= NRT_MAX) {
        g_w[m->id] = m->info;
        if ((int)m->id > g_wn) g_wn = (int)m->id;
    }
}
static void mirror(nr_target t)
{
    w_reg m;
    m.id = t;
    m.info = g_t[t];
    nr_q_call(w_set, NULL, &m, sizeof m);
}
#else
static void mirror(nr_target t) { (void)t; }
#endif

static int depth_fmt(int fmt) { return fmt >= NRT_DEPTH24; }
static int fmt_of_psm(int psm, int depth)
{
    if (depth) return (psm & 0xF) == 1 ? NRT_DEPTH24 : (psm & 0xF) == 0 ? NRT_DEPTH32 : NRT_DEPTH16;
    return psm == 1 ? NRT_RGB24 : psm == 0 ? NRT_RGBA32 : NRT_RGBA16;
}

nr_target nr_target_named(const char *name)
{
    int i;
    for (i = 1; i <= g_n; i++)
        if (!strncmp(g_t[i].name, name, sizeof g_t[i].name - 1)) return (nr_target)i;
    return 0;
}

nr_target nr_target_create(const char *name, int w, int h, int fmt, int purpose, uint32_t group)
{
    nr_target t = nr_target_named(name);
    nr_target_info *e;
    if (!t) {
        if (g_n >= NRT_MAX) { g_full++; return 0; }
        t = (nr_target)++g_n;
        memset(&g_t[t], 0, sizeof g_t[t]);
        strncpy(g_t[t].name, name, sizeof g_t[t].name - 1);
        g_creates++;
    }
    e = &g_t[t];
    if (e->w == w && e->h == h && e->fmt == fmt && e->purpose == purpose && e->group == group) return t;
    e->w = (uint16_t)w; e->h = (uint16_t)h; e->fmt = (uint8_t)fmt; e->purpose = (uint8_t)purpose; e->group = group;
    mirror(t);
    return t;
}

void nr_target_place(nr_target t, uint32_t bp, uint32_t bw, int psm)
{
    nr_target_info *e;
    if (!t || (int)t > g_n) return;
    e = &g_t[t];
    if (!bw) bw = 1;
    if (e->placed && e->bp == bp && e->bw == bw && e->psm == psm) return;
    e->placed = 1; e->bp = bp; e->bw = (uint16_t)bw; e->psm = (uint16_t)psm;
    g_places++;
    mirror(t);
}

static nr_target at(const nr_target_info *tab, int n, uint32_t bp, uint32_t bw, int psm, int depth)
{
    int i;
    (void)psm;
    if (!bw) bw = 1;
    for (i = n; i >= 1; i--)   /* (the newest placement wins: the name table reuses addresses) */
        if (tab[i].placed && tab[i].bp == bp && tab[i].bw == bw && depth_fmt(tab[i].fmt) == depth) return (nr_target)i;
    return 0;
}
nr_target nr_target_at(uint32_t bp, uint32_t bw, int psm)
{
    nr_target t = at(g_t, g_n, bp, bw, psm, 0);
    return t ? t : at(g_t, g_n, bp, bw, psm, 1);
}
const nr_target_info *nr_target_get(nr_target t) { return t && (int)t <= g_n ? &g_t[t] : NULL; }
const nr_target_info *nr_target_w_at(uint32_t bp, uint32_t bw, int psm, int depth, nr_target *id)
{
    nr_target t = at(g_w, g_wn, bp, bw, psm, depth);
    if (id) *id = t;
    return t ? &g_w[t] : NULL;
}

static int purpose_of_group(uint32_t g)
{
    switch (g) {
    case 0x320: case 0x321: return NRT_P_SHADOW;
    case 0x323: return NRT_P_GLARE;
    case 0x324: return NRT_P_FOCUS;
    case 0x325: case 0x7FFF: return NRT_P_BLUR;
    case 0x31B: return NRT_P_DOF;
    case 0x31D: return NRT_P_LENS;
    case 0x322: case 0x32D: return NRT_P_CAPTURE;
    default: return NRT_P_WORK;
    }
}

nr_target nr_target_from_node(const void *node, int depth)
{
    const uint8_t *p = (const uint8_t *)node;
    char name[40];
    int16_t id, w, h;
    uint64_t tex0;
    uint32_t tbp, tbw;
    int psm;
    nr_target t;
    if (!nr_tgt_level() || !p) return 0;
    memcpy(&id, p + 0, 2); memcpy(&w, p + 2, 2); memcpy(&h, p + 4, 2);
    memcpy(name, p + 8, 32);
    name[32] = 0;
    memcpy(&tex0, p + 0x38, 8);
    tbp = BITS(tex0, 0, 14); tbw = BITS(tex0, 14, 6); psm = (int)BITS(tex0, 20, 6);
    if (!name[0]) return 0;
    t = nr_target_create(name, w, h, fmt_of_psm(psm, depth), purpose_of_group((uint32_t)(uint16_t)id), (uint32_t)(uint16_t)id);
    nr_target_place(t, tbp & ~31u, tbw, psm);
    return t;
}

void nr_target_scene_set(uint32_t fbp, uint32_t fbw, int fpsm, int w, int h, uint32_t zbp, int zpsm, uint32_t dbp,
                         uint32_t dbw, int dpsm, int dw, int dh)
{
    nr_target t;
    if (!nr_tgt_level()) return;
    t = nr_target_create("frame", w, h, fmt_of_psm(fpsm, 0), NRT_P_FRAME, 0);
    nr_target_place(t, fbp * 32u, fbw, fpsm);
    t = nr_target_create("depth", w, h, fmt_of_psm(zpsm, 1), NRT_P_DEPTH, 0);
    nr_target_place(t, zbp * 32u, fbw, zpsm);
    t = nr_target_create("display", dw, dh, fmt_of_psm(dpsm, 0), NRT_P_DISPLAY, 0);
    nr_target_place(t, dbp * 32u, dbw, dpsm);
}

/* ---- the display description ---- */
#if TGT_ON
static void from_words(nr_present_desc *d, const uint64_t *w);
static nr_present_desc *desc(void)
{
    nr_present_desc *d = (nr_present_desc *)(void *)nr_display_block_w();
    if (d && d->magic != NR_PRESENT_MAGIC) {
        /* register words (a state saved at level 0, or power-on zeros): the same display as a description */
        uint64_t w[16];
        memcpy(w, d, sizeof w);
        memset(d, 0, sizeof *d);
        d->magic = NR_PRESENT_MAGIC;
        from_words(d, w);
    }
    return d;
}

/* a layer's rectangle from the game's window (the geometry the display builder used to derive from
 * the DISPLAY word and SMODE2 at every present) */
static void layer_geom(const nr_present_desc *d, nr_present_layer *l)
{
    int frame_lines = (d->interlace && d->frame_mode) ? 2 : 1;
    int magh = l->magh ? l->magh : 1, vu = (l->magv ? l->magv : 1) * frame_lines;
    l->w = (int16_t)(l->dw / magh);
    l->h = (int16_t)(l->dh / vu);
    l->ox = (int16_t)(l->dx / magh);
    l->oy = (int16_t)(l->dy / vu);
}
static void layer_set(nr_present_desc *d, int i, uint64_t fb, uint64_t dp)
{
    nr_present_layer *l = &d->layer[i];
    l->bp_blk = (uint16_t)BITS(fb, 0, 9);
    l->bw = (uint8_t)BITS(fb, 9, 6);
    l->psm = (uint8_t)BITS(fb, 15, 5);
    l->sx = (int16_t)BITS(fb, 32, 11);
    l->sy = (int16_t)BITS(fb, 43, 11);
    l->dx = (uint16_t)BITS(dp, 0, 12);
    l->dy = (uint16_t)BITS(dp, 12, 11);
    l->magh = (uint8_t)(BITS(dp, 23, 4) + 1);
    l->magv = (uint8_t)(BITS(dp, 27, 2) + 1);
    l->dw = (uint16_t)(BITS(dp, 32, 12) + 1);
    l->dh = (uint16_t)(BITS(dp, 44, 11) + 1);
    l->target = nr_target_at((uint32_t)l->bp_blk * 32u, l->bw, l->psm);
    layer_geom(d, l);
}
static void mode_set(nr_present_desc *d, uint64_t pmode)
{
    d->layer[0].en = (uint8_t)BITS(pmode, 0, 1);
    d->layer[1].en = (uint8_t)BITS(pmode, 1, 1);
    d->blend_mode = (uint8_t)BITS(pmode, 5, 1);
    d->blend_bg = (uint8_t)BITS(pmode, 7, 1);
    d->alpha = (uint8_t)BITS(pmode, 8, 8);
    d->pad[0] = (uint8_t)(BITS(pmode, 2, 3) | (BITS(pmode, 6, 1) << 3));   /* (CRTMD, AMOD: kept for the read-out only) */
}
static void scan_set(nr_present_desc *d, int interlace, int frame_mode)
{
    d->interlace = (uint8_t)(interlace & 1);
    d->frame_mode = (uint8_t)(frame_mode & 1);
    layer_geom(d, &d->layer[0]);
    layer_geom(d, &d->layer[1]);
}

static void from_words(nr_present_desc *d, const uint64_t *w)
{
    mode_set(d, w[0]);
    d->interlace = (uint8_t)BITS(w[2], 0, 1);
    d->frame_mode = (uint8_t)BITS(w[2], 1, 1);
    layer_set(d, 0, w[7], w[8]);
    layer_set(d, 1, w[9], w[10]);
    d->bg = BITS(w[14], 0, 24);
}

int nr_present_scan(int interlace, int frame_mode)
{
    nr_present_desc *d;
    if (!nr_tgt_level() || !(d = desc())) return 0;
    scan_set(d, interlace, frame_mode);
    return 1;
}
int nr_present_env(uint64_t mode, uint64_t scan, uint64_t buffer, uint64_t window, uint64_t bg)
{
    nr_present_desc *d;
    if (!nr_tgt_level() || !(d = desc())) return 0;
    mode_set(d, mode);
    scan_set(d, (int)BITS(scan, 0, 1), (int)BITS(scan, 1, 1));
    layer_set(d, 1, buffer, window);
    d->bg = BITS(bg, 0, 24);
    g_cnt[2]++;
    return 1;
}
int nr_present_antiflicker(uint64_t buffer, uint64_t window)
{
    nr_present_desc *d;
    if (!nr_tgt_level() || !(d = desc())) return 0;
    d->layer[0].en = d->layer[1].en = 1;
    d->blend_mode = 1; d->blend_bg = 0; d->alpha = 0x7F;
    d->pad[0] = 0;
    layer_set(d, 0, buffer, window);
    g_cnt[2]++;
    return 1;
}
int nr_present_single(void)
{
    nr_present_desc *d;
    if (!nr_tgt_level() || !(d = desc())) return 0;
    d->layer[0].en = 0; d->layer[1].en = 1;
    d->blend_mode = 1; d->blend_bg = 0; d->alpha = 0xFF;
    d->pad[0] = 0;
    g_cnt[2]++;
    return 1;
}
int nr_present_reset(void)
{
    nr_present_desc *d;
    if (!nr_tgt_level() || !(d = (nr_present_desc *)(void *)nr_display_block_w())) return 0;
    memset(d, 0, sizeof *d);
    d->magic = NR_PRESENT_MAGIC;
    return 1;
}

int nr_target_clear_ok(void) { return 0; }
#else
int nr_present_scan(int interlace, int frame_mode) { (void)interlace; (void)frame_mode; return 0; }
int nr_present_env(uint64_t mode, uint64_t scan, uint64_t buffer, uint64_t window, uint64_t bg)
{
    (void)mode; (void)scan; (void)buffer; (void)window; (void)bg;
    return 0;
}
#if !(defined(RG_NATIVE_ONLY) && RG_NATIVE_ONLY)
/* (lane orc) the oracle twin: GsDbufPutEnv_144150's merge-circuit register writes into its GS model */
int nr_orc_present(int antiflicker, uint64_t buffer, uint64_t window);
int nr_present_antiflicker(uint64_t buffer, uint64_t window) { return nr_orc_present(1, buffer, window); }
int nr_present_single(void) { return nr_orc_present(0, 0, 0); }
#else
int nr_present_antiflicker(uint64_t buffer, uint64_t window) { (void)buffer; (void)window; return 0; }
int nr_present_single(void) { return 0; }
#endif
int nr_present_reset(void) { return 0; }
int nr_target_clear_ok(void) { return 0; }
#endif

void nr_target_stats(FILE *f)
{
    static const char *const pn[NRT_P_N] = { "none", "frame", "display", "depth", "shadow", "glare", "focus", "blur", "dof", "lens",
                                             "capture", "work" };
    static const char *const fn[NRT_FMT_N] = { "rgba32", "rgb24", "rgba16", "depth24", "depth32", "depth16" };
    int i;
    if (!nr_tgt_level()) return;
    fprintf(f, "native targets (RG_NR_TGT=%d): %d named (%llu creates, %llu placements, %llu refused: table full); display "
               "descriptions %llu; register-model sites left: %llu writes, %llu reads\n", nr_tgt_level(), g_n,
            (unsigned long long)g_creates, (unsigned long long)g_places, (unsigned long long)g_full, (unsigned long long)g_cnt[2],
            (unsigned long long)g_cnt[0], (unsigned long long)g_cnt[1]);
    for (i = 1; i <= g_n; i++)
        fprintf(f, "  target %2d %-32s %4ux%-4u %-7s %-7s group %03X place bp %04X bw %u psm %02X%s\n", i, g_t[i].name, g_t[i].w,
                g_t[i].h, fn[g_t[i].fmt < NRT_FMT_N ? g_t[i].fmt : 0], pn[g_t[i].purpose < NRT_P_N ? g_t[i].purpose : 0], g_t[i].group,
                g_t[i].bp, g_t[i].bw, g_t[i].psm, g_t[i].placed ? "" : " (never placed)");
}
