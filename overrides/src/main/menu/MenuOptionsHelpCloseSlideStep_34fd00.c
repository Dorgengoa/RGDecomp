/* rg-override: replaces game/src/main/menu/MenuOptionsHelpCloseSlideStep_34fd00.c sha256 55c826d9fa7573485547173cdc32a0b047e31ca7df50ae0d2f825adab98e1627
 * why: cheats (docs/SETTINGS.md "Cheats"): the 9th main-menu row "Cheats" while cheats.enabled is on (src/game/rg_cheats_game.c rg_menu9_*); off = 8 rows, the generated body */
/* rgp:protos */
#define RGP_SELF_MenuOptionsHelpCloseSlideStep_34fd00 1
#include "port/game_protos.h"
#line 1
#include "types.h"

/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
extern f32 D_0047D644;
extern f32 D_0047D648;
extern s32 D_00482360;
extern s32 D_00482EAC;

int rg_cheatui_from_row(void);   /* (cheats) the cheat list opened from the 9th row: its own bar is the tab */
s32 MenuOptionsHelpCloseSlideStep_34fd00(void)
{
    s32 cr = rg_cheatui_from_row();
    s32 bar = cr ? 0x3F0 : 0x1D;
    s32 frm = cr ? 0x3F1 : 0x14;
    s32 sp1C;
    s32 sp18;
    s32 sp14;
    s32 sp10;
    u8 *p;
    s16 *q;

    switch (D_00482EAC) {
    case 0:
        UiPlaceRowWidgetPairMaybe_28cf40(1, 7, bar, frm, D_00482360);
        UiGetWidgetPos_2910a0(D_00482360, bar, &sp1C, &sp18);
        if (sp1C < 0x1F) {
            D_00482EAC = 1;
            UiFadeWidgetAlpha_290690(D_00482360, 0x41, 0.0f, D_0047D644, -1.0f);
        }
        break;
    case 1:
        UiGetWidgetAlpha_290770(D_00482360, 0x41);
        UiFadeWidgetAlpha_290690(D_00482360, cr ? 0x3F3 : 0x40, 1.0f, D_0047D648, -1.0f);   /* (cheats) the row's disc */
        p = ((u8 *)UiFindWidget_290460(D_00482360, cr ? 0x3F3 : 0x40));
        (*(s16 **)(p + 0x20))[4] = 0xE0;
        D_00482EAC = 3;
        break;
    }
    UiGetWidgetPos_2910a0(D_00482360, bar, &sp14, &sp10);
    if (sp14 == -0x12 && sp10 == 0xC) {
        UiPlaceRowWidgetPairMaybe_28cf40(0, cr ? 8 : 7, bar, frm, D_00482360);
        p = ((u8 *)UiFindWidget_290460(D_00482360, 0x25));
        if (p == NULL) {
            return 0;
        }
        q = *(s16 **)(p + 0x20);
        if (q == NULL) {
            return 0;
        }
        q[0] = 0;
        q[4] = 0x56;
        q[5] = 0x68;
        q[6] = 0x56;
        q[2] = 0x56;
    }
    return 0;
}
