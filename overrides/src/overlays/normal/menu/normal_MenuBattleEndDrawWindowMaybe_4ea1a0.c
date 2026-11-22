/* rg-override: replaces game/src/overlays/normal/menu/normal_MenuBattleEndDrawWindowMaybe_4ea1a0.c sha256 b3a50fbdc8c317205b2188539e207e33b5372f21f93efa96e0307fc5db781689
 * why: emufinal lane ui2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_normal_MenuBattleEndDrawWindowMaybe_4ea1a0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"
/* normal 0x004EA1A0 -- builds one window: pull the 4 floats out of the
 * func_290460 record, look the caption up with func_159FB0, then walk the
 * whole func_13Exxx setter list off the func_141B00 handle, scaling the four
 * floats by 128.0f for func_13EE40. */

typedef struct Ea1Rec {
    u8   pad000[4];
    u8   f004[0x20 - 0x4];
    struct Ea1Ent *f020;
    u8   pad024[0x30 - 0x24];
    f32  f030[4];
} Ea1Rec;

typedef struct Ea1Ent {
    s16 f000;
    s16 f002;
    s16 f004;
    s16 f006;
    s16 f008;
    s16 f00A;
    u8  pad00C[0x1C - 0xC];
    u16 f01C;
} Ea1Ent;

typedef struct Ea1Cap {
    s16 f000;
} Ea1Cap;

typedef struct Ea1Obj {
    u8 pad000[0x14];
    u8 f014[0x100 - 0x14];
} Ea1Obj;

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
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/

void normal_MenuBattleEndDrawWindowMaybe_4ea1a0(Ea1Obj *p)
{
    f32 fv[4] __attribute__((aligned(16)));
    s32 iv[4] __attribute__((aligned(16)));
    void *a;
    void *b;
    Ea1Rec *r;
    Ea1Ent *e;
    Ea1Cap *c;
    void *w;
    s32 i;

    a = GetDrawCtx_15de80();
    b = GetDrawCtxNameTable_15de40();
    r = ((Ea1Rec *)UiFindWidget_290460(p->f014, 1));
    e = r->f020;
    for (i = 0; i < 4; i++) {
        fv[i] = r->f030[i];
    }
    c = ((Ea1Cap *)NameTableFindByName_159fb0(b, r->f004, 0x32D));
    if (c != NULL) {
        DrawListAddTexLoad_1418c0(a, c->f000, 1.0f);
    }
    w = DrawListBeginPrim_141b00(a);
    rg2d_blend_mode(w, 1);
    if ((e->f01C & 1) != 0) {
        rg2d_blend_mode(w, 2);
    }
    rg2d_blend_on(w, 1);
    rg2d_antialias(w, 0);
    rg2d_atest_on(w, 1);
    rg2d_ztest_on(RG2D_H(w), 0);
    rg2d_textured(w, 1);
    rg2d_use_uv(w, 1);
    rg2d_origin_mode(w, 0);
    if ((e->f01C & 2) != 0) {
        rg2d_filter(w, 1);
    } else {
        rg2d_filter(w, 0);
    }
    rg2d_zwrite_mask(w, 0);
    rg2d_gouraud(w, 0);
    rg2d_prims(w, RG2D_SPRITE);
    rg2d_texture_node(w, c);
    for (i = 0; i < 4; i++) {
        iv[i] = (s32)(128.0f * fv[i]);
    }
    rg2d_rgbaq(w, iv[0], iv[1], iv[2], iv[3]);
    rg2d_uv(w, e->f008, e->f00A);
    rg2d_xy(w, e->f000, e->f002, 0);
    rg2d_uv(w, e->f008 + 1, e->f00A + 1);
    rg2d_xy(w, e->f000 + e->f004, e->f002 + e->f006, 0);
    rg2d_flush(w);
    DrawListEndPrim_141a20(a);
}
