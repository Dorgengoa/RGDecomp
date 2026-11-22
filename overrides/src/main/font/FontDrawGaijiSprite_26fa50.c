/* rg-override: replaces game/src/main/font/FontDrawGaijiSprite_26fa50.c sha256 65d0bb5e7f59734d2111b09040f4441e783f6e454d7d5d1e956cdfe617362fee
 * why: emufinal lane api2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_FontDrawGaijiSprite_26fa50 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

typedef struct { f32 x; f32 y; f32 z; f32 w; } V4_26F;
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/

void FontDrawGaijiSprite_26fa50(s32 arg0, V4_26F *arg1, V4_26F *arg2, s32 arg3)
{
    V4_26F a __attribute__((aligned(16)));
    V4_26F b __attribute__((aligned(16)));

    a = *arg1;
    b = *arg2;
    rg2d_prims(arg0, RG2D_SPRITE);
    rg2d_texture_node(arg0, GaijiGetTex_270510());
    TextQuadEmitRgba_26fb00(arg0, &a, &b, arg3);
    rg2d_flush(arg0);
}
