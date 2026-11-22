/* SPDX-License-Identifier: CC0-1.0 */
/* The frame list (contract E2, port/rg_fl.h; docs/NATIVE-RENDER.md "Frame list (emurt)").
 *
 * The frame's draw list is a set of typed records (struct nr_cmd kinds: draw state, primitive batches, uploads,
 * copies, palettes, the display, markers, typed 3D draws, nested lists, list ends) named by their producers.  A record
 * is kept under its game list PLACE (where the game's list cursor stood when the game named it): the place is only a
 * hash key and an ordering key.  A list is the run of records from its first place in the game's list order (the
 * places ascending) up to its end record; a nested list is a child record naming the first place of another list and
 * runs where the child record stands.  So the records run in the order the game laid its list out, without any list
 * memory or size arithmetic.  The send (rg_fl_send, called by the game's list start Vif1DmaStart_15e070) runs the
 * frame's list.
 *
 * emurt (lane scene): the encoded record words of the earlier list, the successor rule computed from a record's size,
 * the nested-list return places and the NRCL save-state versions 1-4 are gone; every producer names typed records
 * (the word decoder of the transition, nr_fx_compat.c, is deleted).  A renderer record runs through the immediate-draw
 * worker queue (nr_imm_queue), an upload through the texture store (nr_texstore_run_cmd), in list order. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nr.h"
#include "nr_imm.h"   /* (emurt integ) nr_imm_rec_from_game, nr_imm_queue (gsin E3) */
#include "nr_texstore.h"   /* (emurt gsin r1) nr_texstore_run_cmd: an upload at its place */
#include "nr_api3d.h"   /* order tokens, census counters */
#include "nr_cmd.h"
#include "nr_fx.h"
#include "../../../include/port/rg_fl.h"   /* (rg_native_render has no include/ on its path) */
#if !(defined(RG_NATIVE_ONLY) && RG_NATIVE_ONLY)
#include "nr_oracle_gs.h"   /* (lane orc) the oracle twin's consumer of the list */
#endif
int nr_imm_on(void);   /* (emurt integ) gsin E3 switch (old level / flag queries) */

int nr_fx_on(void)
{
    static int on = -1;
    if (on < 0) {
        const char *e = getenv("RG_NR_FX");
        on = nr_mode() == NR_NATIVE && !(e && e[0] == '0');
    }
    return on;
}

/* the list runs whenever the native renderer mode is on (the shipping default).  (fixer r1) The oracle twin keeps and
 * runs the same typed list (as emufinal's oracle did through its chain adapter): its game files name records only
 * (no list words are written into game memory any more), so without the list its frames never end and the game
 * stalls at the title.  Its immediate-draw records are not drawn there (nr_imm.c has no device in that build). */
int nr_cl_on(void)
{
    static int m = -1;
#if defined(RG_NATIVE_ONLY) && RG_NATIVE_ONLY
    if (m < 0) m = nr_imm_on() ? 1 : 0;
#else
    if (m < 0) m = (nr_orc_on() || nr_mode() == NR_NATIVE) ? 1 : 0;   /* (lane orc) the GS-model adapter runs it in both modes */
#endif
    return m;
}
int nr_cmd_typed(void) { return nr_cl_on() == 1; }

/* ---- the records ------------------------------------------------------------------------------------------------ */
static struct {
    fl_rec *v;
    uint32_t n, cap;
    uint32_t *hk, *hs;          /* the index by place: place, generation stamp (slot valid when hs == gen) */
    int32_t *hv;
    uint32_t hcap, gen, list;
    uint32_t (*pay)[16];        /* upload payloads (fl_rec.pay = 1 + index) */
    uint32_t pn, pcap;
    uint32_t *ord;              /* the run's order: record indices by place */
    uint32_t ocap;
    uint64_t begun, runs, run_recs, run_children, run_ends, run_draws, run_cmds, run_marks, child_empty, empty_named,
             fb_foreign, fb_missing, fb_bad, fb_deep, ss_loaded, ss_skipped, ss_refused, puts, put_kind[16], put_fail;
    uint32_t miss_place, miss_n;
} g_fl;
static struct { uint64_t lists, fails, frame_ends; } g_snd;

