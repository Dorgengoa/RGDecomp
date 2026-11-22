/* rg-override: replaces game/src/main/thread/ThreadYield_1d2b70.c sha256 4bd062bb144a4e64b8c8407a48e0ca5f649bd35c2b07516dc81c4534d46f7698
 * why: C2 kernel boundary (emufinal lane kern): the yield is rg_loop_yield() (a frame-driver point,
 *      then the rotate of the caller's own priority).  Every caller (main, the movie threads) runs
 *      at D_0047DF30, the priority retail rotates, so the queue is the same one. */
/* rgp:protos */
#define RGP_SELF_ThreadYield_1d2b70 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_loop.h" /* rg-override: C2 kernel boundary */

void ThreadYield_1d2b70(void)
{
    rg_loop_yield();
}
