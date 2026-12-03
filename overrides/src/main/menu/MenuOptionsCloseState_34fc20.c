/* rg-override: replaces game/src/main/menu/MenuOptionsCloseState_34fc20.c sha256 a2a02c1a4f6eea3316d7513be58d02ea80deac4911b9404c541f8b1d876beacf
 * why: cheats (docs/SETTINGS.md "Cheats"): System > Settings, R1 opens the cheat list, drawn by the game's own Help list (src/game/rg_cheats_game.c); cheats off = the generated body */
/* rgp:protos */
#define RGP_SELF_MenuOptionsCloseState_34fc20 1
#include "port/game_protos.h"
#line 1
#include "types.h"

/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
extern f32 D_0047D4B0;
extern f32 D_0047D5E4;
extern s32 D_0048235C;
extern s32 D_00482360;
extern s32 D_00482EAC;

int rg_cheatui_pending(void);   /* src/game/rg_cheats_game.c */
extern s16 D_004823A0;   /* the System sub-select's choice + 1 (MenuTopSelectState_2953b0) */
/* (cheats) what MenuTopSelectState_2953b0's entry hides; the System sub-select path skips that
 * entry, so going Settings -> cheat list hides Settings' panels here */
extern s32 D_00482370, D_00482374, D_00482378, D_0048237C;
extern u8 D_004DB1B0[];
static void CheatHidePanels(void)
{
    MenuItemHideWidgets_2a5a60(D_00482374);
    MenuHideAllPanels_29fc40(D_00482370);
    MenuCharaAbilityHideAllPanels_341160(D_00482378);
    MenuTacticsHideAllPanels_357360(D_0048237C);
    UiSetWidgetVisible_290010(D_004DB1B0, 0x1AD, 0, -1);
    UiSetWidgetVisible_290010(D_004DB1B0, 0x1B3, 0, -1);
}

s32 MenuOptionsCloseState_34fc20(void)
{
    s32 sp1C;
    s32 sp18;

    MenuOptionsHelpCloseSlideStep_34fd00();
    if (D_00482EAC == 3) {
        UiMoveWidget_290e00(D_00482360, 1, -0x40, -0x40, 3, D_0047D5E4, 0.0f);
        UiMoveWidgetUniform_290f50(D_00482360, 0x1B3, 0x200, 0x3C, D_0047D4B0, 0);
        UiFadeWidgetAlpha_290690(D_00482360, 0x1B3, 0, -0.0625f, -1.0f);
        D_00482EAC = 4;
    } else if (D_00482EAC == 4) {
        UiGetWidgetPos_2910a0(D_00482360, 1, &sp1C, &sp18);
        if ((sp1C == -0x40) && (sp18 == -0x40)) {
            if (rg_cheatui_pending()) {
                D_004823A0 = 2;
                CheatHidePanels();   /* (cheats) as the System sub-select's "Help": the top menu opens the list (0x82) */
            }
            StateMachineSetState_28ede0(D_0048235C, 2, 0);
        }

    }
    return 1;
}