static uint32_t fl_h(uint32_t a) { return (a >> 4) * 2654435761u; }
static int32_t fl_find(uint32_t a)
{
    uint32_t i;
    if (!g_fl.hcap || !g_fl.gen) return -1;
    for (i = fl_h(a) & (g_fl.hcap - 1);; i = (i + 1) & (g_fl.hcap - 1)) {
        if (g_fl.hs[i] != g_fl.gen) return -1;
        if (g_fl.hk[i] == a) return g_fl.hv[i];
    }
}
static int fl_hgrow(void)
{
    uint32_t nc = g_fl.hcap ? g_fl.hcap * 2 : 16384, k, i;
    uint32_t *hk = (uint32_t *)calloc(nc, 4), *hs = (uint32_t *)calloc(nc, 4);
    int32_t *hv = (int32_t *)calloc(nc, 4);
    if (!hk || !hs || !hv) { free(hk); free(hs); free(hv); return -1; }
    for (k = 0; k < g_fl.n; k++) {
        for (i = fl_h(g_fl.v[k].place) & (nc - 1); hs[i] == g_fl.gen; i = (i + 1) & (nc - 1)) {}
        hk[i] = g_fl.v[k].place; hs[i] = g_fl.gen; hv[i] = (int32_t)k;
    }
    free(g_fl.hk); free(g_fl.hs); free(g_fl.hv);
    g_fl.hk = hk; g_fl.hs = hs; g_fl.hv = hv; g_fl.hcap = nc;
    return 0;
}
/* the record at place (a new one, or the one already there: the game rewrote that list slot) */
fl_rec *nr_fl_slot(uint32_t a)
{
    int32_t k;
    uint32_t i;
    if (!g_fl.gen) g_fl.gen = 1;   /* (a record before the first begin: a state loaded inside a frame) */
    k = fl_find(a);
    if (k >= 0) return &g_fl.v[k];
    if (g_fl.n * 2 >= g_fl.hcap && fl_hgrow()) { g_fl.put_fail++; return NULL; }
    if (g_fl.n == g_fl.cap) {
        uint32_t nc = g_fl.cap ? g_fl.cap * 2 : 8192;
        fl_rec *nv = (fl_rec *)realloc(g_fl.v, (size_t)nc * sizeof *nv);
        if (!nv) { g_fl.put_fail++; return NULL; }
        g_fl.v = nv; g_fl.cap = nc;
    }
    for (i = fl_h(a) & (g_fl.hcap - 1); g_fl.hs[i] == g_fl.gen; i = (i + 1) & (g_fl.hcap - 1)) {}
    g_fl.hk[i] = a; g_fl.hs[i] = g_fl.gen; g_fl.hv[i] = (int32_t)g_fl.n;
    memset(&g_fl.v[g_fl.n], 0, sizeof g_fl.v[0]);
    g_fl.v[g_fl.n].place = a;
    return &g_fl.v[g_fl.n++];
}
uint32_t nr_fl_generation(void) { return g_fl.gen; }
const fl_rec *nr_fl_at(uint32_t place) { int32_t k = fl_find(place); return k < 0 ? NULL : &g_fl.v[k]; }
/* keep an upload's payload (the E1 arguments; M1: the upload command's four qwords) with its record */
int nr_fl_payload(fl_rec *r, const void *data, uint32_t bytes)
{
    if (bytes > 64) return -1;
    if (g_fl.pn == g_fl.pcap) {
        uint32_t nc = g_fl.pcap ? g_fl.pcap * 2 : 1024;
        uint32_t (*nv)[16] = (uint32_t (*)[16])realloc(g_fl.pay, (size_t)nc * 64);
        if (!nv) return -1;
        g_fl.pay = nv; g_fl.pcap = nc;
    }
    memset(g_fl.pay[g_fl.pn], 0, 64);
    memcpy(g_fl.pay[g_fl.pn], data, bytes);
    r->pay = ++g_fl.pn;
    return 0;
}
void nr_fl_count(const fl_rec *r) { g_fl.puts++; g_fl.put_kind[r->kind & 15]++; }

