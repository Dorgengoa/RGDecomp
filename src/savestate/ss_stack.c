/* SPDX-License-Identifier: CC0-1.0
 * The game stack and its one context switch (ss_stack.h).
 *
 * Layout of [base, base + size) (fixed-address range, save states on):
 *   base                 gs_header (the saved stack pointer, the bounds)
 *   base + 64 KiB        guard (reserved, never committed)
 *   base + 128 KiB       the stack [lo, hi)
 * Without save states the same layout is reserved anywhere.
 *
 * The switch (gs_swap) pushes the callee-saved registers, on Windows the TEB's stack fields (i686: the SEH
 * head, StackBase, StackLimit, DeallocationStack; x64: StackBase, StackLimit, DeallocationStack), then the
 * x87 control word and MXCSR, and stores the stack pointer; the other side pops the same frame.  A context
 * that is switched out is therefore entirely on its own stack plus one pointer: writing the header and the
 * live part of the stack back at the same addresses restores it.
 * (The frame layouts are the ones the oracle twin's coroutines use, src/native/threads.)
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "ss_stack.h"

#if defined(_WIN32) && (defined(__i386__) || defined(_M_IX86))
#define GS_SUPPORTED 1
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif (defined(__linux__) && (defined(__i386__) || defined(__x86_64__))) || (defined(__APPLE__) && defined(__x86_64__))
#define GS_SUPPORTED 1
#define GS_POSIX 1
#include <sys/mman.h>
#elif defined(_WIN32) && defined(__x86_64__)
#define GS_SUPPORTED 1
#define GS_X64 1
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#define GS_SUPPORTED 0
#endif

#define GS_MAGIC  0x4B545347u /* "GSTK" */
#define GS_HDR    0x10000u    /* header page share of the range */
#define GS_GUARD  0x10000u

typedef struct gs_header {
    uint32_t  magic;
    int32_t   started;  /* the stack holds a switched-out context */
    void     *sp;       /* the game's stack pointer while it is out */
    uintptr_t lo, hi;   /* the stack */
    uintptr_t base;     /* the range (guard below lo) */
} gs_header;

static gs_header *g_hdr;     /* in the range: saved / written back with the stack */
static int g_fixed;
static void *g_host_sp;      /* the host thread's context while the game runs (host-side: never saved) */
static int g_in_game;
static void (*g_fn)(void *);
static void *g_arg;

#if defined(__APPLE__)
#define GS_ASYM(s) "_" #s
#else
#define GS_ASYM(s) #s
#endif

#if GS_SUPPORTED
static void *gs_reserve(void *at, size_t n)
{
#if defined(GS_POSIX)
    /* Linux x86-64: a NULL hint lands above 4 GB; the game keeps 4-byte pointers into this stack. */
    void *p = mmap(at, n, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | (at ? MAP_FIXED : 0)
#if defined(__linux__) && defined(__x86_64__)
                   | (at ? 0 : MAP_32BIT)
#endif
                   , -1, 0);
    return p == MAP_FAILED ? NULL : p;
#else
    return VirtualAlloc(at, n, MEM_RESERVE, PAGE_NOACCESS);
#endif
}

static int gs_commit_range(uintptr_t lo, size_t n)
{
#if defined(GS_POSIX)
    return mprotect((void *)lo, n, PROT_READ | PROT_WRITE) == 0;
#else
    return VirtualAlloc((void *)lo, n, MEM_COMMIT, PAGE_READWRITE) != NULL;
#endif
}
#endif

