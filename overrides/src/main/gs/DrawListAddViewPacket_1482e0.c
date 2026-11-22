/* rg-override: replaces game/src/main/gs/DrawListAddViewPacket_1482e0.c sha256 0aa20285b7c2138d645b967aad65e9b6e5eb340c34fa7d8e23d7db75ca8c98f7
 * why: (emufinal finisher mesh r2) frame list through port/rg_fl.h (contract C3): the constant packet the builder
 * wrote is named as a nested list at the draw context's list cursor (rg_fl_sub_next / rg_fl_sub_next_ifset:
 * the bodies of DmaPktAddCallTag_141b80 / DmaPktAddCallTagIfSet_141bb0); no DMA call.  Otherwise the game
 * file unchanged.
 */
/* rgp:protos */
#define RGP_SELF_DrawListAddViewPacket_1482e0 1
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

void DrawListAddViewPacket_1482e0(u8 *p0)
{
    struct Node *n;
    u8 *q;
    s32 cnt;

    n = ((struct Node *)DrawListGetCurBuf_142790(p0));
    if (n != 0) {
        q = n->m28 + n->m2C * 16;
        if (q != 0) {
            cnt = CameraWriteViewPacket_148740(p0, q);
            if (cnt > 0) {
                MemStackAllocQw_14d950(n, cnt);
                /* [port] (emurt scene) typed rows (the builder's nr_note_*): the packet is not named in the list */
            }
            *(u8 **)(p0 + 0x36B0) = q;
        }
    }
}
