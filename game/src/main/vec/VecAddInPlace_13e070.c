/* rgp:protos */
#define RGP_SELF_VecAddInPlace_13e070 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "vec.h"

/* In-place Vec4 add: `*pa += *pb`. The destination is the first argument and
   is also the left operand, which is why this is a separate routine from
   VecAdd_13be20 rather than a call to it with pd == pa. */

void VecAddInPlace_13e070(Vec4 *pa, const Vec4 *pb)
{  rg_u128 vf15 = 0; rg_u128 vf16 = 0;
    { /* [port] vu0asm: asm block -> VU0 model */
vf15 = rgv_ld((char *)(pa)); /* lqc2      vf15, 0(pa) */
vf16 = rgv_ld((char *)(pb)); /* lqc2      vf16, 0(pb) */
vf15 = rgv_add(vf15, RGV_XYZW, vf15, vf16); /* vadd.xyzw vf15, vf15, vf16 */
rgv_st((char *)(pa), vf15); /* sqc2      vf15, 0(pa) */
}
}
