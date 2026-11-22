/* rg-override: replaces game/src/main/sound/SoundSysInit_1b6f70.c sha256 b0b4f323a85c30ccc2c89953becd0cd876301d83f0c506a3b7d6b70b854a8a9e
 * why: native audio (emufinal av, R18; docs/NATIVE-AUDIO.md): the sound command queue runs every
 *      command on the caller (SoundQueueCmd_1b6d60 override), so the queue thread
 *      (SoundThreadStart_1b6160 / SoundThreadMain_1b6260), the command worker thread
 *      (SoundCmdWorkerThread_1b6c10) and their three semaphores are not created any more; the
 *      argument checks, the once flag and the per-command flags stay. */
/* rgp:protos */
#define RGP_SELF_SoundSysInit_1b6f70 1
#include "port/game_protos.h"
#line 1
#include "types.h"

typedef struct {
    s32 priority;
    void *stack;
    u32 stack_size;
    u8 flag;
} Params;

extern s32 D_00481428;
extern u8 D_0049D540[];
extern u8 D_0049D552[];
extern u8 D_0049D55B[];
extern u8 D_0049D55C[];
extern u8 D_0049D55D[];
extern u8 D_0049D55E[];
extern u8 D_0049D55F[];
extern u8 D_0049D560[];

s32 SoundSysInit_1b6f70(Params *arg)
{
    s32 i;

    if (D_00481428 != 0) {
        return 0;
    }
    if (arg->stack == 0) {
        return 0;
    }
    if (arg->stack_size < 0x2000) {
        return 0;
    }
    for (i = 0; i < 0x27; i++) {
        D_0049D540[i] = 0;
    }
    if (arg->flag != 0) {
        D_0049D552[0] = 1;
        D_0049D55B[0] = 1;
        D_0049D55C[0] = 1;
        D_0049D560[0] = 1;
        D_0049D55D[0] = 1;
        D_0049D55E[0] = 1;
        D_0049D55F[0] = 1;
    }
    D_00481428 = 1;
    return 1;
}
