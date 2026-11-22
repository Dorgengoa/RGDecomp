/* rgp:protos */
#define RGP_SELF_Swap128_1cb4f0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/vmath.h" /* was libvu0.h */

typedef rg_u128 u128;

void Swap128_1cb4f0(u128 *a, u128 *b)
{  rg_u128 g_a1 = 0; rg_u128 g_a2 = 0;
    do { g_a1 = rgv_ld((const void *)(a)); g_a2 = rgv_ld((const void *)(b));           rgv_st((void *)(b), g_a1); rgv_st((void *)(a), g_a2); } while (0);
}