int rg_gstack_init(void *base, size_t size, size_t stack_bytes)
{
#if GS_SUPPORTED
    if (g_hdr)
        return -1;
    stack_bytes = (stack_bytes + 0xFFFFu) & ~(size_t)0xFFFFu;
    if (stack_bytes < 0x40000u)
        stack_bytes = 0x40000u;
    int given = base != NULL;
    if (given) {
        if (((uintptr_t)base & 0xFFFFu) || size < GS_HDR + GS_GUARD + stack_bytes)
            return -1;
        /* the arena is reserved by the state heap (ss_heap.c) */
    } else {
        size = GS_HDR + GS_GUARD + stack_bytes;
        base = gs_reserve(NULL, size);
        if (!base)
            return -1;
    }
    uintptr_t b = (uintptr_t)base;
    if (!gs_commit_range(b, GS_HDR))
        return -1;
    g_hdr = (gs_header *)base;
    memset(g_hdr, 0, sizeof *g_hdr);
    g_hdr->magic = GS_MAGIC;
    g_hdr->base = b;
    g_hdr->lo = b + GS_HDR + GS_GUARD;
    g_hdr->hi = g_hdr->lo + stack_bytes;
    if (!gs_commit_range(g_hdr->lo, stack_bytes)) {
        g_hdr = NULL;
        return -1;
    }
    g_fixed = given;
    return 0;
#else
    (void)base;
    (void)size;
    (void)stack_bytes;
    return -1;
#endif
}

int rg_gstack_fixed(void) { return g_hdr && g_fixed; }
int rg_gstack_started(void) { return g_hdr && g_hdr->started; }
int rg_gstack_in_game(void) { return g_in_game; }

void rg_gstack_header(void **p, size_t *n)
{
    *p = g_hdr;
    *n = g_hdr ? GS_HDR : 0;
}

int rg_gstack_saved(uintptr_t *lo, uintptr_t *hi)
{
    if (!g_hdr || !g_hdr->started || g_in_game || !g_hdr->sp)
        return 0;
    *lo = (uintptr_t)g_hdr->sp;
    *hi = g_hdr->hi;
    return 1;
}

int rg_gstack_contains(uintptr_t lo, uintptr_t hi)
{
    return g_hdr && lo >= g_hdr->base && hi <= g_hdr->hi && lo < hi;
}

int rg_gstack_commit(uintptr_t lo, uintptr_t hi)
{
#if GS_SUPPORTED
    if (!rg_gstack_contains(lo, hi))
        return -1;
    if (lo >= g_hdr->lo)
        lo = g_hdr->lo; /* the whole stack: the game grows below the saved part once it runs */
    lo &= ~(uintptr_t)0xFFFu;
    return gs_commit_range(lo, hi - lo) ? 0 : -1;
#else
    (void)lo;
    (void)hi;
    return -1;
#endif
}

#if GS_SUPPORTED
#if defined(GS_POSIX) && defined(__x86_64__)
/* x86-64 SysV frame, from the saved rsp upward: MXCSR (4), x87 CW (4), r15 r14 r13 r12 rbx rbp, ret */
__attribute__((naked)) static void gs_swap(void **save_sp, void *load_sp)
{
    __asm__ volatile(
        "pushq %rbp\n\t"
        "pushq %rbx\n\t"
        "pushq %r12\n\t"
        "pushq %r13\n\t"
        "pushq %r14\n\t"
        "pushq %r15\n\t"
        "subq $8, %rsp\n\t"
        "stmxcsr 0(%rsp)\n\t"
        "fnstcw 4(%rsp)\n\t"
        "movq %rsp, (%rdi)\n\t"
        "movq %rsi, %rsp\n\t"
        "ldmxcsr 0(%rsp)\n\t"
        "fldcw 4(%rsp)\n\t"
        "addq $8, %rsp\n\t"
        "popq %r15\n\t"
        "popq %r14\n\t"
        "popq %r13\n\t"
        "popq %r12\n\t"
        "popq %rbx\n\t"
        "popq %rbp\n\t"
        "ret\n\t");
}
static void gs_entry(void);
__attribute__((naked, used)) static void gs_start(void)
{
    __asm__ volatile(
        "call " GS_ASYM(gs_entry) "\n\t"
        "ud2\n\t");
}
#elif defined(GS_POSIX)
/* i386 SysV frame, from the saved esp upward: MXCSR, x87 CW, edi esi ebx ebp, ret */
__attribute__((naked)) static void gs_swap(void **save_sp, void *load_sp)
{
    __asm__ volatile(
        "movl 4(%esp), %eax\n\t"
        "movl 8(%esp), %edx\n\t"
        "pushl %ebp\n\t"
        "pushl %ebx\n\t"
        "pushl %esi\n\t"
        "pushl %edi\n\t"
        "subl $8, %esp\n\t"
        "stmxcsr 0(%esp)\n\t"
        "fnstcw 4(%esp)\n\t"
        "movl %esp, (%eax)\n\t"
        "movl %edx, %esp\n\t"
        "ldmxcsr 0(%esp)\n\t"
        "fldcw 4(%esp)\n\t"
        "addl $8, %esp\n\t"
        "popl %edi\n\t"
        "popl %esi\n\t"
        "popl %ebx\n\t"
        "popl %ebp\n\t"
        "ret\n\t");
}
#elif defined(GS_X64)
/* Win64 frame, from the saved rsp upward: xmm6-15 (160), MXCSR (4), x87 CW (4), pad (8), DeallocationStack,
 * StackLimit, StackBase, r15 r14 r13 r12 rsi rdi rbx rbp, ret */
