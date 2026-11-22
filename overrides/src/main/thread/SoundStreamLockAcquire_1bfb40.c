/* rg-override: replaces game/src/main/thread/SoundStreamLockAcquire_1bfb40.c sha256 018ec99ad7d5a4757ad730fc84c88f4da87f018e2ddef83c30849851a3b73902
 * why: C2 kernel boundary (emufinal av): semaphores / delays as rg_sync / rg_loop calls */
/* rgp:protos */
#define RGP_SELF_SoundStreamLockAcquire_1bfb40 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */

struct S1BFB40 { u8 pad000[0x7C]; s32 f7C; u8 f80; };
struct T1BFB40 { struct S1BFB40 *f00; };


struct S1BFB40 *SoundStreamLockAcquire_1bfb40(struct T1BFB40 *p)
{
    struct S1BFB40 *q;

    q = p->f00;
    if (q != 0) {
        if (q->f80 == 0) {
            if (*(volatile s32 *)&q->f7C > 0) {
                rg_sync_wait(q->f7C);
            }
        }
        q->f80 = 1;
    }
    return p->f00;
}
