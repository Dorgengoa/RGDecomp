/* SPDX-License-Identifier: CC0-1.0 */
/* The display (nr_display.h; lane emurt gsin 2026-11-20).  Successor of nr_hw.c (the description's storage, the field
 * parity) and of libgraph.c's native half (port/rg_disp.h): no hardware register, packet or input path. */
#include "nr_display.h"
#include "nr_target.h"
#include "nr_imm.h"
#include "nr_q.h"
#include "nr_gs.h"
#include "nr_cmd.h"
#include "../../../include/port/rg_disp.h"
#include "../../../include/port/rg_fl.h"

#include <string.h>

#if defined(RG_NATIVE_ONLY) && RG_NATIVE_ONLY && defined(RG_HAVE_GPU)
#define DISP_DEV 1
#include "nr_draw.h"
#include "nr_texstore.h"
#include "nr_interp.h"
#else
#define DISP_DEV 0
#endif

/* ---- device binding ---- */
static nr_gs *g_state;
static struct gpu_renderer *g_gr;
void nr_display_bind(nr_gs *state, struct gpu_renderer *gr)
{
    nr_q_set_batch_hooks(nr_imm_worker_call, nr_imm_batch_flush, nr_imm_batch_tick);   /* (drains first) */
    g_state = state;
    g_gr = gr;
}
struct gpu_renderer *nr_gs_device(void) { return g_gr; }
nr_gs *nr_gs_state(void) { return g_state; }

/* ---- the description and the field parity ---- */
static uint64_t g_desc[16];   /* nr_present_desc (nr_target.h); zero words = power-on (no description yet) */
static uint32_t g_field;
static struct { uint64_t lists, list_items, refused, reads, read_fail, shows, envs; } g_ds;
int nr_gs_movie;          /* (nr_gs.h) a movie is playing, in stream order */
uint32_t nr_gs_fields;    /* (nr_gs.h) fields so far, in stream order */

const uint64_t *nr_display_block(void) { return g_desc; }
uint64_t *nr_display_block_w(void) { return g_desc; }
uint32_t nr_display_field(void) { return g_field & 1u; }
int nr_vsync_field(void) { return (int)(g_field & 1u); }
void nr_display_field_tick(void *unused)
{
    /* an interlaced scan alternates the field it shows; a progressive one always shows field 0 */
    (void)unused;
    if (nr_present_valid(g_desc) ? ((const nr_present_desc *)(const void *)g_desc)->interlace : (int)(g_desc[2] & 1)) g_field ^= 1u;
    else g_field = 0;
}
#if !(defined(RG_NATIVE_ONLY) && RG_NATIVE_ONLY)
/* the oracle twin: the display stays its GS model's (its privileged registers, through the oracle bus) */
unsigned long long rg_gs_reg_r64(unsigned int reg);
void rg_gs_reg_w64(unsigned int reg, unsigned long long v);
void nr_display_off(void) { rg_gs_reg_w64(0, rg_gs_reg_r64(0) & ~3ull); }
#else
void nr_display_off(void)
{
    nr_present_desc *d = nr_present_valid(g_desc) ? (nr_present_desc *)(void *)g_desc : NULL;
    if (d) { d->layer[0].en = 0; d->layer[1].en = 0; }
    else g_desc[0] &= ~3ull;   /* (power-on words, no description yet) */
}
#endif

#if DISP_DEV
/* the draw state, palette sets and vertex attributes as at power-on (worker, in stream order) */
static void w_reset(void *user, const void *data)
{
    (void)user; (void)data;
    nr_ip_w_reset();   /* (the retained frames of interpolated presentation are void) */
    nr_draw_power_on();
    nr_texstore_reset();
    nr_imm_reset();
    if (g_state) memset(g_state->clut, 0, sizeof g_state->clut);
}
#endif
void nr_display_reset(void)
{
    memset(g_desc, 0, sizeof g_desc);
    nr_present_reset();
    g_field = 0;
#if DISP_DEV
    if (g_state) nr_q_call(w_reset, NULL, NULL, 0);
#endif
}
void nr_display_power_on(nr_gs *state)
{
    if (state) memset(state, 0, sizeof *state);
    memset(g_desc, 0, sizeof g_desc);
    g_field = 0;
#if DISP_DEV
    nr_draw_power_on();
    nr_texstore_reset();
#endif
    nr_imm_reset();
}

