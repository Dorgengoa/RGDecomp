/* SPDX-License-Identifier: CC0-1.0
 * Stall watchdog (lane rsoak 2026-11-26, docs/NATIVE-RENDER.md "Interpolation timing on the real display",
 * "Refresh-lock stalls").  Measurement only, off by default: $RG_STALL_WD=path starts (with the present
 * thread) a thread of its own that every 50 ms looks at
 *   - breadcrumbs: the call each instrumented thread is in (rg_host_wd_site: main, GS worker, present
 *     thread, ...; NULL = idle / waiting for work) and since when;
 *   - beats (rg_host_wd_beat): progress counters of the main pump, the worker's ticks, the presents.
 * A crumb held > 1 s, or no beat at all for > 1 s while the run is going (after the first present),
 * is a stall: the file gets the crumbs, every thread's CPU times, and (from a helper thread, so a
 * thread the kernel will not hand over never blocks the watchdog) each thread's EIP / RIP and the stack
 * words that point into a loaded module (module list once), with a "ctx" line before and after each
 * thread so a thread whose context cannot be read is named.  Repeated every second while it lasts;
 * "END" gives the duration.  Rows: tab separated, times = SDL_GetTicksNS ms.  Nothing reaches the game. */
#define RG_WD_SLOTS 8
static const char *const k_wd_slot_name[RG_WD_SLOTS] = { "main", "gs", "present", "pstats", "vblank", "dwm", "gs-fm", "s7" };
static struct {
    int on;
    FILE *f;
    SDL_Thread *t;
    SDL_AtomicInt stop;
    struct { const char *volatile site; uint64_t t; volatile uint32_t tid; volatile uint64_t beats; } s[RG_WD_SLOTS];
#ifdef _WIN32
    HANDLE samp;          /* the sampler thread (one at a time) */
    volatile LONG samp_busy;
#endif
} g_wd;

void rg_host_wd_site(int slot, const char *site)
{
    if (!g_wd.on || slot < 0 || slot >= RG_WD_SLOTS) return;
#ifdef _WIN32
    g_wd.s[slot].tid = GetCurrentThreadId();
#endif
    __atomic_store_n(&g_wd.s[slot].t, SDL_GetTicksNS(), __ATOMIC_RELAXED);   /* (64-bit: one store, never torn on i686) */
    __atomic_store_n(&g_wd.s[slot].site, site, __ATOMIC_RELEASE);
}
void rg_host_wd_beat(int slot)
{
    if (!g_wd.on || slot < 0 || slot >= RG_WD_SLOTS) return;
    __atomic_add_fetch(&g_wd.s[slot].beats, 1, __ATOMIC_RELAXED);
}

