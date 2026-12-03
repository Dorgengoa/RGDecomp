/* SPDX-License-Identifier: CC0-1.0
 * Present statistics and the display's refresh clock (lane ijitt 2026-11-26, docs/NATIVE-RENDER.md
 * "Interpolation timing on the real display"), Direct3D 11 window presents only.
 *
 * rg_host_present_stats(h, path) starts (once) an ID3D11Fence signalled right after every window
 * present and a thread that waits on it (no wait on the present thread): when the GPU finished the
 * window's frame; and a thread on IDXGIOutput::WaitForVBlank: every vblank of the window's output
 * (rg_host_refresh_clock: the latest vblank and the fitted period).  With a path ($RG_PRESENT_STATS)
 * it also writes one TSV; with NULL it only runs the clocks (display.interpolation's refresh-locked
 * presents, $RG_INTERP_REFRESH).  Nothing it does reaches the game or the frames (the fence signal is
 * one queued command).  Times are SDL_GetTicksNS (the pacer's clock), QPC values converted.  Rows:
 *   #I  key value ...                                  (once: refresh, QPC frequency, swap chain)
 *   R   tag call_ns ret_ns gpu_ns pcount st_pcount st_prefresh st_srefresh st_sync_ns mode hr sync dwm_vblank_ns dwm_period_ps
 *       (mode: frame statistics' composition 1 composed, 2 overlay, 3 none = independent flip, 4 failure;
 *        sync: the present's sync interval)
 *   V   ns                                             (a vblank of the output; $RG_PRESENT_STATS_VBLANK=1 only)
 * tools/native/jitter_timeline.py reads it with the runtime's $RG_PRESENT_STATS rows. */
#ifdef _WIN32
#include <d3d11_4.h>
#include <dxgi1_3.h>
#include <dwmapi.h>

/* (the interfaces' IIDs, as the SDK headers define them: no dxguid import library) */
static const GUID k_iid_dev5 = { 0x8ffde202, 0xa0e7, 0x45df, { 0x9e, 0x01, 0xe8, 0x37, 0x80, 0x1b, 0x5e, 0xa0 } };
static const GUID k_iid_fence = { 0xaffde9d1, 0x1df7, 0x4bb7, { 0x8a, 0x34, 0x0f, 0x46, 0x25, 0x1d, 0xab, 0x80 } };
static const GUID k_iid_ctx4 = { 0x917600da, 0xf58c, 0x4c33, { 0x98, 0xd8, 0x3e, 0x15, 0xb3, 0x90, 0xfa, 0x24 } };
static const GUID k_iid_media = { 0xdd95b90b, 0xf05f, 0x4f6a, { 0xbd, 0x65, 0x25, 0xbf, 0xb2, 0x64, 0xbd, 0x84 } };

#define PST_RING 256
static struct {
    int on;
    FILE *f;                     /* (NULL: clocks only) */
    SDL_Mutex *fm;
    ID3D11Fence *fence;
    ID3D11DeviceContext4 *ctx4;
    IDXGISwapChain1 *sc;
    IDXGISwapChainMedia *media;
    IDXGIOutput *out;
    HANDLE ev;
    uint64_t val;
    SDL_Semaphore *sem;
    SDL_Thread *wt, *vt;
    SDL_AtomicInt stop;
    double qpc_to_ns;
    int64_t qpc0;
    uint64_t ns0;
    /* refresh clock (fm): the latest vblank, the period (least squares over the last vblanks) */
    uint64_t vb_last;
    double vb_per;
    uint64_t vb_hist[64];
    unsigned vb_n;
    /* the latest present the GPU finished (fm) */
    uint64_t last_tag, last_gpu, last_ret;
    /* DWM's composition timing (DwmGetCompositionTimingInfo, loaded at run time): the refresh clock
     * without a thread blocked in IDXGIOutput::WaitForVBlank (which, next to presents placed at a fixed
     * point of the refresh, stalled presents, vblanks and the game for 30-150 s on this machine) */
    HRESULT(WINAPI *dwm_timing)(HWND, DWM_TIMING_INFO *);
    struct { uint64_t tag, call, ret; uint32_t pc, st_pc, st_pr, st_sr, mode; uint64_t st_sync; long hr; int sync; uint64_t dvb; uint64_t dper; } ring[PST_RING];
} g_pst;

