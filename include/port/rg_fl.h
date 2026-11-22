/* SPDX-License-Identifier: CC0-1.0 */
/* rg_fl.h -- the frame list (contract C3, owner lane flist, emufinal 2026-11-18; successor of nr_cmd.h's producer calls).
 *
 * The frame's draw list is a typed, ordered list of records named by their producers.  The game-facing calls stay the
 * game's own functions (DrawListBeginPrim_141b00, DrawListEndPrim_141a20, the DrawList* emitters); what they and the
 * other producers do inside is one of the calls below.  Nothing is written at a list place: the place is the game's
 * list cursor (where a DMA tag used to stand) and only identifies / orders the record.  The cursor arithmetic and the
 * memory-stack allocations of the game stay as they are.
 *
 * Order rule (unchanged): records run in list order; a sub-list runs where the record naming it stands; a 3D draw runs
 * where its order token stands.  So the draw order is the one the DMA chain had.
 *
 * No other lane writes DMA tags, CALL / RET entries or nr_cmd_* / nr_cl_* calls; DmaPktAddCallTag(IfSet) /
 * DmaPktPushQword stay game functions (lane flist) and use these calls inside.
 *
 * Types: plain C types only (game files are freestanding).  A sub-list id is the game's address of the sub-list's
 * first record (what a CALL targeted), i.e. (unsigned int)(uintptr_t) of the packet start on i686.
 *
 * (The M1 drop of this header, out/emufinal/flist/drop/, had static inline shims over nr_cmd_*; same signatures.) */
#ifndef RG_PORT_RG_FL_H
#define RG_PORT_RG_FL_H

#ifdef __cplusplus
extern "C" {
#endif

/* the calls (implemented in src/native/render/nr_fx.c):
 *   rg_fl_draw(place, token)      a typed 3D draw (the order token nr_api3d_token made) at its place
 *   rg_fl_sub(place, sublist)     a nested list (sublist = its first place)
 *   rg_fl_end_frame()             end of frame (after rg_fl_end; the frame list's send raises the completion)
 *   rg_fl_begin(list)             the frame's list begins at list (DrawListFrameBegin)
 *   rg_fl_sub_empty(sublist)      1 = the nested list's records are one empty end: name no rg_fl_sub for it
 *   rg_fl_sub_end(place, qw)      the end of a nested list (qw reserved qwords after it nobody reads)
 *   rg_fl_none(place)             a record without effect (keeps the list continuous)
 *   rg_fl_state(place, ad, n, last)  a draw-state record from n (value, register) pairs; last = it ends the nested list
 *   rg_fl_qword(place, qw)        DmaPktPushQword's qword: an order token (1), else 0
 *   rg_fl_end(place)              the list's end record
 *   rg_fl_send(list)              the frame list handed to the renderer (Vif1DmaStart_15e070; native: nr_fx.c, a call of
 *                                 the list run (finish flist r4: libdma_native.c is gone); the oracle twin: libdma.c);
 *                                 returns 1 when the list's end record carried the end of frame: the caller then
 *                                 calls the game's completion directly (port/rg_loop.h rg_loop_complete, RG_COMPLETE_FRAME);
 *                                 no interrupt is raised (emufinal finish r2: was void + the VIF1 interrupt)
 *   rg_fl_sub_next(ctx, sublist)  a nested list at the draw context's list cursor (ctx + 4), cursor advanced
 *                                 (= DmaPktAddCallTag_141b80; an empty nested list: nothing)
 *   rg_fl_sub_next_ifset(ctx, sublist)  the same when sublist != 0; returns the cursor (= DmaPktAddCallTagIfSet_141bb0) */
void rg_fl_draw(void *list_place, unsigned int order_token);
void rg_fl_sub(void *list_place, unsigned int sublist_id);
void rg_fl_end_frame(void);
void rg_fl_begin(unsigned int list);
int rg_fl_sub_empty(unsigned int sublist_id);
void rg_fl_sub_end(void *list_place, unsigned int payload_qw);
void rg_fl_none(void *list_place);
void rg_fl_state(void *list_place, const unsigned long long *ad, int n, int last);
int rg_fl_qword(void *list_place, const void *qw);
void rg_fl_end(void *list_place);
int rg_fl_send(unsigned int list);
void rg_fl_sub_next(void *ctx, unsigned int sublist_id);
unsigned int rg_fl_sub_next_ifset(void *ctx, unsigned int sublist_id);

/* ---- contract E2 (emurt lane scene, 2026-11-20): the typed frame list -------------------------------------------
 * A frame list is a native list object; a game list place (where the game's list cursor stands) is only the KEY that
 * names it.  Records are typed (struct nr_cmd, src/native/render/nr_cmd.h: NR_CMD_STATE / PRIMS / UPLOAD / COPY /
 * PALETTE / DISPLAY / MARKER / DRAW3D / LIST_END); a nested list is a child object at the record's position.
 *   rg_fl_list_of(place)    the list object the game place belongs to.  A record stands where the game's cursor stands:
 *                           name one record per rg_fl_list_of(place) call (a producer naming records at several places
 *                           asks for each place); a place that already holds a record is that record's slot (the record
 *                           is replaced, as the game rewriting a list slot)
 *   rg_fl_put(list, rec)    a typed record at that position
 *   rg_fl_child(list, child)  a nested list at that position (child = rg_fl_list_of(the nested list's first place))
 *   rg_fl_draw / rg_fl_end_frame are kept (C3).
 * The game-facing C3 names above (rg_fl_sub*, rg_fl_none, rg_fl_state, rg_fl_qword, rg_fl_end) are kept as the game
 * files' names; inside they are these calls.  M1 shim: the objects are today's records by place (identity). */
typedef struct rg_fl_list rg_fl_list;
struct nr_cmd;
rg_fl_list *rg_fl_list_of(void *game_place);
void rg_fl_put(rg_fl_list *list, const struct nr_cmd *rec);
void rg_fl_child(rg_fl_list *list, rg_fl_list *child);
/* (E2) GfxEndFrame_141c20 in two parts: rg_gfx_end_frame_submit(draw_ctx, flag) = the frame's end (perf meter, flip /
 * present, list end record, send, T0 reset, completion) and rg_gfx_end_frame_wait(draw_ctx) = the field pacing wait.
 * GfxEndFrame_141c20(ctx, flag) == submit + wait.  M1: the field wait still sits inside the flip
 * (GfxFlipBuffersMaybe_143650, lane gsin), so submit runs today's whole body and wait is empty (identity); the split
 * moves when gsin exposes the flip's pacing (drop/CHANGES.txt). */
void rg_gfx_end_frame_submit(void *draw_ctx, int flag);
void rg_gfx_end_frame_wait(void *draw_ctx);

#ifdef __cplusplus
}
#endif
#endif
