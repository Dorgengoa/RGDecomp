/* rg-override: replaces game/src/main/sound/SoundStreamLockDtor_1bfab0.c sha256 2cd3efcb1b5faace0ea552e72864dbf5ccfd23143046a36d7243c495fa4ae47b
 * why: C2 kernel boundary (emufinal av): semaphores / delays as rg_sync / rg_loop calls */
/* rgp:protos */
#define RGP_SELF_SoundStreamLockDtor_1bfab0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */

/*rgp*/

struct Sub_FUN_001bfab0 {
    u8 pad000[0x7C];
    s32 m7C;
    u8 m80;
};

struct Obj_FUN_001bfab0 {
    struct Sub_FUN_001bfab0 *m00;
};

void *SoundStreamLockDtor_1bfab0(struct Obj_FUN_001bfab0 *o, s16 flag)
{
    struct Sub_FUN_001bfab0 *s;

    if (o != 0) {
        s = o->m00;
        if (s != 0) {
            if (s->m80 != 0) {
                if (s->m7C > 0) {
                    rg_sync_signal(*(volatile s32 *)&s->m7C);
                }
            }
            s->m80 = 0;
        }
        if (flag > 0) {
            OperatorDelete_100840(o);
        }
    }
    return o;
}
