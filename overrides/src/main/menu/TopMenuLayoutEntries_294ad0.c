/* rg-override: replaces game/src/main/menu/TopMenuLayoutEntries_294ad0.c sha256 cd68d3f8361e245057e57d9b6e7f981e59dc9135bd23a38b1dc81ad6f1ef7e16
 * why: cheats (docs/SETTINGS.md "Cheats"): the 9th main-menu row "Cheats" while cheats.enabled is on (src/game/rg_cheats_game.c rg_menu9_*); off = 8 rows, the generated body */
/* rgp:protos */
#define RGP_SELF_TopMenuLayoutEntries_294ad0 1
#include "port/game_protos.h"
#line 1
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
extern u8 D_00461198[16];
extern u8 D_004611A8[16];
extern f32 D_0047D488;
extern u8 D_004DB1B0[0x100];

int rg_menu9_rows(void);   /* (cheats) 8, or 9 with the Cheats row (src/game/rg_cheats_game.c) */
int rg_menu9_bar(int i);
int rg_menu9_frame(int i);
int rg_menu9_word(int i);
int rg_menu9_icon(int i);
int rg_menu9_art(int i);
s32 TopMenuLayoutEntries_294ad0(u8 *arg0) {
    f32 x;
    f32 y;
    s32 i;
    u16 id;
    s32 t;
    s32 k;

    for (i = 0; i < rg_menu9_rows(); i++) {
        t = (u16)rg_menu9_bar(i);
        if (*(s16 *)(arg0 + 0x12) == i) {
            id = t;
            x = 43.0f;
            UiSetSpriteSizeUvSize_28f670(D_004DB1B0, id, 0, 0, 0, 0, 0);
            y = (rg_menu9_art(i) / 2) * 64;
            UiSetWidgetParent_2911a0(D_004DB1B0, 0x15, id);
            UiSetWidgetsVisibleById_291110(D_004DB1B0, 0x15, 1, 1);
        } else {
            id = t;
            UiSetSpriteSizeUvSize_28f670(D_004DB1B0, id, 0x74, 0x1A, 4, 4, 0);
            x = 33.0f;
            y = (rg_menu9_art(i) / 2) * 64 + 0x20;
        }
        k = i * 39;
        UiMoveWidgetUniform_290f50(D_004DB1B0, id, (s32)x, k + 0x50, D_0047D488, 0);
        UiMoveWidgetUniform_290f50(D_004DB1B0, rg_menu9_frame(i), (s32)(3.0f + x), k + 0x53, D_0047D488, 0);
        id = rg_menu9_icon(i);
        UiSetSpriteU_28f930(D_004DB1B0, id, (s32)y, 0);
        if (i == 4) {
            if (TopMenuIsHunterUnlocked_29ac90() == 0) {
                MainMenuPanelSetWidgetTex_297850(id, D_00461198, 0x60, 0x60, 0x20);
            } else {
                MainMenuPanelSetWidgetTex_297850(id, D_004611A8, (s16)y, 0xC1, 0x1F);
            }
        } else if (i == 5) {
            if (TopMenuRow5UnlockedMaybe_29ac50() == 0) {
                MainMenuPanelSetWidgetTex_297850(id, D_00461198, 0x60, 0x60, 0x20);
            } else {
                MainMenuPanelSetWidgetTex_297850(id, D_004611A8, (s16)y, 0xE1, 0x1F);
            }
        } else if (i == 6) {
            if (TopMenuRow6UnlockedMaybe_29ac20() == 0) {
                MainMenuPanelSetWidgetTex_297850(id, D_00461198, 0x60, 0x60, 0x20);
            } else {
                MainMenuPanelSetWidgetTex_297850(id, D_004611A8, (s16)y, 0xC1, 0x1F);
            }
        }
    }
    return 1;
}