static uint64_t pst_qpc_ns(int64_t q);
/* DWM's latest vblank and refresh period (pacer clock ns); 0 when not known */
static int pst_dwm(uint64_t *vb, double *per)
{
    if (!g_pst.dwm_timing) return -1;
    DWM_TIMING_INFO ti;
    memset(&ti, 0, sizeof ti);
    ti.cbSize = sizeof ti;
    if (FAILED(g_pst.dwm_timing(NULL, &ti)) || !ti.qpcVBlank || !ti.qpcRefreshPeriod) return -1;
    *vb = pst_qpc_ns((int64_t)ti.qpcVBlank);
    *per = (double)ti.qpcRefreshPeriod * g_pst.qpc_to_ns;
    return 0;
}

static uint64_t pst_qpc_ns(int64_t q) { return g_pst.ns0 + (uint64_t)((double)(q - g_pst.qpc0) * g_pst.qpc_to_ns); }

static int SDLCALL pst_wait_thread(void *arg)
{
    (void)arg;
    for (uint64_t v = 1;; v++) {
        SDL_WaitSemaphore(g_pst.sem);
        if (SDL_GetAtomicInt(&g_pst.stop) && v > g_pst.val) break;
        rg_host_wd_site(3, "fence wait");
        if (SUCCEEDED(ID3D11Fence_SetEventOnCompletion(g_pst.fence, v, g_pst.ev)))
            WaitForSingleObject(g_pst.ev, 2000);
        rg_host_wd_site(3, NULL);
        uint64_t t = SDL_GetTicksNS();
        unsigned k = (unsigned)(v % PST_RING);
        /* (lane rsoak) the row is formatted under the clock's lock and WRITTEN after it: a log write that
         * blocks (the cache manager throttling writers of a busy disk: 8-180 s on the SMR B: drive) held this
         * lock, and with $RG_INTERP_REFRESH the GS worker takes it every tick (rg_host_present_last), so the
         * game stopped with the log (out/rsoak, docs/NATIVE-RENDER.md "Refresh-lock stalls") */
        char row[512];
        row[0] = 0;
        rg_host_wd_site(3, "fm lock");
        SDL_LockMutex(g_pst.fm);
        rg_host_wd_site(3, NULL);
        g_pst.last_tag = g_pst.ring[k].tag;
        g_pst.last_gpu = t;
        g_pst.last_ret = g_pst.ring[k].ret;
        FILE *lf = g_pst.f;
        if (lf)
            snprintf(row, sizeof row, "R\t%llu\t%llu\t%llu\t%llu\t%u\t%u\t%u\t%u\t%llu\t%u\t%ld\t%d\t%llu\t%llu\n", (unsigned long long)g_pst.ring[k].tag,
                    (unsigned long long)g_pst.ring[k].call, (unsigned long long)g_pst.ring[k].ret, (unsigned long long)t, g_pst.ring[k].pc,
                    g_pst.ring[k].st_pc, g_pst.ring[k].st_pr, g_pst.ring[k].st_sr, (unsigned long long)g_pst.ring[k].st_sync,
                    g_pst.ring[k].mode, g_pst.ring[k].hr, g_pst.ring[k].sync, (unsigned long long)g_pst.ring[k].dvb,
                    (unsigned long long)g_pst.ring[k].dper);
        SDL_UnlockMutex(g_pst.fm);
        if (lf && row[0]) {
            rg_host_wd_site(3, "log write R");
            fputs(row, lf);
            rg_host_wd_site(3, NULL);
        }
        if (SDL_GetAtomicInt(&g_pst.stop) && v >= g_pst.val) break;
    }
    return 0;
}

