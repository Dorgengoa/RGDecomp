/* SPDX-License-Identifier: CC0-1.0
 *
 * x64 macOS: the low-address heap and the start-up self-check (docs/MACOS.md "Low memory").
 * The counterpart of lowmem_linux.c (Linux) and lowmem_check.c (Windows).  NOT YET RUN ON A
 * MAC (2026-11-13): written from the Linux design and Apple's documented interfaces.
 *
 * The game keeps 4-byte pointers in its memory (the ptr32 stage), so every address game code
 * can see must be below 2 GB (RG_X64_LIMIT; code also tests bit 31).  The image is placed low by
 * the link (-no_pie, -pagezero_size; cmake/toolchain-macos-x64.cmake), game RAM and the guest
 * fiber stacks by explicit mmap hints (crt0.c, fiber_ucontext.c).  What Linux gets from glibc
 * (one arena grown by brk right above the image) macOS has no switch for: its malloc zones map
 * high.  So this executable DEFINES the malloc family itself, on a dlmalloc mspace
 * (third_party/dlmalloc, MIT-0) over one low mapping:
 *   - under the two-level namespace the exe's own calls bind to these definitions; system
 *     libraries keep libSystem's malloc (their blocks stay high, which is fine as long as their
 *     pointers never enter game memory: the same rule as Linux's shared libraries);
 *   - the arena is ALSO registered as a malloc zone, so a block of ours that reaches a library
 *     and is freed there with the system free() finds its owner (malloc_zone_from_ptr asks each
 *     zone's size());
 *   - free / realloc of a FOREIGN block (strdup, asprintf, realpath(NULL), SDL) forward to the
 *     zone that owns it;
 *   - C++ operator new / delete: lowmem_macos_new.cpp (process-wide replacement).
 * RG_MAC_LOWHEAP_MB (default 512): the arena size.  RG_X64_LOWMEM_LOG=1 prints the addresses.
 * Self-check at start-up: image, a static, a test malloc below 2 GB, else exit 70. */
#if defined(__x86_64__) && defined(__APPLE__)
#include <errno.h>
#include <mach-o/ldsyms.h>
#include <malloc/malloc.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define RG_X64_LIMIT 0x80000000ull

/* ---- dlmalloc, mspaces only, over the fixed arena (no growth: HAVE_MMAP / MORECORE off) -- */
#define ONLY_MSPACES 1
#define MSPACES 1
#define USE_LOCKS 1
#define HAVE_MORECORE 0
#define HAVE_MMAP 0
#define HAVE_MREMAP 0
#define USE_DL_PREFIX 1
#define MALLOC_FAILURE_ACTION errno = ENOMEM;
#define DLMALLOC_EXPORT static
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#pragma clang diagnostic ignored "-Wsign-compare"
#pragma clang diagnostic ignored "-Wunused-parameter"
#pragma clang diagnostic ignored "-Wnull-pointer-arithmetic"
#pragma clang diagnostic ignored "-Wexpansion-to-defined"
#endif
#include "../../third_party/dlmalloc/malloc.c"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

static mspace g_ms;
static uintptr_t g_lo, g_hi;
static pthread_once_t g_once = PTHREAD_ONCE_INIT;
static malloc_zone_t g_zone;

static int rg_mine(const void *p) { return (uintptr_t)p >= g_lo && (uintptr_t)p < g_hi; }