/* ---- save state ---- */
#define NDS_MAGIC 0x3150444Eu   /* "NDP1" (the draw state is E1's own section "nr_draw") */
#define NDS_DRAW 0u
size_t nr_display_ss_size(void) { return 16 + sizeof g_desc + 8 + NDS_DRAW + NR_IMM_SS_BYTES; }
int nr_display_ss_save(void *buf, size_t cap)
{
    uint8_t *p = (uint8_t *)buf;
    uint32_t h[4] = { NDS_MAGIC, (uint32_t)nr_display_ss_size(), (uint32_t)NDS_DRAW, NR_IMM_SS_BYTES };
    uint32_t f[2] = { g_field, 0 };
    if (cap < nr_display_ss_size()) return -1;
    memcpy(p, h, 16); p += 16;
    memcpy(p, g_desc, sizeof g_desc); p += sizeof g_desc;
    memcpy(p, f, 8); p += 8;
    nr_q_drain();
    nr_imm_ss_get(p);
    return (int)nr_display_ss_size();
}
void nr_display_ss_pre_load(void) {}
int nr_display_ss_load(const void *buf, size_t n)
{
    const uint8_t *p = (const uint8_t *)buf;
    uint32_t h[4], f[2];
    if (n < 16) return -1;
    memcpy(h, p, 16);
    if (h[0] != NDS_MAGIC || h[1] != (uint32_t)nr_display_ss_size() || h[2] != (uint32_t)NDS_DRAW || h[3] != NR_IMM_SS_BYTES ||
        n < nr_display_ss_size()) {
        fprintf(stderr, "save state: section nr_display has another layout (magic %08x, %u bytes): refused (states saved "
                        "before the display section existed do not load)\n", h[0], h[1]);
        return -1;
    }
    p += 16;
    memcpy(g_desc, p, sizeof g_desc); p += sizeof g_desc;
    memcpy(f, p, 8); p += 8;
    g_field = f[0];
    nr_q_drain();
    nr_imm_ss_set(p);
    return 0;
}
void nr_display_ss_post_load(void) {}

void nr_display_stats(FILE *f)
{
    if (!f) return;
    fprintf(f, "native display: descriptions shown %llu, draw environments %llu, state lists %llu (%llu items, refused %llu), "
               "read-backs %llu (failed %llu), field %u\n",
            (unsigned long long)g_ds.shows, (unsigned long long)g_ds.envs, (unsigned long long)g_ds.lists,
            (unsigned long long)g_ds.list_items, (unsigned long long)g_ds.refused, (unsigned long long)g_ds.reads,
            (unsigned long long)g_ds.read_fail, (unsigned)g_field);
}

#if defined(RG_NATIVE_ONLY) && RG_NATIVE_ONLY
/* ==================================================================================== the game boundary (rg_disp.h)
 * The game's structs as the retail library laid them out (game data): a display struct is five words (mode, scan,
 * buffer, window, background); a draw environment is a header qword (count in bits 0-14) and (word, kind) pairs. */
typedef struct disp_env { uint64_t mode, scan, buffer, window, bg; } disp_env;          /* 0x28 */
typedef struct draw_env { uint64_t target, k_target, depth, k_depth, offset, k_offset, scissor, k_scissor,
                          attr_sel, k_attr_sel, clamp, k_clamp, dither, k_dither, test, k_test; } draw_env;   /* 0x80 */
typedef struct clear_env { uint64_t testa, k_testa, prim, k_prim, color, k_color, v0, k_v0, v1, k_v1, testb, k_testb; } clear_env;
typedef struct dbuff {
    disp_env disp[2];          /* 0x000 */
    uint64_t hdr0[2];          /* 0x050 */
    draw_env draw0;            /* 0x060 */
    clear_env clear0;          /* 0x0E0 */
    uint64_t hdr1[2];          /* 0x140 */
    draw_env draw1;            /* 0x150 */
    clear_env clear1;          /* 0x1D0 */
} dbuff;                       /* 0x230 */
typedef char dbuff_is_0x230[sizeof(dbuff) == 0x230 ? 1 : -1];
/* the word kinds the game's structs name (nr_draw.h NR_GW_* and the vertex kinds of nr_api.h) */
enum { K_PRIM = 0x00, K_COLOR = 0x01, K_VERTEX = 0x05, K_OFFSET = 0x18, K_ATTR_SEL = 0x1A, K_SCISSOR = 0x40,
       K_DITHER = 0x45, K_CLAMP = 0x46, K_TEST = 0x47, K_TARGET = 0x4C, K_DEPTH = 0x4E };
