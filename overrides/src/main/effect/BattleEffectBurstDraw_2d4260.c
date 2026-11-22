/* rg-override: replaces game/src/main/effect/BattleEffectBurstDraw_2d4260.c sha256 8248b72da14ac6bb26191360a20cf2aa07dcd3df1519aa97366f9b2eb5b142c4
 * why: emufinal lane world2d: GsPkt builder calls rewritten on the native 2D API rg2d (contract C1) */
/* rgp:protos */
#define RGP_SELF_BattleEffectBurstDraw_2d4260 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"
#pragma opt_propagation off
typedef struct {
    u8 pad0[0x34];
    s8 unk34;
    u8 pad35[0x40 - 0x35];
} Elem;

typedef struct {
    u8 pad0[0x3BA0];
    s32 unk3BA0;
} Obj;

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
extern u8 D_00461610[0x400];

void BattleEffectBurstDraw_2d4260(u8 *arg0) {
    Obj *o;
    s32 r;
    s32 g;
    Elem *p;
    s32 i;

    p = (Elem *)(arg0 + 0x20);
    for (i = 0; i < 0x40; i++, p++) {
        if (p->unk34 != 0) {
            break;
        }
    }
    if (i < 0x40) {
        o = ((Obj *)GetDrawCtx_15de80());
        r = ((s32)NameTableFindByName_159fb0(o->unk3BA0, D_00461610, -1));
        if (r != 0) {
            g = ((s32)DrawListBeginPrim_141b00(o));
            rg2d_blend_on(g, 1);
            rg2d_blend_mode(g, 2);
            rg2d_atest_on(g, 1);
            rg2d_frame_mask(g, 1);
            rg2d_zwrite_mask(g, 1);
            rg2d_filter(g, 1);
            rg2d_textured(g, 1);
            rg2d_origin_mode(g, 1);
            rg2d_gouraud(g, 0);
            rg2d_ztest_on(RG2D_H(g), 1);
            rg2d_ztest(g, 2);
            rg2d_prims(g, RG2D_TRI);
            rg2d_texture_node(g, r);
            p = (Elem *)(arg0 + 0x20);
            i = 0;
            do {
                if (p->unk34 == 0) {
                    p++;
                } else {
                    BattleEffectParticleDraw_2d4400(arg0, g, p);
                    p++;
                }
                i++;
            } while (i < 0x40);
            rg2d_flush(g);
            DrawListEndPrim_141a20(o);
        }
    }
}