static void rg_arena_init(void)
{
    size_t mb = 512;
    const char *e = getenv("RG_MAC_LOWHEAP_MB");
    if (e && atoi(e) >= 64)
        mb = (size_t)atoi(e);
    size_t n = mb << 20;
    /* hints upward from 1 GB (crt0.c's game heap starts at 512 MB, fiber stacks at 256 MB); a
     * hint is taken only when the range is free, each result is checked */
    for (uintptr_t hint = 0x40000000u; hint + n <= RG_X64_LIMIT; hint += 0x01000000u) {
        void *p = mmap((void *)hint, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
        if (p == MAP_FAILED)
            break;
        if ((uintptr_t)p + n <= RG_X64_LIMIT) {
            g_ms = create_mspace_with_base(p, n, 1);
            g_lo = (uintptr_t)p;
            g_hi = (uintptr_t)p + n;
            return;
        }
        munmap(p, n);
    }
    static const char msg[] = "rg x64 macOS: no room below 2 GB for the low heap (docs/MACOS.md)\n";
    write(2, msg, sizeof msg - 1);
    _exit(70);
}

static inline mspace rg_ms(void)
{
    if (!g_ms)
        pthread_once(&g_once, rg_arena_init);
    return g_ms;
}

static void rg_foreign_free(void *p)
{
    malloc_zone_t *z = malloc_zone_from_ptr(p);
    if (z && z != &g_zone)
        malloc_zone_free(z, p);
    /* no owner: not a heap block (or already freed) -- ignore as the system would crash */
}

/* ---- the exe's malloc family ------------------------------------------------------------- */
void *malloc(size_t n) { return mspace_malloc(rg_ms(), n); }
void *calloc(size_t c, size_t n) { return mspace_calloc(rg_ms(), c, n); }
void free(void *p)
{
    if (!p)
        return;
    if (rg_mine(p))
        mspace_free(g_ms, p);
    else
        rg_foreign_free(p);
}
void *realloc(void *p, size_t n)
{
    if (!p || rg_mine(p))
        return mspace_realloc(rg_ms(), p, n);
    /* a foreign block: move it into the arena */
    size_t old = malloc_size(p);
    void *q = mspace_malloc(rg_ms(), n);
    if (!q)
        return NULL;
    memcpy(q, p, old < n ? old : n);
    rg_foreign_free(p);
    return q;
}
void *reallocf(void *p, size_t n)
{
    void *q = realloc(p, n);
    if (!q && n)
        free(p);
    return q;
}
void *valloc(size_t n) { return mspace_memalign(rg_ms(), (size_t)getpagesize(), n); }
void *aligned_alloc(size_t a, size_t n) { return mspace_memalign(rg_ms(), a, n); }
int posix_memalign(void **out, size_t a, size_t n)
{
    if (a < sizeof(void *) || (a & (a - 1)))
        return EINVAL;
    void *p = mspace_memalign(rg_ms(), a, n);
    if (!p)
        return ENOMEM;
    *out = p;
    return 0;
}

/* ---- the arena as a malloc zone (for frees that come from system libraries) --------------- */
static size_t z_size(malloc_zone_t *z, const void *p) { (void)z; return rg_mine(p) ? mspace_usable_size(p) : 0; }
static void *z_malloc(malloc_zone_t *z, size_t n) { (void)z; return malloc(n); }
static void *z_calloc(malloc_zone_t *z, size_t c, size_t n) { (void)z; return calloc(c, n); }
static void *z_valloc(malloc_zone_t *z, size_t n) { (void)z; return valloc(n); }
static void z_free(malloc_zone_t *z, void *p) { (void)z; free(p); }
static void *z_realloc(malloc_zone_t *z, void *p, size_t n) { (void)z; return realloc(p, n); }
static void z_destroy(malloc_zone_t *z) { (void)z; }
static void *z_memalign(malloc_zone_t *z, size_t a, size_t n) { (void)z; return mspace_memalign(rg_ms(), a, n); }
static void z_free_definite(malloc_zone_t *z, void *p, size_t n) { (void)z; (void)n; free(p); }
static size_t z_pressure(malloc_zone_t *z, size_t goal) { (void)z; (void)goal; return 0; }
static boolean_t z_claimed(malloc_zone_t *z, void *p) { (void)z; return rg_mine(p); }

static kern_return_t i_enum(task_t t, void *c, unsigned m, vm_address_t za, memory_reader_t r, vm_range_recorder_t rr)
{ (void)t; (void)c; (void)m; (void)za; (void)r; (void)rr; return KERN_SUCCESS; }
static size_t i_good_size(malloc_zone_t *z, size_t n) { (void)z; return n; }
static boolean_t i_check(malloc_zone_t *z) { (void)z; return 1; }
static void i_print(malloc_zone_t *z, boolean_t v) { (void)z; (void)v; }
static void i_log(malloc_zone_t *z, void *a) { (void)z; (void)a; }
/* fork(): libmalloc locks every registered zone around it; dlmalloc's own mspace lock is the
 * one that matters (a child must not inherit it held) */
static void i_lock(malloc_zone_t *z) { (void)z; if (g_ms) ACQUIRE_LOCK(&((mstate)g_ms)->mutex); }
static void i_unlock(malloc_zone_t *z) { (void)z; if (g_ms) RELEASE_LOCK(&((mstate)g_ms)->mutex); }
static void i_reinit(malloc_zone_t *z) { (void)z; if (g_ms) INITIAL_LOCK(&((mstate)g_ms)->mutex); }
static void i_stats(malloc_zone_t *z, malloc_statistics_t *s) { (void)z; memset(s, 0, sizeof *s); }
static boolean_t i_locked(malloc_zone_t *z) { (void)z; return 0; }

static malloc_introspection_t g_introspect = {
    .enumerator = i_enum,
    .good_size = i_good_size,
    .check = i_check,
    .print = i_print,
    .log = i_log,
    .force_lock = i_lock,
    .force_unlock = i_unlock,
    .statistics = i_stats,
    .zone_locked = i_locked,
    .reinit_lock = i_reinit,
};

static void rg_zone_register(void)
{
    g_zone.size = z_size;
    g_zone.malloc = z_malloc;
    g_zone.calloc = z_calloc;
    g_zone.valloc = z_valloc;
    g_zone.free = z_free;
    g_zone.realloc = z_realloc;
    g_zone.destroy = z_destroy;
    g_zone.zone_name = "rg-lowheap";
    g_zone.introspect = &g_introspect;
    g_zone.version = 10; /* memalign (5), free_definite_size (6), pressure_relief (8), claimed_address (10) */
    g_zone.memalign = z_memalign;
    g_zone.free_definite_size = z_free_definite;
    g_zone.pressure_relief = z_pressure;
    g_zone.claimed_address = z_claimed;
    malloc_zone_register(&g_zone);
}

/* ---- self-check ------------------------------------------------------------------------- */
static int rg_x64_bad(const char *what, const void *p)
{
    if ((uintptr_t)p < RG_X64_LIMIT)
        return 0;
    fprintf(stderr, "rg x64 macOS: %s at %p is above 2 GB: game pointers are 4 bytes (docs/MACOS.md)\n", what, p);
    return 1;
}

static int g_static_probe;

__attribute__((constructor(101))) static void rg_x64_lowmem_init(void)
{
    int bad = 0;
    const char *log = getenv("RG_X64_LOWMEM_LOG");
    rg_ms();
    rg_zone_register();
    void *h = malloc(64);
    bad |= rg_x64_bad("image", &_mh_execute_header);
    bad |= rg_x64_bad("static data", &g_static_probe);
    bad |= rg_x64_bad("heap", h);
    if (log && log[0] == '1')
        fprintf(stderr, "rg x64 macOS lowmem: image %p static %p heap %p arena %p-%p\n", (void *)&_mh_execute_header,
                (void *)&g_static_probe, h, (void *)g_lo, (void *)g_hi);
    free(h);
    if (bad)
        _exit(70);
}
#else
typedef int rg_x64_lowmem_macos_empty;
#endif