void nr_cl_begin(uint32_t list)
{
    if (!nr_cl_on()) return;
    g_fl.gen++;
    if (!g_fl.gen) {   /* (stamps wrapped: clear) */
        if (g_fl.hs) memset(g_fl.hs, 0, (size_t)g_fl.hcap * 4);
        g_fl.gen = 1;
    }
    g_fl.n = 0;
    g_fl.pn = 0;
    g_fl.list = list;
    g_fl.begun++;
#if !(defined(RG_NATIVE_ONLY) && RG_NATIVE_ONLY)
    if (nr_orc_on()) nr_orc_frame_begin();   /* (lane orc) */
#endif
}

/* an empty list: its first record is a plain end (no frame end); a nested list need not be named for it */
static int fl_empty(uint32_t target)
{
    const fl_rec *r;
    if (nr_cl_on() <= 0) return 0;
    r = nr_fl_at(target);
    if (r && r->kind == FL_END && !(r->flags & (FL_F_IRQ | FL_F_STOP))) { g_fl.empty_named++; return 1; }
    return 0;
}

/* ---- contract E2: typed records ------------------------------------------------------------------------------- */
rg_fl_list *rg_fl_list_of(void *game_place) { return (rg_fl_list *)game_place; }
static void put_typed(uint32_t place, const nr_cmd *c)
{
    fl_rec *r;
    if (!nr_cmd_typed() || !place || !c) return;
    r = nr_fl_slot(place);
    if (!r) return;
    r->pay = 0;
    r->flags = (c->flags & NR_RECF_LAST) ? FL_F_LAST : 0;
    r->id = c->id;
    r->aux = 0;
    switch (c->kind) {
    case NR_CMD_STATE: case NR_CMD_PRIMS: case NR_CMD_DISPLAY: case NR_CMD_COPY: case NR_CMD_PALETTE:
        r->kind = FL_REC; break;
    case NR_CMD_UPLOAD:
        r->kind = FL_UPLOAD;
        if (nr_fl_payload(r, c->u.raw, c->n ? c->n : 64)) r->kind = FL_BAD;
        break;
    case NR_CMD_MARKER: r->kind = c->id ? FL_REC : FL_MARK; break;
    case NR_CMD_DRAW3D: r->kind = FL_DRAW; break;
    case NR_CMD_LIST_END:
        r->kind = FL_END;
        if (c->flags & NR_RECF_FRAME_END) r->flags |= FL_F_IRQ | FL_F_STOP;
        break;
    default: r->kind = FL_BAD; break;
    }
    nr_fl_count(r);
}
void rg_fl_put(rg_fl_list *list, const nr_cmd *rec) { put_typed((uint32_t)(uintptr_t)list, rec); }
void rg_fl_child(rg_fl_list *list, rg_fl_list *child)
{
    fl_rec *r;
    if (!nr_cmd_typed() || !list) return;
    r = nr_fl_slot((uint32_t)(uintptr_t)list);
    if (!r) return;
    r->kind = FL_CHILD; r->flags = 0; r->id = (uint32_t)(uintptr_t)child; r->aux = 0; r->pay = 0;
    nr_fl_count(r);
}

/* ---- the game-facing names (port/rg_fl.h C3), as typed records ------------------------------------------------- */
static void put_simple(void *place, uint16_t kind, uint16_t flags, uint32_t id)
{
    fl_rec *r;
    if (!nr_cmd_typed() || !place) return;
    r = nr_fl_slot((uint32_t)(uintptr_t)place);
    if (!r) return;
    r->kind = kind; r->flags = flags; r->id = id; r->aux = 0; r->pay = 0;
    nr_fl_count(r);
}
void rg_fl_draw(void *list_place, unsigned int order_token) { put_simple(list_place, FL_DRAW, 0, order_token); }
void rg_fl_sub(void *list_place, unsigned int sublist_id) { put_simple(list_place, FL_CHILD, 0, sublist_id); }
/* the end of the frame is carried by the list's end record (rg_fl_end): the send that runs it raises the completion */
void rg_fl_end_frame(void) {}
void rg_fl_begin(unsigned int list) { nr_cl_begin(list); }
int rg_fl_sub_empty(unsigned int sublist_id) { return fl_empty(sublist_id); }
void rg_fl_sub_end(void *list_place, unsigned int payload_qw) { (void)payload_qw; put_simple(list_place, FL_END, 0, 0); }
void rg_fl_none(void *list_place) { put_simple(list_place, FL_MARK, 0, 0); }
void rg_fl_state(void *list_place, const unsigned long long *ad, int n, int last)
{
    uint32_t id;
    if (!nr_cmd_typed() || !nr_imm_on() || !list_place || n < 1 || n > 16) return;
    id = nr_imm_rec_from_game((const uint64_t *)ad, n, 0);
    if (!id) return;
    put_simple(list_place, FL_REC, last ? FL_F_LAST : 0, id);
}
/* DmaPktPushQword: the qword a model / effect emitter pushes is a list record only when it is an order token (built by
 * nr_api3d_token in its locals): a typed draw */