/* least-squares period over the kept vblanks (missed wake-ups counted as whole periods) */
static void pst_vb_fit(void)
{
    unsigned n = g_pst.vb_n < 64 ? g_pst.vb_n : 64;
    if (n < 8) return;
    double per = g_pst.vb_per > 0.0 ? g_pst.vb_per : 0.0;
    if (per <= 0.0) {
        uint64_t a = g_pst.vb_hist[(g_pst.vb_n - 1) % 64], b = g_pst.vb_hist[(g_pst.vb_n - 2) % 64];
        per = (double)(a - b);
        if (per < 2e6 || per > 50e6) return;
    }
    double sx = 0, sy = 0, sxx = 0, sxy = 0, x = 0;
    uint64_t y0 = g_pst.vb_hist[(g_pst.vb_n - n) % 64], prev = y0;
    for (unsigned i = 0; i < n; i++) {
        uint64_t y = g_pst.vb_hist[(g_pst.vb_n - n + i) % 64];
        if (i) x += floor((double)(y - prev) / per + 0.5);
        prev = y;
        double yy = (double)(y - y0);
        sx += x; sy += yy; sxx += x * x; sxy += x * yy;
    }
    double d = n * sxx - sx * sx;
    if (d > 0.0) {
        double p = (n * sxy - sx * sy) / d;
        if (p > 2e6 && p < 50e6) g_pst.vb_per = p;
    }
}

static int SDLCALL pst_vblank_thread(void *arg)
{
    (void)arg;
    while (!SDL_GetAtomicInt(&g_pst.stop)) {
        rg_host_wd_site(4, "WaitForVBlank");
        if (FAILED(IDXGIOutput_WaitForVBlank(g_pst.out))) { rg_host_wd_site(4, NULL); SDL_Delay(5); continue; }
        rg_host_wd_site(4, NULL);
        uint64_t t = SDL_GetTicksNS();
        SDL_LockMutex(g_pst.fm);
        g_pst.vb_last = t;
        g_pst.vb_hist[g_pst.vb_n % 64] = t;
        g_pst.vb_n++;
        if ((g_pst.vb_n & 15u) == 0 || g_pst.vb_n < 64) pst_vb_fit();
        FILE *lf = g_pst.f;
        SDL_UnlockMutex(g_pst.fm);
        if (lf) {   /* (lane rsoak: written outside the clock's lock, as the R rows) */
            rg_host_wd_site(4, "log write V");
            fprintf(lf, "V\t%llu\n", (unsigned long long)t);
            rg_host_wd_site(4, NULL);
        }
    }
    return 0;
}

