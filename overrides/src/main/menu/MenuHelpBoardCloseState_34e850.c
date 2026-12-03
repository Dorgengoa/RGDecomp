/* rg-override: replaces game/src/main/menu/MenuHelpBoardCloseState_34e850.c sha256 6f8c0163fb5eb5b1b4aae1feee272ad1eba414e33aa0f25fad8cc379085fb0c4
 * why: cheats (docs/SETTINGS.md "Cheats"): System > Settings, R1 opens the cheat list, drawn by the game's own Help list (src/game/rg_cheats_game.c); cheats off = the generated body */
/* rgp:protos */
#define RGP_SELF_MenuHelpBoardCloseState_34e850 1
#include "port/game_protos.h"
#line 1
/* MATCH (s41m). Stale pre-match note follows -- PARK (round 1): length 0x1E0 vs retail 0x1DC, close. */
#include "types.h"

/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
extern f32 D_0047D4B0;
extern f32 D_0047D5E4;
extern u8 D_0047F6E8;
extern s32 D_0048235C;
extern s32 D_00482360;
extern s32 D_00482EAC;
extern u8 D_00482EB8;

int rg_cheatui_on(void);       /* (cheats) src/game/rg_cheats_game.c */
void rg_cheatui_end(void);
int rg_cheatui_from_row(void);
void rg_cheatui_row_done(void);
extern s16 D_004823A0;

extern s32 D_00482370, D_00482374, D_00482378, D_0048237C;
extern u8 D_004DB1B0[];
static void CheatHidePanels(void)   /* as MenuOptionsCloseState_34fc20's (cheats) */
{
    MenuItemHideWidgets_2a5a60(D_00482374);
    MenuHideAllPanels_29fc40(D_00482370);
    MenuCharaAbilityHideAllPanels_341160(D_00482378);
    MenuTacticsHideAllPanels_357360(D_0048237C);
    UiSetWidgetVisible_290010(D_004DB1B0, 0x1AD, 0, -1);
    UiSetWidgetVisible_290010(D_004DB1B0, 0x1B3, 0, -1);
}

s32 MenuHelpBoardCloseState_34e850(s32 pad0, s32 arg1)
{
    s32 sp2C;
    s32 sp28;
    s32 temp_16;
    u8 var_2;

    if (arg1 != 0) {
        if (D_00482EB8 != 0) {
            MenuResLoad_299400();
        } else {
            var_2 = 1;
            D_0047F6E8 = var_2;
        }
    } else if (D_0047F6E8 == 0) {
        var_2 = MenuResLoadPoll_2992f0() != 0;
        D_0047F6E8 = var_2;
    }
    MenuOptionsHelpCloseSlideStep_34fd00();
    if (D_00482EAC == 3) {
        UiMoveWidget_290e00(D_00482360, 1, -0x40, -0x40, 3, D_0047D5E4, 0.0f);
        UiMoveWidgetUniform_290f50(D_00482360, 0x20F, 0x200, 0x4B, D_0047D4B0, 0);
        UiFadeWidgetAlpha_290690(D_00482360, 0x20F, 0.0f, -0.0625f, -1.0f);
        D_00482EAC = 4;
    } else if (D_00482EAC == 4) {
        UiGetWidgetPos_2910a0(D_00482360, 1, &sp2C, &sp28);
        if ((sp2C == -0x40) && (sp28 == -0x40) && (D_0047F6E8 != 0)) {
            temp_16 = ((s32)UiGetWidgetSprite_28fe10(D_00482360, 0x212, 0));
            UiSetSpriteSizeUvSize_28f670(D_00482360, 0x212, 0x40, 0x40, 0x40, 0x40, 0);
            if (temp_16 != 0) {
                UiLayoutPanelFrame_28d580(temp_16, 0, 0, 0x186, 0x12C, 0);
            }
            UiSetWidgetVisible_290010(D_00482360, 0x20F, 0, -1);
            UiSetWidgetsVisibleById_291110(D_00482360, 0x217, 0, 1);
            UiSetWidgetsVisibleById_291110(D_00482360, 0x21C, 0, 1);
            UiSetWidgetsVisibleById_291110(D_00482360, 0x21D, 0, 1);
            if (rg_cheatui_on() && rg_cheatui_from_row()) {   /* (cheats) from the 9th row: back to the top menu */
                rg_cheatui_end();
                rg_cheatui_row_done();
                D_004823A0 = 0;
                StateMachineSetState_28ede0(D_0048235C, 2, 0);
            } else if (rg_cheatui_on()) {   /* (cheats) back to System > Settings */
                rg_cheatui_end();
                D_004823A0 = 1;   /* the top menu opens Settings (0x7F), as the sub-select does */
                CheatHidePanels();
                StateMachineSetState_28ede0(D_0048235C, 2, 0);
            } else {
            StateMachineSetState_28ede0(D_0048235C, 2, 0);
            }
        }
    }
    return 1;
}
