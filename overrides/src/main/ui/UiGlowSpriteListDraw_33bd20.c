/* rg-override: replaces game/src/main/ui/UiGlowSpriteListDraw_33bd20.c sha256 ca43c409363596d8ee045a430146c5b7c3ffe390136445fd99e5f09a3939cdc1
 * why: emufinal lane ui2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_UiGlowSpriteListDraw_33bd20 1
#include "port/game_protos.h"
#line 1
/* PARK s17c: 1 round trip. Particle/decal-billboard renderer setup: configs
   a draw context via a long chain of FUN_0013eXXX setters, then per-active
   entry (arg0+0x10, stride 0x18) issues two textured-quad draws via
   GsPktSetXYZPixel_13f110 offset by a scaled unk14. 143/136 words (+28 bytes). Not
   isolated further within budget. */
#include "types.h"
#include "port/rg2d.h"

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

typedef struct {
    s16 x;
    s16 y;
    s16 on;
    u8 pad6[6];
    f32 fC;
    u8 pad10[4];
    f32 f14;
} Ent;

typedef struct {
    s32 tex;
    s32 f4;
    s16 f8;
    s16 xA;
    s16 yC;
    s16 nE;
    Ent ent[1];
} Obj;

void UiGlowSpriteListDraw_33bd20(Obj *arg0)
{
    f32 s;
    s32 d;
    s32 h;
    s32 g;
    Ent *e;
    s32 i;

    if (arg0->f8 != 0 && arg0->nE > 0) {
        h = GetDrawCtx_15de80();
        DrawListAddTexLoad_1418c0(h, arg0->f4, 1.0f);
        g = ((s32)DrawListBeginPrim_141b00(h));
        rg2d_origin_mode(g, 0);
        rg2d_textured(g, 1);
        rg2d_blend_on(g, 1);
        rg2d_blend_mode(g, 2);
        rg2d_atest_on(g, 1);
        rg2d_gouraud(g, 1);
        rg2d_filter(g, 1);
        rg2d_zwrite_mask(g, 1);
        rg2d_frame_mask(g, -1);
        rg2d_ztest_on(RG2D_H(g), 0);
        rg2d_use_uv(g, 1);
        e = arg0->ent;
        i = 0;
        while (i < arg0->nE) {
            if (e->on != 0) {
                s = 128.0f * e->fC;
                rg2d_prims(g, RG2D_SPRITE);
                rg2d_texture_node(g, arg0->tex);
                d = (s32)(33.0f * e->f14);
                rg2d_rgbaq(g, 0x60, 0xA0, 0x60, (s32)s);
                rg2d_uv(g, 0x38, 0x98);
                rg2d_xy(g, arg0->xA + e->x, arg0->yC + e->y, 0);
                rg2d_uv(g, 0x59, 0xB9);
                rg2d_xy(g, d + (arg0->xA + e->x), d + (arg0->yC + e->y), 0);
                rg2d_flush(g);
            }
            i++;
            e++;
        }
        DrawListEndPrim_141a20(h);
    }
}
