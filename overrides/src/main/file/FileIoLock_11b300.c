/* rg-override: replaces game/src/main/file/FileIoLock_11b300.c sha256 c75bbdf91b2998594baca40384398cf78b3b17547cc1ff71934b087f559624d6
 * why: C2 kernel boundary (emufinal lane kern): semaphore / VBlank / delay sites are rg_sync_* / rg_loop_* calls (tools/native/rg_sync_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_FileIoLock_11b300 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */

extern void FioSemaCreate_11b2a8(void);

/* Decoded by the pass-11 symbolic executor (build/w1_gen11.py):
   stores in listing order, return value read off $v0 at the jr,
   field types by ACCESS WIDTH.  The BUILD arbitrates -- this unit
   is here because its bytes are retail's bytes. */

extern s32 D_004462A4;

s32 FileIoLock_11b300(void)
{
    s32 t0;

    FioSemaCreate_11b2a8();
    t0 = D_004462A4;
    rg_sync_wait(t0);
    return 0;
}