int rg_host_present_stats(rg_host *h, const char *path)
{
    if (g_pst.on) {
        /* (already running: a log asked for later opens now) */
        if (path && *path && !g_pst.f) {
            FILE *f = rg_host_log_fopen(path);   /* (lane rsoak) */
            SDL_LockMutex(g_pst.fm);
            g_pst.f = f;
            SDL_UnlockMutex(g_pst.fm);
            return f ? 0 : -1;
        }
        return 0;
    }
    if (!h || !h->ren || h->headless || h->vk) return -1;
    SDL_PropertiesID rp = SDL_GetRendererProperties(h->ren);
    ID3D11Device *dev = (ID3D11Device *)SDL_GetPointerProperty(rp, SDL_PROP_RENDERER_D3D11_DEVICE_POINTER, NULL);
    IDXGISwapChain1 *sc = (IDXGISwapChain1 *)SDL_GetPointerProperty(rp, SDL_PROP_RENDERER_D3D11_SWAPCHAIN_POINTER, NULL);
    if (!dev || !sc) return -1;
    ID3D11Device5 *d5 = NULL;
    ID3D11DeviceContext *ctx = NULL;
    if (FAILED(ID3D11Device_QueryInterface(dev, &k_iid_dev5, (void **)&d5)) || !d5) return -1;
    if (FAILED(ID3D11Device5_CreateFence(d5, 0, D3D11_FENCE_FLAG_NONE, &k_iid_fence, (void **)&g_pst.fence))) {
        ID3D11Device5_Release(d5);
        return -1;
    }
    ID3D11Device5_Release(d5);
    ID3D11Device_GetImmediateContext(dev, &ctx);
    if (!ctx || FAILED(ID3D11DeviceContext_QueryInterface(ctx, &k_iid_ctx4, (void **)&g_pst.ctx4))) {
        if (ctx) ID3D11DeviceContext_Release(ctx);
        ID3D11Fence_Release(g_pst.fence);
        g_pst.fence = NULL;
        return -1;
    }
    ID3D11DeviceContext_Release(ctx);
    if (path && *path) {
        g_pst.f = rg_host_log_fopen(path);   /* (lane rsoak) */
        if (!g_pst.f) {
            ID3D11DeviceContext4_Release(g_pst.ctx4);
            ID3D11Fence_Release(g_pst.fence);
            g_pst.fence = NULL;
            g_pst.ctx4 = NULL;
            return -1;
        }
    }
    g_pst.sc = sc;
    if (FAILED(IDXGISwapChain1_QueryInterface(sc, &k_iid_media, (void **)&g_pst.media))) g_pst.media = NULL;
    if (FAILED(IDXGISwapChain1_GetContainingOutput(sc, &g_pst.out))) g_pst.out = NULL;
    LARGE_INTEGER fq, q;
    QueryPerformanceFrequency(&fq);
    QueryPerformanceCounter(&q);
    g_pst.ns0 = SDL_GetTicksNS();
    g_pst.qpc0 = q.QuadPart;
    g_pst.qpc_to_ns = 1e9 / (double)fq.QuadPart;
    g_pst.ev = CreateEventA(NULL, FALSE, FALSE, NULL);
    g_pst.fm = SDL_CreateMutex();
    g_pst.sem = SDL_CreateSemaphore(0);
    SDL_SetAtomicInt(&g_pst.stop, 0);
    {
        HMODULE dm = LoadLibraryA("dwmapi.dll");
        typedef HRESULT(WINAPI * fn_t)(HWND, DWM_TIMING_INFO *);
        g_pst.dwm_timing = dm ? (fn_t)(void *)GetProcAddress(dm, "DwmGetCompositionTimingInfo") : NULL;
    }
    if (g_pst.f) {
        fprintf(g_pst.f, "#I\tqpc_freq\t%lld\n", (long long)fq.QuadPart);
        /* the display's refresh as DWM times it (dwmapi loaded at run time: no import library) */
        HRESULT(WINAPI * fn)(HWND, DWM_TIMING_INFO *) = g_pst.dwm_timing;
        if (fn) {
            DWM_TIMING_INFO ti;
            memset(&ti, 0, sizeof ti);
            ti.cbSize = sizeof ti;
            HRESULT r = fn(NULL, &ti);
            fprintf(g_pst.f, "#I\tdwm_timing\t%ld\t%u\t%u\t%llu\t%llu\n", (long)r, ti.rateRefresh.uiNumerator,
                    ti.rateRefresh.uiDenominator, (unsigned long long)ti.qpcRefreshPeriod,
                    (unsigned long long)(ti.qpcVBlank ? pst_qpc_ns((int64_t)ti.qpcVBlank) : 0));
        }
        if (g_pst.out) {
            DXGI_OUTPUT_DESC od;
            if (SUCCEEDED(IDXGIOutput_GetDesc(g_pst.out, &od)))
                fprintf(g_pst.f, "#I\toutput\t%ld\t%ld\t%ld\t%ld\n", (long)od.DesktopCoordinates.left, (long)od.DesktopCoordinates.top,
                        (long)od.DesktopCoordinates.right, (long)od.DesktopCoordinates.bottom);
        }
        DXGI_SWAP_CHAIN_DESC1 d;
        if (SUCCEEDED(IDXGISwapChain1_GetDesc1(sc, &d)))
            fprintf(g_pst.f, "#I\tswapchain\t%u\t%u\t%u\t%u\t%u\n", d.Width, d.Height, d.BufferCount, (unsigned)d.SwapEffect, d.Flags);
        fprintf(g_pst.f, "#I\tvsync\t%d\n", h->vsync);
    }
    g_pst.on = 1;
    g_pst.wt = SDL_CreateThread(pst_wait_thread, "rg-pstats", NULL);
    {
        /* $RG_PRESENT_STATS_VBLANK=1: also log every vblank from IDXGIOutput::WaitForVBlank (a thread of
         * its own; off by default: see dwm_timing) */
        const char *e = getenv("RG_PRESENT_STATS_VBLANK");
        if (g_pst.out && g_pst.f && e && e[0] == '1') g_pst.vt = SDL_CreateThread(pst_vblank_thread, "rg-vblank", NULL);
    }
    return 0;
}

