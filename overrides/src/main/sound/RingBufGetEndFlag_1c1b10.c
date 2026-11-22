/* rg-override: replaces game/src/main/sound/RingBufGetEndFlag_1c1b10.c sha256 21721127a389dd296ef37d1778efc97fe334200362b608319d37413acbca2846
 * why: C2 kernel boundary (emufinal av): semaphores / delays as rg_sync / rg_loop calls */
/* rgp:protos */
#define RGP_SELF_RingBufGetEndFlag_1c1b10 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */
#pragma opt_common_subs off
typedef struct Obj001c1b10 {
    u8 pad0[0xC];
    s32 unkC;
    u8 pad10[0x1A - 0x10];
    u8 unk1A;
} Obj001c1b10;


u8 RingBufGetEndFlag_1c1b10(Obj001c1b10 *self)
{
    s32 * volatile sp2C;
    s32 *p;
    s32 *q;
    u8 result;

    p = &self->unkC;
    sp2C = p;
    if (self->unkC > 0) {
        rg_sync_wait(*p);
    }
    q = sp2C;
    result = *(volatile u8 *)&self->unk1A;
    if (*(volatile s32 *)q > 0) {
        rg_sync_signal(*q);
    }
    return result;
}
