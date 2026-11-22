/* rg-override: replaces game/src/main/pad/PadUpdateVibration_184250.c sha256 ce96d562a5609bb657068270aaeee78ba3c8ee58eea73e20a36ffd32ca9db292
 * why: the motors are the game pad record's (include/port/rg_pad.h, lane emurt dev): "link ready
 *      (6) or identifying (2)" is rg_gamepad_ready; the levels apply inside rg_gamepad_set_motors. */
#include "port/rg_pad.h"
/* rgp:protos */
#define RGP_SELF_PadUpdateVibration_184250 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */
typedef struct {
    u8 pad0[0x2C];
    u8 unk2C;
    u8 unk2D;
    u8 pad2E[0x38 - 0x2E];
    u8 unk38;
    u8 unk39;
    u8 pad3A[0x44 - 0x3A];
    s32 unk44;
    s32 unk48;
    u8 pad4C[0xB4 - 0x4C];
    s32 unkB4;
    s32 unkB8;
    u8 pad_end[0x254 - 0xBC];
    s32 unk254;
    s32 unk258;
} Obj0Arg0;
extern s32 D_0047E03C;
void PadUpdateVibration_184250(Obj0Arg0 *arg0, s32 arg1)
{
    s32 temp_3;
    s32 temp_3_2;
    s32 temp_3_3;
    temp_3 = arg0->unk258 + arg1;
    arg0->unk258 = temp_3;
    if (temp_3 > 0x3e8) {
        arg0->unk258 = 0;
        arg0->unk258 = 0;
        if (arg0->unk254 != 0) {
            arg0->unk44 = 0;
            arg0->unk2C = 0;
        }
        arg0->unk258 = 0;
        if (arg0->unk254 != 0) {
            arg0->unk48 = 0;
            arg0->unk2D = 0;
        }
        PadUpdateVibration_184250(arg0, 0);
        return;
    }
    if (arg0->unk254 == 0) {
        arg0->unk2C = 0;
        arg0->unk2D = 0;
    }
    temp_3_2 = arg0->unk44;
    if (temp_3_2 > 0) {
        arg0->unk44 = temp_3_2 - arg1;
    } else {
        arg0->unk44 = 0;
        arg0->unk2C = 0;
    }
    temp_3_3 = arg0->unk48;
    if (temp_3_3 > 0) {
        arg0->unk48 = temp_3_3 - arg1;
    } else {
        arg0->unk48 = 0;
        arg0->unk2D = 0;
    }
    if ((arg0->unk38 != arg0->unk2C) || (arg0->unk39 != arg0->unk2D)) {
        if (rg_gamepad_ready(rg_gamepad_port(arg0->unkB4))) {
            rg_sync_wait(D_0047E03C);
            rg_gamepad_set_motors(arg0->unkB4, (u8 *) arg0 + 0x2C);
            rg_sync_signal(D_0047E03C);
            arg0->unk38 = arg0->unk2C;
            arg0->unk39 = arg0->unk2D;
        }
    }
}
