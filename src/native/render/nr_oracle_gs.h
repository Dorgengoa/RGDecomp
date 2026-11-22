/* SPDX-License-Identifier: CC0-1.0 */
/* The oracle twin's frame-list consumer (nr_oracle_gs.c; lane orc).  Only the oracle twin's renderer library defines
 * these (RG_NATIVE_ONLY = 0); nr_fx.c / nr_imm.c call them under #if !RG_NATIVE_ONLY. */
#ifndef RG_NR_ORACLE_GS_H
#define RG_NR_ORACLE_GS_H

#include <stdint.h>
#include <stdio.h>

#include "nr_vu1.h"

#ifdef __cplusplus
extern "C" {
#endif

int nr_orc_on(void);                   /* the adapter consumes the frame list ($RG_ORC=0: off) */
void nr_orc_rec(uint32_t id);          /* an immediate-draw record: its items as GS register writes */
void nr_orc_upload(const void *payload);   /* an upload record (nr_tsr_upload) */
/* a host image now (nr_tex_update: the movie frame): fmt = NR_TF_*, row_bytes = the source row pitch; 0 = not taken */
int nr_orc_present(int antiflicker, uint64_t buffer, uint64_t window);   /* the display merge circuit (GsDbufPutEnv) */
int nr_orc_upload_px(uint32_t base, uint32_t stride, uint32_t fmt, int x, int y, int w, int h, const void *px, int row_bytes);
int nr_orc_chain(uint32_t addr);       /* the game's DMA chain at addr into the VIF1 model; -1 refused */
void nr_orc_draw3d(uint32_t token);    /* a typed 3D draw (nr_orc3d.c) */
void nr_orc_frame_begin(void);         /* a frame list begins (nr_cl_begin) */
void nr_orc_ad(uint32_t reg, uint64_t word);   /* one register write into the open A+D packet */
void nr_orc_ad_flush(void);
void nr_orc_count3d(void);
void nr_orc_stats(FILE *f);
void nr_orc_log(const char *line);   /* $RG_ORC_LOG */
int nr_orc_logging(void);
void nr_orc_kicklog(int on);
void nr_orc_vustat(uint64_t out[4]);
/* (nr_orc3d.c) typed 3D draws */
typedef struct nr_orc3d_rec {
    int variant;              /* NRV_* */
    int part;                 /* a typed particle draw (no mesh) */
    int xrows;                /* per-node rows 82 / 88 applied (effect models) */
    uint32_t place;           /* the mesh group's game place (its VIF packet) */
    const nr_qw *c;           /* the constant block, VU rows 0..111 */
    const nr_qw *bones;       /* VU rows NR_BONE_ROW0.. */
    uint32_t bones_hi;        /* bone rows written */
    const uint32_t *src;      /* the draw request's places (src[4] model info, src[7] material key) */
    const nr_qw *pin;         /* typed particles: 6 qwords each (pos, scale, two corner rows, UV, colour) */
    uint32_t pin_n;
} nr_orc3d_rec;
int nr_orc_rec3d(uint32_t id, nr_orc3d_rec *out);   /* nr_scene.c: 0 = filled, -1 = no record */
void nr_orc_set_game(const void *tab);              /* nr_orc_game.c (rg-game-oracle only): D_00491280 */
void nr_orc_skin(uint32_t key, uint32_t pal, int nbones);   /* nr_api3d.c: the skin palette's UNPACK address */
void nr_orc_minfo(uint32_t key, uint32_t vbase, uint32_t voffset);   /* nr_api3d.c: model info's VIF BASE / OFFSET */
void nr_orc3d_stats(FILE *f);
/* the pieces it uses from the shared files (defined there under #if !RG_NATIVE_ONLY) */
struct nr_api_item;
int nr_imm_rec_walk(uint32_t id, void (*fn)(void *, const struct nr_api_item *, int), void *u);   /* nr_imm.c; -1 stale */
void nr_api_item_enc(const struct nr_api_item *it, uint32_t *reg, uint64_t *word);               /* nr_api.c */

#ifdef __cplusplus
}
#endif
#endif
