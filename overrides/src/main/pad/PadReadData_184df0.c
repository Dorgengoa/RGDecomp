/* rg-override: replaces game/src/main/pad/PadReadData_184df0.c sha256 9f7e0a04698f7afe05c588722fe07936ae289e5dcc38cfe28471eef5adbef5c3
 * why: retail scePadRead copies the length padman reports, 0x20 bytes in mode 0x73
 *      (docs/VALIDATION.md section 4), into this function's u8 sp30[0x18]. On the EE
 *      the 8-byte overrun lands in unused frame padding (sp+0x48..0x4F of a 0x50-byte
 *      frame); on the host it is stack corruption. Since lane emurt dev the read is the game
 *      pad record's field sample (include/port/rg_pad.h): the same record fields and return
 *      value, no controller frame at all (docs/PADMC.md). */
/* rgp:protos */
#define RGP_SELF_PadReadData_184df0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
/* The slot argument is always 0 in this game (PadOpenPorts opens slot 0 of ports 0 and 1). */
#include "port/rg_pad.h"
s32 PadReadData_184df0(void *arg0, s32 arg1, s32 arg2) {
    rg_gamepad_input in;
    s32 kind;
    (void)arg2;
    kind = rg_gamepad_read(arg1, &in);
    if (kind == 0) {
        return 0;
    }
    *(s32 *)((u8 *)arg0 + 0) = in.buttons;
    if (in.analog) {
        *(s32 *)((u8 *)arg0 + 0x10) = in.rx;
        *(s32 *)((u8 *)arg0 + 0xC) = in.ry;
        *(s32 *)((u8 *)arg0 + 8) = in.lx;
        *(s32 *)((u8 *)arg0 + 4) = in.ly;
    } else {
        *(s32 *)((u8 *)arg0 + 0x10) = 0x80;
        *(s32 *)((u8 *)arg0 + 0xC) = 0x80;
        *(s32 *)((u8 *)arg0 + 8) = 0x80;
        *(s32 *)((u8 *)arg0 + 4) = 0x80;
    }
    return kind;
}
