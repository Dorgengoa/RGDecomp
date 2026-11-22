/* rg-override: replaces game/src/main/file/FileReqThreadShutdown_182a50.c sha256 38e960fd19fd68e9ed762a112b1e6705a52b7ecc5223253ed93a7df88fbbeb60
 * why: C2 kernel boundary (emufinal lane kern): semaphore / VBlank / delay sites are rg_sync_* / rg_loop_* calls (tools/native/rg_sync_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_FileReqThreadShutdown_182a50 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */
#include "port/rg_loop.h" /* rg-override: C2 kernel boundary */

/* MEASURED: the spin guard's sltu/xori/bnez is a MATERIALISED boolean.
   Six condition spellings (!(x>0), (x>0)==0, !(x!=0), x<=0, !(u32)(x!=0),
   x<1) are ONE object with a plain beqz; the (s32) cast on the ! and the
   explicit != 0 is what keeps the value. */

extern s32 D_004811F4;
extern s32 D_0047E01C;
extern s32 D_0047E020;
extern s32 D_0047E024;
extern s32 D_00481204;
extern s32 D_004811F8;
extern u32 D_004811FC;


void FileReqThreadShutdown_182a50(void)
{
    if (D_004811F4 != 0) {
        D_00481204 = 1;
        D_004811F8 = 0;
        if (rg_sync_poll(D_0047E020) < 0) {
            rg_sync_signal(D_0047E020);
        }
        rg_sync_wait(D_0047E024);
        while ((s32)!(D_004811FC > 0) != 0) {
            rg_loop_wait_us(10);
        }
        rg_task_delete(D_0047E01C); /* rg-override: C2 (Terminate + Delete) */
        rg_sync_delete(D_0047E020);
        rg_sync_delete(D_0047E024);
        D_0047E020 = -1;
        D_0047E01C = -1;
    }
}
