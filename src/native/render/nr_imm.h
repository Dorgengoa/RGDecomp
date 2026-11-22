/* SPDX-License-Identifier: CC0-1.0 */
/* Immediate draws (lane emurt gsin, 2026-11-20; docs/NATIVE-RENDER.md "Immediate draws"): the native 2D API's journals
 * (port/rg2d.h, nr_api.h items) and the game's own state lists become records the device worker runs in draw order.
 *
 * A record is the typed items as the producer made them (nr_api.h nr_api_item: a state group with named fields, a
 * colour, texel coordinates, a vertex) and nested records (a session's runs).  Nothing is decoded on the worker but
 * the items themselves: state items are made current through E1 (nr_draw.h nr_draw_apply; a texture item also through
 * nr_texstore_palette), vertex items assemble primitives the way an immediate-mode API does (current colour / texel
 * coordinates / fog, the primitive type's vertex count, strips and fans keep their last vertices), and primitives are
 * batched by class and attributes and handed to the device (gpu_nr_im_submit).
 *
 * Records reach the frame list as E2 records (port/rg_fl.h rg_fl_put: NR_CMD_PRIMS at the run's place, NR_CMD_STATE for
 * a state list at its place) or are queued to the worker at once in stream order (nr_imm_queue: the draw environment
 * and the frame -> display copy, port/rg_disp.h).
 *
 * Batches across records: a record that ends with a batch open leaves it open for the next record with the same
 * context (layout flags, task, frame) when the worker's queue runs records back to back; any other worker call draws
 * it first (nr_q.c hooks).  A plain state change that would end a batch freezes it instead (the state it was built
 * under is kept); the next primitive either finds the state back (the batch goes on) or draws it under the kept state.
 * Joined parts become one draw only when the device says the parts would draw the same (gpu_nr_im_mergeable). */
#ifndef RG_NR_IMM_H
#define RG_NR_IMM_H

#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

struct nr_api_item;

/* ---- game thread ---- */
/* the game task running (TaskTableRun_1f5340 override; rg_game_main.c): the screen-effect classes key on it */
const char *nr_imm_task(const char *name);
const char *nr_imm_task_peek(void);
/* the segment being closed was squeezed in X / scaled in Y by the UI layout (rg_layout_items): its sprites are not
 * snapped to native pixels in that axis (gpu_set_im_xfree) */
void nr_imm_note_xscaled(void);
void nr_imm_note_yscaled(void);
/* 1: immediate draws are recorded (the native renderer is on) */
int nr_imm_on(void);
/* rg2d_flush: the closing caller and whether the layout looked at the segment (the per-function census) */
void nr_imm_caller(const void *ra, int layout_scans);
/* a builder's runs: consecutive closed segments of one builder are one record whose E2 record stands at the first
 * segment's place (3 qwords of the builder's memory stack).  nr_imm_close_items: 0 not taken, 1 taken, 2 taken and it
 * starts a run (its slot at base).  nr_imm_end: the builder's run ends (rg2d_end).  nr_imm_abort: a run left open by
 * a session that never ended is dropped (rg2d_init). */
int nr_imm_can_take(void *pkt);
int nr_imm_close_items(void *pkt, void *base, const struct nr_api_item *items, int n, uint32_t qw);
void nr_imm_end(void *pkt);
void nr_imm_abort(void *pkt);
/* rg2d_end's end record: the session's list ends at place (an E2 NR_CMD_LIST_END there) */
void nr_imm_session_end(void *pkt, void *place);
/* raw sessions (rg2d_raw_open .. rg2d_raw_commit): a segment's items kept for the session's record, its E2 slot at base
 * (1 taken, 0 not); comp = the segment carried the offscreen composite's program (the record's flag); dead = the
 * session's list ended inside this segment (nothing after it is drawn) */
int nr_imm_raw_on(void);
int nr_imm_raw_can_take(void *pkt);
int nr_imm_raw_seg(void *pkt, void *base, const struct nr_api_item *items, int n, int comp, int dead);
/* DrawListEndPrim_141a20: the session that began at pkt is complete: one record of its segments in order (runs
 * nested) at pkt, its list end after it.  1 = made, 0 = the session stays as its segments' records */
int nr_imm_end_prim(uint32_t pkt);
/* a state / vertex list from GAME DATA (the game's draw environments, the flip copy's list, the frame list's small
 * state blocks): n (word, kind) pairs, each decoded once here (nr_api_item_from_game).  Returns the record id (0: none) */
/* draws: its vertex items draw (a draw environment's clear, the flip copy); 0: a state list (vertex items set nothing,
 * as they never drew) */
uint32_t nr_imm_rec_from_game(const uint64_t *pairs, int n, int draws);
/* run record id on the worker in stream order (behind everything queued so far) */
void nr_imm_queue(uint32_t id);

/* ---- worker ---- */
void nr_imm_run(uint32_t id);                 /* run one record (the frame list's NR_CMD_PRIMS / STATE) */
int nr_imm_rec_valid(uint32_t id);
/* (nr_interp.c census) a record's signature: FNV of its state items, its vertices counted and hashed apart */
void nr_imm_rec_info(uint32_t id, uint64_t *sig, uint32_t *nvtx, uint64_t *vhash);
/* the worker queue's hooks (nr_q.c): run = the call that may leave a batch open; flush draws it; tick sets it aside */
void nr_imm_batch_flush(void);
void nr_imm_batch_tick(int begin);
void nr_imm_worker_call(void *user, const void *data);   /* the queue entry of nr_imm_queue / the list run */
/* typed state items (nr_api.h; a game word decoded once at its data boundary by nr_api_item_from_game) made current
 * through E1 outside any record, in order: the 3D records' material state before their draw (nr_scene.c) */
void nr_imm_apply_state(const struct nr_api_item *items, int n);
/* the graphics system's reset (rg_disp_reset), in stream order: current vertex attributes and the vertex queue */
void nr_imm_reset(void);

/* save state: the worker's current vertex attributes (nr_display.c's section carries them) */
#define NR_IMM_SS_BYTES 64u
void nr_imm_ss_get(uint8_t out[NR_IMM_SS_BYTES]);
void nr_imm_ss_set(const uint8_t in[NR_IMM_SS_BYTES]);

void nr_imm_stats(FILE *f);

#ifdef __cplusplus
}
#endif
#endif
