/* rg-override: replaces game/src/overlays/insect/insect/insect_InsectBattleDrawStarSprite_4f4e10.c sha256 f768652052f8d5f98ab24cb72d61846a5316075fc8ef0de2ae8cffb72bf6921e
 * why: emufinal lane world2d: GsPkt builder calls rewritten on the native 2D API rg2d (contract C1) */
/* rgp:protos */
#define RGP_SELF_insect_InsectBattleDrawStarSprite_4f4e10 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"
/* insect 0x004F4E10 -- 456 bytes, 114 instructions.
 * Draws the 0x100-wide box centred on the point func_15D160 resolves. */

typedef struct Obj {
    u8  pad00[0xD4];
    s32 fD4;                        /* +0xD4 */
} Obj;

typedef struct Vec {
    s32 x;
    s32 y;
    s32 z;
} Vec;

/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/

void insect_InsectBattleDrawStarSprite_4f4e10(Obj *a, void *b, s32 c)
{
    __attribute__((aligned(16))) unsigned char rgp_blk1[sizeof(union { char m0[0x0 + sizeof(Vec)]; char m1[0x10]; })];
    s32 x0;
    s32 x1;
    s32 y0;
    s32 y1;
    s32 z;

    if (ProjectToScreenOffset_15d160(&(*(Vec *)(rgp_blk1 + 0x0)), c) != 0) {
        rg2d_prims(b, RG2D_SPRITE);
        rg2d_texture_node(b, a->fD4);
        z = (*(Vec *)(rgp_blk1 + 0x0)).z;
        x0 = (*(Vec *)(rgp_blk1 + 0x0)).x - 0x80;
        x1 = (*(Vec *)(rgp_blk1 + 0x0)).x + 0x80;
        y0 = (*(Vec *)(rgp_blk1 + 0x0)).y - 0x80;
        y1 = (*(Vec *)(rgp_blk1 + 0x0)).y + 0x80;
        {
            f32 p[4] __attribute__((aligned(16))) = {0};
            p[0] = (f32)x0;
            p[2] = (f32)(*(Vec *)(rgp_blk1 + 0x0)).z;
            p[1] = (f32)y0;
            {
                f32 q[4] __attribute__((aligned(16))) = {0};
                q[0] = (f32)x1;
                q[2] = (f32)(*(Vec *)(rgp_blk1 + 0x0)).z;
                q[1] = (f32)y1;
                if (ScreenPointInBounds_15d4a0(p) == 0 || ScreenPointInBounds_15d4a0(q) == 0) {
                    return;
                }
                                rg2d_rgbaq(b, 0x80, 0x80, 0x80, 0x80);
                                rg2d_uv(b, 0x41, 1);
                                rg2d_xy16(b, x0, y0, z);
                                rg2d_uv(b, 0x7F, 0x3E);
                                rg2d_xy16(b, x1, y1, z);
                                rg2d_flush(b);
            }
        }
    }
}
