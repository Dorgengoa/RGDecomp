/* rg-override: replaces game/src/main/gfx/RefractionCaptureFrame_13ffd0.c sha256 77a5d997020aabdd335b8c2b4d335a870d6fd575f8fd3262a6c0f30ce8e5ccf6
 * why: asm body (asmexclude); C port on the VU0 model, from the retail listing */
/* (emufinal lane flist) frame-list records named through port/rg_fl.h (contract C3): no DMA tag is written. */
#include "types.h"

extern void NameTableNodeReset_15ada0(void *node);
extern s32 NameTableNodeSetImage_15a640(void *node, s32 a1, void *name, s32 a3, s32 w, s32 h,
                                        s32 psm, s32 a7, s64 a8, s32 a9);
extern void *NameTableNodeCtor_15ae50(void *node);
extern void DrawEnvGetFrameTexDesc_144cc0(void *ctx, void *node);
extern void DrawEnvPush_144830(void *ctx);
extern void DrawEnvSetFrame_1575e0(void *env, s32 fbp, s32 fbw, s32 psm, s32 fbmsk, s32 a5);
extern s32 DrawEnvWritePacket_157460(void *env, void *dst);
extern s32 MemStackAllocQw_14d950(void *stack, s32 nqw);

/* DMA "call" tag template at _gp-0x7330 */
/* texture name buffer passed to NameTableNodeSetImage (lui 0x46 / -0x75B0) */
extern u8 D_00458A50[];

/* ctx +0x0 = frame index, +0x4 = DMA chain cursor, +0x8[] = per-frame
   memory stacks (stack = entry + 8), +0x270 = draw-env stack pointer. */
#include "port/rg_fl.h"   /* [port] (emufinal) the frame list: contract C3, port/rg_fl.h */
#include "port/rg2d.h"
static void rcf_add_call_tag(u8 *ctx, u32 addr)
{
    u8 *p = *(u8 **)(ctx + 0x4);
    if (rg_fl_sub_empty(addr)) return;   /* [port] (cut9) */
    rg_fl_sub(p, addr);
    *(u8 **)(ctx + 0x4) = *(u8 **)(ctx + 0x4) + 0x10;
}

static u8 *rcf_cur_stack(u8 *ctx)
{
    u8 *e = *(u8 **)(ctx + 0x8 + (*(s32 *)ctx << 2));
    return e != 0 ? e + 8 : 0;
}

/* Writes the current draw env (at +0x270) into the frame's memory stack and
   chains it with a call tag. */
static void rcf_emit_env(u8 *ctx)
{
    void *env = *(void **)(ctx + 0x270);
    u8 *ms = rcf_cur_stack(ctx);
    u8 *dst;
    s32 n;

    if (ms == 0)
        return;
    dst = *(u8 **)(ms + 0x28) + (*(s32 *)(ms + 0x2C) << 4);
    n = DrawEnvWritePacket_157460(env, dst);
    MemStackAllocQw_14d950(ms, n);
    rcf_add_call_tag(ctx, (u32)dst);
}

/* Copies the frame buffer into a (1<<lg)-square texture via a sprite drawn
   into a temporary frame, for the refraction effect. */
void RefractionCaptureFrame_13ffd0(void *ctxv, s32 lg)
{
    u8 *ctx = (u8 *)ctxv;
    u8 tex[0x70] __attribute__((aligned(16))); /* sp+0x90 texture node */
    u8 *view;
    s32 size, nblk;
    s32 th, tw, fy, fx;
    u8 *pkt;
    s32 r;

    NameTableNodeReset_15ada0(ctx + 0x3BD8);
    view = *(u8 **)(ctx + 0x3BA0);
    size = 1 << lg;
    NameTableNodeSetImage_15a640(ctx + 0x3BD8, -10, D_00458A50, 0, size, size, 0x20, 0, 0, 0);

    /* the capture's TBP: VRAM top - (size*size*4 bytes) / 256 */
    nblk = (size * size * 4) / 256;
    *(u16 *)(ctx + 0x3C10) = (u16)((*(u16 *)(ctx + 0x3C10) & ~0x3FFF)
                                   | ((*(s32 *)(view + 0x4) - nblk) & 0x3FFF));
    ctx[0x3C14] = (u8)(ctx[0x3C14] & ~0x4);

    NameTableNodeCtor_15ae50(tex);
    DrawEnvGetFrameTexDesc_144cc0(ctx, tex);
    th = (s32)((u32)*(s16 *)(tex + 0x4) << 4);
    tw = (s32)((u32)*(s16 *)(tex + 0x2) << 4);
    fy = (s32)((u32)*(s16 *)(ctx + 0x3BDC) << 4);
    fx = (s32)((u32)*(s16 *)(ctx + 0x3BDA) << 4);
    DrawEnvPush_144830(ctx);

    /* `if (ctx + 0x3BD8 != 0)` in retail: always true */
    {
        u64 t0 = *(u64 *)(ctx + 0x3C10);
        s32 a1 = (*(u16 *)(ctx + 0x3C10) & 0x3FFF) >> 5;
        s32 a2 = (s32)(((t0 >> 14) & 0x3F) << 6);
        s32 a3 = *(s16 *)(ctx + 0x3BDC);
        s32 a4 = (*(u16 *)(ctx + 0x3C12) >> 4) & 0x3F;
        DrawEnvSetFrame_1575e0(*(void **)(ctx + 0x270), a1, a2, a3, a4, 0);
    }

    rcf_emit_env(ctx);

    pkt = ctx + 0x130;
    rg2d_init(pkt, rcf_cur_stack(ctx), *(void **)(ctx + 0x270));
    rg2d_begin(pkt);
    rg2d_origin_mode(pkt, 0);
    rg2d_ztest_on(RG2D_H(pkt), 0);
    rg2d_zwrite_mask(pkt, 1);
    rg2d_ztest(pkt, 0);
    rg2d_blend_on(pkt, 4);
    rg2d_blend_mode(pkt, 1);
    rg2d_atest_on(pkt, 0);
    rg2d_textured(pkt, 0);
    rg2d_textured(pkt, 1);
    rg2d_prims(pkt, RG2D_SPRITE);
    rg2d_rgbaq(pkt, 0x80, 0x80, 0x80, 0x80);
    rg2d_texture_node(pkt, tex);
    rg2d_uv16(pkt, 0, 0);
    rg2d_xy16(pkt, 0, 0, 0);
    rg2d_uv16(pkt, tw, th);
    rg2d_xy16(pkt, fx, fy, 0);
    rg2d_flush(pkt);
    r = rg2d_end(pkt);
    if (r != 0)
        rcf_add_call_tag(ctx, (u32)r);

    rcf_emit_env(ctx);

    /* pop the draw-env stack */
    if ((u32)(ctx + 0x280) < (u32)*(u8 **)(ctx + 0x270))
        *(u8 **)(ctx + 0x270) = *(u8 **)(ctx + 0x270) - 0x190;

    rcf_emit_env(ctx);
}
