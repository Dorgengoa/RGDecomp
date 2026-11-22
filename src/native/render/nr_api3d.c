/* SPDX-License-Identifier: CC0-1.0 */
/* The 3D half of the API cut: census counters and the order token (nr_api3d.h; lane cut3d,
 * docs/NATIVE-RENDER.md "API cut 3D").  The typed draws themselves live with the records
 * (nr_scene.c: nr_api3d_level, nr_api3d_draw). */
#include "nr_api3d.h"
#include "nr_vu1.h"    /* nr_qw */
#include "nr_trig.h"   /* NR_COSF / NR_SINF: the program's sine polynomial */
#include "nr_const.h"  /* nr_cblock (typed constants) */
#include "nr_mesh.h"   /* nr_mesh_built (mesh identity from the builder) */
#if !(defined(RG_NATIVE_ONLY) && RG_NATIVE_ONLY)
#include "nr_oracle_gs.h"   /* (lane orc) */
#endif

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

int nr_c3_on_ = -1;
uint64_t nr_c3_t[C3_N], nr_c3_c[C3_N], nr_c3_x[C3X_N];
static double g_ms0;
static uint64_t g_tsc0;
/* RG_NR_C3DPROF_TAIL=N: a ring of per-frame snapshots (time, counts, extra counts, TSC) */
#define C3_SNAP (C3_N * 2 + C3X_N + 1)
static uint64_t *g_snap;
static uint32_t g_tail, g_snaps;

