/* SPDX-License-Identifier: CC0-1.0 */
/* Save calls.  See rg_save.h (lane emurt dev).  Every call runs on the card files when it is made
 * (mccard.c) and `R` holds the one result the game has not collected yet. */
#include "rg_save.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "mccard.h"

static struct {
    int started;     /* a successful rg_save_start ran */
    int session;     /* between rg_save_start and rg_save_stop */
    int op;          /* the request kind of the held result, 0 = none */
    int result;
    int r1, r2, r3;  /* card info outputs */
    char cwd[MC_PATH_MAX];
    int *o_type, *o_free, *o_format;
    char *o_cwd;
} R;

/* host side (never game state: src/savestate/ss_map.c policy row; external so the compiler
 * keeps it one symbol) */
struct rg_save_host {
    int64_t (*logic_ns)(void);
    int trace;
    mccard_io_stats tr_io;
    struct timespec tr_t0;
};
struct rg_save_host rg_save_host_v = {.trace = -1};
#define g_save_host rg_save_host_v

void rg_save_set_time_source(int64_t (*logic_ns)(void)) { g_save_host.logic_ns = logic_ns; }

void rg_save_reset(void) { memset(&R, 0, sizeof R); }

/* ---- timestamps --------------------------------------------------------------------- */
static int days_in(int y, int m)
{
    static const int d[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0))
        return 29;
    return d[m - 1];
}

void rg_save_datetime(void *user, struct mc_datetime *out)
{
    (void)user;
    int64_t ns = g_save_host.logic_ns ? g_save_host.logic_ns() : 0;
    uint64_t s = (ns > 0 ? (uint64_t)ns / 1000000000u : 0) + 12u * 3600u; /* base 2006-01-31 00:00:00 */
    int y = 2006, mo = 1, d = 31;
    uint64_t days = s / 86400u;
    uint32_t r = (uint32_t)(s % 86400u);
    while (days--) {
        if (++d > days_in(y, mo)) {
            d = 1;
            if (++mo > 12) {
                mo = 1;
                y++;
            }
        }
    }
    memset(out, 0, sizeof *out);
    out->year = (uint16_t)y;
    out->month = (uint8_t)mo;
    out->day = (uint8_t)d;
    out->hour = (uint8_t)(r / 3600u);
    out->min = (uint8_t)(r / 60u % 60u);
    out->sec = (uint8_t)(r % 60u);
}

/* ---- results ------------------------------------------------------------------------ */
int rg_save_result(int wait, int *op, int *result)
{
    (void)wait;
    if (R.op == 0)
        return RG_SAVE_IDLE;
    if (op)
        *op = R.op;
    if (R.o_type)
        *R.o_type = R.r1;
    if (R.o_free)
        *R.o_free = R.r2;
    if (R.o_format)
        *R.o_format = R.r3;
    if (R.o_cwd)
        memcpy(R.o_cwd, R.cwd, MC_PATH_MAX);
    R.o_type = R.o_free = R.o_format = NULL;
    R.o_cwd = NULL;
    R.op = 0;
    if (result)
        *result = R.result;
    return RG_SAVE_DONE;
}

/* RG_MC_TRACE=1: one stderr line per call with its host wall time and host I/O */
static void wall(struct timespec *ts)
{
#ifdef _WIN32
    timespec_get(ts, TIME_UTC);
#else
    clock_gettime(CLOCK_REALTIME, ts);
#endif
}

static int begin(void)
{
    if (!R.started)
        return RG_SAVE_ERR_NOT_STARTED;
    if (!R.session || R.op)
        return RG_SAVE_ERR_BUSY;
    if (g_save_host.trace < 0) {
        const char *e = getenv("RG_MC_TRACE");
        g_save_host.trace = e && *e && *e != '0';
    }
    if (g_save_host.trace) {
        mccard_get_io_stats(&g_save_host.tr_io);
        wall(&g_save_host.tr_t0);
    }
    R.o_type = R.o_free = R.o_format = NULL;
    R.o_cwd = NULL;
    return 0;
}

/* the call ran on the card files: hold its result for the game */
static int done(int op, int result)
{
    if (g_save_host.trace > 0) {
        struct timespec t1;
        wall(&t1);
        mccard_io_stats io;
        mccard_get_io_stats(&io);
        const mccard_io_stats *o = &g_save_host.tr_io;
        long long us = (t1.tv_sec - g_save_host.tr_t0.tv_sec) * 1000000LL + (t1.tv_nsec - g_save_host.tr_t0.tv_nsec) / 1000;
        fprintf(stderr, "mctrace: op %02X res %d host %lld us; wrote %u files %u B, read %u, meta %u, backup %u\n",
                op, result, us, io.files_written - o->files_written, io.bytes_written - o->bytes_written,
                io.files_read - o->files_read, io.meta_saves - o->meta_saves, io.backups - o->backups);
    }
    R.result = result;
    R.op = op;
    return 0;
}