__attribute__((naked)) static void gs_swap(void **save_sp, void *load_sp)
{
    __asm__ volatile(
        "pushq %rbp\n\t"
        "pushq %rbx\n\t"
        "pushq %rdi\n\t"
        "pushq %rsi\n\t"
        "pushq %r12\n\t"
        "pushq %r13\n\t"
        "pushq %r14\n\t"
        "pushq %r15\n\t"
        "pushq %gs:0x8\n\t"
        "pushq %gs:0x10\n\t"
        "pushq %gs:0x1478\n\t"
        "subq $176, %rsp\n\t"
        "movdqu %xmm6, 0(%rsp)\n\t"
        "movdqu %xmm7, 16(%rsp)\n\t"
        "movdqu %xmm8, 32(%rsp)\n\t"
        "movdqu %xmm9, 48(%rsp)\n\t"
        "movdqu %xmm10, 64(%rsp)\n\t"
        "movdqu %xmm11, 80(%rsp)\n\t"
        "movdqu %xmm12, 96(%rsp)\n\t"
        "movdqu %xmm13, 112(%rsp)\n\t"
        "movdqu %xmm14, 128(%rsp)\n\t"
        "movdqu %xmm15, 144(%rsp)\n\t"
        "stmxcsr 160(%rsp)\n\t"
        "fnstcw 164(%rsp)\n\t"
        "movq %rsp, (%rcx)\n\t"
        "movq %rdx, %rsp\n\t"
        "ldmxcsr 160(%rsp)\n\t"
        "fldcw 164(%rsp)\n\t"
        "movdqu 0(%rsp), %xmm6\n\t"
        "movdqu 16(%rsp), %xmm7\n\t"
        "movdqu 32(%rsp), %xmm8\n\t"
        "movdqu 48(%rsp), %xmm9\n\t"
        "movdqu 64(%rsp), %xmm10\n\t"
        "movdqu 80(%rsp), %xmm11\n\t"
        "movdqu 96(%rsp), %xmm12\n\t"
        "movdqu 112(%rsp), %xmm13\n\t"
        "movdqu 128(%rsp), %xmm14\n\t"
        "movdqu 144(%rsp), %xmm15\n\t"
        "addq $176, %rsp\n\t"
        "popq %gs:0x1478\n\t"
        "popq %gs:0x10\n\t"
        "popq %gs:0x8\n\t"
        "popq %r15\n\t"
        "popq %r14\n\t"
        "popq %r13\n\t"
        "popq %r12\n\t"
        "popq %rsi\n\t"
        "popq %rdi\n\t"
        "popq %rbx\n\t"
        "popq %rbp\n\t"
        "ret\n\t");
}
static void gs_entry(void);
/* the first switch "returns" here with rsp 16-aligned: 32 bytes of shadow space, then gs_entry */
__attribute__((naked, used)) static void gs_start(void)
{
    __asm__ volatile(
        "subq $32, %rsp\n\t"
        "call " GS_ASYM(gs_entry) "\n\t"
        "ud2\n\t");
}
#else
/* Win32 i686 frame, from the saved esp upward: MXCSR, x87 CW, DeallocationStack, StackLimit, StackBase,
 * SEH head, edi esi ebx ebp, ret.  cdecl; naked, so only the asm runs. */
