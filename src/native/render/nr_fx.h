/* SPDX-License-Identifier: CC0-1.0 */
/* The frame list's records (nr_fx.c; contract E2 port/rg_fl.h, record kinds nr_cmd.h).  Renderer-internal. */
#ifndef RG_NR_FX_H
#define RG_NR_FX_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* what a record does when its list runs */
enum {
    FL_REC = 1,     /* a renderer record (draw state, primitive batch, display, copy, palette): run by nr_imm_queue */
    FL_UPLOAD = 2,  /* an upload with its arguments (payload) */
    FL_MARK = 3,    /* a record without effect */
    FL_DRAW = 4,    /* a typed 3D draw (id = its order token) */
    FL_CHILD = 5,   /* a nested list (id = its first place) */
    FL_END = 6,     /* the end of its list */
    FL_BAD = 7      /* a record nobody can run (the list stops) */
};
enum {
    FL_F_LAST = 1,  /* the record also ends its list */
    FL_F_STOP = 2,  /* the record ends the whole run (the frame list's end) */
    FL_F_IRQ = 4    /* the record carries the end of the frame */
};
typedef struct fl_rec {
    uint32_t place;   /* the game list place: the key, and the order of the list */
    uint16_t kind;    /* FL_* */
    uint16_t flags;   /* FL_F_* */
    uint32_t id;      /* the renderer record, order token or nested list it names */
    uint32_t aux;     /* reserved (0; kept so the NRCL version 5 record layout of save states stays) */
    uint32_t pay;     /* 1 + index of the payload kept with the record; 0 = none */
} fl_rec;

/* the record at place (created, or the one the game rewrites there); NULL: out of memory */
fl_rec *nr_fl_slot(uint32_t place);
const fl_rec *nr_fl_at(uint32_t place);
int nr_fl_payload(fl_rec *r, const void *data, uint32_t bytes);
void nr_fl_count(const fl_rec *r);
uint32_t nr_fl_generation(void);
/* the runtime's "a renderer consumes the list" (a run without one drops the list); default on */
void nr_fl_set_consumer(int on);
/* (fixer r1) run the frame list begun as list (rg_fl_send's body; the oracle twin's channel adapter calls it): 1 = its
 * end carried the end of frame */
int nr_fl_send(unsigned int list);
/* (fixer r2) 1 once a typed frame list was begun (nr_cl_begin) */
int nr_fl_begun(void);

#ifdef __cplusplus
}
#endif
#endif