static int bad_name(const char *name) { return !(name && name[0]); }

static void copy_name(char *dst, const char *src, size_t n)
{
    strncpy(dst, src, n - 1);
    dst[n - 1] = 0;
}

int rg_save_start(void)
{
    R.session = 1;
    rg_save_result(1, NULL, NULL); /* a result not collected yet is handed over (its outputs) */
    if (!mccard_inited()) {
        mccard_config mc;
        mccard_default_config(&mc);
        mc.clock = rg_save_datetime;
        mccard_init(&mc);
    }
    R.started = 1;
    return 0;
}

int rg_save_stop(void)
{
    if (R.session) {
        rg_save_result(1, NULL, NULL);
        R.session = 0;
    }
    return 1;
}

int rg_save_card_info(int card, int *type, int *free_clusters, int *formatted)
{
    int r = begin();
    if (r)
        return r;
    R.o_type = type;
    R.o_free = free_clusters;
    R.o_format = formatted;
    int res = mccard_getinfo(card, &R.r1, &R.r2, &R.r3);
    return done(RG_SAVE_OP_INFO, res);
}

static int open_as(int card, const char *path, int mode, int op)
{
    int r = begin();
    if (r)
        return r;
    if (bad_name(path))
        return RG_SAVE_ERR_BAD_NAME;
    char n[MC_PATH_MAX];
    copy_name(n, path, sizeof n);
    return done(op, mccard_open(card, n, mode));
}

int rg_save_open(int card, const char *path, int mode) { return open_as(card, path, mode, RG_SAVE_OP_OPEN); }
int rg_save_mkdir(int card, const char *path) { return open_as(card, path, MC_O_MKDIR, RG_SAVE_OP_MKDIR); }

int rg_save_close(int fd)
{
    int r = begin();
    return r ? r : done(RG_SAVE_OP_CLOSE, mccard_close(fd));
}

int rg_save_flush(int fd)
{
    int r = begin();
    return r ? r : done(RG_SAVE_OP_FLUSH, mccard_flush(fd));
}

int rg_save_read(int fd, void *buf, int size)
{
    int r = begin();
    if (r)
        return r;
    int res;
    void *tmp = size > 0 ? malloc((size_t)size) : NULL;
    if (size > 0 && !tmp) {
        res = MC_RES_DENIEDPERMIT;
    } else {
        res = mccard_read(fd, tmp, size);
        if (res > 0 && buf)
            memcpy(buf, tmp, (size_t)res);
        free(tmp);
    }
    return done(RG_SAVE_OP_READ, res);
}

int rg_save_write(int fd, const void *buf, int size)
{
    int r = begin();
    if (r)
        return r;
    return done(RG_SAVE_OP_WRITE, buf ? mccard_write(fd, buf, size) : MC_RES_DENIEDPERMIT);
}

int rg_save_chdir(int card, const char *dir, char *cwd_out)
{
    int r = begin();
    if (r)
        return r;
    if (bad_name(dir))
        return RG_SAVE_ERR_BAD_NAME;
    char n[MC_PATH_MAX];
    copy_name(n, dir, sizeof n);
    memset(R.cwd, 0, sizeof R.cwd);
    R.o_cwd = cwd_out;
    return done(RG_SAVE_OP_CHDIR, mccard_chdir(card, n, R.cwd));
}

int rg_save_list(int card, const char *pattern, unsigned mode, int maxent, void *table)
{
    int r = begin();
    if (r)
        return r;
    if (bad_name(pattern))
        return RG_SAVE_ERR_BAD_NAME;
    char n[MC_PATH_MAX];
    copy_name(n, pattern, sizeof n);
    int m = maxent > 0 ? maxent : 0;
    mc_dirent *tmp = m ? (mc_dirent *)calloc((size_t)m, sizeof *tmp) : NULL;
    int res = mccard_getdir(card, n, (int)mode, m, tmp);
    if (res > 0 && table && tmp)
        memcpy(table, tmp, (size_t)res * sizeof *tmp);
    free(tmp);
    return done(RG_SAVE_OP_LIST, res);
}

int rg_save_rename(int card, const char *from, const char *to)
{
    int r = begin();
    if (r)
        return r;
    if (!from || !from[0] || !to)
        return RG_SAVE_ERR_BAD_NAME;
    char n[MC_PATH_MAX], n2[MC_NAME_MAX];
    copy_name(n, from, sizeof n);
    copy_name(n2, to, sizeof n2);
    mc_dirent info;
    memset(&info, 0, sizeof info);
    memcpy(info.name, n2, MC_NAME_MAX);
    info.name[MC_NAME_MAX - 1] = 0;
    return done(RG_SAVE_OP_RENAME, mccard_setinfo(card, n, &info, MC_INFO_NAME));
}

int rg_save_format(int card)
{
    int r = begin();
    return r ? r : done(RG_SAVE_OP_FORMAT, mccard_format(card));
}
