/* rgp:protos */
#define RGP_SELF_VecCopy_1cbe30 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/vmath.h" /* was libvu0.h */

typedef rg_u128 u128;

void VecCopy_1cbe30(u128 *dst, u128 *src)
{  rg_u128 g_a1 = 0;
    do { g_a1 = rgv_ld((const void *)(src)); rgv_st((void *)(dst), g_a1); } while (0);
}