/* kinds a state list must not carry (events, transfers, the hardware register door, markers): the list is refused */
static int kind_refused(uint32_t k) { return k == 0x60 || k == 0x61 || k == 0x62 || k == 0x53 || k == 0x54 || k == 0x7E; }

/* the scan mode the game set (retail's parameter block: interlace, output mode, field / frame) */
static struct { int16_t inter, omode, ff; } g_mode = { 1, 2, 1 };

int rg_disp_reset(int inter, int omode, int ffmode)
{
    nr_display_reset();
    g_mode.inter = (int16_t)inter;
    g_mode.omode = (int16_t)omode;
    g_mode.ff = (int16_t)((short)ffmode != 0);
    nr_present_scan((short)inter & 1, (short)ffmode & 1);
    return 0;
}
void rg_disp_paths_reset(void) {}   /* (nothing is in flight: the immediate draws are records) */

static void disp_defaults(disp_env *disp, short psm, short w, short h, short dx, short dy)
{
    int inter = g_mode.inter, ff = g_mode.ff, omode = (uint16_t)g_mode.omode;
    disp->mode = 0x66;
    disp->scan = inter == 0 ? 2 : ff != 0 ? 3 : 1;
    disp->buffer = ((uint64_t)(psm & 0xF) << 15) | ((uint64_t)(((w + 63) >> 6) & 0x3F) << 9);
    if (omode == 2 || omode == 3) {
        int32_t magh = w ? (w + 0x9FF) / w : 0;
        int32_t x0 = omode == 2 ? 0x27C : 0x290, ydx, dh;
        uint64_t vdx, vdy;
        if ((uint16_t)inter == 1) {
            ydx = omode == 2 ? 0x32 : 0x48;
            dh = ff ? 2 * h - 1 : h - 1;
        } else {
            ydx = omode == 2 ? 0x19 : 0x24;
            dh = h - 1;
        }
        vdy = (uint64_t)((dy + ydx) & 0xFFF);
        vdx = (uint64_t)((magh * dx + x0) & 0xFFF);
        disp->window = vdx | (vdy << 12) | ((uint64_t)(uint32_t)(magh - 1) << 23) | ((uint64_t)(uint32_t)(magh * w - 1) << 32) |
                       ((uint64_t)(uint32_t)dh << 44);
    } else if (omode == 0x50) {
        uint64_t vdx = (uint64_t)((((0x2D0 - w) / 2) * 2 + dx * 2 + 0xE8) & 0xFFF);
        uint64_t vdy = (uint64_t)((dy + 0x23) & 0xFFF);
        disp->window = vdx | 0x800000u | (vdy << 12) | ((uint64_t)(uint32_t)(2 * w - 1) << 32) | ((uint64_t)(uint32_t)(h - 1) << 44);
    } else {
        fprintf(stderr, "rg_disp_env_defaults: invalid output mode %d\n", omode);
    }
    disp->bg = 0;
}
static short depth_addr(short psm, short w, short h)
{
    int32_t wp = (w + 63 > -1 ? w + 63 : w + 126) >> 6;
    int32_t hp = (psm & 2) ? (h + 63 > -1 ? h + 63 : h + 126) >> 6 : (h + 31 > -1 ? h + 31 : h + 62) >> 5;
    int32_t pages = wp * hp;
    int field_mode = g_mode.inter == 1 && g_mode.ff == 0;
    return field_mode ? (short)pages : (short)(pages << 1);
}
static int draw_defaults(draw_env *draw, short psm, short w, short h, short ztest, short zpsm)
{
    uint64_t zb = (uint64_t)(uint32_t)(int32_t)depth_addr(psm, w, h);
    draw->k_target = K_TARGET;
    draw->target = ((uint64_t)(((w + 63) >> 6) & 0x3F) << 16) | ((uint64_t)(psm & 0xF) << 24);
    draw->k_depth = K_DEPTH;
    zb = (uint64_t)(int64_t)(int16_t)zb;   /* (the retail value: sign-extended from 16 bits) */
    draw->depth = zb | ((uint64_t)(zpsm & 0xF) << 24) | (ztest == 0 ? 1ull << 32 : 0);
    draw->offset = ((uint64_t)(int64_t)(0x800 - (w >> 1)) << 4) | ((uint64_t)(int64_t)(0x800 - (h >> 1)) << 36);
    draw->k_offset = K_OFFSET;
    draw->scissor = ((uint64_t)(int64_t)(w - 1) << 16) | ((uint64_t)(int64_t)(h - 1) << 48);
    draw->k_scissor = K_SCISSOR;
    draw->attr_sel |= 1;
    draw->k_attr_sel = K_ATTR_SEL;
    draw->clamp |= 1;
    draw->k_clamp = K_CLAMP;
    draw->k_dither = K_DITHER;
    if (psm & 2) draw->dither |= 1;
    else draw->dither &= ~1ull;
    draw->k_test = K_TEST;
    draw->test = ztest ? (((uint64_t)(ztest & 3) << 17) | 0x10000) : 0x30000;
    return 8;
}
static void clear_defaults(clear_env *cp, short ztest, short x, short y, short w, short h)
{
    cp->testa = 0x30000;
    cp->k_testa = K_TEST;
    cp->prim = 6;   /* sprites */
    cp->k_prim = K_PRIM;
    cp->color = 0x3F800000ull << 32;
    cp->k_color = K_COLOR;
    cp->v0 = (uint64_t)(int64_t)(x << 4) | ((uint64_t)(int64_t)(y << 4) << 16);
    cp->k_v0 = K_VERTEX;
    cp->v1 = (uint64_t)(int64_t)((x + w) << 4) | ((uint64_t)(int64_t)((y + h) << 4) << 16);
    cp->k_v1 = K_VERTEX;
    cp->testb = ztest ? (((uint64_t)(ztest & 3) << 17) | 0x10000) : 0x30000;
    cp->k_testb = K_TEST;
}
/* the header of a draw environment block: count, end of the block, one (word, kind) pair per entry */
static void env_header(uint64_t *hdr, int clear)
{
    hdr[0] = (uint64_t)(clear ? 14 : 8) | 0x8000 | (1ull << 60);
    hdr[1] = 0xE;
}
void rg_disp_dbuff_defaults(void *dbuff_, int psm, int w, int h, int ztest, int zpsm, int clear)
{
    dbuff *db = (dbuff *)dbuff_;
    short zb;
    disp_defaults(&db->disp[0], (short)psm, (short)w, (short)h, 0, 0);
    disp_defaults(&db->disp[1], (short)psm, (short)w, (short)h, 0, 0);
    draw_defaults(&db->draw0, (short)psm, (short)w, (short)h, (short)ztest, (short)zpsm);
    draw_defaults(&db->draw1, (short)psm, (short)w, (short)h, (short)ztest, (short)zpsm);
    if ((short)clear) {
        short cx = (short)(0x800 - ((short)w >> 1)), cy = (short)(0x800 - ((short)h >> 1));
        clear_defaults(&db->clear0, (short)ztest, cx, cy, (short)w, (short)h);
        clear_defaults(&db->clear1, (short)ztest, cx, cy, (short)w, (short)h);
    }
    env_header(db->hdr0, (short)clear);
    env_header(db->hdr1, (short)clear);
    zb = depth_addr((short)psm, (short)w, (short)h);
    /* field mode, or progressive: the second buffer starts half a depth allocation in (the first draw environment's
     * target and the second display struct's buffer) */
    if ((g_mode.inter == 1 && g_mode.ff == 0) || g_mode.inter == 0) {
        uint64_t base = (uint64_t)((zb >> 1) & 0x1FF);
        db->draw0.target = (db->draw0.target & ~0x1FFull) | base;
        db->disp[1].buffer = (db->disp[1].buffer & ~0x1FFull) | base;
    }
}
void rg_disp_env_defaults(void *disp, int psm, int w, int h, int dx, int dy)
{
    disp_defaults((disp_env *)disp, (short)psm, (short)w, (short)h, (short)dx, (short)dy);
}
int rg_draw_env_defaults(void *draw, int psm, int w, int h, int ztest, int zpsm)
{
    return draw_defaults((draw_env *)draw, (short)psm, (short)w, (short)h, (short)ztest, (short)zpsm);
}
void rg_disp_show(const void *disp)
{
    const disp_env *d = (const disp_env *)disp;
    nr_present_env(d->mode, d->scan, d->buffer, d->window, d->bg);   /* the description only */
    g_ds.shows++;
}

