/* rg-override: replaces game/src/main/sys/GameReqPushWarp_285ea0.c sha256 10188ec4bd6d61520bb8c4c9ead597bd714f488f79915101bdcd5542dc7d26fd
 * why: Dorgenark Insectron (lane dorginsect): during a crew match the INSECT battle's warps to the stadium's jump points (500 at the start, 501 / 503 at the end) are dropped, so the field under the battle stays the ship and the party is back where it stood (src/game/rg_dorgins.c) */
/* rgp:protos */
#define RGP_SELF_GameReqPushWarp_285ea0 1
#include "port/game_protos.h"
#line 1
#include "types.h"

/* Tail-call adapter: marshal and forward.  The callee arity is the
   w1_arity read-before-write scan; a register overwritten without
   being read may hide an ignored parameter the bytes cannot see. */

/*rgp*/

int rg_dorgins_drop_warp(int point);

s32 GameReqPushWarp_285ea0(s32 a4, s32 a5, s32 a6, s32 a7)
{
    if (rg_dorgins_drop_warp(a5)) {
        return 0;
    }
    return GameReqQueuePushWarp_1f5af0(a6, a5, a7, a4);
}
