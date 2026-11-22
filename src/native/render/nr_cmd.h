/* SPDX-License-Identifier: CC0-1.0 */
/* The frame list's record kinds (contract E2, port/rg_fl.h; docs/NATIVE-RENDER.md "Frame list (emurt)").
 *
 * A producer names a record by its kind (enum nr_cmd_kind) and what the record runs: a renderer record (draw state, a
 * primitive batch, the display description), an upload / copy / palette with its E1 arguments, a typed 3D draw, a
 * marker or a list end.  The frame list (nr_fx.c) keeps the records by their game list place and runs them in the
 * game's list order.  (emurt finisher scene r1) the chain-command encoding of the earlier list (command words inside
 * transfer tags, the A+D state packets, the switch bits) is deleted. */
#ifndef RG_NR_CMD_H
#define RG_NR_CMD_H

#include <stdint.h>

/* (emufinal, from the deleted nr_cut.h) the RG_NR_API levels: the highest gated level set (7 = the frame list +
 * the typed state block = 9) and the highest the environment may ask for; the highest RG_NR_API3D level */
#ifndef NR_API_TOP
#define NR_API_TOP 9
#define NR_API_MAX 9
#define NR_API3D_TOP 9
#endif

/* ---- contract E2 (emurt lane scene): typed frame-list records (port/rg_fl.h rg_fl_put) -------------------------
 * The record kinds a producer names (gsin's nr_im / nr_api / rg2d, scene's DrawList* producers).  Values start at 16
 * (the transitional run codes 1 and 2 went with nr_gsin_compat.c; fixer r1). */
enum nr_cmd_kind {
    NR_CMD_STATE = 16,   /* draw state: id = the renderer's state record (E1 nr_draw_state delta) */
    NR_CMD_PRIMS,        /* a 2D / immediate primitive batch: id = the renderer's record */
    NR_CMD_UPLOAD,       /* E1 nr_texstore_upload at this position: u = its arguments (M1: the upload command) */
    NR_CMD_COPY,         /* E1 nr_texstore_copy: u = its arguments; M1: id = the state record it is today */
    NR_CMD_PALETTE,      /* E1 nr_texstore_palette: u = its arguments; M1: id = the state record it is today */
    NR_CMD_DISPLAY,      /* gsin's display description record: id */
    NR_CMD_MARKER,       /* a record without effect, or a producer's marker (id = the renderer's marker record, 0 = none) */
    NR_CMD_DRAW3D,       /* a typed 3D draw: id = its order token (nr_api3d_token; = rg_fl_draw) */
    NR_CMD_LIST_END      /* the end of this list (flags NR_RECF_FRAME_END: the list's end carries the end of frame) */
};
enum { NR_RECF_LAST = 1,       /* the record also ends its list (a nested list's last record) */
       NR_RECF_FRAME_END = 2 }; /* (NR_CMD_LIST_END) the end of the frame */
typedef struct nr_cmd {
    uint16_t kind;       /* enum nr_cmd_kind */
    uint16_t flags;      /* NR_RECF_* */
    uint32_t id;         /* the renderer record / token / marker the kind names */
    uint32_t span;       /* bytes of the game's list memory the record stands for (its cursor advance; 0 = 16) */
    uint32_t n;          /* bytes used in u */
    union { uint8_t raw[64]; uint32_t w[16]; uint64_t d[8]; } u;   /* UPLOAD / COPY / PALETTE: the E1 arguments */
} nr_cmd;

#ifdef __cplusplus
extern "C" {
#endif

/* (emufinal lane flist; port/rg_fl.h, contract C3) the frame list: typed records named by their producers, kept by
 * their place (the game's list cursor; nothing is written there) and run in list order by nr_fx.c.  Game code uses
 * port/rg_fl.h's rg_fl_* names; these are the renderer-side forms (nr_im.c, nr_api.c, nr_scene.c and the shims).
 * nr_cl_on / nr_cmd_typed: 1 = the list runs (RG_NR_API >= 7; always at the shipping defaults).  nr_cl_begin: the
 * list's first place (DrawListFrameBegin). */
int nr_cl_on(void);
void nr_cl_begin(uint32_t list);
int nr_cmd_typed(void);
#ifdef __cplusplus
}
#endif
#endif
