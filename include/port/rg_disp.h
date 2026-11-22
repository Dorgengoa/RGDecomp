/* SPDX-License-Identifier: CC0-1.0 */
/* rg_disp.h -- the display description and the draw environment at the game boundary (emufinal lane flist, CENSUS R12;
 * successor of the game's libgraph calls).  Implemented in src/sce/graphics/libgraph.c.
 *
 * In the native-only rg-game these are src/native/render/nr_display.c: the display is a typed description (what is shown,
 * how it is scanned), a draw environment or the flip copy's list is game data read into an immediate-draw record run in
 * stream order, a read-back goes through the texture store; nothing is in flight, no register, channel or path wait is
 * involved.  The oracle twin (rg-game-oracle) keeps its emulated path behind the same names (src/sce/graphics/libgraph.c:
 * the libgraph / libdma calls the game made before), so its identity gates see what they saw.
 *
 *   rg_disp_reset(inter, omode, ff)   the display's reset and scan mode (was sceGsResetGraph(0, ..))
 *   rg_disp_paths_reset()             the GS input reset (was sceGsResetPath)
 *   rg_disp_dbuff_defaults(db, ..)    fills the game's double-buffer description with the defaults (sceGsSetDefDBuff);
 *                                     db is the game's 0x230-byte block (SDK sceGsDBuff layout)
 *   rg_disp_env_defaults(disp, ..)    the same for one display description (sceGsSetDefDispEnv)
 *   rg_draw_env_defaults(draw, ..)    the same for one draw environment (sceGsSetDefDrawEnv); returns its 8 entries
 *   rg_disp_show(disp)                the shown buffer / display window (was sceGsPutDispEnv): the description only
 *   rg_draw_env(env)                  a draw environment block (its header qword + (word, kind) entries, game data) run
 *                                     in stream order at the call (was sceGsPutDrawEnv)
 *   rg_disp_swap(db, id)              rg_disp_show(db's display id) + rg_draw_env(db's environment id) (sceGsSwapDBuff)
 *   rg_gs_drain()                     nothing left in flight (was sceGsSyncPath(0, 0)); natively nothing ever is
 *   rg_gs_read_rect(dst, bp, bw, psm, x, y, w, h)
 *                                     a local -> host read of a rectangle, done at return (was sceGsSetDefStoreImage +
 *                                     FlushCache + sceGsExecStoreImage + sceGsSyncPath)
 *   rg_disp_copy(ad, n)               the frame -> display copy (GfxFlipBuffersMaybe_143650): its n (word, kind) entries
 *                                     (game data the game keeps in its packet memory) run in stream order at the call
 *                                     (was a chain built with sceGifPk* and sent on DMA channel 2)
 * Plain C types only (game files are freestanding). */
#ifndef RG_PORT_RG_DISP_H
#define RG_PORT_RG_DISP_H

#ifdef __cplusplus
extern "C" {
#endif

int rg_disp_reset(int inter, int omode, int ffmode);
void rg_disp_paths_reset(void);
void rg_disp_dbuff_defaults(void *dbuff, int psm, int w, int h, int ztest, int zpsm, int clear);
void rg_disp_env_defaults(void *disp, int psm, int w, int h, int dx, int dy);
int rg_draw_env_defaults(void *draw, int psm, int w, int h, int ztest, int zpsm);
void rg_disp_show(const void *disp);
void rg_draw_env(const void *env);
void rg_disp_swap(void *dbuff, int id);
void rg_gs_drain(void);
int rg_gs_read_rect(void *dst, int bp, int bw, int psm, int x, int y, int w, int h);
void rg_disp_copy(const unsigned long long *ad, int n);
/* (emurt gsin, E3 addition) a draw environment block (its header qword + eight (word, kind) entries, game data) as a
 * state record of the frame list at place (DrawEnvWritePacket_157460): 1 = done (one list qword), 0 = not taken (the
 * oracle twin: the caller builds its packet) */
int rg_draw_env_place(void *place, const void *env);

#ifdef __cplusplus
}
#endif
#endif