/* a (word, kind) list from game data as an immediate-draw record, run at the call in stream order */
static void run_list(const uint64_t *pairs, int n)
{
    int k;
    for (k = 0; k < n; k++)
        if (kind_refused((uint32_t)(pairs[2 * k + 1] & 0xFF))) { g_ds.refused++; return; }
    g_ds.lists++;
    g_ds.list_items += (uint64_t)n;
    nr_imm_queue(nr_imm_rec_from_game(pairs, n, 1));
}
void rg_draw_env(const void *env)
{
    /* a block in game memory: its header qword (count, the format the retail library wrote) and the pairs */
    const uint8_t *b = (const uint8_t *)env;
    uint32_t a = (uint32_t)(uintptr_t)env, w[4], n;
    if (a < 0x10000u || (a & 0x80000000u)) { g_ds.refused++; return; }
    memcpy(w, b, 16);
    n = w[0] & 0x7FFFu;
    if ((w[1] >> 26) != 0x04u || (w[1] & 0x4000u) || (w[0] & 0xFFFF0000u) || w[2] != 0xEu || w[3] != 0 || !(w[0] & 0x8000u) || !n) {
        g_ds.refused++;
        return;
    }
    g_ds.envs++;
    run_list((const uint64_t *)(const void *)(b + 16), (int)n);
}
void rg_disp_swap(void *dbuff_, int id)
{
    dbuff *db = (dbuff *)dbuff_;
    rg_disp_show(&db->disp[id & 1]);
    rg_draw_env(id & 1 ? (const void *)db->hdr1 : (const void *)db->hdr0);
}
void rg_gs_drain(void) {}   /* (the immediate draws are records in stream order: nothing is ever in flight) */

