/* SPDX-License-Identifier: CC0-1.0 */
/* The address -> resource registry of the native device's store (gsm lane; C++, nr_dev.cpp's side).
 *
 * The game names its resources by GS block addresses (base, row width, format: nr_texref / nr_targetref), and reuses
 * blocks across resources and formats (a target's rows read as an index texture, a palette taken from a target, an
 * upload read as target rows).  This registry answers, per 256-byte block, which resources wrote it and in what
 * order, so that every reader of a block is served from the resources themselves:
 *   - per block an ordered list of writers (oldest first); a writer that covers every bit of the block ends the list,
 *     one that covers every texel in some planes drops the earlier writers of those planes only;
 *   - a writer is an upload (its texels as the game sent them), a target write-back or a store copy (rows of stored
 *     values, made on the GPU: CS_store_wb_* / CS_store_copy), or a block's words (a block with more than 48 writers
 *     composed into one, CS_store_compose; a state load);
 *   - the words of a block are made only where a reader reads them, from the writers in order (gs_store.hlsli
 *     st_word on the GPU).
 * Stage B: the registry IS the store.  It keeps, in one GPU buffer the backend holds (GpuBackend::store_*), its own
 * tables (per block the writer list) and the writers' data; nothing in it is an image of local memory.
 * The GPU side is kept in step lazily: tr_flush() sends what changed (the device calls it before every GPU op that
 * reads the store). */
#ifndef RG_NR_TEXREG_H
#define RG_NR_TEXREG_H

#include <stdint.h>
#include <stdio.h>

#include <chrono>
#include <vector>

enum { TRK_NONE = 0, TRK_UPLOAD, TRK_COPYUP, TRK_WB, TRK_COPY, TRK_LOAD, TRK_MAT, TRK_N };
/* the conversion a reader's block needs (tr_class) */
enum { TRC_NEVER = 0, TRC_SAME, TRC_SAMEFMT_OTHER, TRC_T4T8UP_CT32, TRC_CT32UP_INDEX, TRC_CT32TGT_INDEX, TRC_T4HH_24,
       TRC_CROSS, TRC_MIXED, TRC_N };
extern const char *const tr_kind_name[TRK_N];
extern const char *const tr_class_name[TRC_N];

/* the GPU side (the device's backend): grow keeps the contents; put writes nruns byte ranges (runs: destination
 * offset, length, offset in blob); compose makes block b's 64 words from its writers into the store at off */
typedef struct tr_gpu {
    void *user;
    int (*grow)(void *user, uint32_t cap);
    void (*put)(void *user, const uint32_t *runs, uint32_t nruns, const uint8_t *blob, uint32_t nblob);
    void (*compose)(void *user, uint32_t block, uint32_t off);
    /* (stage C) len bytes of the store buffer at off to the host (a state save; waits): 0 failed */
    int (*get)(void *user, uint32_t off, uint32_t len, uint8_t *out);
} tr_gpu;
/* a new store on this GPU side (NULL: none): every writer dropped, the tables sent again */
void tr_attach(const tr_gpu *g);
/* send the changed tables and the pending data */
void tr_flush(void);
/* (perf lane) nonzero when a block of rectangle [x0, x1) x [y0, y1) of (psm, bp, bw) has a table entry not yet sent
 * (written since the last tr_flush): a GPU reader of only those blocks' stored words needs the flush first */
int tr_rect_dirty(int psm, uint32_t bp, uint32_t bw, int x0, int y0, int x1, int y1);
/* (perf lane) nonzero when a flush is due anyway: more than 4 MB freed since the last one (reused only after it) or
 * 6 MB of texels pending */
int tr_flush_due(void);
/* (perf lane) nonzero when a block of the byte runs (runs[2i] = local-memory byte address, runs[2i + 1] = bytes) has a
 * table entry not yet sent, or a flush is due (tr_flush_due): a GPU read of those words needs the flush first */
int tr_runs_dirty(const uint32_t *runs, int nruns);
/* (perf lane) nonzero when every block of rectangle [x0, x1) x [y0, y1) of (psm, bp, bw) has as its LAST writer the same
 * write-back (TRK_WB) of (psm, bp, bw) whose rows cover the rectangle: out = (its data offset, x0, y0, row width).
 * Its rows then hold the rectangle's stored values, whatever the store's table on the GPU says yet */
int tr_rows_prev(int psm, uint32_t bp, uint32_t bw, int x0, int y0, int x1, int y1, uint32_t out[4]);

/* an upload: npx linear texels of psm into (x, y, w, .) of (bp, bw); copy: a store copy made as an upload; oid: the
 * texels' content key (the device's 64-bit hash of bytes + rectangle, 0: none): (stage B2) uploads of the same oid share
 * one copy of the texels in the store (sent once; kept a while after its last writer dies, for the next one) */
