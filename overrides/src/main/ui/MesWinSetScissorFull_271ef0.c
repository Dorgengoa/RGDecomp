/* rg-override: replaces game/src/main/ui/MesWinSetScissorFull_271ef0.c sha256 6aff6b7cb6f0e7470c9e07016a204bbc31423e53c64b70324ddb45eb2bcf5a37
 * why: emufinal lane ui2d: the scissor A+D write said with the native 2D API (rg2d_scissor, include/port/rg2d.h, contract C1; tools/native/rg2d_scissor_ad.py) */
/* rgp:protos */
#define RGP_SELF_MesWinSetScissorFull_271ef0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/

void MesWinSetScissorFull_271ef0(s32 p0, s32 p1, s32 p2)
{
    s32 r0;
    s32 r1;
    s32 r2;
    s32 r3;
    s32 r4;
    s32 r5;

    r0 = ((unsigned char)MesWinGetClipMode_2721d0(p0));
    if (r0 == 0) {
        return;
    }
    r1 = MesWinGetLineFixedPos_272440(p0, p2);
    if (r1 != 0) {
        return;
    }
    r2 = GetDrawCtx_15de80();
    r3 = DrawEnvGetWidth_1451e0(r2);
    r4 = DrawEnvGetHeight_1451d0(r2);
    r5 = (rg2d_scissor(RG2D_H(p1), 0, 0, r3 - 1, r4 - 1), (s32)0);
}