int rg_fl_qword(void *list_place, const void *qw)
{
    uint32_t id;
    if (!nr_cmd_typed() || !qw || !nr_api3d_token_of(qw, &id)) return 0;
    put_simple(list_place, FL_DRAW, 0, id);
    return 1;
}
void rg_fl_end(void *list_place) { put_simple(list_place, FL_END, FL_F_IRQ | FL_F_STOP, 0); }
/* a nested list at a draw context's list cursor (the 32-bit place at ctx + 4), the cursor moved past the record; an
 * empty nested list is not named and the cursor stays (DmaPktAddCallTag_141b80's body: the game's cursor step) */
void rg_fl_sub_next(void *ctx, unsigned int sublist_id)
{
    uint32_t cur;
    if (fl_empty(sublist_id)) return;
    memcpy(&cur, (uint8_t *)ctx + 4, 4);
    put_simple((void *)(uintptr_t)cur, FL_CHILD, 0, sublist_id);
    cur += 16;
    memcpy((uint8_t *)ctx + 4, &cur, 4);
}
/* the same when sublist_id != 0 (else nothing, returns 0); returns the cursor (DmaPktAddCallTagIfSet_141bb0's body) */
unsigned int rg_fl_sub_next_ifset(void *ctx, unsigned int sublist_id)
{
    uint32_t cur;
    if (!sublist_id) return 0;
    if (!fl_empty(sublist_id)) {
        memcpy(&cur, (uint8_t *)ctx + 4, 4);
        put_simple((void *)(uintptr_t)cur, FL_CHILD, 0, sublist_id);
        cur += 16;
        memcpy((uint8_t *)ctx + 4, &cur, 4);
    }
    memcpy(&cur, (uint8_t *)ctx + 4, 4);
    return cur;
}

/* ---- save states (hook "nr_cl", src/game/rg_game_ss.c): a state is taken between fields, usually inside a frame whose
 * list is half named; its records go with it.  Format (version 5): magic, version, record size, list, count, records;
 * payload count, (record index, 64 bytes) per payload.  Versions 1-4 (encoded record words) are
 * refused with a message (memory-card saves are not affected). */
