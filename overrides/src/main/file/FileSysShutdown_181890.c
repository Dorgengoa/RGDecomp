/* rg-override: replaces game/src/main/file/FileSysShutdown_181890.c sha256 0332fc48ad0d731611d0138b526af0a3ac82932dd86b7fca6f479f23aff9801a
 * why: C2 kernel boundary (emufinal lane kern): semaphore / VBlank / delay sites are rg_sync_* / rg_loop_* calls (tools/native/rg_sync_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_FileSysShutdown_181890 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */

extern s32 D_0047E028;
extern s32 D_0047E02C;
extern s32 D_0048120C;


s32 FileSysShutdown_181890(void)
{
    if (D_0047E028 >= 0) {
        rg_sync_delete(D_0047E028);
    }
    if (D_0047E02C >= 0) {
        rg_sync_delete(D_0047E02C);
    }
    D_0048120C = 0;
    return 1;
}