static double now_ms(void)
{
    struct timespec ts;
#ifdef _WIN32
    timespec_get(&ts, TIME_UTC);
#else
    clock_gettime(CLOCK_REALTIME, &ts);   /* (integ9) glibc declares timespec_get for C11 only: the Linux build */
#endif
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

int nr_c3_init(void)
{
    const char *e = getenv("RG_NR_C3DPROF");
    int on = e && e[0] && e[0] != '0';
    if (on) {
        const char *t = getenv("RG_NR_C3DPROF_TAIL");
        g_ms0 = now_ms();
        g_tsc0 = NR_C3_TSC();
        g_tail = t ? (uint32_t)atoi(t) : 0;
        if (g_tail > 65536u) g_tail = 65536u;
        if (g_tail) g_snap = (uint64_t *)calloc((size_t)(g_tail + 1) * C3_SNAP, 8);
        if (!g_snap) g_tail = 0;
    }
    nr_c3_on_ = on;
    return on;
}

void nr_c3_frame(uint32_t frame)
{
    uint64_t *s;
    (void)frame;
    if (nr_c3_on_ < 0) nr_c3_init();
    if (nr_c3_on_ <= 0 || !g_tail) return;
    s = g_snap + (size_t)(g_snaps % (g_tail + 1)) * C3_SNAP;
    memcpy(s, nr_c3_t, sizeof nr_c3_t);
    memcpy(s + C3_N, nr_c3_c, sizeof nr_c3_c);
    memcpy(s + 2 * C3_N, nr_c3_x, sizeof nr_c3_x);
    s[C3_SNAP - 1] = NR_C3_TSC();
    g_snaps++;
}

void nr_api3d_token(uint32_t id, uint32_t q[4])
{
    /* DMA CNT, no payload; its two VIF words: MARK codes (cmd 0x07; the NUM field, which MARK
     * does not use, holds 0xC3 / 0xD3) carrying the record id's halves */
    q[0] = 0x10000000u;
    q[1] = 0;
    q[2] = 0x07C30000u | (id & 0xFFFFu);
    q[3] = 0x07D30000u | (id >> 16);
}

void nr_c3_stats(FILE *f, uint32_t frames)
{
    static const char *tn[C3_N] = {
        "ee_rec", "ee_const", "ee_constbase", "ee_constmat", "ee_meshget", "ee_reccopy", "ee_clip", "ee_note",
        "ee_fxwalk", "ee_fxsink", "ee_token",
        "w_mesh", "w_cb", "w_submit", "w_fadd", "w_ip", "w_shadow", "w_shfaces", "w_lines", "w_prepose", "w_part" };
    static const char *xn[C3X_N] = {
        "req", "rec_mesh", "rec_shadow", "rec_lines", "rec_zscale", "rec_skin", "const_base", "const_bytes",
        "w_mesh", "w_shadow", "w_lines", "sh_faces", "ln_recs", "tokens",
        "fx_qw", "fx_direct_qw", "fx_unpack_w", "fx_vustarts", "part_recs", "part_quads" };
    double ms, tpm;
    int k;
    if (!f || nr_c3_on_ <= 0) return;
    ms = now_ms() - g_ms0;
    tpm = ms > 0.0 ? (double)(NR_C3_TSC() - g_tsc0) / ms : 1.0;   /* TSC ticks per ms over the run */
    if (!(tpm > 0.0)) tpm = 1.0;
    if (g_tail && g_snaps > 1) {
        /* the window: from the oldest snapshot kept (taken at the start of that frame) to now */
        uint32_t n = g_snaps - 1 < g_tail ? g_snaps - 1 : g_tail;
        const uint64_t *s = g_snap + (size_t)((g_snaps - 1 - n) % (g_tail + 1)) * C3_SNAP;
        for (k = 0; k < C3_N; k++) { nr_c3_t[k] -= s[k]; nr_c3_c[k] -= s[C3_N + k]; }
        for (k = 0; k < C3X_N; k++) nr_c3_x[k] -= s[2 * C3_N + k];
        ms = (double)(NR_C3_TSC() - s[C3_SNAP - 1]) / tpm;
        frames = n;
    }
    fprintf(f, "cut3d prof: frames %u wall_ms %.0f", frames, ms);
    for (k = 0; k < C3_N; k++) fprintf(f, " %s %.2fms/%llu", tn[k], (double)nr_c3_t[k] / tpm, (unsigned long long)nr_c3_c[k]);
    fprintf(f, "\ncut3d cnt:");
    for (k = 0; k < C3X_N; k++) fprintf(f, " %s %llu", xn[k], (unsigned long long)nr_c3_x[k]);
    fprintf(f, "\n");
}

/* ---- typed particles: the program's math (nr_api3d.h) -----------------------------------
 * Transcribed from nr_vux.c "the particle quads (row 5)", operation for operation (the
 * picture is the VU-memory path's): no VU memory, no packet. */
static float pt_ftoi4f(float v) { return v * 16.0f; }
static int32_t pt_ftoi(float v)
{
    if (!(v == v)) return 0;
    if (v >= 2147483647.0f) return 2147483647;
    if (v <= -2147483648.0f) return (int32_t)0x80000000u;
    return (int32_t)v;
}
static void pt_mul(float o[4], const float m[4][4], const float v[4])
{
    int k;
    for (k = 0; k < 4; k++) o[k] = m[0][k] * v[0] + m[1][k] * v[1] + m[2][k] * v[2] + m[3][k] * v[3];
}
void nr_api3d_part_mtx(const void *cv, nr_api3d_pmtx *m)
{
    const nr_qw *M = (const nr_qw *)cv;
    int j;
    /* V' = qw8..11 x view (columns), screen = qw12..15 x V', clip = V' with x, y x qw16.xy */
    for (j = 0; j < 4; j++) {
        float t[4];
        pt_mul(t, (const float (*)[4])M[8].f, M[24 + j].f);
        memcpy(m->clp[j], t, 16);
        pt_mul(m->scr[j], (const float (*)[4])M[12].f, t);
        m->clp[j][0] *= M[16].f[0];
        m->clp[j][1] *= M[16].f[1];
    }
}
void nr_api3d_part_quad(const void *cv, const nr_api3d_pmtx *m, const void *inv, nr_api3d_pquad *o)
{
    const nr_qw *M = (const nr_qw *)cv, *in = (const nr_qw *)inv;
    const float *pos = in[0].f, *sc = in[1].f, *c0 = in[2].f, *c1 = in[3].f;
    const float *uA = in[4].f, *uB = in[4].f + 2, *cl = in[5].f;
    float W[3], D[3], R[3], U[3], A[3], B[3], l, cs, sn, ang = sc[2];
    float cx[4], cy[4], us[4], vs[4];
    uint32_t adc = 0;
    int i, j;
    for (i = 0; i < 3; i++) W[i] = M[60].f[i] * pos[0] + M[61].f[i] * pos[1] + M[62].f[i] * pos[2] + M[63].f[i];
    for (i = 0; i < 3; i++) D[i] = M[28].f[i] - W[i];
    R[0] = D[2]; R[1] = 0.0f; R[2] = -D[0];
    U[0] = D[1] * R[2] - R[1] * D[2];
    U[1] = D[2] * R[0] - R[2] * D[0];
    U[2] = D[0] * R[1] - R[0] * D[1];
    l = sqrtf(R[0] * R[0] + R[1] * R[1] + R[2] * R[2]);
    l = l > 0.0f ? sc[0] / l : 0.0f;
    for (i = 0; i < 3; i++) R[i] *= l;
    l = sqrtf(U[0] * U[0] + U[1] * U[1] + U[2] * U[2]);
    l = l > 0.0f ? sc[1] / l : 0.0f;
    for (i = 0; i < 3; i++) U[i] *= l;
    cs = NR_COSF(ang);
    sn = NR_SINF(ang);
    for (i = 0; i < 3; i++) { A[i] = R[i] * cs + U[i] * sn; B[i] = U[i] * cs - R[i] * sn; }
    cx[0] = c0[0]; cy[0] = c0[1]; us[0] = uA[0]; vs[0] = uA[1];
    cx[1] = c1[0]; cy[1] = c0[1]; us[1] = uB[0]; vs[1] = uA[1];
    cx[2] = c0[0]; cy[2] = c1[1]; us[2] = uA[0]; vs[2] = uB[1];
    cx[3] = c1[0]; cy[3] = c1[1]; us[3] = uB[0]; vs[3] = uB[1];
    for (i = 0; i < 4; i++) {
        float c = cl[i] * 128.0f;
        if (c > 128.0f) c = 128.0f;
        if (!(c > 0.0f)) c = 0.0f;
        o->rgba[i] = (int32_t)c;
    }
    for (i = 0; i < 4; i++) {
        float P[4] = { W[0] + A[0] * cx[i] + B[0] * cy[i], W[1] + A[1] * cx[i] + B[1] * cy[i],
                       W[2] + A[2] * cx[i] + B[2] * cy[i], 1.0f };
        float s[4], c[4], q;
        pt_mul(s, (const float (*)[4])m->scr, P);
        pt_mul(c, (const float (*)[4])m->clp, P);
        {
            float aw = fabsf(c[3]);
            for (j = 0; j < 3; j++)
                if (!(c[j] <= aw && c[j] >= -aw)) adc = 1;   /* NaN / inf too (the VU has neither) */
            if (!(fabsf(s[3]) > 0.0f) || !isfinite(s[0]) || !isfinite(s[1]) || !isfinite(s[2]) || !isfinite(s[3])) adc = 1;
        }
        q = 1.0f / s[3];
        o->st[i][0] = us[i] * q; o->st[i][1] = vs[i] * q; o->st[i][2] = q;
        o->xyz[i][0] = pt_ftoi(pt_ftoi4f(s[0] * q));
        o->xyz[i][1] = pt_ftoi(pt_ftoi4f(s[1] * q));
        o->xyz[i][2] = pt_ftoi(pt_ftoi4f(s[2] * q));
    }
    o->adc = (int)adc;
}

/* ---- typed constants (nr_api3d.h, lane cut3d2) ---------------------------
 * EE thread only.  Per-frame keys (packets in the frame packet stacks: object matrix, model
 * info, skin, the notes' packets, a request's material) live in an open-addressed table whose
 * rows are copies in a ring; an entry whose rows the ring has passed is stale (its key reads
 * as not registered).  Static keys (the per-mesh material rows) have their own table and rows. */
#define TC_AR (1u << 17)          /* ring: qwords (2 MB) */
#define TC_BLK 4
typedef struct tc_ent {
    uint32_t key;                 /* 0 = empty */
    uint8_t nblk, flags, mat, has82;
    uint8_t nst, has_tex0;        /* mat: GS state writes at st_off (nst pairs, then the TEX0 value) */
    uint64_t st_off;
    uint32_t stat;                /* mat: the static key */
    uint64_t stamp;               /* ring head when registered */
    struct { uint16_t row, n; uint32_t src; uint64_t off; } blk[TC_BLK];
} tc_ent;
typedef struct tc_stat {
    uint32_t key;
    uint8_t nblk;
    struct { uint16_t row, n; } blk[2];
    nr_qw rows[8];
    uint8_t nreg;                 /* GS writes of the static packet (TEX1, CLAMP) */
    uint64_t reg[2][2];
} tc_stat;
static nr_qw *g_tc_ar;
static uint64_t g_tc_head = 1;
static tc_ent *g_tc;
static uint32_t g_tc_cap, g_tc_used;
static tc_stat *g_ts;
static uint32_t g_ts_cap, g_ts_used;
static tc_ent *g_tc_last;
static tc_stat *g_ts_last;
static struct { uint64_t reg, reg_static, reg_mat, applied, miss, stale, rehash, dropped; } g_tcs;

/* (cut3d5) census only: the archive member name of a lookup (labels refused meshes, RG_NR_REFUSED=1) */
void nr_api3d_member(const char *name) { nr_mesh_source_name(name); }

int nr_api3d_token_of(const void *qw, uint32_t *id)
{
    uint32_t w[4];
    memcpy(w, qw, 16);
    return ((w[0] >> 28) & 7u) == 1u && !(w[0] & 0xFFFFu) && nr_api3d_is_token(w[2], w[3], id);
}
/* (emurt scene R4) the model draws' variant by material indices (nr_variant_tab.h, generated and proven by
 * tools/native/variant_tab.py); the emitters' census key packs the same indices */
#include "nr_variant_tab.h"
static uint64_t g_var_out;   /* lookups outside the table (refused) */
int nr_variant_of(int row, int lod, int k4, int k5)
{
    int v = nr_variant_tab_of(row, lod, k4, k5);
    if (v == -2) { g_var_out++; return -1; }
    return v;
}
uint32_t nr_variant_key(int row, int lod, int k4, int k5)
{
    return 0x80000000u | ((uint32_t)row & 0xFFFu) << 12 | ((uint32_t)lod & 15u) << 8 | ((uint32_t)k4 & 15u) << 4 | ((uint32_t)k5 & 15u);
}
uint64_t nr_variant_outside(void) { return g_var_out; }
void nr_api3d_mesh_group(uint32_t obj, uint32_t grp, uint32_t place, int bones)
{
    nr_mesh_built(obj, grp, place, bones);   /* (emurt finisher scene r1) parsed from the asset */
}

int nr_tc_on(void) { return 1; }   /* (emufinal mesh) builders always register their rows */
static uint32_t tc_hash(uint32_t k) { k >>= 4; k *= 0x9E3779B1u; return k ^ (k >> 15); }
static int tc_stale(const tc_ent *e) { return g_tc_head - e->stamp > TC_AR; }
static uint64_t tc_alloc(uint32_t n)
{
    uint64_t o;
    if (!g_tc_ar) g_tc_ar = (nr_qw *)malloc((size_t)TC_AR * sizeof(nr_qw));
    if (!g_tc_ar || n > TC_AR / 4) return 0;
    if (g_tc_head % TC_AR + n > TC_AR) g_tc_head += TC_AR - g_tc_head % TC_AR;   /* no entry wraps */
    o = g_tc_head;
    g_tc_head += n;
    return o;
}
static tc_ent *tc_find(uint32_t key)
{
    uint32_t i, m;
    if (!g_tc_cap) return NULL;
    m = g_tc_cap - 1;
    for (i = tc_hash(key) & m; g_tc[i].key; i = (i + 1) & m)
        if (g_tc[i].key == key) return &g_tc[i];
    return NULL;
}
static void tc_grow(void)
{
    /* rebuild without the stale entries (twice the size while the live ones fill a quarter) */
    tc_ent *old = g_tc;
    uint32_t oc = g_tc_cap, i, live = 0, nc;
    for (i = 0; i < oc; i++) if (old[i].key && !tc_stale(&old[i])) live++;
    nc = oc ? oc : 4096;
    while (live * 4 > nc) nc *= 2;
    g_tc = (tc_ent *)calloc(nc, sizeof(tc_ent));
    if (!g_tc) { g_tc = old; return; }
    g_tc_cap = nc;
    g_tc_used = 0;
    for (i = 0; i < oc; i++)
        if (old[i].key && !tc_stale(&old[i])) {
            uint32_t j, m = nc - 1;
            for (j = tc_hash(old[i].key) & m; g_tc[j].key; j = (j + 1) & m) {}
            g_tc[j] = old[i];
            g_tc_used++;
        }
    free(old);
    g_tc_last = NULL;
    g_tcs.rehash++;
}
/* the entry for key, emptied (a new description) */
static tc_ent *tc_new(uint32_t key)
{
    tc_ent *e;
    uint32_t i, m;
    if (!key) return NULL;
    e = tc_find(key);
    if (!e) {
        if (!g_tc_cap || (g_tc_used + 1) * 2 > g_tc_cap) tc_grow();
        if (!g_tc_cap || (g_tc_used + 1) * 2 > g_tc_cap) return NULL;
        m = g_tc_cap - 1;
        for (i = tc_hash(key) & m; g_tc[i].key; i = (i + 1) & m) {}
        e = &g_tc[i];
        g_tc_used++;
    }
    memset(e, 0, sizeof *e);
    e->key = key;
    e->stamp = g_tc_head;
    return e;
}
static tc_stat *ts_find(uint32_t key)
{
    uint32_t i, m;
    if (!g_ts_cap) return NULL;
    m = g_ts_cap - 1;
    for (i = tc_hash(key) & m; g_ts[i].key; i = (i + 1) & m)
        if (g_ts[i].key == key) return &g_ts[i];
    return NULL;
}
static tc_stat *ts_new(uint32_t key)
{
    tc_stat *e = ts_find(key);
    uint32_t i, m;
    if (!e) {
        if ((g_ts_used + 1) * 2 > g_ts_cap) {
            tc_stat *old = g_ts;
            uint32_t oc = g_ts_cap, nc = oc ? oc * 2 : 4096;
            tc_stat *nt = (tc_stat *)calloc(nc, sizeof(tc_stat));
            if (!nt) return NULL;
            for (i = 0; i < oc; i++)
                if (old[i].key) {
                    uint32_t j;
                    for (j = tc_hash(old[i].key) & (nc - 1); nt[j].key; j = (j + 1) & (nc - 1)) {}
                    nt[j] = old[i];
                }
            free(old);
            g_ts = nt;
            g_ts_cap = nc;
            g_ts_last = NULL;
        }
        m = g_ts_cap - 1;
        for (i = tc_hash(key) & m; g_ts[i].key; i = (i + 1) & m) {}
        e = &g_ts[i];
        g_ts_used++;
    }
    memset(e, 0, sizeof *e);
    e->key = key;
    return e;
}

void nr_api3d_rows(uint32_t key, int row, int n, const void *rows, int flags)
{
    if (!nr_tc_on() || !key || n < 0 || row < 0) return;
    if (flags & NR_ROWS_STATIC) {
        tc_stat *e = (flags & NR_ROWS_FIRST) ? ts_new(key) : (g_ts_last && g_ts_last->key == key ? g_ts_last : ts_find(key));
        uint32_t have = 0, k;
        g_ts_last = e;
        if (!e) { g_tcs.dropped++; return; }
        if (flags & NR_ROWS_FIRST) g_tcs.reg_static++;
        for (k = 0; k < e->nblk; k++) have += e->blk[k].n;
        if (!n) return;
        if (e->nblk == 2 || have + (uint32_t)n > 8) { e->nblk = 0xFF; g_tcs.dropped++; return; }   /* (never met: reads as unregistered) */
        e->blk[e->nblk].row = (uint16_t)row;
        e->blk[e->nblk].n = (uint16_t)n;
        memcpy(&e->rows[have], rows, (size_t)n * 16);
        e->nblk++;
        return;
    }
    {
        tc_ent *e = (flags & NR_ROWS_FIRST) ? tc_new(key) : (g_tc_last && g_tc_last->key == key ? g_tc_last : tc_find(key));
        uint64_t o;
        g_tc_last = e;
        if (!e) { g_tcs.dropped++; return; }
        if (flags & NR_ROWS_FIRST) g_tcs.reg++;
        e->flags |= (uint8_t)(flags & NR_ROWS_OBJPROG);
        if (!n) return;
        o = e->nblk < TC_BLK ? tc_alloc((uint32_t)n) : 0;
        if (!o) { e->flags |= 0x80; e->nblk = 0; g_tcs.dropped++; return; }   /* (reads as stale: the interpreter) */
        memcpy(&g_tc_ar[o % TC_AR], rows, (size_t)n * 16);
        e->blk[e->nblk].row = (uint16_t)row;
        e->blk[e->nblk].n = (uint16_t)n;
        e->blk[e->nblk].src = (uint32_t)(uintptr_t)rows;
        e->blk[e->nblk].off = o;
        if (!e->nblk) e->stamp = o;
        e->nblk++;
    }
}

/* (emufinal finisher mesh r4) nr_api3d.h: the named model info and skin values */
void nr_api3d_model_info(uint32_t key, const nr_api3d_minfo *mi)
{
    if (!key || !mi) return;
#if !(defined(RG_NATIVE_ONLY) && RG_NATIVE_ONLY)
    nr_orc_minfo(key, mi->vbase, mi->voffset);   /* (lane orc) the oracle's VIF BASE / OFFSET */
#endif
    nr_api3d_rows(key, 76, 4, mi->batch, NR_ROWS_FIRST);   /* rows 76-79: batch, scales */
    nr_api3d_rows(key, 81, 1, mi->flags, 0);
    nr_api3d_rows(key, 42, 1, mi->mat_colour, 0);
}
void nr_api3d_skin(uint32_t key, uint32_t pal_addr, int nbones, const void *rows)
{
    if (!key) return;
#if !(defined(RG_NATIVE_ONLY) && RG_NATIVE_ONLY)
    nr_orc_skin(key, pal_addr, nbones);   /* (lane orc) the oracle's palette UNPACK address */
#endif
    if (nbones <= 0) { nr_api3d_rows(key, 0, 0, NULL, NR_ROWS_FIRST); return; }   /* a rigid item: no rows */
    nr_api3d_rows(key, (int)(pal_addr & 0x3FFu), nbones * 4, rows, NR_ROWS_FIRST);
}

/* (emufinal finisher mesh r2) the object matrix as a named value (nr_api3d.h) */
int nr_api3d_obj_matrix(uint32_t key, const void *m)
{
    nr_api3d_rows(key, 60, 4, m, NR_ROWS_FIRST | NR_ROWS_OBJPROG);
    return NR_OBJ_MATRIX_QW;
}

void nr_api3d_mat(uint32_t key, uint32_t static_key, const void *row82)
{
    tc_ent *e;
    if (!nr_tc_on() || !key) return;
    e = tc_new(key);
    g_tc_last = NULL;
    if (!e) { g_tcs.dropped++; return; }
    g_tcs.reg_mat++;
    e->mat = 1;
    e->stat = static_key;
    if (row82) {
        uint64_t o = tc_alloc(1);
        if (!o) { e->flags |= 0x80; g_tcs.dropped++; return; }
        memcpy(&g_tc_ar[o % TC_AR], row82, 16);
        e->blk[0].row = 82;
        e->blk[0].n = 1;
        e->blk[0].off = o;
        e->stamp = o;
        e->nblk = 1;
        e->has82 = 1;
    }
}

void nr_api3d_mat_state(uint32_t key, int npairs, const void *pairs, const void *tex0)
{
    tc_ent *e;
    uint64_t o;
    if (!nr_tc_on() || !key || npairs < 0 || npairs > 6) return;
    e = tc_find(key);
    if (!e || !e->mat || tc_stale(e)) return;
    o = tc_alloc((uint32_t)npairs + 1);
    if (!o) return;
    if (npairs) memcpy(&g_tc_ar[o % TC_AR], pairs, (size_t)npairs * 16);
    memset(&g_tc_ar[(o + (uint32_t)npairs) % TC_AR], 0, 16);
    if (tex0) memcpy(&g_tc_ar[(o + (uint32_t)npairs) % TC_AR], tex0, 8);
    e->nst = (uint8_t)(npairs + 1);   /* (+ 1: registered, even with no pair) */
    e->has_tex0 = tex0 != NULL;
    e->st_off = o;
}
void nr_api3d_mat_regs(uint32_t static_key, int npairs, const void *pairs)
{
    tc_stat *e;
    if (!nr_tc_on() || npairs < 0 || npairs > 2) return;
    e = g_ts_last && g_ts_last->key == static_key ? g_ts_last : ts_find(static_key);
    if (!e) return;
    e->nreg = (uint8_t)npairs;
    if (npairs) memcpy(e->reg, pairs, (size_t)npairs * 16);
}
int nr_tc_mat_state(uint32_t key, uint64_t out[][2], int cap)
{
    const tc_ent *e = tc_find(key);
    int n = 0, k;
    if (!e || !e->mat || !e->nst || tc_stale(e) || (e->flags & 0x80)) return -1;
    for (k = 0; k < e->nst - 1 && n < cap; k++, n++) memcpy(out[n], &g_tc_ar[(e->st_off + (uint32_t)k) % TC_AR], 16);
    if (e->stat) {
        const tc_stat *s = ts_find(e->stat);
        if (!s) return -1;
        for (k = 0; k < s->nreg && n < cap; k++, n++) { out[n][0] = s->reg[k][0]; out[n][1] = s->reg[k][1]; }
    }
    if (e->has_tex0 && n < cap) {
        memcpy(&out[n][0], &g_tc_ar[(e->st_off + (uint32_t)e->nst - 1) % TC_AR], 8);
        out[n][1] = 0x06;   /* TEX0_1 */
        n++;
    }
    return n;
}

int nr_tc_put(struct nr_cblock *b, uint32_t row, uint32_t n, const void *rows)
{
    /* = nr_const.c unpack(): constant rows 0..111 (written flags), bone rows NR_BONE_ROW0.. */
    const uint8_t *p = (const uint8_t *)rows;
    uint32_t e;
    for (e = 0; e < n; e++) {
        uint32_t a = row + e;
        if (a < NRQ_CONST_N) {
            memcpy(b->c[a].u, p + 16 * e, 16);
            b->wr[a] = 1;
        } else if (a >= NR_BONE_ROW0 && a < NR_BONE_ROW0 + NR_BONE_ROWS) {
            memcpy(b->bones[a - NR_BONE_ROW0].u, p + 16 * e, 16);
            if (a - NR_BONE_ROW0 + 1 > b->bones_hi) b->bones_hi = a - NR_BONE_ROW0 + 1;
        } else {
            return -7;   /* E_ADDR */
        }
    }
    return 0;
}

int nr_tc_apply(struct nr_cblock *b, uint32_t key)
{
    const tc_ent *e = tc_find(key);
    uint32_t k;
    int r;
    if (!e) { g_tcs.miss++; return 1; }
    if (tc_stale(e) || (e->flags & 0x80)) { g_tcs.stale++; return 1; }
    if (e->mat && e->stat) {
        const tc_stat *s = ts_find(e->stat);
        uint32_t have = 0;
        if (!s || s->nblk > 2) { g_tcs.miss++; return 1; }
        for (k = 0; k < s->nblk; k++) {
            if ((r = nr_tc_put(b, s->blk[k].row, s->blk[k].n, &s->rows[have])) != 0) return r;
            have += s->blk[k].n;
        }
    }
    for (k = 0; k < e->nblk; k++)
        if ((r = nr_tc_put(b, e->blk[k].row, e->blk[k].n, &g_tc_ar[e->blk[k].off % TC_AR])) != 0) return r;
    if (e->flags & NR_ROWS_OBJPROG) nr_const_prog0(b);
    g_tcs.applied++;
    return 0;
}

/* (emurt scene) the rows a builder registered under key (one block): its row number, count and a copy of the values
 * (at most cap bytes).  1 = registered; 0 = not (or stale, or not one block) */
int nr_tc_rows(uint32_t key, uint32_t *row, uint32_t *n, void *out, uint32_t cap)
{
    const tc_ent *e = tc_find(key);
    if (!e || tc_stale(e) || e->mat || e->nblk != 1 || e->flags || (uint32_t)e->blk[0].n * 16u > cap) return 0;
    *row = e->blk[0].row;
    *n = e->blk[0].n;
    memcpy(out, &g_tc_ar[e->blk[0].off % TC_AR], (size_t)e->blk[0].n * 16u);
    return 1;
}
int nr_tc_shape(uint32_t key, uint32_t *row, uint32_t *n, uint32_t *off)
{
    const tc_ent *e = tc_find(key);
    if (!e || tc_stale(e) || e->mat || e->nblk != 1 || e->flags || e->blk[0].src < key) return 0;
    *row = e->blk[0].row;
    *n = e->blk[0].n;
    *off = e->blk[0].src - key;
    return 1;
}

/* (integ9 2026-11-15) save states.  The renderer library is host state "rebuilt on demand" (ss_map.c), but
 * the STATIC rows are handed over once, when the game builds a mesh's material packet, and at level 9 that
 * packet is emptied in game memory afterwards (nr_api3d_pkt_done kind 1): a state loaded into a fresh process
 * had every material constant refused -> no map, no characters (fixtures verify.py: 6 of 8 frames differed).
 * The static table therefore travels in the state (hook "nr_api3d", src/game/rg_game_ss.c); the per-frame
 * table is only cleared (its keys are re-registered by the next frame's builders). */
#define TC_SS_MAGIC 0x31534354u   /* "TCS1" */
static void tc_ss_clear(void)
{
    if (g_ts) memset(g_ts, 0, (size_t)g_ts_cap * sizeof(tc_stat));
    g_ts_used = 0;
    g_ts_last = NULL;
    if (g_tc) memset(g_tc, 0, (size_t)g_tc_cap * sizeof(tc_ent));
    g_tc_used = 0;
    g_tc_last = NULL;
}
size_t nr_api3d_ss_size(void) { return 12 + (size_t)g_ts_used * sizeof(tc_stat); }
int nr_api3d_ss_save(void *buf, size_t cap)
{
    uint32_t h[3] = { TC_SS_MAGIC, (uint32_t)sizeof(tc_stat), 0 }, i;
    uint8_t *o = (uint8_t *)buf + 12;
    if (cap < 12) return -1;
    for (i = 0; i < g_ts_cap; i++) {
        if (!g_ts[i].key) continue;
        if ((size_t)(o - (uint8_t *)buf) + sizeof(tc_stat) > cap) return -1;
        memcpy(o, &g_ts[i], sizeof(tc_stat));
        o += sizeof(tc_stat);
        h[2]++;
    }
    memcpy(buf, h, 12);
    return (int)(o - (uint8_t *)buf);
}
void nr_api3d_ss_pre_load(void) { tc_ss_clear(); }
int nr_api3d_ss_load(const void *buf, size_t n)
{
    uint32_t h[3], i;
    const uint8_t *s = (const uint8_t *)buf + 12;
    if (n < 12) return -1;
    memcpy(h, buf, 12);
    if (h[0] != TC_SS_MAGIC || h[1] != sizeof(tc_stat) || n < 12 + (size_t)h[2] * sizeof(tc_stat)) return -1;
    tc_ss_clear();
    for (i = 0; i < h[2]; i++, s += sizeof(tc_stat)) {
        tc_stat t, *e;
        memcpy(&t, s, sizeof t);
        e = ts_new(t.key);
        if (!e) return -1;
        *e = t;
    }
    g_ts_last = NULL;
    return 0;
}

void nr_tc_stats(FILE *f)
{
    if (!f || !nr_tc_on()) return;
    fprintf(f, "native render API 3D typed constants store: registered %llu (static %llu, materials %llu), applied %llu, "
               "not registered %llu, rows gone %llu, dropped %llu; table %u of %u (rebuilt %llu), static %u of %u, ring %.1f MB written\n",
            (unsigned long long)g_tcs.reg, (unsigned long long)g_tcs.reg_static, (unsigned long long)g_tcs.reg_mat,
            (unsigned long long)g_tcs.applied, (unsigned long long)g_tcs.miss, (unsigned long long)g_tcs.stale,
            (unsigned long long)g_tcs.dropped, g_tc_used, g_tc_cap, (unsigned long long)g_tcs.rehash, g_ts_used, g_ts_cap,
            (double)g_tc_head * 16.0 / 1e6);
}

/* ---- RG_NR_C3DSAMPLE=HZ: a sampling profile of the device call for mesh records -------------
 * (lane cut3d2: "what in gpu_nr_submit costs").  The worker brackets the call with
 * nr_c3_sample_enter / _leave; a sampler thread suspends it HZ times a second while it is
 * inside, takes its instruction pointer and the first two stack words that point into this
 * exe's code (the exe functions that called into a driver / system DLL), and resumes it.  The
 * samples and the module table are written at exit to $RG_NR_C3DSAMPLE_OUT (default
 * c3sample.txt in the working directory); tools/native/c3sample.py symbolizes them with the
 * linker map.  Nothing is allocated or printed while the worker is suspended. */
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#define C3S_CAP 400000u
static volatile LONG g_c3s_in;
static int g_c3s_hz = -1;
static HANDLE g_c3s_thread;         /* the sampled thread (a real handle) */
static DWORD g_c3s_tid;
static uintptr_t g_c3s_lo, g_c3s_hi;   /* its stack */
static uintptr_t g_c3s_x0[8], g_c3s_x1[8];   /* the exe's code sections */
static int g_c3s_nx;
static uintptr_t (*g_c3s_s)[3];
static volatile LONG g_c3s_n;
static uint64_t g_c3s_ticks, g_c3s_miss;

static DWORD WINAPI c3s_main(LPVOID arg)
{
    LARGE_INTEGER f, t, next;
    (void)arg;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&next);
    for (;;) {
        next.QuadPart += f.QuadPart / g_c3s_hz;
        for (;;) {
            QueryPerformanceCounter(&t);
            if (t.QuadPart >= next.QuadPart) break;
            if (next.QuadPart - t.QuadPart > f.QuadPart / 500) Sleep(1); else YieldProcessor();
        }
        if (t.QuadPart - next.QuadPart > f.QuadPart / 50) next = t;   /* fell behind: no burst */
        g_c3s_ticks++;
        if (!g_c3s_in || !g_c3s_thread || (uint32_t)g_c3s_n >= C3S_CAP) continue;
        if (SuspendThread(g_c3s_thread) == (DWORD)-1) continue;
        if (g_c3s_in) {
            CONTEXT c;
            c.ContextFlags = CONTEXT_CONTROL;
            if (GetThreadContext(g_c3s_thread, &c)) {
#if defined(_M_X64) || defined(__x86_64__)
                uintptr_t ip = (uintptr_t)c.Rip, sp = (uintptr_t)c.Rsp;
#else
                uintptr_t ip = (uintptr_t)c.Eip, sp = (uintptr_t)c.Esp;
#endif
                uintptr_t r[2] = { 0, 0 };
                int nr = 0, k;
                if (sp >= g_c3s_lo && sp < g_c3s_hi) {
                    const uintptr_t *w = (const uintptr_t *)(sp & ~(sizeof(uintptr_t) - 1));
                    const uintptr_t *e = (const uintptr_t *)g_c3s_hi;
                    if (e - w > 2048) e = w + 2048;
                    for (; w < e && nr < 2; w++)
                        for (k = 0; k < g_c3s_nx; k++)
                            if (*w >= g_c3s_x0[k] && *w < g_c3s_x1[k]) { r[nr++] = *w; break; }
                }
                k = (int)g_c3s_n;
                g_c3s_s[k][0] = ip; g_c3s_s[k][1] = r[0]; g_c3s_s[k][2] = r[1];
                g_c3s_n = k + 1;
            }
        } else {
            g_c3s_miss++;
        }
        ResumeThread(g_c3s_thread);
    }
    return 0;
}
static void c3s_init(void)
{
    const char *e = getenv("RG_NR_C3DSAMPLE");
    HMODULE m = GetModuleHandleA(NULL);
    const IMAGE_DOS_HEADER *dh = (const IMAGE_DOS_HEADER *)m;
    const IMAGE_NT_HEADERS *nh;
    const IMAGE_SECTION_HEADER *sh;
    int i;
    g_c3s_hz = e ? atoi(e) : 0;
    if (g_c3s_hz <= 0) { g_c3s_hz = 0; return; }
    if (g_c3s_hz > 20000) g_c3s_hz = 20000;
    nh = (const IMAGE_NT_HEADERS *)((const uint8_t *)m + dh->e_lfanew);
    sh = IMAGE_FIRST_SECTION(nh);
    for (i = 0; i < nh->FileHeader.NumberOfSections && g_c3s_nx < 8; i++)
        if (sh[i].Characteristics & IMAGE_SCN_MEM_EXECUTE) {
            g_c3s_x0[g_c3s_nx] = (uintptr_t)m + sh[i].VirtualAddress;
            g_c3s_x1[g_c3s_nx] = g_c3s_x0[g_c3s_nx] + sh[i].Misc.VirtualSize;
            g_c3s_nx++;
        }
    g_c3s_s = (uintptr_t (*)[3])malloc((size_t)C3S_CAP * sizeof *g_c3s_s);
    if (!g_c3s_s) { g_c3s_hz = 0; return; }
    {
        HANDLE t = CreateThread(NULL, 0, c3s_main, NULL, 0, NULL);
        if (t) { SetThreadPriority(t, THREAD_PRIORITY_TIME_CRITICAL); CloseHandle(t); }
        else g_c3s_hz = 0;
    }
}
void nr_c3_sample_enter(void)
{
    if (g_c3s_hz < 0) c3s_init();
    if (!g_c3s_hz) return;
    if (g_c3s_tid != GetCurrentThreadId()) {
        HANDLE h = NULL;
        ULONG_PTR lo = 0, hi = 0;
        g_c3s_in = 0;
        if (g_c3s_thread) { HANDLE o = g_c3s_thread; g_c3s_thread = NULL; CloseHandle(o); }
        GetCurrentThreadStackLimits(&lo, &hi);
        g_c3s_lo = lo; g_c3s_hi = hi;
        if (DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &h,
                            THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, 0))
            g_c3s_thread = h;
        g_c3s_tid = GetCurrentThreadId();
    }
    g_c3s_in = 1;
}
void nr_c3_sample_leave(void) { g_c3s_in = 0; }
void nr_c3_sample_dump(void)
{
    const char *path = getenv("RG_NR_C3DSAMPLE_OUT");
    FILE *f;
    HANDLE snap;
    LONG i, n;
    if (g_c3s_hz <= 0 || !g_c3s_s) return;
    g_c3s_in = 0;
    n = g_c3s_n;
    f = fopen(path && path[0] ? path : "c3sample.txt", "w");
    if (!f) return;
    fprintf(f, "c3sample hz %d ticks %llu samples %ld left_before_suspend %llu exe_base %p\n", g_c3s_hz,
            (unsigned long long)g_c3s_ticks, (long)n, (unsigned long long)g_c3s_miss, (void *)GetModuleHandleA(NULL));
    snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, GetCurrentProcessId());
    if (snap != INVALID_HANDLE_VALUE) {
        MODULEENTRY32 me;
        me.dwSize = sizeof me;
        if (Module32First(snap, &me))
            do fprintf(f, "M %p %lu %s\n", (void *)me.modBaseAddr, (unsigned long)me.modBaseSize, me.szModule);
            while (Module32Next(snap, &me));
        CloseHandle(snap);
    }
    for (i = 0; i < n; i++)
        fprintf(f, "S %p %p %p\n", (void *)g_c3s_s[i][0], (void *)g_c3s_s[i][1], (void *)g_c3s_s[i][2]);
    fclose(f);
}
#else
void nr_c3_sample_enter(void) {}
void nr_c3_sample_leave(void) {}
void nr_c3_sample_dump(void) {}
#endif
