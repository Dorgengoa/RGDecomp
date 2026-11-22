/* rg-override: replaces game/src/main/sound/SoundBankPartRelease_1ba620.c sha256 59c6da56a4420804a929a04222bff84203fd243c90f7d5ad5a7b59bbc3857521
 * why: native audio (emufinal av r3, R18 / R15): the bank part keeps no IOP heap address (the
 *      native SoundBankLoad_1b9f00 / SoundBankUploadPart_1ba770 store 0 in unk4 and unk28[i]; the
 *      engine holds the bank memory), so the two IopHeapFreeLocked_1c2290 frees, which never ran
 *      natively, are gone.  The engine releases (SoundSendCmd 0x17 / 0x15) and the game's own SPU
 *      block-heap bookkeeping (BlockHeapFree_1c2370) stay, in the retail order. */
/* rgp:protos */
#define RGP_SELF_SoundBankPartRelease_1ba620 1
#include "port/game_protos.h"
#line 1
#pragma opt_dead_assignments off
#include "types.h"

extern u8 D_0049EB10[][0x1E0];

typedef struct {
    u8 pad0[0x4];
    s32 unk4;   /* was the IOP heap address of the part: always 0 natively */
    s32 unk8;
    u8 padC[0x4];
    s32 unk10;
    u8 pad14[0xc];
    s32 unk20;
    u8 pad24[0x4];
    s32 *unk28; /* was the IOP heap address per sequence: always 0 natively */
    s32 *unk2C;
} T1ba620_arg1;

void SoundBankPartRelease_1ba620(s32 arg0, T1ba620_arg1 *arg1, s32 arg2)
{
    s32 i;
    s32 *p;

    if (arg0 < 0 || arg0 > 0x10) {
        p = NULL;
    } else {
        p = (s32 *)D_0049EB10[arg0];
    }
    if (p != NULL) {
        if (arg1->unk10 >= 0) {
            SoundSendCmd_1b6cc0(0x17, 1, arg1->unk10);
            arg1->unk10 = -1;
        }
        if (arg2 == 0 && arg1->unk28 != 0 && arg1->unk20 > 0) {
            for (i = 0; i < arg1->unk20; i++) {
                if (arg1->unk2C[i] >= 0) {
                    SoundSendCmd_1b6cc0(0x15, 1, arg1->unk2C[i]);
                }
            }
        }
        if (arg1->unk8 != 0) {
            if (*p != 0) {
                BlockHeapFree_1c2370(*p, arg1->unk8);
            }
            arg1->unk8 = 0;
        }
    }
}
