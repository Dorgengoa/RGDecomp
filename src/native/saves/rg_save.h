/* SPDX-License-Identifier: CC0-1.0 */
/* Save calls (lane emurt dev; PLAN.md D9 "Pad/MC servers -> native save files"; docs/SAVES.md,
 * docs/NATIVE-IOP.md section 6).  The game's own save code (the McXxxStep functions,
 * SaveMcInitStatus, McPollCardChange, SaveDirRenameJpToUs, ...: overrides under
 * overrides/src/main/file and sys) calls these functions by name.  Each call runs on the card
 * files (mccard.c: the card FILE STORE, byte-compatible with existing saves and PCSX2 imports)
 * and completes inside the call; its result is stored until the game collects it with
 * rg_save_result, which returns it at once.  No command queue, no pacing, no clock.
 *
 * The game's save steps are written as "make a call, then collect its result", so one result
 * is held at a time (RG_SAVE_ERR_BUSY while a result is not collected).  Request kinds are
 * numbered as the game compares them (RG_SAVE_OP_*); results are the card results (mccard.h
 * MC_RES_*, >= 0 = success value).  `card` is 0 / 1 (the game's two card slots); a save path is
 * a card path ("/BASCUS-97490.../file"). */
#ifndef RG_NATIVE_SAVE_H
#define RG_NATIVE_SAVE_H
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    RG_SAVE_OP_INFO = 1, RG_SAVE_OP_OPEN = 2, RG_SAVE_OP_CLOSE = 3,
    RG_SAVE_OP_READ = 5, RG_SAVE_OP_WRITE = 6, RG_SAVE_OP_FLUSH = 10, RG_SAVE_OP_MKDIR = 11,
    RG_SAVE_OP_CHDIR = 12, RG_SAVE_OP_LIST = 13, RG_SAVE_OP_FORMAT = 16, RG_SAVE_OP_RENAME = 19
};
/* rg_save_result: IDLE nothing to collect, DONE a result was collected (the value 0 is the
 * game's "not finished" answer, which this service never gives) */
enum { RG_SAVE_IDLE = -1, RG_SAVE_DONE = 1 };
/* call-time answers (0 = ran) */
#define RG_SAVE_ERR_NOT_STARTED (-100) /* rg_save_start has not run */
#define RG_SAVE_ERR_BUSY        (-200) /* the previous result is not collected yet */
#define RG_SAVE_ERR_BAD_NAME    (-210)

/* Save-file timestamps: 2006-01-31 12:00:00 + the game's logic time.  `logic_ns` returns the
 * logic time in ns (the runtime installs rg_loop_time_ns; NULL = the base time).  An mccard
 * clock function (mccard_config.clock) for the card's directory-entry times. */
void rg_save_set_time_source(int64_t (*logic_ns)(void));
struct mc_datetime;
void rg_save_datetime(void *user, struct mc_datetime *out);

void rg_save_reset(void); /* no session, nothing held (tests) */
int rg_save_start(void);  /* 0; opens the card files on first use */
int rg_save_stop(void);   /* 1; a result not collected is handed over (its outputs) first */
/* The held result: RG_SAVE_IDLE, or RG_SAVE_DONE with the request kind in *op and its result in
 * *result (either may be NULL).  `wait` is the game's argument; every call has completed. */
int rg_save_result(int wait, int *op, int *result);

int rg_save_card_info(int card, int *type, int *free_clusters, int *formatted);
int rg_save_open(int card, const char *path, int mode);
int rg_save_mkdir(int card, const char *path);
int rg_save_close(int fd);
int rg_save_read(int fd, void *buf, int size);
int rg_save_write(int fd, const void *buf, int size);
int rg_save_flush(int fd);
int rg_save_chdir(int card, const char *dir, char *cwd_out);
/* table: maxent 64-byte directory entries (mccard.h mc_dirent) */
int rg_save_list(int card, const char *pattern, unsigned mode, int maxent, void *table);
int rg_save_rename(int card, const char *from, const char *to);
int rg_save_format(int card);

#ifdef __cplusplus
}
#endif
#endif
