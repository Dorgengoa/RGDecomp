// SPDX-License-Identifier: CC0-1.0
//
// x64 macOS: the replaceable global operator new / delete on the low heap (lowmem_macos.c,
// docs/MACOS.md "Low memory").  The executable's definitions replace libc++'s for the whole
// process (weak-definition coalescing), so C++ objects of the port -- the native renderer's
// among them -- are below 2 GB like its malloc blocks.  NOT YET RUN ON A MAC.
#if defined(__x86_64__) && defined(__APPLE__)
#include <cstdlib>
#include <new>

static void *rg_new(std::size_t n)
{
    void *p = std::malloc(n ? n : 1);
    if (!p) {
#if defined(__cpp_exceptions)
        throw std::bad_alloc();
#else
        std::abort();
#endif
    }
    return p;
}

static void *rg_new_aligned(std::size_t n, std::align_val_t a)
{
    void *p = nullptr;
    std::size_t al = static_cast<std::size_t>(a);
    if (al < sizeof(void *))
        al = sizeof(void *);
    if (posix_memalign(&p, al, n ? n : 1) != 0) {
#if defined(__cpp_exceptions)
        throw std::bad_alloc();
#else
        std::abort();
#endif
    }
    return p;
}

void *operator new(std::size_t n) { return rg_new(n); }
void *operator new[](std::size_t n) { return rg_new(n); }
void *operator new(std::size_t n, const std::nothrow_t &) noexcept { return std::malloc(n ? n : 1); }
void *operator new[](std::size_t n, const std::nothrow_t &) noexcept { return std::malloc(n ? n : 1); }
void *operator new(std::size_t n, std::align_val_t a) { return rg_new_aligned(n, a); }
void *operator new[](std::size_t n, std::align_val_t a) { return rg_new_aligned(n, a); }
void *operator new(std::size_t n, std::align_val_t a, const std::nothrow_t &) noexcept
{
    void *p = nullptr;
    std::size_t al = static_cast<std::size_t>(a) < sizeof(void *) ? sizeof(void *) : static_cast<std::size_t>(a);
    return posix_memalign(&p, al, n ? n : 1) == 0 ? p : nullptr;
}
void *operator new[](std::size_t n, std::align_val_t a, const std::nothrow_t &t) noexcept { return operator new(n, a, t); }

void operator delete(void *p) noexcept { std::free(p); }
void operator delete[](void *p) noexcept { std::free(p); }
void operator delete(void *p, std::size_t) noexcept { std::free(p); }
void operator delete[](void *p, std::size_t) noexcept { std::free(p); }
void operator delete(void *p, const std::nothrow_t &) noexcept { std::free(p); }
void operator delete[](void *p, const std::nothrow_t &) noexcept { std::free(p); }
void operator delete(void *p, std::align_val_t) noexcept { std::free(p); }
void operator delete[](void *p, std::align_val_t) noexcept { std::free(p); }
void operator delete(void *p, std::size_t, std::align_val_t) noexcept { std::free(p); }
void operator delete[](void *p, std::size_t, std::align_val_t) noexcept { std::free(p); }
void operator delete(void *p, std::align_val_t, const std::nothrow_t &) noexcept { std::free(p); }
void operator delete[](void *p, std::align_val_t, const std::nothrow_t &) noexcept { std::free(p); }
#endif