#ifdef _WIN32
#include <tlhelp32.h>
#include <psapi.h>
static void wd_threads(double tms)
{
    HANDLE sn = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (sn == INVALID_HANDLE_VALUE) return;
    THREADENTRY32 te;
    te.dwSize = sizeof te;
    DWORD me = GetCurrentProcessId();
    for (BOOL ok = Thread32First(sn, &te); ok; ok = Thread32Next(sn, &te)) {
        if (te.th32OwnerProcessID != me) continue;
        HANDLE th = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, te.th32ThreadID);
        FILETIME a, b, k, u;
        if (th && GetThreadTimes(th, &a, &b, &k, &u))
            fprintf(g_wd.f, "T\t%.1f\t%lu\t%.3f\t%.3f\n", tms, (unsigned long)te.th32ThreadID,
                    (double)(((uint64_t)k.dwHighDateTime << 32) | k.dwLowDateTime) / 1e4,
                    (double)(((uint64_t)u.dwHighDateTime << 32) | u.dwLowDateTime) / 1e4);
        if (th) CloseHandle(th);
    }
    CloseHandle(sn);
    fflush(g_wd.f);
}
static struct { uintptr_t lo, hi; } g_wd_mods[256];
static int g_wd_nmods;
static void wd_mods(void)
{
    HMODULE m[256];
    DWORD need = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), m, sizeof m, &need)) return;
    int n = (int)(need / sizeof(HMODULE));
    if (n > 256) n = 256;
    g_wd_nmods = 0;
    for (int i = 0; i < n; i++) {
        MODULEINFO mi;
        char path[MAX_PATH];
        if (!K32GetModuleInformation(GetCurrentProcess(), m[i], &mi, sizeof mi)) continue;
        if (!K32GetModuleFileNameExA(GetCurrentProcess(), m[i], path, MAX_PATH)) strcpy(path, "?");
        g_wd_mods[g_wd_nmods].lo = (uintptr_t)mi.lpBaseOfDll;
        g_wd_mods[g_wd_nmods].hi = (uintptr_t)mi.lpBaseOfDll + mi.SizeOfImage;
        g_wd_nmods++;
        fprintf(g_wd.f, "M\t%p\t%08lx\t%s\n", mi.lpBaseOfDll, (unsigned long)mi.SizeOfImage, path);
    }
    fflush(g_wd.f);
}
static int wd_in_mod(uintptr_t a)
{
    for (int i = 0; i < g_wd_nmods; i++)
        if (a >= g_wd_mods[i].lo && a < g_wd_mods[i].hi) return 1;
    return 0;
}
/* the sampler: each thread's context + stack words into modules (never the watchdog / itself) */
static DWORD WINAPI wd_sampler(LPVOID arg)
{
    DWORD wdt = (DWORD)(uintptr_t)arg, me = GetCurrentThreadId(), pid = GetCurrentProcessId();
    double tms = (double)SDL_GetTicksNS() / 1e6;
    HANDLE sn = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (sn != INVALID_HANDLE_VALUE) {
        THREADENTRY32 te;
        te.dwSize = sizeof te;
        for (BOOL ok = Thread32First(sn, &te); ok; ok = Thread32Next(sn, &te)) {
            if (te.th32OwnerProcessID != pid || te.th32ThreadID == me || te.th32ThreadID == wdt) continue;
            HANDLE th = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, te.th32ThreadID);
            if (!th) continue;
            fprintf(g_wd.f, "ctx\t%.1f\t%lu\tbegin\n", tms, (unsigned long)te.th32ThreadID);
            fflush(g_wd.f);
            if (SuspendThread(th) != (DWORD)-1) {
                CONTEXT c;
                memset(&c, 0, sizeof c);
                c.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
                if (GetThreadContext(th, &c)) {
#ifdef _WIN64
                    uintptr_t ip = (uintptr_t)c.Rip, sp = (uintptr_t)c.Rsp;
#else
                    uintptr_t ip = (uintptr_t)c.Eip, sp = (uintptr_t)c.Esp;
#endif
                    char line[1024];
                    int L = snprintf(line, sizeof line, "S\t%.1f\t%lu\t%p", tms, (unsigned long)te.th32ThreadID, (void *)ip);
                    static uintptr_t buf[2048];
                    SIZE_T got = 0;
                    /* (the stack's top page may end before 8/16 KB: read what there is, page by page) */
                    while (got < sizeof buf) {
                        uintptr_t a = sp + got;
                        SIZE_T want = 4096 - (a & 4095), g = 0;
                        if (want > sizeof buf - got) want = sizeof buf - got;
                        if (!ReadProcessMemory(GetCurrentProcess(), (const void *)a, (char *)buf + got, want, &g) || !g) break;
                        got += g;
                    }
                    for (size_t i = 0, nw = 0; i < got / sizeof buf[0] && nw < 40 && L < (int)sizeof line - 24; i++)
                        if (wd_in_mod(buf[i])) { L += snprintf(line + L, sizeof line - L, "\t%p", (void *)buf[i]); nw++; }
                    line[L++] = '\n';
                    line[L] = 0;
                    fputs(line, g_wd.f);
                } else
                    fprintf(g_wd.f, "ctx\t%.1f\t%lu\tnoctx %lu\n", tms, (unsigned long)te.th32ThreadID, (unsigned long)GetLastError());
                ResumeThread(th);
            }
            fprintf(g_wd.f, "ctx\t%.1f\t%lu\tend\n", tms, (unsigned long)te.th32ThreadID);
            fflush(g_wd.f);
            CloseHandle(th);
        }
        CloseHandle(sn);
    }
    InterlockedExchange(&g_wd.samp_busy, 0);
    return 0;
}
#endif

static int64_t wd_age(int i, uint64_t now)
{
    int64_t a = (int64_t)(now - __atomic_load_n(&g_wd.s[i].t, __ATOMIC_RELAXED));
    return a > 0 ? a : 0;
}
static void wd_report(const char *what, double tms, double since)
{
    fprintf(g_wd.f, "%s\t%.1f\t%.1f", what, tms, since);
    uint64_t now = SDL_GetTicksNS();
    for (int i = 0; i < RG_WD_SLOTS; i++) {
        const char *s = __atomic_load_n(&g_wd.s[i].site, __ATOMIC_ACQUIRE);
        if (!g_wd.s[i].beats && !s) continue;
        fprintf(g_wd.f, "\t%s:%lu:%s:%.0f:%llu", k_wd_slot_name[i], (unsigned long)g_wd.s[i].tid, s ? s : "-",
                s ? (double)wd_age(i, now) / 1e6 : 0.0, (unsigned long long)g_wd.s[i].beats);
    }
    fputc('\n', g_wd.f);
    fflush(g_wd.f);
}

