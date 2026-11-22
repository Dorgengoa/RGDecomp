/* rg-override: replaces game/src/main/sound/SoundQueueCmd_1b6d60.cpp sha256 0abc1b7a640862be6335860b081fcbfdc8cebcbc0cd4a70499e49154603026a9
 * why: native audio (docs/NATIVE-AUDIO.md, PLAN.md D9): this queue is the game's single
 *      entry into its sound driver (38 commands, D_0044AE10).  Every command runs on the
 *      native engine directly on the caller's thread (rg_audio_game_cmd): no queue, no worker
 *      thread, no SK blocks, no SIF RPC.  (emufinal av, R18) the queue / worker path
 *      (SoundThreadMain_1b6260, SoundCmdWorkerThread_1b6c10, the D_0044AE10 handlers and
 *      their sceSdRemote calls) and RG_AUDIO=hle/compare are gone.  Commands 0x03 / 0x05 /
 *      0x09 carried IOP addresses (sequence / bank / SPU transfer); their native forms are
 *      at the upload sites (SoundBankLoad_1b9f00, SoundBankUploadPart_1ba770), so here they
 *      do nothing (as in native mode before: no engine call, no command-log line). */
#include "types.h"
#include "port/native_audio.h"

extern "C" s32 SoundQueueCmd_1b6d60(s32 arg0, void *arg1, s32 arg2)
{
    s32 a[10];
    s32 i;

    if (arg0 == 0x03 || arg0 == 0x05 || arg0 == 0x09) {
        return 0;
    }
    for (i = 0; i < 10; i++) {
        a[i] = (arg1 != 0 && i * 4 < arg2) ? ((s32 *)arg1)[i] : 0;
    }
    return rg_audio_game_cmd(arg0, a);
}
