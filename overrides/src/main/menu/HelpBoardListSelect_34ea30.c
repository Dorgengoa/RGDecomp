/* rg-override: replaces game/src/main/menu/HelpBoardListSelect_34ea30.c sha256 cc620fcf1d3469c6a5002e46078b1de5a33a285851db98d9a44d267f14bc6994
 * why: cheats (docs/SETTINGS.md "Cheats"): System > Settings, R1 opens the cheat list, drawn by the game's own Help list (src/game/rg_cheats_game.c); cheats off = the generated body */
/* rgp:protos */
#define RGP_SELF_HelpBoardListSelect_34ea30 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include <stdint.h>

typedef struct T {
    u8 pad0[2];
    s16 s2;     /* 02 */
    u8 pad4[2];
    s16 s6;     /* 06 */
    u8 pad8[2];
    s16 sA;     /* 0A */
    u8 padC[2];
    s16 sE;     /* 0E */
    u8 pad10[2];
    s16 s12;    /* 12 */
    u8 pad14[2];
    s16 s16;    /* 16 */
    u8 pad18[2];
    s16 s1A;    /* 1A */
} T;
typedef struct M { u8 pad[0x14]; s32 i14; } M;
typedef struct G2 { u8 pad[0x26]; s16 s26; } G2;
typedef struct G { u8 pad[0xC]; G2 *p0C; u8 pad10[8]; s32 i18; } G;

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
extern f32 D_0047D634;
extern u8 D_0047F6E8;
extern s16 D_0047F6F0;
extern s32 D_00482338;
extern s32 D_0048235C;
extern s32 D_00482360;
extern M *D_00482364;
extern s16 D_00482E86;
extern f32 D_00482E88;
extern s32 D_00482EAC;
extern s16 D_00482EB4;
extern u8 D_00482EB8;
extern u8 D_004B2570[];

/* ---- (cheats) the cheat list's input (src/game/rg_cheats_game.c): UP / DOWN as the help list,
 * CROSS = choose, CIRCLE = back (a page, then the list), LEFT / RIGHT = change the row's value,
 * L1 / R1 = a page of rows up / down (the help list's LEFT / RIGHT paging) ---- */
int rg_cheatui_on(void);
int rg_cheatui_count(void);
int rg_cheatui_first_row(void);
const char *rg_cheatui_title(void);
int rg_cheatui_input(int row, int cmd);

static void CheatListShow(T *t, s32 n)
{
    f32 f;
    UiSetTextString_28f510(D_00482360, 0x214, (s32)(uintptr_t)rg_cheatui_title(), 0);
    HelpBoardFillList_34dc90(t->s16);
    f = HelpBoardScrollBarLayout_34de40(0xF0, 9, n);
    D_00482E88 = f;
    UiSetWidgetPos_290f60(D_00482360, 0x21B, 0, (s32)((f32)t->s16 * f));
    UiSetSpritePos_28fd10(D_00482360, 0x217, 0x17, t->s2 + t->s12 * t->s6, 0);
    UiSetWidgetPos_290f60(D_00482360, 0x219, *(s16 *)t, t->s2 + t->s12 * t->s6);
    D_00482E86 = t->s12;
}

/* a new page: cursor on rg_cheatui_first_row(), scrolled so it is visible */
static void CheatListReset(T *t)
{
    s32 n = rg_cheatui_count();
    s32 first = rg_cheatui_first_row();
    s32 vis = n < 9 ? n : 9;
    if (vis < 1) vis = 1;
    if (first >= n) first = n - 1;
    if (first < 0) first = 0;
    t->sA = vis - 1;
    t->sE = n - 1;
    if (first < vis) {
        t->s16 = 0;
        t->s12 = first;
    } else {
        t->s16 = first - (vis - 1);
        t->s12 = vis - 1;
    }
    CheatListShow(t, n);
}