static int SDLCALL wd_thread(void *arg)
{
    (void)arg;
#ifdef _WIN32
    wd_mods();
    DWORD wdt = GetCurrentThreadId();
#endif
    uint64_t sum_prev = 0, prog_t = SDL_GetTicksNS(), stall_t0 = 0, last_rep = 0;
    while (!SDL_GetAtomicInt(&g_wd.stop)) {
        SDL_Delay(50);
        uint64_t now = SDL_GetTicksNS(), sum = 0;
        for (int i = 0; i < RG_WD_SLOTS; i++) sum += g_wd.s[i].beats;
        if (sum != sum_prev) { sum_prev = sum; prog_t = now; }
        int stalled = g_wd.s[2].beats > 0 && now - prog_t > 1000000000ull;
        const char *why = stalled ? "nobeat" : NULL;
        /* one stream stopped while others go on: the main pump, the worker's ticks / composes, the presents */
        static uint64_t sb[3], st[3];
        static const char *const sw[3] = { "nobeat main", "nobeat gs", "nobeat present" };
        for (int i = 0; i < 3; i++) {
            uint64_t b = g_wd.s[i].beats;
            if (b != sb[i] || !b) { sb[i] = b; st[i] = now; }
            else if (!why && now - st[i] > 1000000000ull) why = sw[i];
        }
        for (int i = 0; i < RG_WD_SLOTS && !why; i++) {
            const char *s = __atomic_load_n(&g_wd.s[i].site, __ATOMIC_ACQUIRE);
            /* (signed age: a crumb set after `now` was read is not 2^64 ns old; the site must still be the
             * same after the age is read) */
            if (s && wd_age(i, SDL_GetTicksNS()) > 1000000000ll && s == __atomic_load_n(&g_wd.s[i].site, __ATOMIC_ACQUIRE)) why = s;
        }
        double tms = (double)now / 1e6;
        if (why) {
            if (!stall_t0) {
                stall_t0 = now;
                fprintf(g_wd.f, "STALL\t%.1f\t%s\n", tms, why);
            }
            if (!last_rep || now - last_rep >= 1000000000ull) {
                last_rep = now;
                wd_report("W", tms, (double)(now - stall_t0) / 1e6);
#ifdef _WIN32
                wd_threads(tms);
                if (!InterlockedCompareExchange(&g_wd.samp_busy, 1, 0)) {
                    if (g_wd.samp) CloseHandle(g_wd.samp);
                    g_wd.samp = CreateThread(NULL, 0, wd_sampler, (LPVOID)(uintptr_t)wdt, 0, NULL);
                    if (!g_wd.samp) g_wd.samp_busy = 0;
                } else
                    fprintf(g_wd.f, "ctx\t%.1f\t0\tsampler still blocked\n", tms);
#endif
            }
        } else if (stall_t0) {
            wd_report("END", tms, (double)(now - stall_t0) / 1e6);
            stall_t0 = last_rep = 0;
        }
    }
    return 0;
}

int rg_host_wd_start(const char *path)
{
    if (g_wd.on || !path || !*path) return 0;
    g_wd.f = fopen(path, "w");
    if (!g_wd.f) return -1;
    fprintf(g_wd.f, "#rg stall watchdog (lane rsoak): STALL/W/END t_ms since_ms slot:tid:site:age_ms:beats ...; T t tid kernel_ms user_ms; S t tid ip words; ctx; M\n");
    g_wd.on = 1;
    SDL_SetAtomicInt(&g_wd.stop, 0);
    g_wd.t = SDL_CreateThread(wd_thread, "rg-stallwd", NULL);
    return g_wd.t ? 0 : -1;
}
void rg_host_wd_stop(void)
{
    if (!g_wd.on) return;
    SDL_SetAtomicInt(&g_wd.stop, 1);
    if (g_wd.t) SDL_WaitThread(g_wd.t, NULL);
#ifdef _WIN32
    if (g_wd.samp) { WaitForSingleObject(g_wd.samp, 2000); CloseHandle(g_wd.samp); }
#endif
    g_wd.on = 0;
    fclose(g_wd.f);
    g_wd.f = NULL;
}