/* (after the window's present, renderer lock held) */
static void pst_after_present(uint64_t tag, uint64_t call, uint64_t ret, int sync)
{
    if (!g_pst.on) return;
    uint64_t v = ++g_pst.val;
    unsigned k = (unsigned)(v % PST_RING);
    ID3D11DeviceContext4_Signal(g_pst.ctx4, g_pst.fence, v);
    ID3D11DeviceContext4_Flush(g_pst.ctx4);
    memset(&g_pst.ring[k], 0, sizeof g_pst.ring[k]);
    g_pst.ring[k].tag = tag;
    g_pst.ring[k].call = call;
    g_pst.ring[k].ret = ret;
    g_pst.ring[k].sync = sync;
    if (g_pst.f) {
        uint64_t dvb = 0;
        double dper = 0.0;
        if (pst_dwm(&dvb, &dper) == 0) { g_pst.ring[k].dvb = dvb; g_pst.ring[k].dper = (uint64_t)(dper * 1000.0); }
        UINT pc = 0;
        IDXGISwapChain1_GetLastPresentCount(g_pst.sc, &pc);
        g_pst.ring[k].pc = pc;
        if (g_pst.media) {
            DXGI_FRAME_STATISTICS_MEDIA st;
            memset(&st, 0, sizeof st);
            HRESULT r = IDXGISwapChainMedia_GetFrameStatisticsMedia(g_pst.media, &st);
            g_pst.ring[k].hr = (long)r;
            if (SUCCEEDED(r)) {
                g_pst.ring[k].st_pc = st.PresentCount;
                g_pst.ring[k].st_pr = st.PresentRefreshCount;
                g_pst.ring[k].st_sr = st.SyncRefreshCount;
                g_pst.ring[k].st_sync = st.SyncQPCTime.QuadPart ? pst_qpc_ns(st.SyncQPCTime.QuadPart) : 0;
                g_pst.ring[k].mode = (uint32_t)st.CompositionMode + 1u;
            }
        } else {
            DXGI_FRAME_STATISTICS st;
            memset(&st, 0, sizeof st);
            HRESULT r = IDXGISwapChain1_GetFrameStatistics(g_pst.sc, &st);
            g_pst.ring[k].hr = (long)r;
            if (SUCCEEDED(r)) {
                g_pst.ring[k].st_pc = st.PresentCount;
                g_pst.ring[k].st_pr = st.PresentRefreshCount;
                g_pst.ring[k].st_sr = st.SyncRefreshCount;
                g_pst.ring[k].st_sync = st.SyncQPCTime.QuadPart ? pst_qpc_ns(st.SyncQPCTime.QuadPart) : 0;
            }
        }
    }
    SDL_SignalSemaphore(g_pst.sem);
}

