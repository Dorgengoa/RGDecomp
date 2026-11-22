/* rg-override: replaces game/src/main/file/SoundEnvPresetApplyWaitLoad_2f48c0.c sha256 5f02c992b7e775e310689e45f16420f17c94466b69e44ab10d7bc19b0ff8b49f
 * why: C2 kernel boundary (emufinal lane kern): semaphore / VBlank / delay sites are rg_sync_* / rg_loop_* calls (tools/native/rg_sync_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_SoundEnvPresetApplyWaitLoad_2f48c0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_loop.h" /* rg-override: C2 kernel boundary */

/* MAIN SoundEnvPresetApplyWaitLoad_2f48c0 -- spin until LoaderCountQueued_1cd620 stops returning a
   positive count, sleeping 10 between polls.  The `blezl` exit with
   `ld $31` in the delay slot is the `break`. */

/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/

void SoundEnvPresetApplyWaitLoad_2f48c0(void)
{
    void *o;

    o = GetLoaderMgr_1f59d0();
    TaskUpdateSoundSet_206ff0();
    for (;;) {
        LoaderTickGlobal_2f74c0();
        TaskLoadSound_207a80();
        if (LoaderCountQueued_1cd620(o) <= 0) {
            break;
        }
        rg_loop_wait_us(10);
    }
}
