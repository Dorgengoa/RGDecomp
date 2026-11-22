/* rg-override: replaces game/src/main/file/FileReqThreadResume_182670.c sha256 be2b93f5fec1357b7cf582f7d6ce39fcd19c756f38ebda9126bcf8ab12743f3f
 * why: C2 kernel boundary (emufinal lane kern): semaphore / VBlank / delay sites are rg_sync_* / rg_loop_* calls (tools/native/rg_sync_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_FileReqThreadResume_182670 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */

/* Clear the flag, then release the semaphore if nothing else holds it.
   PollSema returns negative when the count is already zero, and only then is
   the Signal needed -- so a failed poll is the normal path, not an error.
   The flag store sits in the jal's delay slot, i.e. before the call. */

extern s32 D_0047E020;    /* the semaphore id */
extern s32 D_00481204;


void FileReqThreadResume_182670(void)
{
    D_00481204 = 0;
    if (rg_sync_poll(D_0047E020) < 0) {
        rg_sync_signal(D_0047E020);
    }
}
