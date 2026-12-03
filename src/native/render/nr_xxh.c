/* SPDX-License-Identifier: CC0-1.0 */
/* (lane updedup) XXH3-64 with the AVX2 kernel, for upload bytes (nr_dev.cpp mem_xfer_ex).  XXH3's value does not depend
 * on the kernel (scalar, SSE2 and AVX2 compute the same function): the AVX2 one is compiled here under a target attribute
 * (the build's baseline is SSE2) and used only when nr_xxh3_avx2_ok() (the CPU has AVX2, the OS saves YMM state).
 * $RG_NR_XXHAVX2=0: never. */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

int nr_xxh3_avx2_ok(void);
uint64_t nr_xxh3_64_avx2(const void *p, size_t n);

#if defined(__clang__) && (defined(__i386__) || defined(__x86_64__))
#ifdef _MSC_VER
#include <intrin.h>
#define NR_CPUID(r, l, sub) __cpuidex((int *)(r), (l), (sub))
#else
#include <cpuid.h>
#define NR_CPUID(r, l, sub) __cpuid_count((l), (sub), (r)[0], (r)[1], (r)[2], (r)[3])
#endif
#include <immintrin.h>   /* __m256i etc.: xxhash.h includes it only when the whole build targets AVX2 (Linux) */
#pragma clang attribute push(__attribute__((target("avx2"))), apply_to = function)
#define XXH_INLINE_ALL
#define XXH_VECTOR 2   /* XXH_AVX2 */
#include "../../../third_party/xxhash/xxhash.h"
uint64_t nr_xxh3_64_avx2(const void *p, size_t n) { return XXH3_64bits(p, n); }
#pragma clang attribute pop
static int cpu_avx2(void)
{
    unsigned r[4], lo, hi;
    NR_CPUID(r, 0, 0);
    if (r[0] < 7) return 0;
    NR_CPUID(r, 1, 0);
    if (!(r[2] & (1u << 27)) || !(r[2] & (1u << 28))) return 0;   /* OSXSAVE, AVX */
    __asm__ volatile(".byte 0x0f, 0x01, 0xd0" : "=a"(lo), "=d"(hi) : "c"(0));   /* xgetbv(0) */
    (void)hi;
    if ((lo & 6u) != 6u) return 0;   /* XMM and YMM state enabled by the OS */
    NR_CPUID(r, 7, 0);
    return (int)((r[1] >> 5) & 1u);
}
int nr_xxh3_avx2_ok(void)
{
    static int ok = -1;
    if (ok < 0) {
        const char *e = getenv("RG_NR_XXHAVX2");
        ok = !(e && e[0] == '0') && cpu_avx2();
    }
    return ok;
}
#else
uint64_t nr_xxh3_64_avx2(const void *p, size_t n) { (void)p; (void)n; return 0; }
int nr_xxh3_avx2_ok(void) { return 0; }
#endif