void tr_upload(int psm, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y, uint32_t w, uint32_t npx, const uint8_t *texels,
               int copy, uint64_t oid);
/* a rows writer (TRK_WB / TRK_COPY) of rectangle [x0, x1) x [y0, y1) of (psm, bp, bw): begin gives its data offset in
 * the store (the GPU op that makes the rows goes between, after a tr_flush), end puts it into the blocks' lists */
uint32_t tr_rows_begin(int kind, int psm, uint32_t bp, uint32_t bw, int x0, int y0, int x1, int y1, uint32_t tgt,
                       uint32_t *data_off, uint32_t tag = 0);
void tr_rows_end(uint32_t w);
/* (gsm stage C) save states: the store's live writers, the texel copies they hold, their data (read back from the
 * store) and every block's writer list -- never an image of local memory.  tr_save fills out (0 ok, -1 read-back
 * failed); tr_restore replaces the store by a saved one (n 0: an empty store; 0 ok, -1 refused: the store is empty) */
int tr_save(std::vector<uint8_t> &out);
int tr_restore(const uint8_t *buf, size_t n);
/* the class of reading block b as reader_psm */
int tr_class(uint32_t b, int reader_psm);
/* a content key of block b: changes whenever its writer list changes (0: never written); (stage C) uploads are keyed by
 * their texels' content key, so an upload of the same texels to the same place keys the block as before */
uint32_t tr_key(uint32_t b);
/* (gsm stage C) the device's bookkeeping from the registry: every write operation (upload, write-back, copy, state load)
 * has a key, increasing (tr_next_key: the next operation's); per block the key of the last operation that wrote it
 * (tr_epoch, 0: never written) and the one before (tr_epoch_prev); per 8 KB page the key of the last write into it
 * (tr_page_stamp; a block list merged into one writer is no write); tr_last_ex: that operation's kind (TRK_*; a state
 * load: TRK_LOAD), whether it covered the whole block, the target it wrote back (tgt), the device's tag */
uint32_t tr_next_key(void);
/* (perf lane) kept in compact tables outside the registry's block records and read inline: the device asks them per
 * block in its loops (f2_compose, tx_pal, blk_write_gpu), where an out-of-line call into a 40-byte record per block
 * cost what emufinal's flat r->blk_epoch / r->page_stamp arrays did not */
struct tr_lastw { uint32_t ep, ep_prev, tgt, tag; uint8_t kind, whole, pad_[2]; };
extern tr_lastw tr_lw[16384];
extern uint32_t tr_pst[512];
inline uint32_t tr_epoch(uint32_t b) { return tr_lw[b & 16383u].ep; }
inline uint32_t tr_epoch_prev(uint32_t b) { return tr_lw[b & 16383u].ep_prev; }
inline uint32_t tr_page_stamp(uint32_t pg) { return tr_pst[pg & 511u]; }
inline void tr_last_ex(uint32_t b, int *kind, int *whole, uint32_t *tgt, uint32_t *tag)
{
    const tr_lastw &L = tr_lw[b & 16383u];
    *kind = L.kind; *whole = L.whole; *tgt = L.tgt; *tag = L.tag;
}
/* the block's writers as text (diagnostics) */
void tr_describe(uint32_t b, char *buf, size_t cap);
/* the holder map's answer: kind of the last writer, the target it wrote back (0 none) */
void tr_last(uint32_t b, int *kind, uint32_t *tgt);
void tr_stats(FILE *f);

/* (gsm stage B2, dev only: $RG_GSM_PROF=1) per-phase CPU time of the GS worker's store upkeep (QueryPerformanceCounter
 * ticks + call / item counts); exit lines "gsm prof" (tr_stats) */
enum { TRP_XFER = 0, TRP_UP_WRITER, TRP_UP_BLOCKS, TRP_FL_ALL, TRP_FL_RUNS, TRP_FL_TAB, TRP_FL_TEXELS, TRP_FL_PUT,
       TRP_PUT_DESC, TRP_PUT_COPY, TRP_PUT_DISPATCH, TRP_WB, TRP_COPY, TRP_MAT, TRP_WB_BE, TRP_N };
/* (fixer r3) the dev profiler ($RG_GSM_PROF) lives here as C++17 inline definitions: the backends (nr_d3d11.cpp /
 * nr_vulkan.cpp) are also linked into rg_gpu users without nr_texreg.cpp (rg-gpu-tests, rg-host-demo) */
inline int tr_prof_on;
inline uint64_t tr_prof_acc[TRP_N][2];
inline uint64_t tr_prof_now(void)   /* ns */
{
    return (uint64_t)std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
inline void tr_prof_add(int ph, uint64_t t0, uint64_t n)
{
    tr_prof_acc[ph][0] += tr_prof_now() - t0;
    tr_prof_acc[ph][1] += n;
}

#endif
