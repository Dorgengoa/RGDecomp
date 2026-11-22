/* SPDX-License-Identifier: CC0-1.0 */
/* The address -> resource registry: the native device's store (nr_texreg.h, gsm lane stage B). */
#include "nr_texreg.h"

#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <chrono>
#include <map>
#include <unordered_map>
#include <vector>

#include "gs.h"
#ifdef _WIN32
#include <windows.h>
#endif
#include "nr_texconv.h"

const char *const tr_kind_name[TRK_N] = { "none", "upload", "copy-as-upload", "writeback", "store-copy", "state-load", "merged" };
const char *const tr_class_name[TRC_N] = { "never-written", "same-resource-format", "same-format-other-geometry",
                                           "t4t8-upload->ct32-rows", "ct32-upload->index", "ct32-target->index",
                                           "t4hh-upload->24", "other-cross-format", "mixed-writers" };

static struct { int on; uint64_t hits, bad; } g_shchk;   /* ($RG_GSM_SHARECHECK=1, dev) */
namespace {
const char *const prof_name[TRP_N] = { "mem_xfer (whole)", "upload: writer + texel copy", "upload: block entries",
    "flush (whole)", "flush: writer lists", "flush: block table", "flush: texel sends", "flush: backend put",
    "put: descriptors", "put: data copy", "put: dispatch / copy cmd", "write-back (dev)", "store copy (dev)", "compose",
    "write-back: backend" };
}
namespace {
inline double now_us() { return std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
/* the store buffer's fixed regions (gs_store.hlsli) */
enum : uint32_t { ST_TAB = 0, ST_INV = 16384u * 8u, ST_HEAP = ST_INV + 4096u, ST_CAP0 = 12u << 20, ST_REC = 32u };
enum { GK_UPLOAD = 1, GK_ROWS = 2, GK_WORDS = 3 };
enum : uint32_t { NONE = 0xFFFFFFFFu };

/* (stage B2) a writer's GPU side is a 32-byte record (gs_store.hlsli) at goff, its data after it: an upload's record +
 * texels are a Data (shared by the uploads of the same oid), a rows / words writer owns its range (gsize) */
struct Writer {
    uint8_t kind = 0, psm = 0, ld = 0;   /* ld: (stage C) from a state load (tr_last: a state load) */
    uint32_t bp = 0, bw = 1, x0 = 0, y0 = 0, w = 0, n = 0, tgt = 0, refs = 0;
    uint32_t goff = 0, gsize = 0, key = 0, di = NONE;
    uint32_t ck = 0, tag = 0;   /* (stage C) content key (tr_key); the device's tag (tr_rows_begin) */
    uint8_t inpl = 0;   /* (perf lane) a write-back over its own rows in place, between tr_rows_begin and tr_rows_end */
};
struct Ent { uint32_t w, aux; };   /* upload / rows: aux = ox | oy << 16 (texel origin of the block); words: slot */
/* (stage B2) an upload's texels in the store: record + texels at goff (gsize bytes).  Pending (host bytes in R.hb[di])
 * until the flush sends it if a writer still holds it then; a pending copy no writer holds at the flush keeps its host
 * bytes only (DS_HOST, no store range) in the host limbo; a sent copy after its last writer stays in the store limbo.
 * Either is taken again by an upload of the same oid, until its limbo's budget (LRU) evicts it */
enum : uint8_t { DS_FREE = 0, DS_PEND, DS_SENT, DS_HOST };
struct Data {
    uint64_t oid = 0;
    uint32_t goff = 0, gsize = 0, refs = 0, prev = NONE, next = NONE;
    uint32_t psm = 0, x = 0, y = 0, w = 0, npx = 0;
    uint8_t state = DS_FREE, in_map = 0, lim = 0;   /* lim: 0 none, 1 store limbo, 2 host limbo */
};
/* a block's writer list: the first entry inline, the rest in rest[] (oldest first) */
struct Blk {
    Ent first;
    uint32_t n, run_off, run_cap;
    /* (stage C) the last write operation (key, the key before, target, tag, kind, whole): (perf lane) in tr_lw[] */
};

/* the store's heap: 32-byte classes up to 64 KB, larger ranges first-fit (4 KB granules); frees take effect at the
 * next flush (the GPU tables still name the range until then) */
struct Heap {
    uint32_t cap = 0, top = ST_HEAP;
    std::vector<uint32_t> fl[12];
    std::map<uint32_t, uint32_t> big;
    std::vector<std::pair<uint32_t, uint32_t>> later;
    uint64_t live = 0, live_max = 0, grows = 0;
    uint64_t later_bytes = 0;   /* (perf lane) bytes waiting in later (tr_rect_dirty: a flush when it is large) */
};

struct Reg {
    tr_gpu gpu = {};
    int on = 0;
    std::vector<Writer> wr;
    std::vector<uint32_t> freel;
    Blk blk[16384];
    std::vector<Ent> rest[16384];
    uint32_t tab[16384 * 2];   /* the GPU block table as last sent */
    uint64_t dbits[256];
    std::vector<uint16_t> dl;   /* (flush scratch: the dirty blocks in order) */
    std::vector<Ent> tmp;
    Heap h;
    std::vector<uint8_t> blob;
    std::vector<uint32_t> runs;
    /* data: pending texels in pend (sent at the flush if a writer still holds them) */
    std::vector<Data> data;
    std::vector<uint32_t> dfree;
    std::unordered_map<uint64_t, uint32_t> by_oid;
    std::vector<uint8_t *> hb;   /* per data: its host bytes (pending / host limbo; hb_get / hb_put) */
    std::vector<uint8_t *> hpool[32];   /* free host buffers by class (32 << k bytes) */
    uint64_t hpool_bytes = 0;
    std::vector<uint32_t> pendd;
    uint64_t pend_bytes = 0;
    uint32_t lim_head[3] = { NONE, NONE, NONE }, lim_tail[3] = { NONE, NONE, NONE };
    uint64_t lim_bytes[3] = {}, lim_max[3] = { 0, 4u << 20, 32u << 20 };   /* (store limbo 4 MB: battle keeps the 24 MB store) */
    uint64_t n_pend_dead, n_revived, n_shared, n_shared_bytes, n_sent, n_sent_bytes, n_evicted;
    double us_up, us_flush, us_put;
    uint32_t seq = 0;
    uint64_t n_sv, n_sv_bytes, n_sv_read, n_rs;   /* (stage C) state saves, the last one's bytes, bytes read back; loads */
    uint64_t n_up_inplace;   /* (perf lane) uploads over the same upload before (tr_upload) */
    uint64_t n_inplace;   /* (perf lane) write-backs into the previous write-back's rows (tr_rows_begin) */
    uint64_t n_snap_dirty, n_snap_clean;   /* (perf lane) early copies that needed a flush / did not */
    uint64_t n_wb_prev;   /* (perf lane) depth write-backs reading the previous write-back's rows (tr_rows_prev) */
    uint64_t n_wr[TRK_N], n_ent, n_pruned, n_cleared, n_mat, n_live_max, n_flush, n_flush_bytes, n_puts;
} g_r;

inline int cls_of(uint32_t sz) { int k = 0; while ((32u << k) < sz) k++; return k; }
uint32_t h_bump(uint32_t sz)
{
    Heap &H = g_r.h;
    if ((uint64_t)H.top + sz > H.cap) {
        uint64_t nc = (uint64_t)H.cap * 2u;
        while (nc < (uint64_t)H.top + sz) nc *= 2u;
        if (nc > 0x7FFFFFFFu) abort();
        if (g_r.gpu.grow && !g_r.gpu.grow(g_r.gpu.user, (uint32_t)nc)) abort();
        H.cap = (uint32_t)nc;
        H.grows++;
    }
    const uint32_t o = H.top;
    H.top += sz;
    return o;
}
uint32_t h_size(uint32_t sz) { return sz <= 65536u ? (32u << cls_of(sz ? sz : 1)) : (sz + 4095u) & ~4095u; }
uint32_t h_alloc(uint32_t sz)
{
    Heap &H = g_r.h;
    sz = h_size(sz);
    H.live += sz;
    if (H.live > H.live_max) H.live_max = H.live;
    if (sz <= 65536u) {
        std::vector<uint32_t> &f = H.fl[cls_of(sz)];
        if (!f.empty()) { const uint32_t o = f.back(); f.pop_back(); return o; }
        return h_bump(sz);
    }
    for (auto it = H.big.begin(); it != H.big.end(); ++it)
        if (it->second >= sz) {
            const uint32_t o = it->first, rest = it->second - sz;
            H.big.erase(it);
            if (rest) H.big[o + sz] = rest;
            return o;
        }
    return h_bump(sz);
}
void h_free(uint32_t off, uint32_t sz)
{
    if (!sz) return;
    g_r.h.later.push_back(std::make_pair(off, h_size(sz)));
    g_r.h.later_bytes += h_size(sz);
}
void h_release()
{
    Heap &H = g_r.h;
    for (const auto &e : H.later) {
        H.live -= e.second;
        if (e.second <= 65536u) { H.fl[cls_of(e.second)].push_back(e.first); continue; }
        auto it = H.big.emplace(e.first, e.second).first;
        auto nx = std::next(it);
        if (nx != H.big.end() && it->first + it->second == nx->first) { it->second += nx->second; H.big.erase(nx); }
        if (it != H.big.begin()) {
            auto pv = std::prev(it);
            if (pv->first + pv->second == it->first) { pv->second += it->second; H.big.erase(it); }
        }
    }
    H.later.clear();
    H.later_bytes = 0;
}

/* a byte range for the next flush's put */
uint8_t *put_at(uint32_t dst, uint32_t len)
{
    Reg &R = g_r;
    const uint32_t at = (uint32_t)R.blob.size();
    R.blob.resize(at + ((len + 3u) & ~3u));
    R.runs.push_back(dst); R.runs.push_back(len); R.runs.push_back(at);
    R.n_puts++;
    return R.blob.data() + at;
}
/* a writer's 32-byte record (gs_store.hlsli): kind | psm << 8, -, x0, y0, row width, texels / rows, data offset, - */
void rec_fill(uint32_t *o, uint32_t gk, uint32_t psm, uint32_t x0, uint32_t y0, uint32_t w, uint32_t n, uint32_t doff)
{
    o[0] = gk | (psm << 8); o[1] = 0; o[2] = x0; o[3] = y0; o[4] = w; o[5] = n; o[6] = doff; o[7] = 0;
}

/* ---- data (uploads' texels) ---- */
void lim_unlink(uint32_t di)
{
    Reg &R = g_r;
    Data &d = R.data[di];
    const int l = d.lim;
    if (!l) return;
    if (d.prev != NONE) R.data[d.prev].next = d.next; else R.lim_head[l] = d.next;
    if (d.next != NONE) R.data[d.next].prev = d.prev; else R.lim_tail[l] = d.prev;
    d.prev = d.next = NONE;
    d.lim = 0;
    R.lim_bytes[l] -= d.gsize;
}
inline int hcls(uint32_t sz) { int k = 0; while ((32ull << k) < sz) k++; return k; }
uint8_t *hb_get(uint32_t sz)
{
    Reg &R = g_r;
    const int k = hcls(sz);
    if (!R.hpool[k].empty()) { uint8_t *p = R.hpool[k].back(); R.hpool[k].pop_back(); R.hpool_bytes -= 32ull << k; return p; }
    uint8_t *p = (uint8_t *)malloc((size_t)(32ull << k));
    if (!p) abort();
    return p;
}
void hb_put(uint8_t *p, uint32_t sz)
{
    Reg &R = g_r;
    if (!p) return;
    const int k = hcls(sz);
    if (R.hpool_bytes + (32ull << k) > (48ull << 20)) { free(p); return; }
    R.hpool[k].push_back(p);
    R.hpool_bytes += 32ull << k;
}
void d_release(uint32_t di);
void lim_push(uint32_t di, int l)
{
    Reg &R = g_r;
    Data &d = R.data[di];
    d.prev = R.lim_tail[l]; d.next = NONE;
    if (R.lim_tail[l] != NONE) R.data[R.lim_tail[l]].next = di; else R.lim_head[l] = di;
    R.lim_tail[l] = di;
    d.lim = (uint8_t)l;
    R.lim_bytes[l] += d.gsize;
    while (R.lim_bytes[l] > R.lim_max[l] && R.lim_head[l] != NONE) { R.n_evicted++; d_release(R.lim_head[l]); }
}
void d_release(uint32_t di)   /* (no writer, not pending) its range goes */
{
    Reg &R = g_r;
    Data &d = R.data[di];
    lim_unlink(di);
    if (d.in_map) {
        auto it = R.by_oid.find(d.oid);
        if (it != R.by_oid.end() && it->second == di) R.by_oid.erase(it);
    }
    if (d.state != DS_HOST) h_free(d.goff, d.gsize);
    hb_put(R.hb[di], d.gsize);
    R.hb[di] = NULL;
    d = Data();
    R.dfree.push_back(di);
}
void d_unref(uint32_t di)
{
    Reg &R = g_r;
    Data &d = R.data[di];
    if (--d.refs || d.state != DS_SENT) return;   /* (pending: the flush decides) */
    if (!d.in_map) { d_release(di); return; }
    lim_push(di, 1);
}

uint32_t w_alloc()
{
    Reg &R = g_r;
    uint32_t i;
    if (!R.freel.empty()) { i = R.freel.back(); R.freel.pop_back(); }
    else { i = (uint32_t)R.wr.size(); R.wr.emplace_back(); }
    R.wr[i] = Writer();
    const uint64_t live = R.wr.size() - R.freel.size();
    if (live > R.n_live_max) R.n_live_max = live;
    return i;
}
inline void w_unref(uint32_t i)
{
    Reg &R = g_r;
    Writer &w = R.wr[i];
    if (w.refs && --w.refs) return;
    h_free(w.goff, w.gsize);
    if (w.di != NONE) d_unref(w.di);
    w.kind = TRK_NONE;
    w.gsize = 0;
    w.di = NONE;
    R.freel.push_back(i);
}
/* k references of writer i at once */
inline void w_unref_n(uint32_t i, uint32_t k)
{
    Writer &w = g_r.wr[i];
    if (w.refs > k) { w.refs -= k; return; }
    w.refs = 1;
    w_unref(i);
}
inline void mark(uint32_t b) { g_r.dbits[b >> 6] |= 1ull << (b & 63u); }
/* (stage C) writer w's operation wrote block b (whole: every texel of it) */
inline void wrote(Blk &B, uint32_t b, const Writer &w, int whole)
{
    (void)B;
    tr_lastw &L = tr_lw[b];
    if (L.ep != w.key) { L.ep_prev = L.ep; L.ep = w.key; }
    L.kind = w.kind; L.whole = (uint8_t)whole; L.tgt = w.tgt; L.tag = w.tag;
    tr_pst[b >> 5] = w.key;
}
inline const Ent &ent(uint32_t b, uint32_t i) { return i ? g_r.rest[b][i - 1] : g_r.blk[b].first; }
void mat(uint32_t b);
/* a new entry of writer wi in block b; whole: every texel of the block in the writer's planes pl (nr_tc_planes) */
void add(uint32_t b, uint32_t wi, uint32_t aux, int whole, int pl)
{
    Reg &R = g_r;
    b &= 16383u;
    Blk &B = R.blk[b];
    if (whole && B.n) {
        if (pl == 7) {
            w_unref(B.first.w);
            if (B.n > 1) { for (const Ent &e : R.rest[b]) w_unref(e.w); R.rest[b].clear(); }
            B.n = 0;
            R.n_cleared++;
        } else {
            /* the earlier writers of those planes only (block words / state loads stay) */
            std::vector<Ent> &T = R.tmp;
            T.clear();
            for (uint32_t i = 0; i < B.n; i++) {
                const Ent e = ent(b, i);
                const Writer &x = R.wr[e.w];
                if ((nr_tc_planes(x.psm) & ~pl) == 0 && x.kind != TRK_MAT && x.kind != TRK_LOAD) { w_unref(e.w); R.n_pruned++; continue; }
                T.push_back(e);
            }
            B.n = (uint32_t)T.size();
            if (B.n) B.first = T[0];
            R.rest[b].assign(T.begin() + (T.empty() ? 0 : 1), T.end());
        }
    }
    if (!B.n) B.first = Ent{ wi, aux };
    else R.rest[b].push_back(Ent{ wi, aux });
    B.n++;
    R.wr[wi].refs++;
    R.n_ent++;
    mark(b);
    wrote(B, b, R.wr[wi], whole);
    if (B.n > 48) mat(b);
}
/* a block many partial writers wrote: their result as one writer (composed on the GPU from the list as it stands) */
void mat(uint32_t b)
{
    Reg &R = g_r;
    if (!R.gpu.compose) return;
    const uint64_t q0 = tr_prof_on ? tr_prof_now() : 0;
    tr_flush();
    const uint32_t mi = w_alloc();
    Writer &mw = R.wr[mi];
    mw.kind = TRK_MAT;
    mw.psm = GS_PSMCT32;
    mw.gsize = ST_REC + 256;
    mw.goff = h_alloc(mw.gsize);
    mw.key = 0x6D617400u ^ ++R.seq;
    mw.ck = mw.key;
    R.n_wr[TRK_MAT]++;
    R.gpu.compose(R.gpu.user, b, mw.goff + ST_REC);
    rec_fill((uint32_t *)put_at(mw.goff, ST_REC), GK_WORDS, GS_PSMCT32, 0, 0, 0, 0, mw.goff + ST_REC);
    Blk &B = R.blk[b];
    for (uint32_t i = 0; i < B.n; i++) w_unref(ent(b, i).w);
    R.rest[b].clear();
    B.first = Ent{ mi, 0 };
    B.n = 1;
    R.wr[mi].refs = 1;
    R.n_mat++;
    mark(b);
    if (tr_prof_on) tr_prof_add(TRP_MAT, q0, 1);
}
/* (stage B2) the block number of a block-aligned texel, nr_tc_addr's arithmetic without its per-texel parts: page
 * (x >> shx) + (y >> shy) * (bw >> bws), block in the page from a 32-entry table (made by nr_tc_addr itself) */
struct BlkGeo { uint8_t ok, shx, shy, bws, lbx, lby, nbx; uint8_t bid[32]; };
const BlkGeo &blk_geo(int psm)
{
    static BlkGeo g[64];
    BlkGeo &G = g[psm & 63];
    if (G.ok) return G;
    int bwk, bhk;
    (void)nr_tc_blk_dims(psm, &bwk, &bhk);
    /* (the addressing family by the block: 8x8 32-bit pages 64x32, 16x8 16-bit 64x64, 16x16 T8 128x64, 32x16 T4 128x128) */
    const int pgw = bhk == 16 ? 128 : 64, pgh = bwk == 32 ? 128 : bhk == 16 || bwk == 16 ? 64 : 32;
    G.shx = (uint8_t)(pgw == 128 ? 7 : 6); G.shy = (uint8_t)(pgh == 128 ? 7 : pgh == 64 ? 6 : 5);
    G.bws = (uint8_t)(pgw == 128 ? 1 : 0);
    G.lbx = (uint8_t)(bwk == 32 ? 5 : bwk == 16 ? 4 : 3); G.lby = (uint8_t)(bhk == 16 ? 4 : 3);
    G.nbx = (uint8_t)(pgw / bwk);
    for (int by = 0; by < pgh / bhk; by++)
        for (int bx = 0; bx < pgw / bwk; bx++)
            G.bid[by * G.nbx + bx] = (uint8_t)((nr_tc_addr(psm, 0, 2, (uint32_t)(bx * bwk), (uint32_t)(by * bhk), NULL) >> 8) & 31u);
    G.ok = 1;
    return G;
}
inline uint32_t blk_at(const BlkGeo &G, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y)
{
    const uint32_t page = (x >> G.shx) + (y >> G.shy) * (bw >> G.bws);
    const uint32_t k = ((y & ((1u << G.shy) - 1u)) >> G.lby) * G.nbx + ((x & ((1u << G.shx) - 1u)) >> G.lbx);
    return (bp + page * 32u + G.bid[k]) & 16383u;
}
/* every block of rectangle [x0, x1) x [y0, y1) of (psm, bp, bw) gets an entry of wi; full_rows: rows of whole width
 * (uploads: the last row may be partial) */
void add_rect(uint32_t wi, int psm, uint32_t bp, uint32_t bw, uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1, uint32_t yfull)
{
    int bwk, bhk;
    (void)nr_tc_blk_dims(psm, &bwk, &bhk);
    const BlkGeo &G = blk_geo(psm);
    static int chk = -1;
    if (chk < 0) { const char *e = getenv("RG_GSM_ADDRCHECK"); chk = e && *e && *e != '0'; }
    const int pl = nr_tc_planes(psm);
    Reg &R = g_r;
    uint32_t run_w = NONE, run_k = 0;
    /* (perf lane) the writer's fields wrote() records, read once (add() -> mat() may grow R.wr: copies, not a
     * reference); its references and the entry count added in one go, before anything that could drop them (add(),
     * w_unref_n).  The blocks of a row are found first, 32 at a time, and their Blk entries prefetched: the Blk array
     * (16,384 x 40 bytes) misses the L2, and those misses were most of add_rect's time (town: ~0.23 ms per field) */
    const uint32_t wkey = R.wr[wi].key, wtgt = R.wr[wi].tgt, wtag = R.wr[wi].tag;
    const uint8_t wkind = R.wr[wi].kind;
    uint32_t nref = 0;
    auto refs_now = [&]() { if (nref) { R.wr[wi].refs += nref; R.n_ent += nref; nref = 0; } };
    for (uint32_t yb = y0 & ~(uint32_t)(bhk - 1); yb < y1; yb += (uint32_t)bhk)
        for (uint32_t xc = x0 & ~(uint32_t)(bwk - 1); xc < x1;) {
            uint32_t bl[32], xs[32], nbl = 0;
            for (; xc < x1 && nbl < 32; xc += (uint32_t)bwk) {
                const uint32_t b = blk_at(G, bp, bw, xc & 2047u, yb & 2047u);
                __builtin_prefetch(&R.blk[b], 1);
                __builtin_prefetch(&tr_lw[b], 1);
                bl[nbl] = b; xs[nbl++] = xc;
            }
            for (uint32_t k = 0; k < nbl; k++) {
            const uint32_t b = bl[k], xb = xs[k];
            if (chk && b != ((nr_tc_addr(psm, bp, bw, xb & 2047u, yb & 2047u, NULL) >> 8) & 16383u)) {
                fprintf(stderr, "gsm store: ADDRCHECK psm %d bp %u bw %u (%u, %u): %u vs %u\n", psm, bp, bw, xb, yb, b,
                        (nr_tc_addr(psm, bp, bw, xb & 2047u, yb & 2047u, NULL) >> 8) & 16383u);
                abort();
            }
            const int whole = xb >= x0 && xb + (uint32_t)bwk <= x1 && yb >= y0 && yb + (uint32_t)bhk <= yfull;
            const uint32_t aux = (xb & 0xFFFFu) | (yb << 16);
            Blk &B = R.blk[b];
            if (whole && pl == 7 && B.n <= 1) {
                /* (stage B2, the common case: a block written whole over at most one writer) add()'s clear, the old
                 * writer's references dropped in runs */
                if (B.n) {
                    if (B.first.w == run_w) run_k++;
                    else { refs_now(); if (run_k) w_unref_n(run_w, run_k); run_w = B.first.w; run_k = 1; }
                    R.n_cleared++;
                }
                B.first = Ent{ wi, aux };
                B.n = 1;
                nref++;
                mark(b);
                /* (wrote(B, b, R.wr[wi], 1)) */
                tr_lastw &L = tr_lw[b];
                if (L.ep != wkey) { L.ep_prev = L.ep; L.ep = wkey; }
                L.kind = wkind; L.whole = 1; L.tgt = wtgt; L.tag = wtag;
                tr_pst[b >> 5] = wkey;
                continue;
            }
            refs_now();
            if (run_k) { w_unref_n(run_w, run_k); run_k = 0; run_w = NONE; }
            add(b, wi, aux, whole, pl);
            }
        }
    refs_now();
    if (run_k) w_unref_n(run_w, run_k);
}
void inv_tables(uint32_t *inv)
{
    static const int fm[4] = { GS_PSMCT32, GS_PSMCT16, GS_PSMT8, GS_PSMT4 };
    static const int base[4] = { 0, 64, 192, 448 }, nsub[4] = { 1, 2, 4, 8 }, step[4] = { 32, 16, 8, 4 };
    for (int c = 0; c < 4; c++) {
        const nr_tc_blk *t = nr_tc_blk_of(fm[c]);
        for (uint32_t k = 0; k < t->bwk * t->bhk; k++) {
            const uint32_t px = k % t->bwk, py = k / t->bwk, s = t->shift[k] / (uint32_t)step[c];
            inv[base[c] + t->word[k] * (uint32_t)nsub[c] + s] = px | (py << 8);
        }
    }
}
}   // namespace

void tr_attach(const tr_gpu *g)
{
    Reg &R = g_r;
    for (uint32_t b = 0; b < 16384; b++) { R.blk[b] = Blk{ Ent{ 0, 0 }, 0, 0, 0 }; R.rest[b].clear(); }
    memset(R.tab, 0, sizeof R.tab);
    memset(R.dbits, 0, sizeof R.dbits);
    memset(tr_pst, 0, sizeof tr_pst);
    memset(tr_lw, 0, sizeof tr_lw);
    R.wr.clear(); R.freel.clear();
    R.blob.clear(); R.runs.clear(); R.pendd.clear(); R.pend_bytes = 0;
    for (size_t i = 0; i < R.hb.size(); i++) free(R.hb[i]);
    for (int k = 0; k < 32; k++) { for (uint8_t *q : R.hpool[k]) free(q); R.hpool[k].clear(); }
    R.hpool_bytes = 0;
    R.data.clear(); R.hb.clear(); R.dfree.clear(); R.by_oid.clear();
    for (int l = 0; l < 3; l++) { R.lim_head[l] = R.lim_tail[l] = NONE; R.lim_bytes[l] = 0; }
    R.h = Heap();
    R.gpu = g ? *g : tr_gpu();
    R.on = g != NULL;
    if (!R.on) return;
    { const char *e = getenv("RG_GSM_PROF"); tr_prof_on = e && *e && *e != '0'; }
    { const char *e = getenv("RG_GSM_SHARECHECK"); g_shchk.on = e && *e && *e != '0'; }
    { const char *e = getenv("RG_GSM_LIMBO_MB"); if (e && *e) R.lim_max[1] = (uint64_t)atol(e) << 20; }
    { const char *e = getenv("RG_GSM_HLIMBO_MB"); if (e && *e) R.lim_max[2] = (uint64_t)atol(e) << 20; }
    R.h.cap = ST_CAP0;
    if (!R.gpu.grow(R.gpu.user, R.h.cap)) { R.on = 0; R.gpu = tr_gpu(); return; }
    memset(put_at(ST_TAB, 16384u * 8u), 0, 16384u * 8u);
    uint32_t *inv = (uint32_t *)put_at(ST_INV, 960u * 4u);
    memset(inv, 0, 960u * 4u);
    inv_tables(inv);
    tr_flush();
}

/* (stage B2) a block's table entry (gs_store.hlsli): none (0, 0); one writer inline (record | 1, aux); more: their
 * entries (record, aux) at a run (run, count) */
void tr_flush(void)
{
    Reg &R = g_r;
    if (!R.on) return;
    const double t0 = now_us();
    const uint64_t q0 = tr_prof_on ? tr_prof_now() : 0;
    uint64_t q1 = q0;
    R.dl.clear();
    for (uint32_t k = 0; k < 256; k++) {
        uint64_t m = R.dbits[k];
        if (!m) continue;
        R.dbits[k] = 0;
        do {
            const uint32_t b = k * 64u + (uint32_t)__builtin_ctzll(m);
            m &= m - 1;
            R.dl.push_back((uint16_t)b);
        } while (m);
    }
    if (R.dl.empty() && R.runs.empty() && R.pendd.empty()) { h_release(); return; }
    if (!R.dl.empty()) {
        size_t nd = 0;
        const size_t ndirty = R.dl.size();
        for (size_t di_ = 0; di_ < ndirty; di_++) {
            const uint16_t b = R.dl[di_];
            Blk &B = R.blk[b];
            const uint32_t n = B.n;
            if (n == 0 && B.run_cap) { h_free(B.run_off, B.run_cap * 8u); B.run_cap = 0; B.run_off = 0; }
            uint32_t t0v, t1v;
            if (n == 0) { t0v = 0; t1v = 0; }
            else if (n == 1) { t0v = R.wr[B.first.w].goff | 1u; t1v = B.first.aux; }
            else {
            if (n > B.run_cap) {
                if (B.run_cap) h_free(B.run_off, B.run_cap * 8u);
                uint32_t c = 4;
                while (c < n) c <<= 1;
                B.run_off = h_alloc(c * 8u);
                B.run_cap = h_size(c * 8u) / 8u;
            }
            uint32_t *o = (uint32_t *)put_at(B.run_off, n * 8u);
            for (uint32_t i = 0; i < n; i++) { const Ent &e = ent(b, i); o[2 * i] = R.wr[e.w].goff; o[2 * i + 1] = e.aux; }
            t0v = B.run_off; t1v = n;
            }
            /* (stage B2) a block whose entry is what the GPU table holds already (a block written back to the same
             * writer record, e.g. an upload sharing the texels of the one before the last) is not sent again */
            if (R.tab[2 * b] == t0v && R.tab[2 * b + 1] == t1v) continue;
            R.tab[2 * b] = t0v; R.tab[2 * b + 1] = t1v;
            R.dl[nd++] = (uint16_t)b;
        }
        R.dl.resize(nd);
        if (tr_prof_on) { tr_prof_add(TRP_FL_RUNS, q1, ndirty); q1 = tr_prof_now(); }
        for (size_t i = 0; i < R.dl.size();) {
            size_t j = i + 1;
            while (j < R.dl.size() && R.dl[j] == R.dl[j - 1] + 1) j++;
            memcpy(put_at(ST_TAB + R.dl[i] * 8u, (uint32_t)(j - i) * 8u), R.tab + 2u * R.dl[i], (j - i) * 8u);
            i = j;
        }
        if (tr_prof_on) { tr_prof_add(TRP_FL_TAB, q1, R.dl.size()); q1 = tr_prof_now(); }
    }
    if (!R.pendd.empty()) {
        for (uint32_t di : R.pendd) {
            Data &d = R.data[di];
            if (d.state != DS_PEND) continue;   /* (released since) */
            if (!d.refs) {
                R.n_pend_dead++;
                if (!d.in_map) { d_release(di); continue; }
                h_free(d.goff, d.gsize);   /* (host limbo: its bytes only) */
                d.goff = 0;
                d.state = DS_HOST;
                lim_push(di, 2);
                continue;
            }
            memcpy(put_at(d.goff, d.gsize), R.hb[di], d.gsize);
            if (!g_shchk.on) { hb_put(R.hb[di], d.gsize); R.hb[di] = NULL; }
            d.state = DS_SENT;
            R.n_sent++; R.n_sent_bytes += d.gsize;
        }
        if (tr_prof_on) { tr_prof_add(TRP_FL_TEXELS, q1, R.pendd.size()); q1 = tr_prof_now(); }
        R.pendd.clear();
        R.pend_bytes = 0;
    }
    if (!R.runs.empty()) {
        R.n_flush++;
        R.n_flush_bytes += R.blob.size();
        const double t1 = now_us();
        R.gpu.put(R.gpu.user, R.runs.data(), (uint32_t)(R.runs.size() / 3u), R.blob.data(), (uint32_t)R.blob.size());
        R.us_put += now_us() - t1;
        if (tr_prof_on) tr_prof_add(TRP_FL_PUT, q1, R.runs.size() / 3u);
        R.runs.clear();
        R.blob.clear();
    }
    h_release();
    R.us_flush += now_us() - t0;
    if (tr_prof_on) tr_prof_add(TRP_FL_ALL, q0, 1);
}

int tr_flush_due(void)
{
    /* freed ranges are reused only after a flush (h_release): without one for long, e.g. write-backs with no reader
     * between them, the heap would only grow (as tr_upload's 6 MB pending bound) */
    const Reg &R = g_r;
    return R.on && (R.h.later_bytes > (4u << 20) || R.pend_bytes > (6u << 20));
}
int tr_runs_dirty(const uint32_t *runs, int nruns)
{
    Reg &R = g_r;
    if (!R.on) return 1;
    if (tr_flush_due()) return 1;
    for (int i = 0; i < nruns; i++) {
        const uint32_t a = runs[2 * i], n = runs[2 * i + 1];
        if (!n) continue;
        if ((uint64_t)a + n > (4u << 20)) return 1;
        for (uint32_t b = a >> 8; b <= (a + n - 1) >> 8; b++)
            if ((R.dbits[b >> 6] >> (b & 63u)) & 1u) { R.n_snap_dirty++; return 1; }
    }
    R.n_snap_clean++;
    return 0;
}
int tr_rows_prev(int psm, uint32_t bp, uint32_t bw, int x0, int y0, int x1, int y1, uint32_t out[4])
{
    Reg &R = g_r;
    if (!R.on || x1 <= x0 || y1 <= y0 || x0 < 0 || y0 < 0 || x1 > 2048 || y1 > 2048) return 0;
    int bwk, bhk;
    (void)nr_tc_blk_dims(psm, &bwk, &bhk);
    if (bwk <= 0 || bhk <= 0) return 0;
    const BlkGeo &G = blk_geo(psm);
    if (!bw) bw = 1;
    uint32_t pw = NONE;
    for (uint32_t yb = (uint32_t)y0 & ~(uint32_t)(bhk - 1); yb < (uint32_t)y1; yb += (uint32_t)bhk)
        for (uint32_t xb = (uint32_t)x0 & ~(uint32_t)(bwk - 1); xb < (uint32_t)x1; xb += (uint32_t)bwk) {
            /* the block's LAST writer (st_word applies them oldest first): an earlier one of other bit planes (a 24-bit
             * depth's upper byte) leaves the bits a same-format write-back made alone */
            const uint32_t b = blk_at(G, bp, bw, xb, yb);
            const Blk &B = R.blk[b];
            if (!B.n) return 0;
            const uint32_t lw = B.n == 1 ? B.first.w : R.rest[b].back().w;
            if (pw != NONE && lw != pw) return 0;
            pw = lw;
        }
    if (pw == NONE || pw >= R.wr.size()) return 0;
    const Writer &P = R.wr[pw];
    if (P.kind != TRK_WB || P.ld || P.psm != (uint32_t)psm || P.bp != bp || P.bw != bw || !P.w) return 0;
    if ((uint32_t)x0 < P.x0 || (uint32_t)y0 < P.y0 || (uint32_t)x1 > P.x0 + P.w || (uint32_t)y1 > P.y0 + P.n) return 0;
    out[0] = P.goff + ST_REC; out[1] = P.x0; out[2] = P.y0; out[3] = P.w;
    R.n_wb_prev++;
    return out[0] != 0;
}
int tr_rect_dirty(int psm, uint32_t bp, uint32_t bw, int x0, int y0, int x1, int y1)
{
    Reg &R = g_r;
    if (!R.on || x1 <= x0 || y1 <= y0 || x0 < 0 || y0 < 0) return 1;   /* (no answer: flush) */

    int bwk, bhk;
    (void)nr_tc_blk_dims(psm, &bwk, &bhk);
    if (bwk <= 0 || bhk <= 0) return 1;
    const BlkGeo &G = blk_geo(psm);
    if (!bw) bw = 1;
    for (uint32_t yb = (uint32_t)y0 & ~(uint32_t)(bhk - 1); yb < (uint32_t)y1; yb += (uint32_t)bhk)
        for (uint32_t xb = (uint32_t)x0 & ~(uint32_t)(bwk - 1); xb < (uint32_t)x1; xb += (uint32_t)bwk) {
            const uint32_t b = blk_at(G, bp, bw, xb & 2047u, yb & 2047u);
            if ((R.dbits[b >> 6] >> (b & 63u)) & 1u) return 1;
        }
    return 0;
}

/* (perf lane) the upload writer that a new upload of texel copy di over [x0, x1) x [y0, y1) of (psm, bp, bw) would only
 * replace: the only writer of every block there, of the same kind, copy, format and rectangle, held by those blocks only */
static uint32_t up_inplace(int psm, uint32_t bp, uint32_t bw, uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1, int kind, uint32_t di)
{
    Reg &R = g_r;
    static int on = -1;
    if (on < 0) { const char *e = getenv("RG_GSM_INPLACE"); on = !(e && e[0] == '0'); }
    if (!on || di == NONE || R.data[di].state == DS_HOST) return NONE;
    int bwk, bhk;
    (void)nr_tc_blk_dims(psm, &bwk, &bhk);
    if (bwk <= 0 || bhk <= 0) return NONE;
    const BlkGeo &G = blk_geo(psm);
    /* (the first block's writer decides first: most uploads go over another texture's writer, a failure costs O(1)) */
    const Blk &B0 = R.blk[blk_at(G, bp, bw, (x0 & ~(uint32_t)(bwk - 1)) & 2047u, (y0 & ~(uint32_t)(bhk - 1)) & 2047u)];
    if (B0.n != 1 || B0.first.w >= R.wr.size()) return NONE;
    const uint32_t pw = B0.first.w;
    {
        const Writer &P0 = R.wr[pw];
        if (P0.kind != kind || P0.di != di || P0.x0 != x0 || P0.y0 != y0 || P0.w != x1 - x0) return NONE;
    }
    uint32_t nb = 0;
    for (uint32_t yb = y0 & ~(uint32_t)(bhk - 1); yb < y1; yb += (uint32_t)bhk)
        for (uint32_t xb = x0 & ~(uint32_t)(bwk - 1); xb < x1; xb += (uint32_t)bwk) {
            const Blk &B = R.blk[blk_at(G, bp, bw, xb & 2047u, yb & 2047u)];
            if (B.n != 1 || B.first.w != pw) return NONE;
            nb++;
        }
    const Writer &P = R.wr[pw];
    if (P.kind != kind || P.di != di || P.ld || P.inpl || P.psm != (uint32_t)psm || P.bp != bp || P.bw != bw || P.x0 != x0 ||
        P.y0 != y0 || P.w != x1 - x0 || P.n != R.data[di].npx || P.refs != nb || P.goff != R.data[di].goff)
        return NONE;
    return pw;
}

void tr_upload(int psm, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y, uint32_t w, uint32_t npx, const uint8_t *texels,
               int copy, uint64_t oid)
{
    Reg &R = g_r;
    const int bpp = nr_tc_bpp(psm);
    const uint64_t oid0 = oid;   /* (the content key, also when sharing is off) */
    if (!R.on || !bpp || !w || !npx) return;
    if (!bw) bw = 1;
    if (R.pend_bytes > (6u << 20)) tr_flush();   /* (no reader since: the data goes now, in bounded pieces) */
    const double t0 = now_us();
    const uint64_t q0 = tr_prof_on ? tr_prof_now() : 0;
    const uint32_t bytes = (uint32_t)(((uint64_t)npx * (uint32_t)bpp + 7) / 8);
    const uint32_t tsize = (bytes + 7u) & ~3u;   /* (+4: the 24-bit fetch's second word) */
    /* the texels: an earlier upload's copy of the same oid, or a new one */
    uint32_t di = NONE;
    std::unordered_map<uint64_t, uint32_t>::iterator it = R.by_oid.end();
    static int noshare = -1;   /* (dev: $RG_GSM_NOSHARE=1, every upload its own copy) */
    if (noshare < 0) { const char *e = getenv("RG_GSM_NOSHARE"); noshare = e && *e && *e != '0'; }
    if (noshare) oid = 0;
    if (oid) {
        it = R.by_oid.find(oid);
        if (it != R.by_oid.end()) {
            const Data &d = R.data[it->second];
            /* (gsm stage C: also a copy still pending while a writer holds it -- stage B2 fenced that case after a
             * grey save2 Load screen on D3D11, whose cause was the backend's draw state, not the sharing: nr_d3d11.cpp
             * nr_draw) */
            if (d.psm == (uint32_t)psm && d.x == x && d.y == y && d.w == w && d.npx == npx && d.gsize == ST_REC + tsize)
                di = it->second;
        }
    }
    if (di != NONE && g_shchk.on && R.hb[di]) {
        g_shchk.hits++;
        if (memcmp(R.hb[di] + ST_REC, texels, bytes)) {
            if (!g_shchk.bad++)
                fprintf(stderr, "gsm store: SHARECHECK first mismatch: oid %016llx psm %d bp %u bw %u (%u,%u) w %u npx %u copy %d state %d\n",
                        (unsigned long long)oid, psm, bp, bw, x, y, w, npx, copy, R.data[di].state);
        }
    }
    if (di != NONE) {
        lim_unlink(di);
        Data &d = R.data[di];
        if (d.state == DS_HOST) {   /* (its bytes back into the store at the next flush, in a new range) */
            d.goff = h_alloc(d.gsize);
            rec_fill((uint32_t *)R.hb[di], GK_UPLOAD, (uint32_t)psm, x, y, w, npx, d.goff + ST_REC);
            d.state = DS_PEND;
            R.pendd.push_back(di);
            R.pend_bytes += d.gsize;
            R.n_revived++;
        }
        R.n_shared++; R.n_shared_bytes += bytes;
    } else {
        if (!R.dfree.empty()) { di = R.dfree.back(); R.dfree.pop_back(); }
        else { di = (uint32_t)R.data.size(); R.data.emplace_back(); R.hb.push_back(NULL); }
        Data &d = R.data[di];
        d = Data();
        d.oid = oid; d.psm = (uint32_t)psm; d.x = x; d.y = y; d.w = w; d.npx = npx;
        d.gsize = ST_REC + tsize;
        d.goff = h_alloc(d.gsize);
        d.state = DS_PEND;
        R.hb[di] = hb_get(d.gsize);
        R.pend_bytes += d.gsize;
        uint8_t *p = R.hb[di];
        rec_fill((uint32_t *)p, GK_UPLOAD, (uint32_t)psm, x, y, w, npx, d.goff + ST_REC);
        memcpy(p + ST_REC, texels, bytes);
        memset(p + ST_REC + bytes, 0, tsize - bytes);
        R.pendd.push_back(di);
        if (oid) {
            if (it != R.by_oid.end()) {   /* (the same oid, another shape: the old copy leaves the map) */
                const uint32_t od = it->second;
                it->second = di;
                R.data[od].in_map = 0;
                if (!R.data[od].refs && (R.data[od].state == DS_SENT || R.data[od].state == DS_HOST)) d_release(od);
            } else R.by_oid.emplace(oid, di);
            R.data[di].in_map = 1;
        }
    }
    const uint32_t rows = (npx + w - 1) / w, full_rows = npx / w;
    {
        /* (perf lane) the same texels uploaded again over exactly the upload before (each frame's re-upload): that
         * writer stays, under a new key, as rows_inplace -- its record is the shared copy's, every block's entry is
         * what the GPU has already: nothing dirty, nothing put, no entries replaced */
        const uint32_t pi = up_inplace(psm, bp, bw, x, y, x + w, y + rows, copy ? TRK_COPYUP : TRK_UPLOAD, di);
        if (pi != NONE) {
            Writer &P = R.wr[pi];
            P.key = ++R.seq;
            P.ck = oid0 ? ((uint32_t)oid0 ^ (uint32_t)(oid0 >> 32)) : P.key;
            R.n_wr[P.kind]++;
            R.n_up_inplace++;
            int bwk, bhk;
            (void)nr_tc_blk_dims(psm, &bwk, &bhk);
            const BlkGeo &G = blk_geo(psm);
            const uint32_t x1 = x + w, y1 = y + rows, yf = y + full_rows;
            for (uint32_t yb = y & ~(uint32_t)(bhk - 1); yb < y1; yb += (uint32_t)bhk)
                for (uint32_t xb = x & ~(uint32_t)(bwk - 1); xb < x1; xb += (uint32_t)bwk) {
                    const uint32_t b = blk_at(G, bp, bw, xb & 2047u, yb & 2047u);
                    wrote(R.blk[b], b, P, xb >= x && xb + (uint32_t)bwk <= x1 && yb >= y && yb + (uint32_t)bhk <= yf);
                }
            if (tr_prof_on) tr_prof_add(TRP_UP_WRITER, q0, bytes);
            R.us_up += now_us() - t0;
            return;
        }
    }
    R.data[di].refs++;
    const uint32_t wi = w_alloc();
    Writer &wr = R.wr[wi];
    wr.kind = (uint8_t)(copy ? TRK_COPYUP : TRK_UPLOAD);
    wr.psm = (uint8_t)psm; wr.bp = bp; wr.bw = bw; wr.x0 = x; wr.y0 = y; wr.w = w; wr.n = npx;
    wr.goff = R.data[di].goff; wr.gsize = 0; wr.di = di;
    wr.key = ++R.seq;
    wr.ck = oid0 ? ((uint32_t)oid0 ^ (uint32_t)(oid0 >> 32)) : wr.key;   /* (stage C) the texels' content key */
    R.n_wr[wr.kind]++;
    wr.refs = 1;   /* (held while its entries go in) */
    uint64_t q1 = 0, e0 = R.n_ent;
    if (tr_prof_on) { q1 = tr_prof_now(); tr_prof_add(TRP_UP_WRITER, q0, bytes); }
    add_rect(wi, psm, bp, bw, x, y, x + w, y + rows, y + full_rows);
    w_unref(wi);
    if (tr_prof_on) tr_prof_add(TRP_UP_BLOCKS, q1, R.n_ent - e0);
    R.us_up += now_us() - t0;
}

/* (perf lane, REPORT.md source B) a target written back again over exactly its previous write-back (each frame's
 * depth / colour target): that writer's rows take the new values IN PLACE when every block of the rectangle has it as
 * its last writer and nothing else holds it (refs = one entry per block).  Its record (kind, format, rectangle, data
 * offset) and every block's writer list stay what they are on the GPU, so nothing is dirty and nothing is put: the
 * early copy that follows a write-back (13 per field in town) needs no flush.  The writer gets a new key (content key)
 * as a new writer would; each block's last write is recorded (tr_rows_end).  The depth shader reads each pixel's old
 * value from the same word it writes (tr_rows_prev).  $RG_GSM_INPLACE=0: a new writer every time, as before */
static uint32_t rows_inplace(int psm, uint32_t bp, uint32_t bw, int x0, int y0, int x1, int y1)
{
    Reg &R = g_r;
    static int on = -1;
    if (on < 0) { const char *e = getenv("RG_GSM_INPLACE"); on = !(e && e[0] == '0'); }
    if (!on || x0 < 0 || y0 < 0 || x1 > 2048 || y1 > 2048) return NONE;
    int bwk, bhk;
    (void)nr_tc_blk_dims(psm, &bwk, &bhk);
    if (bwk <= 0 || bhk <= 0) return NONE;
    const BlkGeo &G = blk_geo(psm);
    uint32_t pw = NONE, nb = 0;
    for (uint32_t yb = (uint32_t)y0 & ~(uint32_t)(bhk - 1); yb < (uint32_t)y1; yb += (uint32_t)bhk)
        for (uint32_t xb = (uint32_t)x0 & ~(uint32_t)(bwk - 1); xb < (uint32_t)x1; xb += (uint32_t)bwk) {
            const uint32_t b = blk_at(G, bp, bw, xb, yb);
            const Blk &B = R.blk[b];
            if (!B.n) return NONE;
            const uint32_t lw = B.n == 1 ? B.first.w : R.rest[b].back().w;
            if (pw != NONE && lw != pw) return NONE;
            pw = lw;
            nb++;
        }
    if (pw == NONE || pw >= R.wr.size()) return NONE;
    const Writer &P = R.wr[pw];
    if (P.kind != TRK_WB || P.ld || P.inpl || P.psm != (uint32_t)psm || P.bp != bp || P.bw != bw || P.x0 != (uint32_t)x0 ||
        P.y0 != (uint32_t)y0 || P.w != (uint32_t)(x1 - x0) || P.n != (uint32_t)(y1 - y0) || P.refs != nb ||
        P.gsize != ST_REC + P.w * P.n * 4u || !P.goff)
        return NONE;
    return pw;
}

uint32_t tr_rows_begin(int kind, int psm, uint32_t bp, uint32_t bw, int x0, int y0, int x1, int y1, uint32_t tgt,
                       uint32_t *data_off, uint32_t tag)
{
    Reg &R = g_r;
    *data_off = 0;
    if (!R.on || x1 <= x0 || y1 <= y0) return 0xFFFFFFFFu;
    if (kind == TRK_WB) {
        const uint32_t pi = rows_inplace(psm, bp, bw ? bw : 1, x0, y0, x1, y1);
        if (pi != NONE) {
            Writer &w = R.wr[pi];
            w.key = ++R.seq;
            w.ck = w.key;
            w.tgt = tgt;
            w.tag = tag;
            w.refs++;   /* (held until tr_rows_end, as a new writer is) */
            w.inpl = 1;
            R.n_wr[kind]++;
            R.n_inplace++;
            *data_off = w.goff + ST_REC;
            return pi;
        }
    }
    const uint32_t wi = w_alloc();
    Writer &w = R.wr[wi];
    w.kind = (uint8_t)kind; w.psm = (uint8_t)psm; w.bp = bp; w.bw = bw ? bw : 1; w.tgt = tgt;
    w.x0 = (uint32_t)x0; w.y0 = (uint32_t)y0; w.w = (uint32_t)(x1 - x0); w.n = (uint32_t)(y1 - y0);
    w.gsize = ST_REC + w.w * w.n * 4u;
    w.goff = h_alloc(w.gsize);
    w.key = ++R.seq;
    w.ck = w.key;
    w.tag = tag;
    w.refs = 1;
    R.n_wr[kind]++;
    rec_fill((uint32_t *)put_at(w.goff, ST_REC), GK_ROWS, (uint32_t)psm, w.x0, w.y0, w.w, w.n, w.goff + ST_REC);
    *data_off = w.goff + ST_REC;
    return wi;
}
void tr_rows_end(uint32_t wi)
{
    Reg &R = g_r;
    if (wi == 0xFFFFFFFFu || !R.on) return;
    const Writer w = R.wr[wi];
    if (w.inpl) {
        /* (perf lane) the same writer, its entries as they were: only each block's last write (add()'s wrote()) */
        R.wr[wi].inpl = 0;
        int bwk, bhk;
        (void)nr_tc_blk_dims(w.psm, &bwk, &bhk);
        const BlkGeo &G = blk_geo(w.psm);
        const uint32_t x0 = w.x0, y0 = w.y0, x1 = w.x0 + w.w, y1 = w.y0 + w.n;
        for (uint32_t yb = y0 & ~(uint32_t)(bhk - 1); yb < y1; yb += (uint32_t)bhk)
            for (uint32_t xb = x0 & ~(uint32_t)(bwk - 1); xb < x1; xb += (uint32_t)bwk) {
                const uint32_t b = blk_at(G, w.bp, w.bw, xb & 2047u, yb & 2047u);
                wrote(R.blk[b], b, w, xb >= x0 && xb + (uint32_t)bwk <= x1 && yb >= y0 && yb + (uint32_t)bhk <= y1);
            }
        w_unref(wi);
        return;
    }
    add_rect(wi, w.psm, w.bp, w.bw, w.x0, w.y0, w.x0 + w.w, w.y0 + w.n, w.y0 + w.n);
    w_unref(wi);
}

/* (gsm stage C) a save state's store section: the registry's live writers, the texel copies they share, their data and
 * every block's writer list (no image of local memory).  Little-endian 32-bit words:
 *   'TRS1', version 1, ndata, nwriters, nblocks (blocks with writers), payload bytes
 *   data   x ndata:    oid lo, oid hi, psm, x, y, w, npx, texel bytes (tsize), then the texels (tsize bytes)
 *   writer x nwriters: kind, psm, bp, bw, x0, y0, w, n, tgt, data index (NONE: own data), own data bytes, then them
 *   block  x nblocks:  block, count, then count x (writer index, aux)
 * A load gives every writer a new key and ranges in the store; loaded writers answer tr_last as state loads (the
 * targets that wrote them do not exist in the loading process). */
namespace {
enum : uint32_t { TRS_MAGIC = 0x31535254u /* "TRS1" */, TRS_VERSION = 1u };
inline void sv_u32(std::vector<uint8_t> &o, uint32_t v) { const size_t at = o.size(); o.resize(at + 4); memcpy(o.data() + at, &v, 4); }
struct SvRd {
    const uint8_t *p, *e;
    bool bad = false;
    uint32_t u32() { if (e - p < 4) { bad = true; p = e; return 0; } uint32_t v; memcpy(&v, p, 4); p += 4; return v; }
    const uint8_t *bytes(uint32_t n) { if ((uint64_t)(e - p) < n) { bad = true; p = e; return NULL; } const uint8_t *q = p; p += n; return q; }
};
uint32_t gk_of(int kind) { return kind == TRK_UPLOAD || kind == TRK_COPYUP ? GK_UPLOAD : kind == TRK_WB || kind == TRK_COPY ? GK_ROWS : GK_WORDS; }
}   // namespace

int tr_save(std::vector<uint8_t> &out)
{
    Reg &R = g_r;
    out.clear();
    if (!R.on) return 0;
    tr_flush();   /* (every texel copy a writer holds is in the store now) */
    std::vector<uint32_t> wmap(R.wr.size(), NONE), dmap(R.data.size(), NONE), wl, dl;
    uint32_t nblk = 0;
    for (uint32_t b = 0; b < 16384; b++) {
        const Blk &B = R.blk[b];
        nblk += B.n != 0;
        for (uint32_t i = 0; i < B.n; i++) {
            const uint32_t w = ent(b, i).w;
            if (wmap[w] != NONE) continue;
            wmap[w] = (uint32_t)wl.size();
            wl.push_back(w);
            const uint32_t di = R.wr[w].di;
            if (di != NONE && dmap[di] == NONE) { dmap[di] = (uint32_t)dl.size(); dl.push_back(di); }
        }
    }
    /* the GPU ranges to read back (texels of the copies, rows / words of the others): (store offset, bytes, out offset) */
    struct Rd { uint32_t off, len; size_t at; };
    std::vector<Rd> rd;
    sv_u32(out, TRS_MAGIC); sv_u32(out, TRS_VERSION); sv_u32(out, (uint32_t)dl.size()); sv_u32(out, (uint32_t)wl.size());
    sv_u32(out, nblk); sv_u32(out, 0);
    for (uint32_t di : dl) {
        const Data &d = R.data[di];
        const uint32_t ts = d.gsize - ST_REC;
        sv_u32(out, (uint32_t)d.oid); sv_u32(out, (uint32_t)(d.oid >> 32)); sv_u32(out, d.psm); sv_u32(out, d.x); sv_u32(out, d.y);
        sv_u32(out, d.w); sv_u32(out, d.npx); sv_u32(out, ts);
        const size_t at = out.size();
        out.resize(at + ts);
        if (d.state == DS_PEND && R.hb[di]) memcpy(out.data() + at, R.hb[di] + ST_REC, ts);   /* (not reached after the flush) */
        else rd.push_back(Rd{ d.goff + ST_REC, ts, at });
    }
    for (uint32_t w : wl) {
        const Writer &x = R.wr[w];
        const uint32_t own = x.di == NONE && x.gsize > ST_REC ? x.gsize - ST_REC : 0;
        sv_u32(out, x.kind); sv_u32(out, x.psm); sv_u32(out, x.bp); sv_u32(out, x.bw); sv_u32(out, x.x0); sv_u32(out, x.y0);
        sv_u32(out, x.w); sv_u32(out, x.n); sv_u32(out, x.tgt); sv_u32(out, x.di == NONE ? NONE : dmap[x.di]); sv_u32(out, own);
        if (own) { const size_t at = out.size(); out.resize(at + own); rd.push_back(Rd{ x.goff + ST_REC, own, at }); }
    }
    for (uint32_t b = 0; b < 16384; b++) {
        const Blk &B = R.blk[b];
        if (!B.n) continue;
        sv_u32(out, b); sv_u32(out, B.n);
        for (uint32_t i = 0; i < B.n; i++) { const Ent &e = ent(b, i); sv_u32(out, wmap[e.w]); sv_u32(out, e.aux); }
    }
    /* the read-back: ranges in store order, neighbours (gaps under 64 KB) read as one */
    if (!rd.empty()) {
        if (!R.gpu.get) return -1;
        std::sort(rd.begin(), rd.end(), [](const Rd &a, const Rd &b) { return a.off < b.off; });
        std::vector<uint8_t> tmp;
        uint64_t got = 0;
        for (size_t i = 0; i < rd.size();) {
            size_t j = i + 1;
            uint32_t hi = rd[i].off + rd[i].len;
            while (j < rd.size() && rd[j].off <= hi + 65536u) { if (rd[j].off + rd[j].len > hi) hi = rd[j].off + rd[j].len; j++; }
            const uint32_t lo = rd[i].off;
            tmp.resize(hi - lo);
            if (!R.gpu.get(R.gpu.user, lo, hi - lo, tmp.data())) return -1;
            got += hi - lo;
            for (size_t k = i; k < j; k++) memcpy(out.data() + rd[k].at, tmp.data() + (rd[k].off - lo), rd[k].len);
            i = j;
        }
        R.n_sv_read += got;
    }
    { const uint32_t pay = (uint32_t)out.size(); memcpy(out.data() + 20, &pay, 4); }
    R.n_sv++;
    R.n_sv_bytes = out.size();
    return 0;
}

int tr_restore(const uint8_t *buf, size_t n)
{
    Reg &R = g_r;
    if (!R.on) return n ? -1 : 0;
    SvRd in{ buf, buf + n };
    uint32_t nd = 0, nw = 0, nb = 0;
    if (n) {
        const uint32_t mg = in.u32(), ver = in.u32();
        nd = in.u32(); nw = in.u32(); nb = in.u32();
        const uint32_t pay = in.u32();
        if (in.bad || mg != TRS_MAGIC || ver != TRS_VERSION || pay != n) { in.bad = true; nd = nw = nb = 0; }
    }
    /* a new registry on the same GPU side (the buffer keeps its size; its contents are rewritten) */
    tr_flush();
    {
        const tr_gpu g = R.gpu;
        const uint32_t cap = R.h.cap;
        const uint64_t keep_lim[3] = { R.lim_max[0], R.lim_max[1], R.lim_max[2] };
        for (uint32_t b = 0; b < 16384; b++) { R.blk[b] = Blk{ Ent{ 0, 0 }, 0, 0, 0 }; R.rest[b].clear(); }
        memset(tr_lw, 0, sizeof tr_lw);   /* (perf lane: the last-write fields reset with the blocks, as when they were in Blk) */
        memset(R.tab, 0, sizeof R.tab);
        memset(R.dbits, 0, sizeof R.dbits);
        R.wr.clear(); R.freel.clear();
        R.blob.clear(); R.runs.clear(); R.pendd.clear(); R.pend_bytes = 0;
        for (size_t i = 0; i < R.hb.size(); i++) free(R.hb[i]);
        R.data.clear(); R.hb.clear(); R.dfree.clear(); R.by_oid.clear();
        for (int l = 0; l < 3; l++) { R.lim_head[l] = R.lim_tail[l] = NONE; R.lim_bytes[l] = 0; R.lim_max[l] = keep_lim[l]; }
        R.h = Heap();
        R.h.cap = cap;
        R.gpu = g;
        memset(put_at(ST_TAB, 16384u * 8u), 0, 16384u * 8u);
        uint32_t *inv = (uint32_t *)put_at(ST_INV, 960u * 4u);
        memset(inv, 0, 960u * 4u);
        inv_tables(inv);
    }
    std::vector<uint32_t> dix(nd), wix(nw);
    uint32_t nwc = 0;   /* (writers made so far) */
    for (uint32_t i = 0; i < nd && !in.bad; i++) {
        const uint32_t lo = in.u32(), hi = in.u32(), psm = in.u32(), x = in.u32(), y = in.u32(), w = in.u32(), npx = in.u32(), ts = in.u32();
        const uint8_t *tx = in.bytes(ts);
        if (in.bad) break;
        const uint32_t di = (uint32_t)R.data.size();
        R.data.emplace_back(); R.hb.push_back(NULL);
        Data &d = R.data[di];
        d.oid = (uint64_t)lo | ((uint64_t)hi << 32); d.psm = psm; d.x = x; d.y = y; d.w = w; d.npx = npx;
        d.gsize = ST_REC + ts;
        d.goff = h_alloc(d.gsize);
        d.state = DS_PEND;
        R.hb[di] = hb_get(d.gsize);
        rec_fill((uint32_t *)R.hb[di], GK_UPLOAD, psm, x, y, w, npx, d.goff + ST_REC);
        memcpy(R.hb[di] + ST_REC, tx, ts);
        R.pendd.push_back(di);
        R.pend_bytes += d.gsize;
        if (d.oid && R.by_oid.find(d.oid) == R.by_oid.end()) { R.by_oid.emplace(d.oid, di); d.in_map = 1; }
        dix[i] = di;
    }
    for (uint32_t i = 0; i < nw && !in.bad; i++) {
        const uint32_t kind = in.u32(), psm = in.u32(), bp = in.u32(), bw = in.u32(), x0 = in.u32(), y0 = in.u32(), w = in.u32(),
                       cnt = in.u32(), tgt = in.u32(), dref = in.u32(), own = in.u32();
        const uint8_t *od = own ? in.bytes(own) : NULL;
        if (in.bad || kind == TRK_NONE || kind >= TRK_N || (dref != NONE && dref >= nd)) { in.bad = true; break; }
        const uint32_t wi = w_alloc();
        Writer &x = R.wr[wi];
        x.kind = (uint8_t)kind; x.psm = (uint8_t)psm; x.bp = bp; x.bw = bw; x.x0 = x0; x.y0 = y0; x.w = w; x.n = cnt; x.tgt = tgt;
        x.ld = 1;
        x.key = ++R.seq;
        x.ck = x.key;
        x.refs = 1;   /* (held until the lists are in) */
        if (dref != NONE) {
            x.di = dix[dref];
            x.goff = R.data[x.di].goff;
            R.data[x.di].refs++;
        } else {
            x.gsize = ST_REC + own;
            x.goff = h_alloc(x.gsize);
            uint8_t *p = put_at(x.goff, x.gsize);
            rec_fill((uint32_t *)p, gk_of((int)kind), kind == TRK_MAT || kind == TRK_LOAD ? (uint32_t)GS_PSMCT32 : psm, x0, y0, w, cnt,
                     x.goff + ST_REC);
            if (own) memcpy(p + ST_REC, od, own);
        }
        R.n_wr[TRK_LOAD]++;
        wix[i] = wi;
        nwc++;
    }
    for (uint32_t i = 0; i < nb && !in.bad; i++) {
        const uint32_t b = in.u32(), cnt = in.u32();
        if (in.bad || b >= 16384u || !cnt || R.blk[b].n) { in.bad = true; break; }
        Blk &B = R.blk[b];
        for (uint32_t k = 0; k < cnt && !in.bad; k++) {
            const uint32_t w = in.u32(), aux = in.u32();
            if (in.bad || w >= nwc) { in.bad = true; break; }
            const Ent e{ wix[w], aux };
            if (!B.n) B.first = e; else R.rest[b].push_back(e);
            B.n++;
            R.wr[wix[w]].refs++;
        }
    }
    for (uint32_t i = 0; i < nwc; i++) w_unref(wix[i]);   /* (the holds: a writer no list names goes) */
    if (in.bad) {   /* (a damaged section: an empty store, as at power-on) */
        for (uint32_t b = 0; b < 16384; b++) {
            Blk &B = R.blk[b];
            for (uint32_t i = 0; i < B.n; i++) w_unref(ent(b, i).w);
            R.rest[b].clear();
            B.n = 0;
        }
    }
    {   /* (stage C) the load is the last write of every block and page */
        const uint32_t lk = ++R.seq;
        for (uint32_t b = 0; b < 16384; b++) {
            tr_lastw &L = tr_lw[b];
            L.ep_prev = L.ep; L.ep = lk; L.kind = TRK_LOAD; L.whole = 0; L.tgt = 0; L.tag = 0;
            mark(b);
        }
        for (uint32_t p = 0; p < 512; p++) tr_pst[p] = lk;
    }
    tr_flush();
    if (in.bad) return -1;
    R.n_rs++;
    return 0;
}

uint32_t tr_key(uint32_t b)
{
    b &= 16383u;
    const Blk &B = g_r.blk[b];
    uint32_t h = 0;
    for (uint32_t i = 0; i < B.n; i++) { const Ent &e = ent(b, i); h = ((h ^ g_r.wr[e.w].ck) * 16777619u ^ e.aux) * 16777619u; }
    return B.n ? (h | 1u) : 0u;
}
uint32_t tr_next_key(void) { return g_r.seq + 1u; }
tr_lastw tr_lw[16384];   /* (perf lane) nr_texreg.h */
uint32_t tr_pst[512];

int tr_class(uint32_t b, int rpsm)
{
    const Reg &R = g_r;
    b &= 16383u;
    const Blk &B = R.blk[b];
    if (!B.n) return TRC_NEVER;
    const Writer &w0 = R.wr[ent(b, B.n - 1).w];
    for (uint32_t i = 0; i < B.n; i++) if (R.wr[ent(b, i).w].psm != w0.psm) return TRC_MIXED;
    const int wp = w0.psm, up = w0.kind == TRK_UPLOAD || w0.kind == TRK_COPYUP, tg = w0.kind == TRK_WB;
    if (wp == rpsm) return B.n == 1 ? TRC_SAME : TRC_SAMEFMT_OTHER;
    if (up && (wp == GS_PSMT8 || wp == GS_PSMT4) && (rpsm == GS_PSMCT32 || rpsm == GS_PSMCT24)) return TRC_T4T8UP_CT32;
    if (up && wp == GS_PSMCT32 && (rpsm == GS_PSMT8 || rpsm == GS_PSMT4)) return TRC_CT32UP_INDEX;
    if (tg && (wp == GS_PSMCT32 || wp == GS_PSMCT24) && (rpsm == GS_PSMT8 || rpsm == GS_PSMT4)) return TRC_CT32TGT_INDEX;
    if (up && wp == GS_PSMT4HH && (rpsm == GS_PSMCT24 || rpsm == GS_PSMZ24)) return TRC_T4HH_24;
    if (nr_tc_blk_of(wp)->bwk == nr_tc_blk_of(rpsm)->bwk && nr_tc_blk_of(wp)->bhk == nr_tc_blk_of(rpsm)->bhk &&
        nr_tc_addr(wp, 0, 1, 9, 9, NULL) == nr_tc_addr(rpsm, 0, 1, 9, 9, NULL))
        return TRC_SAMEFMT_OTHER;
    return TRC_CROSS;
}

void tr_describe(uint32_t b, char *buf, size_t cap)
{
    const Reg &R = g_r;
    size_t at = 0;
    buf[0] = 0;
    b &= 16383u;
    for (uint32_t i = 0; i < R.blk[b].n; i++) {
        const Ent &e = ent(b, i);
        const Writer &w = R.wr[e.w];
        int n = snprintf(buf + at, cap - at, "[%s psm %d bp %u bw %u rect %u,%u %ux%u org %u,%u tgt %u]", tr_kind_name[w.kind], w.psm, w.bp,
                         w.bw, w.x0, w.y0, w.w, w.n, e.aux & 0xFFFFu, e.aux >> 16, w.tgt);
        if (n < 0 || (size_t)n >= cap - at) break;
        at += (size_t)n;
    }
}

void tr_last(uint32_t b, int *kind, uint32_t *tgt)
{
    b &= 16383u;
    const Blk &B = g_r.blk[b];
    if (!B.n) { *kind = TRK_NONE; *tgt = 0; return; }
    const Writer &w = g_r.wr[ent(b, B.n - 1).w];
    *kind = w.ld ? TRK_LOAD : w.kind;
    *tgt = w.ld ? 0 : w.tgt;
}

void tr_stats(FILE *f)
{
    const Reg &R = g_r;
    if (!f || !R.on) return;
    uint64_t ents = 0, maxl = 0, blocks = 0;
    for (const Blk &B : R.blk) { ents += B.n; if (B.n > maxl) maxl = B.n; blocks += B.n != 0; }
    fprintf(f, "gsm store: writers made");
    for (int k = 1; k < TRK_N; k++) fprintf(f, " %s %llu", tr_kind_name[k], (unsigned long long)R.n_wr[k]);
    fprintf(f, "; live %llu (max %llu); entries %llu in %llu blocks (longest %llu), cleared %llu, pruned %llu, merged %llu\n",
            (unsigned long long)(R.wr.size() - R.freel.size()), (unsigned long long)R.n_live_max, (unsigned long long)ents,
            (unsigned long long)blocks, (unsigned long long)maxl, (unsigned long long)R.n_cleared, (unsigned long long)R.n_pruned,
            (unsigned long long)R.n_mat);
    fprintf(f, "gsm store: GPU buffer %u bytes (grown %llu times), heap live %llu (max %llu) top %u; flushes %llu, %llu bytes, %llu ranges\n",
            R.h.cap, (unsigned long long)R.h.grows, (unsigned long long)R.h.live, (unsigned long long)R.h.live_max, R.h.top,
            (unsigned long long)R.n_flush, (unsigned long long)R.n_flush_bytes, (unsigned long long)R.n_puts);
    fprintf(f, "gsm store: uploads overwritten before their texels were sent %llu; CPU ms: uploads %.0f, flushes %.0f (backend puts %.0f)\n", (unsigned long long)R.n_pend_dead, R.us_up / 1000.0, R.us_flush / 1000.0, R.us_put / 1000.0);
    fprintf(f, "gsm store: texel copies sent %llu (%llu KB); uploads sharing an earlier copy %llu (%llu KB, %llu from the host limbo); limbo: store %llu KB of %llu MB, host %llu KB of %llu MB, evicted %llu\n",
            (unsigned long long)R.n_sent, (unsigned long long)(R.n_sent_bytes >> 10), (unsigned long long)R.n_shared,
            (unsigned long long)(R.n_shared_bytes >> 10), (unsigned long long)R.n_revived, (unsigned long long)(R.lim_bytes[1] >> 10),
            (unsigned long long)(R.lim_max[1] >> 20), (unsigned long long)(R.lim_bytes[2] >> 10), (unsigned long long)(R.lim_max[2] >> 20),
            (unsigned long long)R.n_evicted);
    if (R.n_sv || R.n_rs)
        fprintf(f, "gsm store: state saves %llu (last %llu bytes; %llu bytes read back), state loads %llu\n", (unsigned long long)R.n_sv,
                (unsigned long long)R.n_sv_bytes, (unsigned long long)R.n_sv_read, (unsigned long long)R.n_rs);
    if (g_shchk.on)
        fprintf(f, "gsm store: share check: %llu hits compared, %llu with other bytes\n", (unsigned long long)g_shchk.hits,
                (unsigned long long)g_shchk.bad);
    if (tr_prof_on) {
        fprintf(f, "gsm prof (perf lane): depth write-backs from the previous rows %llu; early copies: %llu flushed first, %llu without (no unsent block); write-backs in place %llu, uploads in place %llu", (unsigned long long)R.n_wb_prev, (unsigned long long)R.n_snap_dirty, (unsigned long long)R.n_snap_clean, (unsigned long long)R.n_inplace, (unsigned long long)R.n_up_inplace);
        fprintf(f, "%c", 10);
        const double tick_ms = 1e-6;   /* (fixer r3) tr_prof_now counts ns */
        for (int k = 0; k < TRP_N; k++)
            fprintf(f, "gsm prof: %-28s %9.1f ms  n %llu\n", prof_name[k], (double)tr_prof_acc[k][0] * tick_ms, (unsigned long long)tr_prof_acc[k][1]);
    }
}
