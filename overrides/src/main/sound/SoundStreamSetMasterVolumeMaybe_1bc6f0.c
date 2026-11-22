/* rg-override: replaces game/src/main/sound/SoundStreamSetMasterVolumeMaybe_1bc6f0.c sha256 0924aefeba53dd2470879559abd6b2076d3533812ac9ad100ebd1d634e45643c
 * why: native audio (emufinal av, R18): the PCM master volume is a direct engine call, not the
 *      pcm_mixer RPC (SoundRpcCall_1bc5e0 0x200); the same packed (L << 16) | R word. */
/* rgp:protos */
#define RGP_SELF_SoundStreamSetMasterVolumeMaybe_1bc6f0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/native_audio.h"

/*rgp*/

void SoundStreamSetMasterVolumeMaybe_1bc6f0(f32 v)
{
    u32 n;

    n = (u32)((f32)32767 * v);
    rg_audio_pcm_volume((n & 0xFFFF) | (n << 16));
}