__attribute__((naked)) static void gs_swap(void **save_sp, void *load_sp)
{
    __asm__ volatile(
        "movl 4(%esp), %eax\n\t"
        "movl 8(%esp), %edx\n\t"
        "pushl %ebp\n\t"
        "pushl %ebx\n\t"
        "pushl %esi\n\t"
        "pushl %edi\n\t"
        "pushl %fs:0\n\t"
        "pushl %fs:4\n\t"
        "pushl %fs:8\n\t"
        "pushl %fs:0xE0C\n\t"
        "subl $8, %esp\n\t"
        "stmxcsr 0(%esp)\n\t"
        "fnstcw 4(%esp)\n\t"
        "movl %esp, (%eax)\n\t"
        "movl %edx, %esp\n\t"
        "ldmxcsr 0(%esp)\n\t"
        "fldcw 4(%esp)\n\t"
        "addl $8, %esp\n\t"
        "popl %fs:0xE0C\n\t"
        "popl %fs:8\n\t"
        "popl %fs:4\n\t"
        "popl %fs:0\n\t"
        "popl %edi\n\t"
        "popl %esi\n\t"
        "popl %ebx\n\t"
        "popl %ebp\n\t"
        "ret\n\t");
}
#endif

/* The game stack's first frame.  A fault on it goes to the process's unhandled-exception filter (rg-game's
 * crash report) as on the host thread; fn never returns (the loop leaves at the end of a run). */
#if defined(GS_POSIX)
__attribute__((used, noinline)) static void gs_entry(void)
{
    g_fn(g_arg);
    abort();
}
#else
#if defined(GS_X64)
__attribute__((used, noinline)) static void gs_entry(void)
#else
static void __cdecl gs_entry(void)
#endif
{
    __try {
        g_fn(g_arg);
    } __except (UnhandledExceptionFilter(GetExceptionInformation())) {
        ExitProcess(3);
    }
    abort();
}
#endif

