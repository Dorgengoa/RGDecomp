/* rg-override: replaces game/src/main/gfx/DrawListAddPlaneShadowMtxPkt_147ae0.c sha256 d753190787ed8f645c1f33263adf4196456146c6be132fab592ed776b46fd487
 * why: (emufinal finisher mesh r2) frame list through port/rg_fl.h (contract C3): the constant packet the builder
 * wrote is named as a nested list at the draw context's list cursor (rg_fl_sub_next / rg_fl_sub_next_ifset:
 * the bodies of DmaPktAddCallTag_141b80 / DmaPktAddCallTagIfSet_141bb0); no DMA call.  Otherwise the game
 * file unchanged.
 */
/* rgp:protos */
#define RGP_SELF_DrawListAddPlaneShadowMtxPkt_147ae0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_fl.h"   /* [port] (emufinal) the frame list: contract C3 */

struct Node {
    u8  pad000[0x28];
    u8  *m28;
    s32 m2C;
};

/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/

void DrawListAddPlaneShadowMtxPkt_147ae0(void *p0, void *p1)
{
    struct Node *n;
    u8 *q;
    s32 cnt;

    n = ((struct Node *)DrawListGetCurBuf_142790(p0));
    if (n != 0) {
        q = n->m28 + n->m2C * 16;
        if (q != 0) {
            cnt = DrawPktBuildPlaneShadowMtx_147eb0(p0, q, p1, 0);
            if (cnt > 0) {
                MemStackAllocQw_14d950(n, cnt);
                /* [port] (emurt scene) typed rows (the builder's nr_note_*): the packet is not named in the list */
            }
        }
    }
}
