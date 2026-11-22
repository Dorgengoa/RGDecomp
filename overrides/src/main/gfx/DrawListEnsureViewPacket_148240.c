/* rg-override: replaces game/src/main/gfx/DrawListEnsureViewPacket_148240.c sha256 35a6c094db377d4b80c155297af898c95b78f77b9559879a4859d1869b547e8e
 * why: (emufinal finisher mesh r2) frame list through port/rg_fl.h (contract C3): the constant packet the builder
 * wrote is named as a nested list at the draw context's list cursor (rg_fl_sub_next / rg_fl_sub_next_ifset:
 * the bodies of DmaPktAddCallTag_141b80 / DmaPktAddCallTagIfSet_141bb0); no DMA call.  Otherwise the game
 * file unchanged.
 */
/* rgp:protos */
#define RGP_SELF_DrawListEnsureViewPacket_148240 1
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

u8 *DrawListEnsureViewPacket_148240(u8 *p0)
{
    struct Node *n;
    u8 *q;
    s32 cnt;

    if (*(u8 **)(p0 + 0x36B0) == 0) {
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
    return *(u8 **)(p0 + 0x36B0);
}