#define FL_SS_MAGIC 0x4C43524Eu   /* "NRCL" */
#define FL_SS_VERSION 5u
static uint32_t ss_npay(void)
{
    uint32_t i, m = 0;
    for (i = 0; i < g_fl.n; i++) m += g_fl.v[i].pay != 0;
    return m;
}
size_t nr_cl_ss_size(void) { return 20 + (size_t)g_fl.n * sizeof(fl_rec) + 4 + (size_t)ss_npay() * 68; }
int nr_cl_ss_save(void *buf, size_t cap)
{
    uint32_t h[5], m = ss_npay(), i;
    size_t need = nr_cl_ss_size(), o;
    if (cap < need) return -1;
    h[0] = FL_SS_MAGIC; h[1] = FL_SS_VERSION; h[2] = (uint32_t)sizeof(fl_rec); h[3] = g_fl.list; h[4] = g_fl.n;
    memcpy(buf, h, 20);
    if (g_fl.n) memcpy((uint8_t *)buf + 20, g_fl.v, (size_t)g_fl.n * sizeof(fl_rec));
    o = 20 + (size_t)g_fl.n * sizeof(fl_rec);
    memcpy((uint8_t *)buf + o, &m, 4); o += 4;
    for (i = 0; m && i < g_fl.n; i++)
        if (g_fl.v[i].pay) {
            memcpy((uint8_t *)buf + o, &i, 4);
            memcpy((uint8_t *)buf + o + 4, g_fl.pay[g_fl.v[i].pay - 1], 64);
            o += 68;
        }
    return (int)need;
}
void nr_cl_ss_pre_load(void) { g_fl.list = 0; g_fl.n = 0; g_fl.pn = 0; if (g_fl.gen) g_fl.gen++; if (!g_fl.gen) g_fl.gen = 1; }
int nr_cl_ss_load(const void *buf, size_t n)
{
    uint32_t h[5], i, m = 0, k, ix;
    size_t o;
    if (n < 20) return 0;
    memcpy(h, buf, 20);
    if (h[0] != FL_SS_MAGIC) { g_fl.ss_skipped++; return 0; }
    if (h[1] != FL_SS_VERSION) {
        g_fl.ss_refused++;
        fprintf(stderr, "nr: this save state holds a frame list of version %u (encoded record words); this exe keeps "
                        "typed frame-list records (version %u) and cannot load it -- memory-card saves are not affected\n", h[1], FL_SS_VERSION);
        return -1;
    }
    if (h[2] != sizeof(fl_rec) || n < 20 + (size_t)h[4] * sizeof(fl_rec)) { g_fl.ss_skipped++; return 0; }
    if (nr_cl_on() <= 0) return 0;
    nr_cl_ss_pre_load();
    for (i = 0; i < h[4]; i++) {
        fl_rec t, *d;
        memcpy(&t, (const uint8_t *)buf + 20 + (size_t)i * sizeof(fl_rec), sizeof t);
        d = nr_fl_slot(t.place);
        if (d) { *d = t; d->pay = 0; }
    }
    o = 20 + (size_t)h[4] * sizeof(fl_rec);
    if (n >= o + 4) memcpy(&m, (const uint8_t *)buf + o, 4);
    o += 4;
    for (k = 0; k < m && n >= o + 68; k++, o += 68) {
        fl_rec t;
        int32_t d;
        memcpy(&ix, (const uint8_t *)buf + o, 4);
        if (ix >= h[4]) continue;
        memcpy(&t, (const uint8_t *)buf + 20 + (size_t)ix * sizeof(fl_rec), sizeof t);
        d = fl_find(t.place);
        if (d >= 0) (void)nr_fl_payload(&g_fl.v[d], (const uint8_t *)buf + o + 4, 64);
    }
    g_fl.list = h[3];
    g_fl.ss_loaded++;
    return 0;
}

static int g_consumer;   /* runtime.c: nr_fl_set_consumer (a renderer consumes the list) */
void nr_fl_set_consumer(int on) { g_consumer = on; }
/* (fixer r1) the run below is in both builds: rg-game's rg_fl_send calls it; the oracle twin's libdma.c send reaches it
 * through the runtime's channel adapter (rg_vif1_chain_hook), so its frames end as in emufinal's oracle */
/* ---- the run: the list's records in the game's list order ------------------------------------------------------- */
/* the order of the list's records: record indices sorted by place (a stable byte-wise radix sort of (place, index):
 * linear in the records named this frame); g_pos[] = each record's position in that order */
static uint32_t *g_pos;
static uint64_t *g_key[2];
static int fl_order(void)
{
    uint32_t i, n = g_fl.n, pass;
    uint64_t *a, *b;
    if (n > g_fl.ocap) {
        uint32_t nc = n + 1024;
        uint32_t *no = (uint32_t *)realloc(g_fl.ord, (size_t)nc * 4), *np;
        uint64_t *k0, *k1;
        if (!no) return -1;
        g_fl.ord = no;
        np = (uint32_t *)realloc(g_pos, (size_t)nc * 4);
        if (!np) return -1;
        g_pos = np;
        k0 = (uint64_t *)realloc(g_key[0], (size_t)nc * 8);
        if (!k0) return -1;
        g_key[0] = k0;
        k1 = (uint64_t *)realloc(g_key[1], (size_t)nc * 8);
        if (!k1) return -1;
        g_key[1] = k1;
        g_fl.ocap = nc;
    }
    a = g_key[0];
    b = g_key[1];
    for (i = 0; i < n; i++) a[i] = (uint64_t)g_fl.v[i].place << 32 | i;
    for (pass = 0; pass < 4; pass++) {
        uint32_t cnt[257], sh = 32 + 8 * pass;
        uint64_t *t;
        memset(cnt, 0, sizeof cnt);
        for (i = 0; i < n; i++) cnt[((a[i] >> sh) & 0xFF) + 1]++;
        if (!n || cnt[((a[0] >> sh) & 0xFF) + 1] == n) continue;   /* every key has this byte: nothing moves */
        for (i = 1; i < 257; i++) cnt[i] += cnt[i - 1];
        for (i = 0; i < n; i++) b[cnt[(a[i] >> sh) & 0xFF]++] = a[i];
        t = a; a = b; b = t;
    }
    for (i = 0; i < n; i++) {
        g_fl.ord[i] = (uint32_t)a[i];
        g_pos[(uint32_t)a[i]] = i;
    }
    return 0;
}
/* the order log (RG_FL_ORDER_LOG=file, tools/native/fl_order_cmp.py): per run, the frame and per record run its kind
 * letter (and a typed draw's token) */
