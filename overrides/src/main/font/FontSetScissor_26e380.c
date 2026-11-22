/* rg-override: replaces game/src/main/font/FontSetScissor_26e380.c sha256 5cb89be65339117305aaf0ff32c62876768fbe5098bfe784bbeb4ded60d2bde7
 * why: emufinal lane api2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_FontSetScissor_26e380 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

typedef struct {
    u8 pad0[0x24];
    s32 unk24;
    s32 unk28;
    s32 unk2C;
    s32 unk30;
} Obj0026E380;

/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/

void FontSetScissor_26e380(Obj0026E380 *arg0, s32 arg1) {
    s32 temp_7;

    if (arg1 != 0 && ((short)TextStyleHasClipRect_26f5f0((void *)arg0)) != 0) {
        rg2d_prims(arg1, RG2D_SPRITE);
        temp_7 = arg0->unk24;
        rg2d_scissor(arg1, temp_7, arg0->unk2C, arg0->unk28, arg0->unk30);
        rg2d_flush(arg1);
    }
}