static s32 CheatListSelect(s32 init)
{
    s32 r;
    s32 cmd;
    s32 res;
    T *t;

    if (init) {
        UiEntryListSelectByTag_28ea90(D_00482364, 0x1E, 0);
        UiFadeWidgetAlpha_290690(D_00482360, 0x219, 1.0f, D_0047D634, -1.0f);
        CheatListReset((T *)UiEntryListGetCurrentData_28ec60(D_00482364));
    }
    r = MenuGridCursorInput_28e170(D_00482364, D_004B2570, 0, 0);
    t = ((T *)UiEntryListGetCurrentData_28ec60(D_00482364));
    cmd = -1;
    if (r == 1) {
        cmd = 0;
    } else if (r == 2) {
        cmd = 1;
    } else if (PadIsTriggered_1839f0(D_004B2570, 0x8000) != 0) {
        cmd = 2;
    } else if (PadIsTriggered_1839f0(D_004B2570, 0x2000) != 0) {
        cmd = 3;
    }
    if (cmd >= 0) {
        res = rg_cheatui_input(t->s16 + t->s12, cmd);
        if (res == 2) {
            D_00482EAC = 0;
            D_0047F6E8 = 1;
            StateMachineSetState_28ede0(D_0048235C, 0x84, 0);
            return 1;
        }
        if (res == 1) {
            PlayMenuSe_289ef0(0x2D);
            CheatListReset(t);
            return 1;
        }
        if (cmd == 0 || cmd >= 2) {
            PlayMenuSe_289ef0(cmd == 0 ? 0x2D : 4);
        }
        CheatListShow(t, rg_cheatui_count());
        return 1;
    }
    /* L1 / R1: a page up / down (the help list's paging, on the shoulder buttons) */
    if (PadIsTriggered_1839f0(D_004B2570, 0x4) != 0) {
        if (t->s12 > 0 || t->s16 > 0) MenuGridCursorRequestSe_28e9e0(D_00482364, 0);
        t->s16 = t->s16 - (s16)(t->sA + 1);
        if (t->s16 < 0) {
            t->s16 = 0;
            t->s12 = 0;
        }
        CheatListShow(t, rg_cheatui_count());
    } else if (PadIsTriggered_1839f0(D_004B2570, 0x8) != 0) {
        if (t->s12 < t->sA || t->s16 < t->sE - t->sA) MenuGridCursorRequestSe_28e9e0(D_00482364, 0);
        t->s16 = t->s16 + (s16)(t->sA + 1);
        if (t->s16 > t->sE - t->sA) {
            t->s16 = t->sE - t->sA;
            t->s12 = t->sA;
        }
        if (t->s16 < 0) t->s16 = 0;
        CheatListShow(t, rg_cheatui_count());
    }
    return 1;
}