static FILE *g_olog;
static int olog_on(void)
{
    static int on = -1;
    if (on < 0) { const char *e = getenv("RG_FL_ORDER_LOG"); on = e && e[0] && (g_olog = fopen(e, "w")) != NULL; }
    return on;
}
static int fl_run(uint32_t list, int *irq_out)
{
    uint32_t stack[2], sp = 0, n = 0, i;
    int32_t k;
    int irq = 0, log = olog_on();
    if (fl_order()) return -1;
    k = fl_find(list);
    if (k < 0) { g_fl.miss_place = list; g_fl.fb_missing++; return -1; }
    i = g_pos[k];
    if (log) fprintf(g_olog, "F %u\n", nr_frame_no());
    for (;;) {
        const fl_rec *e;
        if (i >= g_fl.n) {                       /* past the last record without an end */
            if (sp) { i = stack[--sp]; continue; }
            g_fl.fb_missing++;
            return -1;
        }
        e = &g_fl.v[g_fl.ord[i]];
        if (++n > (1u << 20)) return -1;
        if (e->kind == FL_BAD || !e->kind) { g_fl.fb_bad++; return -1; }
        irq |= (e->flags & FL_F_IRQ) != 0;
        g_fl.run_recs++;
        if (log) fprintf(g_olog, e->kind == FL_DRAW ? "%c %u\n" : "%c\n", "?RUMDCEX"[e->kind & 7], e->id);
        switch (e->kind) {
        case FL_CHILD:
            g_fl.run_children++;
            k = fl_find(e->id);
            if (k < 0) {   /* a nested list nobody named: nothing runs */
                g_fl.child_empty++;
#if !(defined(RG_NATIVE_ONLY) && RG_NATIVE_ONLY)
                if (nr_orc_on()) (void)nr_orc_chain(e->id);   /* (lane orc) the oracle: the game's own chain there */
#endif
                i++;
                continue;
            }
            if (sp >= 2) { g_fl.fb_deep++; return -1; }
            stack[sp++] = i + 1;
            i = g_pos[k];
            continue;
        case FL_DRAW: {
            uint64_t t0 = c3_begin();
#if !(defined(RG_NATIVE_ONLY) && RG_NATIVE_ONLY)
            if (nr_orc_on()) { nr_orc_draw3d(e->id); g_fl.run_draws++; break; }   /* (lane orc) */
#endif
            nr_api3d_draw(e->id);
            c3_end(C3_EE_TOKEN, t0);
            g_fl.run_draws++;
            break;
        }
        case FL_REC:
#if !(defined(RG_NATIVE_ONLY) && RG_NATIVE_ONLY)
            if (nr_orc_on()) { nr_orc_rec(e->id); g_fl.run_cmds++; break; }   /* (lane orc) */
#endif
            nr_imm_queue(e->id);   /* (a renderer record: the worker runs it in stream order) */
            g_fl.run_cmds++;
            break;
        case FL_UPLOAD:
#if !(defined(RG_NATIVE_ONLY) && RG_NATIVE_ONLY)
            if (nr_orc_on()) { nr_orc_upload(e->pay ? (const void *)g_fl.pay[e->pay - 1] : NULL); g_fl.run_cmds++; break; }   /* (lane orc) */
#endif
            (void)nr_texstore_run_cmd(e->pay ? (const void *)g_fl.pay[e->pay - 1] : NULL, 4);
            g_fl.run_cmds++;
            break;
        case FL_MARK: g_fl.run_marks++; break;
        default: break;
        }
        if (e->kind == FL_END || (e->flags & (FL_F_LAST | FL_F_STOP))) {
            g_fl.run_ends++;
            if (!(e->flags & FL_F_STOP) && sp) { i = stack[--sp]; continue; }
            *irq_out = irq;
            return 0;
        }
        i++;
    }
}

