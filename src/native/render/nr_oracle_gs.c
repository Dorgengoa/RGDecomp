/* SPDX-License-Identifier: CC0-1.0 */
/* The oracle twin's frame-list consumer (lane orc, 2026-11-21; docs/NATIVE-RENDER.md "Oracle twin adapter").
 *
 * rg-game runs the typed frame list (nr_fx.c) on the native renderer.  The oracle twin (rg-game-oracle, the PCSX2-faithful
 * reference with the GS / VIF1 / VU1 / DMAC models of src/ps2) runs the SAME typed list, in the same order, but turns each
 * record into what the PS2 received for it:
 *   - an immediate-draw record (draw state, primitive batch, copy, palette, game state lists: nr_imm.c) -> its items as GS
 *     register writes (the exact inverse of their decode, nr_api_item_enc) in one A+D GIF packet on PATH2;
 *   - an upload (nr_texstore_upload_at's payload) -> BITBLTBUF / TRXPOS / TRXREG / TRXDIR and the texels as IMAGE data;
 *   - a nested list nobody named -> the game's own DMA chain at that address (the draw environment packet the oracle's
 *     libgraph writes, the VU1 microcode packets, material packets), walked tag by tag into the VIF1 model (VU1 runs its
 *     programs, XGKICK and DIRECT reach the GS model);
 *   - a typed 3D draw -> nr_orc3d.c (the VU1 model fed with the draw's microcode pieces, constants and mesh packet).
 * Everything here is compiled only into the oracle twin's renderer library (RG_NATIVE_ONLY = 0): rg-game's clone of
 * rg_native_render compiles this file to nothing.  $RG_ORC=0: off (the earlier oracle: the list runs only in native mode
 * and draws nothing of its own). */
#if !(defined(RG_NATIVE_ONLY) && RG_NATIVE_ONLY)
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nr_api.h"
#include "nr_imm.h"
#include "nr_draw.h"
#include "nr_texstore.h"
#include "nr_oracle_gs.h"
#include "nr_orc_vu.h"
#include "nr_mem.h"   /* nr_game_ptr: the checked translation of a game address */
#include "gs.h"
#include "../../ps2/vif/vif.h"

/* the oracle's models, bound by the runtime (runtime.c, graphics init): no link-time reference to the runtime or the game
 * (the tests link this library without them) */
static gs_state *g_gs;
static vif_state *g_vif1;
void nr_orc_bind(void *gs, void *vif1) { g_gs = (gs_state *)gs; g_vif1 = (vif_state *)vif1; }

int nr_orc_on(void)
{
    static int on = -1;
    if (on < 0) { const char *e = getenv("RG_ORC"); on = !(e && e[0] == '0'); }
    return on;
}

static struct {
    uint64_t recs, recs_stale, items, regs, vtx_nodraw, packets, uploads, upload_qw, upload_bad, chains, chain_tags,
             chain_qw, chain_bad, chain_deep, draws3d, uploads_px, presents, vif_err;
    uint32_t bad_at[8], nbad;
} g_o;

static gs_state *gs_of(void) { return g_gs; }
static vif_state *vif1_of(void) { return g_vif1; }

/* ---- one A+D packet on PATH2 ---------------------------------------------------------------------------------- */
#define AD_MAX 4096
static uint64_t g_ad[2 * (AD_MAX + 1)];
static uint32_t g_adn;
static void ad_flush(void)
{
    gs_state *gs = gs_of();
    if (!g_adn) return;
    g_ad[0] = (uint64_t)g_adn | (1ull << 15) | (1ull << 60);   /* NLOOP, EOP, PACKED, NREG 1 */
    g_ad[1] = 0xE;                                             /* A+D */
    if (gs) gs_gif_write(gs, GS_PATH2, g_ad, g_adn + 1);
    g_o.packets++;
    g_adn = 0;
}
/* $RG_ORC_LOG=file: every register write but vertex data, uploads and walked chains (debugging; tools: orclog.py) */
static FILE *g_log;
static unsigned g_lf, g_lf_a, g_lf_b = ~0u;   /* frame lists begun; $RG_ORC_LOG_FRAMES=a-b: the ones logged */
static int log_on(void)
{
    static int on = -1;
    if (on < 0) {
        const char *e = getenv("RG_ORC_LOG"), *r = getenv("RG_ORC_LOG_FRAMES");
        on = e && e[0] && (g_log = fopen(e, "w")) != NULL;
        if (r && *r) { char *x = NULL; g_lf_a = (unsigned)strtoul(r, &x, 0); g_lf_b = x && *x == '-' ? (unsigned)strtoul(x + 1, NULL, 0) : g_lf_a; }
    }
    return on && g_lf >= g_lf_a && g_lf <= g_lf_b;
}
void nr_orc_log_frame(void) { g_lf++; if (log_on()) fprintf(g_log, "F %u\n", g_lf); }
void nr_orc_ad(uint32_t reg, uint64_t word)
{
    if (log_on() && reg > 5 && reg != 0x3F) fprintf(g_log, "R %02X %016llX\n", reg, (unsigned long long)word);
    if (g_adn == AD_MAX) ad_flush();
    g_adn++;
    g_ad[2 * g_adn] = word;
    g_ad[2 * g_adn + 1] = reg & 0xFFu;
    g_o.regs++;
}
void nr_orc_ad_flush(void) { ad_flush(); }

