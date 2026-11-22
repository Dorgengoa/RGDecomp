/* rg-override: replaces game/src/main/gs/GsDownloadImage_140f20.c sha256 1d3322b2d1e0e1fde8fcd75fa0821a935da695ae59239c3042385b7ff2437a8c
 * why: emufinal lane tex (finisher r2): the read-back is the texture store's nr_tex_read_area (src/native/render/nr_tex.h,
 *   the game's texture I/O; the same sizes, padding and completion events as the retail store-image transfer) instead of
 *   libgraph's store-image VIF packet (sceGsSetDefStoreImage / sceGsExecStoreImage), FlushCache and sceGsSyncPath.
 *   emurt lane tex: by the typed texture reference (include/port/rg_texstore.h, contract E1: nr_texstore_read). */
/* rgp:protos */
#define RGP_SELF_GsDownloadImage_140f20 1
#include "port/game_protos.h"
#line 1
#include "types.h"

/*rgp*/
#include "port/rg_texstore.h"   /* (emurt tex) contract E1 */

typedef struct {
    u8 pad0[0x2];
    s16 unk2;
    s16 unk4;
    s16 unk6;
    u8 pad8[0x30];
    u16 unk38;
    u16 unk3A;
} T140f20_arg1;

s32 GsDownloadImage_140f20(void *arg0, T140f20_arg1 *arg1, void *arg2)
{
    s16 temp_10;
    s32 var_2;

    Vif1DmaHandlerShutdown_15dfb0();
    *(s32 *)((u8 *)arg0 + 0xF1C) = 0;
    temp_10 = arg1->unk2;
    var_2 = temp_10 >> 6;
    if (temp_10 < 0) {
        var_2 = (s32)(temp_10 + 0x3F) >> 6;
    }
    if (var_2 == 0) {
        var_2 = 1;
    }
    {
        nr_texref a = rg_texstore_area((u32)(arg1->unk38 & 0x3FFF), (u32)(s16)var_2,
                                       (u32)(s16)((u64)((u64) arg1->unk3A << 54) >> 58));
        nr_texstore_read(&a, 0, 0, temp_10, arg1->unk4, arg2, 0);
    }
    return arg1->unk6 * (arg1->unk2 * arg1->unk4);
}