int rg_host_refresh_clock(rg_host *h, uint64_t *vblank_ns, double *period_ns)
{
    (void)h;
    if (!g_pst.on) return -1;
    uint64_t v = 0;
    double p = 0.0;
    if (!g_pst.vt) {
        /* DWM's timing read at most every 250 ms (its qpcVBlank is a vblank 1-2 refreshes ahead);
         * between reads the grid is extrapolated, and the result is the latest vblank at or before now */
        static uint64_t c_vb, c_at;
        static double c_per;
        uint64_t now = SDL_GetTicksNS();
        if (!c_at || now - c_at > 250000000ull) {
            rg_host_wd_site(5, "DwmGetCompositionTimingInfo");
            int dr = pst_dwm(&c_vb, &c_per);
            rg_host_wd_site(5, NULL);
            if (dr != 0) return -1;
            c_at = now;
        }
        p = c_per;
        double d = ((double)now - (double)c_vb) / p;
        v = (uint64_t)((double)c_vb + floor(d) * p);
    } else {
        SDL_LockMutex(g_pst.fm);
        v = g_pst.vb_last;
        p = g_pst.vb_per;
        SDL_UnlockMutex(g_pst.fm);
    }
    if (!v || !(p > 0.0)) return -1;
    *vblank_ns = v;
    *period_ns = p;
    return 0;
}

int rg_host_present_last(rg_host *h, uint64_t *tag, uint64_t *gpu_ns, uint64_t *ret_ns)
{
    (void)h;
    if (!g_pst.on) return -1;
    rg_host_wd_site(6, "present_last fm lock");
    SDL_LockMutex(g_pst.fm);
    rg_host_wd_site(6, NULL);
    *tag = g_pst.last_tag;
    *gpu_ns = g_pst.last_gpu;
    *ret_ns = g_pst.last_ret;
    SDL_UnlockMutex(g_pst.fm);
    return *gpu_ns ? 0 : -1;
}

void rg_host_present_stats_close(void)
{
    if (!g_pst.on) return;
    g_pst.on = 0;
    SDL_SetAtomicInt(&g_pst.stop, 1);
    SDL_SignalSemaphore(g_pst.sem);
    if (g_pst.wt) SDL_WaitThread(g_pst.wt, NULL);
    if (g_pst.vt) SDL_WaitThread(g_pst.vt, NULL);   /* (wakes at the next vblank) */
    if (g_pst.f) fclose(g_pst.f);
    if (g_pst.media) IDXGISwapChainMedia_Release(g_pst.media);
    if (g_pst.out) IDXGIOutput_Release(g_pst.out);
    ID3D11DeviceContext4_Release(g_pst.ctx4);
    ID3D11Fence_Release(g_pst.fence);
    CloseHandle(g_pst.ev);
    SDL_DestroySemaphore(g_pst.sem);
    SDL_DestroyMutex(g_pst.fm);
    memset(&g_pst, 0, sizeof g_pst);
}
#else
static struct { int on; } g_pst;
int rg_host_present_stats(rg_host *h, const char *path) { (void)h; (void)path; return -1; }
static void pst_after_present(uint64_t tag, uint64_t call, uint64_t ret, int sync) { (void)tag; (void)call; (void)ret; (void)sync; }
int rg_host_refresh_clock(rg_host *h, uint64_t *vblank_ns, double *period_ns) { (void)h; (void)vblank_ns; (void)period_ns; return -1; }
int rg_host_present_last(rg_host *h, uint64_t *tag, uint64_t *gpu_ns, uint64_t *ret_ns) { (void)h; (void)tag; (void)gpu_ns; (void)ret_ns; return -1; }
void rg_host_present_stats_close(void) {}
#endif