/* ---- immediate-draw records ------------------------------------------------------------------------------------ */
static void rec_item(void *user, const nr_api_item *it, int nodraw)
{
    uint32_t reg;
    uint64_t w;
    (void)user;
    g_o.items++;
    if (it->op == NRA_NOP || it->op == NRA_MARK || it->op == 0xFFu) return;   /* (no register: the native marker) */
    if (nodraw && (it->op == NRA_VTX || it->op == NRA_VTXF)) { g_o.vtx_nodraw++; return; }
    nr_api_item_enc(it, &reg, &w);
    if (reg > 0x7Fu || reg == NRA_NOP) return;
    nr_orc_ad(reg, w);
}
void nr_orc_rec(uint32_t id)
{
    if (log_on()) fprintf(g_log, "Q %u\n", id);
    g_o.recs++;
    if (nr_imm_rec_walk(id, rec_item, NULL) < 0) g_o.recs_stale++;
    ad_flush();
}

/* ---- uploads ---------------------------------------------------------------------------------------------------- */
void nr_orc_upload(const void *payload)
{
    nr_tsr_upload u;
    gs_state *gs = gs_of();
    uint32_t need, n, left, src;
    int bpp;
    uint64_t tag[2];
    if (!payload) { g_o.upload_bad++; return; }
    memcpy(&u, payload, sizeof u);
    bpp = nr_tf_bpp(u.area.fmt);
    if (u.magic != NR_TSR_MAGIC || !bpp || u.w <= 0 || u.h <= 0 || !gs) { g_o.upload_bad++; return; }
    nr_orc_ad(GS_BITBLTBUF, ((uint64_t)(u.area.base & 0x3FFF) << 32) | ((uint64_t)((u.area.stride >> 6) & 0x3F) << 48) |
                            ((uint64_t)(nr_tf_to_game(u.area.fmt) & 0x3F) << 56));
    nr_orc_ad(GS_TRXPOS, ((uint64_t)((uint32_t)u.x & 0x7FF) << 32) | ((uint64_t)((uint32_t)u.y & 0x7FF) << 48));
    nr_orc_ad(GS_TRXREG, (uint64_t)((uint32_t)u.w & 0xFFF) | ((uint64_t)((uint32_t)u.h & 0xFFF) << 32));
    nr_orc_ad(GS_TRXDIR, 0);
    ad_flush();
    /* the texels the game's reference covers (its REF tags moved avail / 16 qwords), at most the rectangle */
    need = (uint32_t)(((uint64_t)(uint32_t)u.w * (uint32_t)u.h * (uint32_t)bpp + 127u) / 128u);
    left = u.avail / 16u;
    if (left > need) left = need;
    src = u.src;
    g_o.uploads++;
    if (log_on()) fprintf(g_log, "U src %08X avail %u qw %u\n", u.src, u.avail, left);
    while (left) {
        n = left > 0x7FFFu ? 0x7FFFu : left;
        tag[0] = (uint64_t)n | (2ull << 58) | (left == n ? (1ull << 15) : 0);   /* IMAGE, EOP on the last */
        tag[1] = 0;
        {
            const uint8_t *d = nr_game_ptr(src, n * 16u);
            if (!d) { g_o.upload_bad++; break; }
            gs_gif_write(gs, GS_PATH2, tag, 1);
            gs_gif_write(gs, GS_PATH2, d, n);
        }
        g_o.upload_qw += n;
        src += n * 16u;
        left -= n;
    }
}

/* a host image (the movie frame, nr_tex_update): straight into the GS model on PATH3 as the retail VoBuf upload's
 * channel-2 transfer was, without the DMAC model (no completion: the port's movie service has no game handler on it) */
