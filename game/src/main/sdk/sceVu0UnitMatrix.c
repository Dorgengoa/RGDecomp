/* rgp:protos */
#define RGP_SELF_sceVu0UnitMatrix 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "vec.h"

/* The identity matrix, built without touching memory for the constants:
   `vf0` is VU0's hard-wired (0,0,0,1), so `vf0 - vf0` is zero and adding
   `vf0`'s w back gives (0,0,0,1). Three `vmr32` rotations then produce
   (0,0,1,0), (0,1,0,0), (1,0,0,0) -- which is why the rows are STORED in
   descending address order, 0x30 first and 0x00 last.

   libvu0 is inline assembly in the SDK and the content says so: no compiler
   derives four rows from a rotate chain. */

void sceVu0UnitMatrix(Mtx4 *m)
{  rg_u128 vf4 = 0; rg_u128 vf5 = 0; rg_u128 vf6 = 0; rg_u128 vf7 = 0;
    { /* [port] vu0asm: asm block -> VU0 model */
vf4 = rgv_sub(vf4, RGV_XYZW, RGV_VF0, RGV_VF0); /* vsub.xyzw  vf4, vf0, vf0 */
vf4 = rgv_add(vf4, RGV_W, vf4, RGV_VF0); /* vadd.w     vf4, vf4, vf0 */
vf5 = rgv_rot(vf5, RGV_XYZW, vf4); /* vmr32.xyzw vf5, vf4 */
vf6 = rgv_rot(vf6, RGV_XYZW, vf5); /* vmr32.xyzw vf6, vf5 */
vf7 = rgv_rot(vf7, RGV_XYZW, vf6); /* vmr32.xyzw vf7, vf6 */
rgv_st((char *)(m) + 0x30, vf4); /* sqc2       vf4, 0x30(m) */
rgv_st((char *)(m) + 0x20, vf5); /* sqc2       vf5, 0x20(m) */
rgv_st((char *)(m) + 0x10, vf6); /* sqc2       vf6, 0x10(m) */
rgv_st((char *)(m), vf7); /* sqc2       vf7, 0x0(m) */
}
}