/* the frame gs_swap pops on the first switch into the game stack */
static void *first_frame(void)
{
    uintptr_t hi = g_hdr->hi, lo = g_hdr->lo;
    (void)lo;
#if defined(GS_POSIX) && defined(__x86_64__)
    uint64_t *q = (uint64_t *)(hi - 64);    /* gs_start runs with rsp = hi - 64 (16-aligned) */
    *--q = (uint64_t)(uintptr_t)gs_start;    /* ret target */
    *--q = 0;                                /* rbp */
    *--q = 0;                                /* rbx */
    *--q = 0;                                /* r12 */
    *--q = 0;                                /* r13 */
    *--q = 0;                                /* r14 */
    *--q = 0;                                /* r15 */
    uint32_t *x = (uint32_t *)(q - 1);
    x[0] = x[1] = 0;
    __asm__ volatile("stmxcsr %0" : "=m"(x[0]));
    __asm__ volatile("fnstcw %0" : "=m"(*(uint16_t *)&x[1]));
    return x;
#elif defined(GS_POSIX)
    uint32_t *sp = (uint32_t *)(hi - 60);
    *--sp = 0;                                /* (gs_entry's stack argument slot, unused) */
    *--sp = 0;                                /* fake return address */
    *--sp = (uint32_t)(uintptr_t)gs_entry;    /* ret target */
    *--sp = 0;                                /* ebp */
    *--sp = 0;                                /* ebx */
    *--sp = 0;                                /* esi */
    *--sp = 0;                                /* edi */
    uint16_t cw;
    uint32_t mx;
    __asm__ volatile("fnstcw %0" : "=m"(cw));
    __asm__ volatile("stmxcsr %0" : "=m"(mx));
    *--sp = cw;
    *--sp = mx;
    return sp;
#elif defined(GS_X64)
    uint64_t *q = (uint64_t *)(hi - 64);
    *--q = (uint64_t)(uintptr_t)gs_start;    /* ret target */
    *--q = 0;                                /* rbp */
    *--q = 0;                                /* rbx */
    *--q = 0;                                /* rdi */
    *--q = 0;                                /* rsi */
    *--q = 0;                                /* r12 */
    *--q = 0;                                /* r13 */
    *--q = 0;                                /* r14 */
    *--q = 0;                                /* r15 */
    *--q = (uint64_t)hi;                     /* gs:0x8    StackBase */
    *--q = (uint64_t)lo;                     /* gs:0x10   StackLimit */
    *--q = (uint64_t)g_hdr->base;            /* gs:0x1478 DeallocationStack */
    uint8_t *x = (uint8_t *)q - 176;
    memset(x, 0, 176);
    __asm__ volatile("stmxcsr %0" : "=m"(*(uint32_t *)(x + 160)));
    __asm__ volatile("fnstcw %0" : "=m"(*(uint16_t *)(x + 164)));
    return x;
#else
    uint32_t *sp = (uint32_t *)(hi - 64);
    *--sp = 0;                                /* (argument slot, unused) */
    *--sp = 0;                                /* fake return address */
    *--sp = (uint32_t)(uintptr_t)gs_entry;    /* ret target */
    *--sp = 0;                                /* ebp */
    *--sp = 0;                                /* ebx */
    *--sp = 0;                                /* esi */
    *--sp = 0;                                /* edi */
    *--sp = 0xFFFFFFFFu;                      /* fs:0   SEH head: end of chain */
    *--sp = (uint32_t)hi;                     /* fs:4   StackBase */
    *--sp = (uint32_t)lo;                     /* fs:8   StackLimit */
    *--sp = (uint32_t)g_hdr->base;            /* fs:E0C DeallocationStack */
    uint16_t cw;
    uint32_t mx;
    __asm__ volatile("fnstcw %0" : "=m"(cw));
    __asm__ volatile("stmxcsr %0" : "=m"(mx));
    *--sp = cw;
    *--sp = mx;
    return sp;
#endif
}

void rg_gstack_enter(void (*fn)(void *), void *arg)
{
    if (!g_hdr || g_in_game)
        abort();
    g_fn = fn;
    g_arg = arg;
    g_hdr->sp = first_frame();
    g_hdr->started = 1;
    g_in_game = 1;
    gs_swap(&g_host_sp, g_hdr->sp);
}

void rg_gstack_resume(void)
{
    if (!g_hdr || g_in_game || !g_hdr->started || !g_hdr->sp)
        abort();
    g_in_game = 1;
    gs_swap(&g_host_sp, g_hdr->sp);
}

void rg_gstack_leave(void)
{
    if (!g_hdr || !g_in_game)
        abort();
    g_in_game = 0;
    gs_swap(&g_hdr->sp, g_host_sp);
    /* resumed (this process, or a process that wrote a state back) */
}

#else /* !GS_SUPPORTED */

void rg_gstack_enter(void (*fn)(void *), void *arg)
{
    (void)fn;
    (void)arg;
    abort();
}
void rg_gstack_resume(void) { abort(); }
void rg_gstack_leave(void) { abort(); }

#endif