int nr_orc_upload_px(uint32_t base, uint32_t stride, uint32_t fmt, int x, int y, int w, int h, const void *px, int row_bytes)
{
    gs_state *gs = gs_of();
    int bpp = nr_tf_bpp(fmt), r;
    uint32_t rb = (uint32_t)(((uint64_t)(uint32_t)w * (uint32_t)bpp + 7u) / 8u), total, n, left;
    uint8_t *buf;
    uint64_t tag[2];
    if (!gs || !bpp || w <= 0 || h <= 0 || !px) return 0;
    total = (rb * (uint32_t)h + 15u) & ~15u;
    buf = (uint8_t *)calloc(1, total);
    if (!buf) return 0;
    for (r = 0; r < h; r++) memcpy(buf + (size_t)r * rb, (const uint8_t *)px + (size_t)r * (size_t)row_bytes, rb);
    ad_flush();
    g_adn = 0;
    {
        uint64_t q[10];
        q[0] = 4 | (1ull << 15) | (1ull << 60); q[1] = 0xE;
        q[2] = ((uint64_t)(base & 0x3FFF) << 32) | ((uint64_t)((stride >> 6) & 0x3F) << 48) | ((uint64_t)(nr_tf_to_game(fmt) & 0x3F) << 56);
        q[3] = GS_BITBLTBUF;
        q[4] = ((uint64_t)((uint32_t)x & 0x7FF) << 32) | ((uint64_t)((uint32_t)y & 0x7FF) << 48); q[5] = GS_TRXPOS;
        q[6] = (uint64_t)((uint32_t)w & 0xFFF) | ((uint64_t)((uint32_t)h & 0xFFF) << 32); q[7] = GS_TRXREG;
        q[8] = 0; q[9] = GS_TRXDIR;
        gs_gif_write(gs, GS_PATH3, q, 5);
    }
    for (left = total / 16u, n = 0; left; left -= n) {
        const uint8_t *d = buf + (size_t)(total / 16u - left) * 16u;
        n = left > 0x7FFFu ? 0x7FFFu : left;
        tag[0] = (uint64_t)n | (2ull << 58) | (left == n ? (1ull << 15) : 0);
        tag[1] = 0;
        gs_gif_write(gs, GS_PATH3, tag, 1);
        gs_gif_write(gs, GS_PATH3, d, n);
    }
    free(buf);
    g_o.uploads_px++;
    return 1;
}

/* the display's merge circuit (GsDbufPutEnv_144150's register writes, nr_present_antiflicker / _single in the native
 * build): PMODE and, for the anti-flicker blend, circuit 1 one row shorter over the same buffer */
int nr_orc_present(int antiflicker, uint64_t buffer, uint64_t window)
{
    gs_state *gs = gs_of();
    if (!gs || !nr_orc_on()) return 0;
    if (antiflicker) {
        gs_write_priv(gs, 0x12000000u, 0x7F23);
        gs_write_priv(gs, 0x12000070u, buffer);
        gs_write_priv(gs, 0x12000080u, window);
    } else gs_write_priv(gs, 0x12000000u, 0xFF22);
    g_o.presents++;
    return 1;
}

