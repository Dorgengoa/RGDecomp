/* rg-override: replaces game/src/main/pad/PadIsAnalogMode_184960.c sha256 018a359c8a5d93618b7f42be5f4c06992427c25a7bbbef99e40f71a403f1c593
 * why: the pad state is the game pad record (include/port/rg_pad.h, lane emurt dev): "link ready
 *      (6) or identifying (2)" is rg_gamepad_ready, the kind read is rg_gamepad_kind_of. */
#include "port/rg_pad.h"
/* rgp:protos */
#define RGP_SELF_PadIsAnalogMode_184960 1
#include "port/game_protos.h"
#line 1
#include "types.h"
struct Obj0 { u8 pad000[0xB4]; s32 mB4; s32 mB8; };
u8 PadIsAnalogMode_184960(struct Obj0 *p0)
{
    const rg_gamepad *g;
    g = rg_gamepad_port(p0->mB4);
    if (!rg_gamepad_ready(g)) {
        return (u8)0;
    }
    return (rg_gamepad_kind_of(g) == RG_GP_KIND_ANALOG);
}