s32 HelpBoardListSelect_34ea30(s32 pad0, s32 init) {
    s32 r;
    T *t;
    G *g;
    s32 a;

    if (rg_cheatui_on()) {   /* (cheats) */
        return CheatListSelect(init);
    }
    if (init) {
        UiEntryListSelectByTag_28ea90(D_00482364, 0x1E, 0);
        UiFadeWidgetAlpha_290690(D_00482360, 0x219, 1.0f, D_0047D634, -1.0f);
        HelpBoardFillList_34dc90(((T *)UiEntryListFindByTag_28ea40(D_00482364, 0x1E))->s1A);
    }
    r = MenuGridCursorInput_28e170(D_00482364, D_004B2570, 0, 0);
    t = ((T *)UiEntryListGetCurrentData_28ec60(D_00482364));
    HelpBoardDebugUnlockAll_34f060();
    if (r == 1) {
        if (UiGetWidgetAlpha_290770(D_00482360, 0x219) == 0.0f) return 1;
        if (D_00482EB8 == 0) {
            MenuResRelease_299280();
            D_00482EB8 = 1;
        }
        D_0047F6F0 = 1;
        HelpBoardLoadSelected_34daa0();
        PlayMenuSe_289ef0(0x2D);
        StateMachineSetState_28ede0(D_0048235C, 0x86, 0);
    } else if (r == 2) {
        D_00482EAC = 0;
        D_00482EB4 = t->s12 + t->s16;
        g = ((G *)GetGameData_1fede0());
        if (g->p0C->s26 == 1) {
            PartyMenuCursorSet_3c0710(g->i18, 0x14, D_00482EB4);
        }
        D_0047F6E8 = 0;
        if (D_00482EB8 != 0) {
            NameTableFreeGroup_158ac0(GetDrawCtxNameTable_15de40(), 0x32E);
            MemStackReset_14d830(D_00482338);
        } else {
            D_0047F6E8 = 1;
        }
        StateMachineSetState_28ede0(D_0048235C, 0x84, 0);
    } else if (PadIsTriggered_1839f0(D_004B2570, 0x8000) != 0) {
        if (t->s12 > 0 || t->s16 > 0) MenuGridCursorRequestSe_28e9e0(D_00482364, 0);
        if (t->s16 > 0) {
            t->s16 = t->s16 - (s16)(t->sA + 1);
            if (t->s16 < 0) {
                t->s16 = 0;
                t->s12 = 0;
                UiSetSpritePos_28fd10(D_00482360, 0x217, 0x17, t->s2, 0);
            }
            HelpBoardFillList_34dc90(t->s16);
        } else {
            t->s16 = 0;
            t->s12 = 0;
            UiSetSpritePos_28fd10(D_00482360, 0x217, 0x17, t->s2, 0);
        }
        if (t->s16 < 0) t->s16 = 0;
        UiMoveWidgetUniform_290f50(D_00482360, 0x21B, 0, (s32)((f32)t->s16 * D_00482E88), D_0047D634, 0);
        D_00482E86 = t->s12;
    } else if (PadIsTriggered_1839f0(D_004B2570, 0x2000) != 0) {
        if (t->s12 < t->sA || t->s16 < t->sE - t->sA) MenuGridCursorRequestSe_28e9e0(D_00482364, 0);
        a = t->sA;
        if (t->s16 < t->sE - a) {
            t->s16 = t->s16 + (s16)(a + 1);
            if (t->s16 > t->sE - t->sA) {
                t->s12 = t->sA;
                t->s16 = t->sE - t->sA;
                UiSetSpritePos_28fd10(D_00482360, 0x217, 0x17, t->s2 + t->s12 * t->s6, 0);
            }
            HelpBoardFillList_34dc90(t->s16);
        } else {
            t->s12 = a;
            t->s16 = t->sE - t->sA;
            UiSetSpritePos_28fd10(D_00482360, 0x217, 0x17, t->s2 + t->s12 * t->s6, 0);
        }
        if (t->s16 < 0) t->s16 = 0;
        UiMoveWidgetUniform_290f50(D_00482360, 0x21B, 0, (s32)((f32)t->s16 * D_00482E88), D_0047D634, 0);
        D_00482E86 = t->s12;
    } else if ((D_00482364->i14 & 1) && PadIsTriggered_1839f0(D_004B2570, 0x1000) != 0 && PadIsRepeatTriggered_183dd0(D_004B2570, 0x1000) == 0) {
        if (t->s12 == 0 && t->s16 == 0 && t->sE > 0) {
            MenuGridCursorRequestSe_28e9e0(D_00482364, 0);
            t->s12 = t->sA;
            t->s16 = t->sE - t->sA;
            UiSetSpritePos_28fd10(D_00482360, 0x217, 0x17, t->s2 + t->s12 * t->s6, 0);
            HelpBoardFillList_34dc90(t->s16);
            UiSetWidgetPos_290f60(D_00482360, 0x21B, 0, (s32)((f32)t->s16 * D_00482E88));
            D_00482E86 = t->s12;
            if (t->s16 < 0) t->s16 = 0;
        }
    } else if ((D_00482364->i14 & 2) && PadIsTriggered_1839f0(D_004B2570, 0x4000) != 0 && PadIsRepeatTriggered_183dd0(D_004B2570, 0x4000) == 0) {
        if (t->s12 == t->sA && t->s16 == t->sE - t->sA && t->sE > 0) {
            MenuGridCursorRequestSe_28e9e0(D_00482364, 0);
            t->s12 = 0;
            t->s16 = 0;
            UiSetSpritePos_28fd10(D_00482360, 0x217, 0x17, t->s2 + t->s12 * t->s6, 0);
            HelpBoardFillList_34dc90(t->s16);
            UiSetWidgetPos_290f60(D_00482360, 0x21B, 0, (s32)((f32)t->s16 * D_00482E88));
            D_00482E86 = t->s12;
            if (t->s16 < 0) t->s16 = 0;
        }
    }
    return 1;
}