/* ---- the game's own DMA chains (a nested list nobody named) ------------------------------------------------------ */
static void vif_feed(vif_state *v, const uint32_t *w, size_t n)
{
    while (n) {
        size_t k = vif_write(v, w, n);
        if (k >= n) break;
        v->irq = 0;   /* (an i bit inside a nested chain: the walk goes on, as the channel does after the stall) */
        w += k;
        n -= k;
        if (!k) break;
    }
    if (v->error[0] || (v->vu && v->vu->error[0])) {   /* (the models' own error text: counted, the first few logged) */
        g_o.vif_err++;
        if (g_o.vif_err <= 8) fprintf(stderr, "oracle adapter: VIF1/VU1: %s %s\n", v->error, v->vu ? v->vu->error : "");
        v->error[0] = 0;
        if (v->vu) v->vu->error[0] = 0;
    }
}
void nr_orc_log(const char *line) { if (log_on()) fputs(line, g_log); }
int nr_orc_logging(void) { return log_on(); }
/* (debugging, $RG_ORC_LOG) the first qwords of each XGKICK packet while a 3D draw's mesh packet runs */
static vu_gif_sink_fn g_ksink;
static void *g_kuser;
static unsigned g_kn;
static void kick_log(void *user, const uint8_t *data, uint32_t bytes, uint32_t vu_addr)
{
    uint32_t q;
    if (g_kn++ < 2) {
        fprintf(g_log, "X addr %X bytes %u\n", vu_addr, bytes);
        for (q = 0; q < 8 && q * 16 < bytes; q++) {
            const uint32_t *w = (const uint32_t *)(data + q * 16);
            fprintf(g_log, "  %08X %08X %08X %08X\n", w[0], w[1], w[2], w[3]);
        }
    }
    g_ksink(user, data, bytes, vu_addr);
}
void nr_orc_kicklog(int on)
{
    vif_state *v = vif1_of();
    if (!v || !v->vu || !log_on()) return;
    if (on && v->vu->gif_sink != kick_log) { g_ksink = v->vu->gif_sink; g_kuser = v->vu->gif_user; v->vu->gif_sink = kick_log; g_kn = 0; }
    else if (!on && v->vu->gif_sink == kick_log) v->vu->gif_sink = g_ksink;
}
/* VU1 program starts, XGKICKs, their bytes, instruction pairs (the 3D log's per-draw deltas) */
void nr_orc_vustat(uint64_t out[4])
{
    vif_state *v = vif1_of();
    memset(out, 0, 4 * sizeof out[0]);
    if (!v || !v->vu) return;
    out[0] = v->vu->stats.runs; out[1] = v->vu->stats.xgkicks; out[2] = v->vu->stats.xgkick_bytes; out[3] = v->vu->stats.pairs;
}
void nr_orc_vif(const uint32_t *words, uint32_t n) { vif_state *v = vif1_of(); ad_flush(); if (v) vif_feed(v, words, n); }
static int tag_ok(uint32_t lo)
{
    return (lo & 0x0FFF0000u) == 0;   /* (the unused bits and PCE clear: a tag the game wrote) */
}
int nr_orc_chain(uint32_t addr)
{
    vif_state *v = vif1_of();
    uint32_t stack[2], sp = 0, ntag = 0;
    if (!v || !addr || (addr & 15u)) { g_o.chain_bad++; return -1; }
    ad_flush();
    g_o.chains++;
    if (log_on()) fprintf(g_log, "C %08X\n", addr);
    for (;;) {
        const uint32_t *t = (const uint32_t *)nr_game_ptr(addr, 16u);
        uint32_t lo = t ? t[0] : 0x0FFF0000u, qwc = lo & 0xFFFFu, id = (lo >> 28) & 7u, a = t ? t[1] & 0x7FFFFFF0u : 0,
                 data = addr + 16u, next = 0;
        int end = 0;
        if (!t || !tag_ok(lo) || ++ntag > 65536u) {
            g_o.chain_bad++;
            if (g_o.nbad < 8) g_o.bad_at[g_o.nbad++] = addr;
            return -1;
        }
        g_o.chain_tags++;
        vif_feed(v, t + 2, 2);   /* (TTE: the tag's upper half goes to the VIF) */
        switch (id) {
        case 0: data = a; end = 1; break;                                  /* REFE */
        case 1: next = data + qwc * 16u; break;                            /* CNT */
        case 2: next = a; break;                                           /* NEXT */
        case 3: case 4: data = a; next = addr + 16u; break;                /* REF, REFS */
        case 5:                                                            /* CALL */
            if (sp >= 2) { g_o.chain_deep++; return -1; }
            stack[sp++] = data + qwc * 16u;
            next = a;
            break;
        case 6:                                                            /* RET */
            if (sp) next = stack[--sp];
            else end = 1;
            break;
        default: end = 1; break;                                           /* END */
        }
        if (qwc) {
            const uint32_t *dp = (const uint32_t *)nr_game_ptr(data, qwc * 16u);
            if (!dp) { g_o.chain_bad++; return -1; }
            vif_feed(v, dp, (size_t)qwc * 4u);
        }
        g_o.chain_qw += qwc;
        if (end) return 0;
        addr = next;
    }
}

void nr_orc_stats(FILE *f)
{
    unsigned i;
    if (!f || !nr_orc_on()) return;
    fprintf(f, "oracle adapter (lane orc): records %llu (stale %llu, %llu items, %llu register writes, %llu vertices of state lists "
               "left out), A+D packets %llu; uploads %llu (%llu qwords, refused %llu); game chains walked %llu (%llu tags, %llu "
               "qwords; refused %llu, nested too deep %llu); typed 3D draws %llu; host images (movie frames) %llu, display merges %llu; VIF1 / VU1 errors %llu\n",
            (unsigned long long)g_o.recs, (unsigned long long)g_o.recs_stale, (unsigned long long)g_o.items,
            (unsigned long long)g_o.regs, (unsigned long long)g_o.vtx_nodraw, (unsigned long long)g_o.packets,
            (unsigned long long)g_o.uploads, (unsigned long long)g_o.upload_qw, (unsigned long long)g_o.upload_bad,
            (unsigned long long)g_o.chains, (unsigned long long)g_o.chain_tags, (unsigned long long)g_o.chain_qw,
            (unsigned long long)g_o.chain_bad, (unsigned long long)g_o.chain_deep, (unsigned long long)g_o.draws3d,
            (unsigned long long)g_o.uploads_px, (unsigned long long)g_o.presents, (unsigned long long)g_o.vif_err);
    for (i = 0; i < g_o.nbad; i++) fprintf(f, "oracle adapter: refused chain at %08X\n", g_o.bad_at[i]);
    nr_orc3d_stats(f);
}
void nr_orc_count3d(void) { g_o.draws3d++; }

#else
typedef int nr_oracle_gs_empty;   /* (rg-game: nothing) */
#endif
