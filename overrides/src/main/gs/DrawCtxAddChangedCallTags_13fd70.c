/* rg-override: replaces game/src/main/gs/DrawCtxAddChangedCallTags_13fd70.c sha256 96ca15e45d2022066718c065515611801c3d76e01b5a4ae6b28107db126e17d8
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal lane flist) frame-list records named through port/rg_fl.h (contract C3): no DMA tag is written. */
#include "types.h"

/* DMA "call" tag template at _gp-0x7330 (the same qword DmaPktAddCallTag
   copies); word 1 (ADDR) is patched per call. */

/* ctx +0x4 = DMA chain cursor; +0x3C44 = cached count; +0x3C48.. = the
   cached call-target addresses. */
#include "port/rg_fl.h"   /* [port] (emufinal) the frame list: contract C3, port/rg_fl.h */
static void dctx_add_call_tag(u8 *ctx, u32 addr)
{
    u8 *p = *(u8 **)(ctx + 0x4);
    if (rg_fl_sub_empty(addr)) return;   /* [port] (cut9) an empty packet (level 9's emptied view / light ...): no CALL */
    rg_fl_sub(p, addr);
    *(u8 **)(ctx + 0x4) = *(u8 **)(ctx + 0x4) + 0x10;
}

/* Adds a DMA call tag for each of the n packet addresses that differs from
   the cached one.  n == 6 is unrolled in retail and does NOT update the
   cached count at +0x3C44; any other n first checks the count: if it
   changed, every address is emitted and the count stored. */
void DrawCtxAddChangedCallTags_13fd70(void *ctxv, const s32 *addrs, s32 n)
{
    u8 *ctx = (u8 *)ctxv;
    s32 *cache = (s32 *)(ctx + 0x3C48);

    if (n == 6) {
        s32 a[6];
        s32 k;
        for (k = 0; k < 6; k++)
            a[k] = addrs[k];
        for (k = 0; k < 6; k++) {
            if (cache[k] != a[k]) {
                dctx_add_call_tag(ctx, (u32)a[k]);
                cache[k] = a[k];
            }
        }
        return;
    }

    if (*(s32 *)(ctx + 0x3C44) != n) {
        s32 i;
        for (i = n; i > 0; i--) {
            s32 v = *addrs++;
            dctx_add_call_tag(ctx, (u32)v);
            *cache++ = v;
        }
        *(s32 *)(ctx + 0x3C44) = n;
        return;
    }

    while (n > 0) {
        s32 v = *addrs;
        if (*cache != v) {
            dctx_add_call_tag(ctx, (u32)v);
            *cache = v;
        }
        n--;
        addrs++;
        cache++;
    }
}
