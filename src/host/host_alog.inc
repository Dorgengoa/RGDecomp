/* SPDX-License-Identifier: CC0-1.0
 * Measurement logs that never block the thread writing them (lane rsoak 2026-11-26, docs/NATIVE-RENDER.md
 * "Refresh-lock stalls").  rg_host_log_fopen(path) returns a FILE * (text mode, as fopen(path, "w")) whose
 * bytes go through an anonymous pipe (1 MB) to a drain thread that keeps them in memory, and a writer thread
 * that writes them to the file: a disk that stalls (the cache manager throttles writers of a busy volume;
 * 8-180 s seen on the SMR B: drive while other lanes copied trees) stalls only the writer thread, never the
 * game, worker or present thread that logs.  fclose() as usual; rg_host_log_wait_all() (also at exit) waits
 * until every closed log is on disk.  Off Windows (and if the pipe cannot be made): plain fopen. */
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
typedef struct rg_alog {
    HANDLE rd;
    FILE *out;
    SDL_Mutex *m;
    SDL_Condition *c;
    char *buf;
    size_t len, cap;
    int eof;
    SDL_AtomicInt done;   /* the writer finished (file closed) */
    SDL_Thread *drain, *writer;
    struct rg_alog *next;
} rg_alog;
static rg_alog *g_alogs;
static SDL_Mutex *g_alogs_m;

static int SDLCALL alog_drain(void *arg)
{
    rg_alog *a = (rg_alog *)arg;
    char tmp[65536];
    for (;;) {
        DWORD n = 0;
        BOOL ok = ReadFile(a->rd, tmp, sizeof tmp, &n, NULL);
        SDL_LockMutex(a->m);
        if (ok && n) {
            if (a->len + n > a->cap) {
                size_t nc = a->cap ? a->cap * 2 : 1u << 20;
                while (nc < a->len + n) nc *= 2;
                char *nb = (char *)realloc(a->buf, nc);
                if (nb) { a->buf = nb; a->cap = nc; }
            }
            if (a->len + n <= a->cap) { memcpy(a->buf + a->len, tmp, n); a->len += n; }
        }
        if (!ok || !n) a->eof = 1;
        SDL_SignalCondition(a->c);
        SDL_UnlockMutex(a->m);
        if (!ok || !n) break;
    }
    CloseHandle(a->rd);
    return 0;
}
static int SDLCALL alog_writer(void *arg)
{
    rg_alog *a = (rg_alog *)arg;
    char *mine = NULL;
    size_t mcap = 0;
    for (;;) {
        SDL_LockMutex(a->m);
        while (!a->len && !a->eof) SDL_WaitCondition(a->c, a->m);
        size_t n = a->len;
        int eof = a->eof;
        if (n) {
            if (n > mcap) { free(mine); mine = (char *)malloc(n); mcap = mine ? n : 0; }
            if (mine) memcpy(mine, a->buf, n); else n = 0;
            a->len = 0;
        }
        SDL_UnlockMutex(a->m);
        if (n) fwrite(mine, 1, n, a->out);   /* (may block on the disk: only this thread) */
        if (eof && !n) break;
    }
    free(mine);
    fclose(a->out);
    SDL_SetAtomicInt(&a->done, 1);
    return 0;
}
void rg_host_log_wait_all(void)
{
    if (!g_alogs_m) return;
    SDL_LockMutex(g_alogs_m);
    rg_alog *l = g_alogs;
    g_alogs = NULL;
    SDL_UnlockMutex(g_alogs_m);
    /* (a log still open, or a disk stalled past 30 s: left to the process exit) */
    uint64_t until = SDL_GetTicks() + 30000;
    for (rg_alog *x = l; x; x = x->next)
        while (!SDL_GetAtomicInt(&x->done) && SDL_GetTicks() < until) SDL_Delay(5);
    while (l) {
        rg_alog *nx = l->next;
        if (SDL_GetAtomicInt(&l->done)) {
            SDL_WaitThread(l->drain, NULL);
            SDL_WaitThread(l->writer, NULL);
            SDL_DestroyCondition(l->c);
            SDL_DestroyMutex(l->m);
            free(l->buf);
            free(l);
        } else {
            SDL_DetachThread(l->drain);
            SDL_DetachThread(l->writer);
        }
        l = nx;
    }
}
static void alog_atexit(void) { rg_host_log_wait_all(); }
void *rg_host_log_fopen(const char *path)
{
    FILE *out = fopen(path, "wb");   /* (the bytes as the text-mode FILE below produced them) */
    if (!out) return NULL;
    HANDLE rd = NULL, wr = NULL;
    rg_alog *a = (rg_alog *)calloc(1, sizeof *a);
    int fd = -1;
    FILE *f = NULL;
    if (a && CreatePipe(&rd, &wr, NULL, 1u << 20) && (fd = _open_osfhandle((intptr_t)wr, _O_WRONLY | _O_TEXT)) >= 0)
        f = _fdopen(fd, "w");
    if (!f) {
        if (fd >= 0) _close(fd); else if (wr) CloseHandle(wr);
        if (rd) CloseHandle(rd);
        free(a);
        fclose(out);
        return fopen(path, "w");
    }
    a->rd = rd;
    a->out = out;
    a->m = SDL_CreateMutex();
    a->c = SDL_CreateCondition();
    a->drain = SDL_CreateThread(alog_drain, "rg-logdrain", a);
    a->writer = SDL_CreateThread(alog_writer, "rg-logwrite", a);
    if (!g_alogs_m) { g_alogs_m = SDL_CreateMutex(); atexit(alog_atexit); }
    SDL_LockMutex(g_alogs_m);
    a->next = g_alogs;
    g_alogs = a;
    SDL_UnlockMutex(g_alogs_m);
    return f;
}
#else
void *rg_host_log_fopen(const char *path) { return fopen(path, "w"); }
void rg_host_log_wait_all(void) {}
#endif
