/* rg-override: replaces game/src/main/file/FileIoUnlock_11b330.c sha256 1be44e064f1757ce129f9167ffe68bb67938d4080be767e83c00f4fe0bcb23fc
 * why: C2 kernel boundary (emufinal lane kern): semaphore / VBlank / delay sites are rg_sync_* / rg_loop_* calls (tools/native/rg_sync_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_FileIoUnlock_11b330 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */


/* Decoded by the pass-11 symbolic executor (build/w1_gen11.py):
   stores in listing order, return value read off $v0 at the jr,
   field types by ACCESS WIDTH.  The BUILD arbitrates -- this unit
   is here because its bytes are retail's bytes. */

extern s32 D_004462A4;

void FileIoUnlock_11b330(void)
{
    s32 t0;

    t0 = D_004462A4;
    rg_sync_signal(t0);
}
