/* rg-override: replaces game/src/main/font/TextQuadEmitRgba_26fb00.c sha256 982dcd06d15301268acde45fd7561072c478ec99e4b3510e865b274ab6fbb775
 * why: emufinal lane api2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_TextQuadEmitRgba_26fb00 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

typedef struct { f32 x, y, z, w; } V_0026fb00;

/*rgp*/
/*rgp*/

void TextQuadEmitRgba_26fb00(void *p, V_0026fb00 *a, V_0026fb00 *b, u8 *c)
{
    V_0026fb00 x __attribute__((aligned(16)));
    V_0026fb00 y __attribute__((aligned(16)));

    x = *a;
    y = *b;
    rg2d_rgbaq(p, c[0], c[1], c[2], c[3]);
    TextQuadEmit_26fb90(p, &x, &y);
}
