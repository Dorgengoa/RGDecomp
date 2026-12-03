/* rg-override: replaces game/src/main/menu/HelpBoardFillList_34dc90.c sha256 b6f95797ebef8039d7e984b8d2ab541597eae0532fcab199bbdca955d31a4f92
 * why: cheats (docs/SETTINGS.md "Cheats"): System > Settings, R1 opens the cheat list, drawn by the game's own Help list (src/game/rg_cheats_game.c); cheats off = the generated body */
/* rgp:protos */
#define RGP_SELF_HelpBoardFillList_34dc90 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include <stdint.h>
#pragma opt_propagation off
#pragma opt_common_subs off

typedef struct {
    u8 pad0[0x10];
    s32 unk10;
} Ctx0034DC90;

/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
extern s32 D_00482360;
extern s32 D_004823D8;
extern s32 D_00482E98;
extern u8 *D_00482E9C;

/* (cheats) src/game/rg_cheats_game.c: in cheat mode the rows are the cheat list's (label in the
 * row text 0x214, value in the row's second text 0x216, no "New" marker) */
int rg_cheatui_on(void);
int rg_cheatui_count(void);
const char *rg_cheatui_label(int slot, int top);
const char *rg_cheatui_value(int slot);
void rg_cheatui_place_values(void);

static s32 CheatFillList(s32 top)
{
    s32 i;
    const char *l;
    for (i = 0; i < 10; i++) {
        l = rg_cheatui_label(i, top);
        UiSetTextString_28f510(D_00482360, 0x214, (s32)(uintptr_t)l, i + 1);
        UiSetTextString_28f510(D_00482360, 0x216, l ? (s32)(uintptr_t)rg_cheatui_value(i) : 0, i);
        UiSetSpriteSizeUvSize_28f670(D_00482360, 0x218, 0, 0, 0, 0, i);
    }
    rg_cheatui_place_values();
    return rg_cheatui_count();
}

s32 HelpBoardFillList_34dc90(s32 arg0) {
    Ctx0034DC90 *ctx;
    s32 i;
    s32 row;
    s32 cnt;
    s32 off;
    s32 w;
    s32 h;

    if (rg_cheatui_on()) {
        return CheatFillList(arg0);
    }
    ctx = ((Ctx0034DC90 *)GetGameData_1fede0());
    i = 0;
    do {
        UiSetTextString_28f510(D_00482360, 0x216, 0, i);
        UiSetTextString_28f510(D_00482360, 0x214, 0, i + 1);
        UiSetSpriteSizeUvSize_28f670(D_00482360, 0x218, 0, 0, 0, 0, i);
        i += 1;
    } while (i < 9);
    row = 0;
    cnt = 0;
    for (i = 0; i < D_00482E98; i++) {
        if (StateFlagTest_3ccd70(ctx->unk10, *(s16 *)(D_00482E9C + i * 0x7A + 6)) == 0) {
            continue;
        }
        cnt++;
        if (arg0 <= 0) {
            if (row >= 10) {
                continue;
            }
            UiSetTextString_28f510(D_00482360, 0x216, MsgTableLookup_28aa30(D_004823D8, 0x1FA4), row);
            off = i * 0x7A;
            UiSetTextString_28f510(D_00482360, 0x214, (s32)(D_00482E9C + off + 0xA), row + 1);
            if (StateFlagTest_3ccd70(ctx->unk10, *(s16 *)(D_00482E9C + off + 8)) == 0) {
                w = 0x1C;
                h = 0xE;
                UiSetSpriteSizeUvSize_28f670(D_00482360, 0x218, w, h, w, h, row);
            }
            row++;
        }
        arg0--;
    }
    return cnt;
}
