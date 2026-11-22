/* rg-override: replaces game/src/main/sound/SoundIopInit_1b7160.c sha256 05633473a122eca9ef1659b3e583c7556d989ac2fa36ec63d19d1184308de457
 * why: native audio (docs/NATIVE-AUDIO.md, PLAN.md D9): the sound driver init also
 *      starts the native engine (rg_audio_game_init: bus volumes, reverb, effects as the
 *      driver init set them).  (emufinal av, R18) the IOP-side init (sdremote init, master
 *      volumes, SK settings: SdRemoteInitMasterVolume_165608, SoundIopSendCmdG0S2_1656b8)
 *      that ran only for RG_AUDIO=hle/compare is gone. */
/* rgp:protos */
#define RGP_SELF_SoundIopInit_1b7160 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/native_audio.h"

/*rgp*/
/*rgp*/
/*rgp*/

extern u8 D_0049D540[];

void SoundIopInit_1b7160(void)
{
    s32 i;

    SoundInitStub_165600();

    for (i = 0; i < 0x27; i++) {
        D_0049D540[i] = 0;
    }
    rg_audio_game_init();
}