#if DISP_DEV
int rg_gs_read_rect(void *dst, int bp, int bw, int psm, int x, int y, int w, int h)
{
    nr_texref r;
    int rc;
    memset(&r, 0, sizeof r);
    r.base = (uint32_t)(uint16_t)(short)bp & 0x3FFFu;
    r.stride = (uint16_t)(((uint32_t)(short)bw & 0x3Fu) << 6);
    r.fmt = nr_tf_from_game((uint32_t)psm);
    g_ds.reads++;
    if (!nr_tf_bpp(r.fmt)) return 0;   /* (a format the library computes no size for: nothing is read) */
    rc = nr_texstore_read(&r, (short)x & 0x7FF, (short)y & 0x7FF, (short)w & 0xFFF, (short)h & 0xFFF, dst, 0);
    if (rc) g_ds.read_fail++;
    return rc;
}
#else
int rg_gs_read_rect(void *dst, int bp, int bw, int psm, int x, int y, int w, int h)
{
    (void)dst; (void)bp; (void)bw; (void)psm; (void)x; (void)y; (void)w; (void)h;
    g_ds.read_fail++;
    return -1;
}
#endif
void rg_disp_copy(const unsigned long long *ad, int n)
{
    if (n <= 0 || n > 255) return;
    run_list((const uint64_t *)ad, n);
}
int rg_draw_env_place(void *place, const void *env)
{
    /* the draw environment block DrawEnvWritePacket_157460 copies: eight entries, the end flag set */
    uint32_t w[4], id;
    nr_cmd c;
    if (!nr_imm_on() || !place) return 0;
    memcpy(w, env, 16);
    if (w[0] != 0x00008008u || w[1] != 0x10000000u || w[2] != 0xEu || w[3] != 0) { g_ds.refused++; return 0; }
    id = nr_imm_rec_from_game((const uint64_t *)(const void *)((const uint8_t *)env + 16), 8, 0);
    if (!id) { g_ds.refused++; return 0; }
    memset(&c, 0, sizeof c);
    c.kind = NR_CMD_STATE;
    c.flags = NR_RECF_LAST;   /* (the record ends the environment's list) */
    c.id = id;
    c.span = 16;
    rg_fl_put(rg_fl_list_of(place), &c);
    g_ds.envs++;
    return 1;
}
#endif
