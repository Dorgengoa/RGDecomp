/* rg-override: replaces game/src/main/gfx/PauseReasonDrawMaybe_2f5c40.c sha256 ed53cf16ec4dcf2e7a830012c00b60ddf0951f88f08c6541d55c7ecc6c6b7b40
 * why: emufinal lane fx2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_PauseReasonDrawMaybe_2f5c40 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

typedef struct Item {
    s32 id;
    s32 x;
    s32 y;
    s32 u;
    s32 v;
    s32 w;
    s32 h;
} Item;

typedef struct P8 { s32 a; s32 b; } P8;
typedef struct Tbl8 {
    Item *p[8];
} Tbl8;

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
extern s32 D_00451CD0[];

void PauseReasonDrawMaybe_2f5c40(s32 arg0)
{
    Item *t[8];
    Item *it;
    void *obj;
    void *g;
    void *tex;
    s32 a;

    if ((u32)(arg0 - 4) < 2) {
        PadLostMsgDrawMaybe_2f5e90(arg0 != 4, 0);
        return;
    }
    {
        s32 *src = D_00451CD0;
        s32 *d = (s32 *)t;
        s32 n = 4;
        do {
            s32 w = src[0];
            n -= 1;
            d[0] = w;
            d[1] = src[1];
            src += 2;
            d += 2;
        } while (n > 0);
    }
    it = t[arg0];
    if (it != 0) {
        obj = GetDrawCtx_15de80();
        DrawListAddTexLoad_1418c0(obj, 0x32B, 1.0f);
        g = DrawListBeginPrim_141b00(obj);
        tex = GetDrawCtxNameTable_15de40();
        rg2d_origin_mode(g, 0);
        rg2d_blend_on(g, 1);
        rg2d_blend_mode(g, 1);
        rg2d_atest_on(g, 1);
        rg2d_zwrite_mask(g, 0);
        rg2d_ztest_on(RG2D_H(g), 0);
        rg2d_filter(g, 0);
        rg2d_textured(g, 1);
        rg2d_use_uv(g, 1);
        rg2d_prims(g, RG2D_SPRITE);
        for (; *(s32 *)it != 0; it++) {
            rg2d_texture_node(g, ((s32)NameTableFindByName_159fb0(tex, it->id, 0x32B)));
            rg2d_rgbaq(g, 0x80, 0x80, 0x80, 0x80);
            a = TexelToUvFixed_2f5fa0(it->u);
            rg2d_uv16(g, a, TexelToUvFixed_2f5fa0(it->v));
            rg2d_xy(g, it->x, it->y, 0);
            a = TexelToUvFixed_2f5fa0(it->u + it->w - 1);
            rg2d_uv16(g, a, TexelToUvFixed_2f5fa0(it->v + it->h - 1));
            rg2d_xy(g, it->x + it->w - 1, it->y + it->h - 1, 0);
        }
        rg2d_flush(g);
        DrawListEndPrim_141a20(obj);
    }
}
