/* rg-override: replaces game/src/main/gs/GsPktSpriteUVRect_26eb30.c sha256 bdd8684c064ca821054984088b2301d2288b0a3edfcc79c9b51fd9bbf31c474a
 * why: emufinal lane api2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_GsPktSpriteUVRect_26eb30 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

typedef struct { f32 x, y, z, w; } RF;
typedef struct { s32 x, y, z, w; } RI;
typedef union { RF f; RI i; } R;

/*rgp*/
/*rgp*/

void GsPktSpriteUVRect_26eb30(void *a, RF *p, RF *q, s32 d)
{
    RF r1 __attribute__((aligned(16)));
    RF r2 __attribute__((aligned(16)));

    r1 = *p;
    r2 = *q;

    *(s32 *)&r2.z = *(s32 *)&r2.z + *(s32 *)&r2.x;
    *(s32 *)&r2.w = *(s32 *)&r2.w + *(s32 *)&r2.y;
    *(s32 *)&r1.z = *(s32 *)&r1.z + (*(s32 *)&r1.x - 1);
    *(s32 *)&r1.w = *(s32 *)&r1.w + (*(s32 *)&r1.y - 1);

    rg2d_uv(a, *(s32 *)&r2.x, *(s32 *)&r2.y);
    rg2d_xy(a, *(s32 *)&r1.x, *(s32 *)&r1.y, d);
    rg2d_uv(a, *(s32 *)&r2.z, *(s32 *)&r2.w);
    rg2d_xy(a, *(s32 *)&r1.z, *(s32 *)&r1.w, d);
}