#include "nr_fpukeep.h"   /* NR_HOST_FLOAT_SCOPE */
/* the frame list handed to the renderer (Vif1DmaStart_15e070's send).  Returns 1 when the list's end carried the end of
 * frame (the caller completes it: port/rg_loop.h rg_loop_complete).  A run without a consumer (no renderer: RG_GPU=0)
 * drops the list as before (nr_fl_set_consumer) */
/* (fixer r2) 1 once the game has begun a typed frame list in this process (nr_cl_begin): before that, a channel-1
 * chain is not a frame list (the runtime demo / tests walk real chains) */
int nr_fl_begun(void) { return g_fl.begun != 0; }
int nr_fl_send(unsigned int list)
{
    uint64_t ct0 = c3_begin();
    int irq = 0, r = -1;
    NR_HOST_FLOAT_SCOPE;   /* the renderer's float rules inside the game's call (nr_fpukeep.h) */
    g_snd.lists++;
#if !(defined(RG_NATIVE_ONLY) && RG_NATIVE_ONLY)
    if ((nr_orc_on() || (g_consumer && nr_fx_on())) && nr_cl_on() == 1) {   /* (lane orc) the adapter is the consumer */
#else
    if (g_consumer && nr_fx_on() && nr_cl_on() == 1) {
#endif
        if (list != g_fl.list || !g_fl.n) g_fl.fb_foreign++;
        else {
            r = fl_run(list, &irq);
            if (r == 0) { g_fl.runs++; g_fl.list = 0; }
            else if (g_fl.miss_n++ < 8)
                fprintf(stderr, "nr: frame list %08X: records not runnable (place %08X): rest of the list dropped\n", list, g_fl.miss_place);
        }
    }
    c3_end(C3_EE_FXWALK, ct0);
    if (r) { g_snd.fails++; return 0; }
    if (irq) g_snd.frame_ends++;
    return irq;
}
#if defined(RG_NATIVE_ONLY) && RG_NATIVE_ONLY
int rg_fl_send(unsigned int list) { return nr_fl_send(list); }
#endif

void nr_fx_stats(FILE *f)
{
    if (!f || !g_snd.lists || !nr_cl_on()) return;
    fprintf(f, "native render frame list (emurt): lists begun %llu, sent %llu, run %llu, not run %llu, end of frame %llu; records run "
               "%llu (%.1f per list): nested lists %llu (nobody named %llu), ends %llu, renderer records %llu, typed draws %llu, "
               "markers %llu; empty nested lists not named %llu; not runnable: not the begun list %llu, a place without a record %llu, "
               "an unknown record %llu, nested too deep %llu; records named %llu, not taken %llu; save states loaded %llu, refused "
               "(version < 5) %llu (typed records)\n",
            (unsigned long long)g_fl.begun, (unsigned long long)g_snd.lists, (unsigned long long)g_fl.runs,
            (unsigned long long)g_snd.fails, (unsigned long long)g_snd.frame_ends, (unsigned long long)g_fl.run_recs,
            g_fl.runs ? (double)g_fl.run_recs / (double)g_fl.runs : 0.0, (unsigned long long)g_fl.run_children,
            (unsigned long long)g_fl.child_empty, (unsigned long long)g_fl.run_ends, (unsigned long long)g_fl.run_cmds,
            (unsigned long long)g_fl.run_draws, (unsigned long long)g_fl.run_marks, (unsigned long long)g_fl.empty_named,
            (unsigned long long)g_fl.fb_foreign, (unsigned long long)g_fl.fb_missing, (unsigned long long)g_fl.fb_bad,
            (unsigned long long)g_fl.fb_deep, (unsigned long long)g_fl.puts, (unsigned long long)g_fl.put_fail,
            (unsigned long long)g_fl.ss_loaded, (unsigned long long)g_fl.ss_refused);
}
