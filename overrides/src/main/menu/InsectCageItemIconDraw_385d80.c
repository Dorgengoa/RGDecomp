/* rg-override: replaces game/src/main/menu/InsectCageItemIconDraw_385d80.c sha256 98371375a0e75db3747cf0cd5a784662e23bc6056f5a1536c26a27202fb1e619
 * why: emufinal lane ui2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_InsectCageItemIconDraw_385d80 1
#include "port/game_protos.h"
#line 1
/* PARKED at triage (0 round trips): has an adda.s/madd.s M2C_ERROR site (see
 * ps2-float-accumulator lever) feeding an s128 local and several unresolved
 * "?" stack locals (sp70, sp60) passed by address -- would need a raw-asm
 * read to recover the exact accumulator constants and stack layout together.
 * Deferred to preserve lane throughput. See asm/matchings/main/InsectCageItemIconDraw_385d80.s. */
/* s49m: MATCH */
#include "types.h"
#include "vec.h"
#include "port/rg2d.h"

typedef struct Sub2 {
    u8 pad0[0x2C];
    s16 m2C;
} Sub2;

typedef struct Sub1 {
    u8 pad0[0x10];
    Sub2 *m10;
} Sub1;

typedef struct Self {
    Vec4 pos;
    Sub1 *m10;
    f32 m14;
    s32 m18;
} Self;

/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
extern u8 D_00463F20[];
extern f32 D_0047D81C;

void InsectCageItemIconDraw_385d80(Self *self)
{
    s16 x;
    s16 y;
    s16 w;
    s16 h;
    Vec4 pos __attribute__((aligned(16)));
    s32 a[4] __attribute__((aligned(16)));
    s32 b[4] __attribute__((aligned(16)));
    s32 n;
    s16 *r;
    s32 alpha;
    void *g;
    void *q;

    if (self->m10 == 0) {
        return;
    }
    n = self->m18;
    if (n <= 0) {
        return;
    }
    r = ((s16 *)NameTableFindByName_159fb0(GetDrawCtxNameTable_15de40(), D_00463F20, -1));
    if (r == 0) {
        return;
    }
    *(u128 *)&pos = *(u128 *)&self->pos;
    if (CameraProjectBillboardRect_15cde0(a, b, D_0047D81C, D_0047D81C, &pos) == 0) {
        return;
    }
    a[3] = 1;
    b[3] = 1;
    UiIconGetCellRect_288830(self->m10->m10->m2C, &x, &y, &w, &h);
    alpha = 128.0f + 64.0f * Sinf_128fd0(self->m14);
    g = GetDrawCtx_15de80();
    DrawListAddTexLoad_1418c0(g, *r, 1.0f);
    q = DrawListBeginPrim_141b00(g);
    GsPktSetup2DState_3892a0(q);
    rg2d_ztest_on(RG2D_H(q), 1);
    rg2d_prims(q, RG2D_SPRITE);
    rg2d_texture_node(q, r);
    rg2d_rgbaq(q, alpha, alpha, alpha, n);
    rg2d_uv(q, x, y);
    rg2d_xy_vi(q, (const int32_t *)(a));
    rg2d_uv(q, x + w, y + h);
    rg2d_xy_vi(q, (const int32_t *)(b));
    rg2d_flush(q);
    DrawListEndPrim_141a20(g);
}
