/* rg-override: replaces game/src/main/movie/AudioDecSendToIop2Area_1d2ca0.c sha256 d1d678093deb5fcb47ccf531621098fe11a66d29b0bc1b6d5db17a9fbd52bb70
 * why: native audio (emufinal av, R18 / R15): the movie audio ring copy (up to three spans of the
 *      wrapped read buffer into the AudioDec ring) is a direct write into the engine's stream buffer,
 *      not three SIF DMA sends (SifDmaSendSync_1d2c20 left the link).  Same spans, same order. */
/* rgp:protos */
#define RGP_SELF_AudioDecSendToIop2Area_1d2ca0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/native_audio.h"
#pragma opt_common_subs off
#pragma opt_propagation off

/*rgp*/

/* one span into the engine stream buffer (an empty span writes nothing) */
static void AudioDecStreamPut(void *dst, void *src, s32 n)
{
    rg_audio_game_stream_write((unsigned)dst, src, n);
}

s32 AudioDecSendToIop2Area_1d2ca0(s32 arg0, s32 arg1, s32 arg2, s32 arg3, s32 arg4, s32 arg5, s32 arg6, s32 arg7)
{
    s32 temp_19;
    s32 temp_3;
    s32 temp_3_2;
    s32 temp_2;

    temp_3 = arg5 + arg7;
    temp_2 = arg1 + arg3;
    if (temp_2 < temp_3) {
        temp_3_2 = temp_3 - temp_2;
        if (temp_3_2 >= arg7) {
            arg5 -= temp_3_2 - arg7;
            arg7 = 0;
        } else {
            arg7 -= temp_3_2;
        }
    }
    if (arg5 >= arg1) {
        AudioDecStreamPut(arg0, arg4, arg1);
        AudioDecStreamPut(arg2, arg4 + arg1, arg5 - arg1);
        AudioDecStreamPut((arg2 + arg5) - arg1, arg6, arg7);
    } else {
        if (arg7 >= (arg1 - arg5)) {
            AudioDecStreamPut(arg0, arg4, arg5);
            temp_19 = arg1 - arg5;
            AudioDecStreamPut(arg0 + arg5, arg6, temp_19);
            AudioDecStreamPut(arg2, (arg6 + arg1) - arg5, arg7 - temp_19);
        } else {
            AudioDecStreamPut(arg0, arg4, arg5);
            AudioDecStreamPut(arg0 + arg5, arg6, arg7);
        }
    }
    return arg5 + arg7;
}
