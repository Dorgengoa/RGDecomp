/* rg-override: replaces game/src/main/menu/MenuItemGridState_2b1e10.cpp sha256 56103ed01c5be45cbf78f79a130db01e60ece4f545c76b357436d6fcf70bfe31
 * why: USER feature "sort items by category" (lane invsort 2026-11-09, docs/SETTINGS.md "Sort items by
 * category"): R2 in the item grid sorts list 0 by rg_invsort_rank (key, revelation, Insectron items,
 * then each character's equipment in party order, ...) and leaves through the SELECT sort's close
 * state 0x3B.  (sortmenu 2026-11-23) an "[r2] Sort" prompt beside the tabs; R2 opens a sort menu
 * (group order, one tab per group, Yes / No with Yes preselected (sortmenu2 2026-11-25)) built from the item screen's own
 * widgets; Yes stores gameplay.item_sort_order / item_sort_tabs and sorts.  Without R2 the generated
 * code runs unchanged (the prompt is a text on the item panel). */
/* rgp:protos */
#line 1
#include "types.h"
/* snprintf, declared (merge 2026-11-23: <stdio.h> under the x64 prelude fails in C++, NULL = (void *)0) */
extern "C" int snprintf(char *, __SIZE_TYPE__, const char *, ...);
#pragma optimization_level 3

typedef struct { u8 pad[0x10]; } Buf;
typedef struct { u8 pad0[4]; u8 body[0xC]; s16 f10; s16 f12; s16 f14; s16 f16; } Wnd;
typedef struct {
    u8 pad0[0x10];
    s8 f10;
    s8 f11;
    u8 pad12[0x2C - 0x12];
    s32 f2C;
    s32 f30;
    u8 pad34[8];
    s32 f3C;
    u8 f40;
    u8 pad41[0x6C - 0x41];
    s32 f6C;
} Menu;
typedef struct { u8 pad0[0x22]; u8 f22; } Lay;
typedef struct { u8 pad0[0x74]; s16 f74; u8 pad76[0x95 - 0x76]; u8 f95; } Party;
typedef struct { u8 pad0[0x26]; s16 f26; } QC;
typedef struct { u8 pad0[0xC]; QC *fC; u8 pad10[8]; s32 f18; } Game;
typedef struct { u8 pad0[0xA]; u8 b0 : 1; u8 rest : 7; } Flg;
class Item {
public:
    VC_VPTR_MEMBER;
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    s32 Get() { return VCM0(s32, 0x50); }
};

extern "C" {
Game *GetGameData_1fede0(void);
void UiHideWidgetIfFaded_2a59e0(Menu *, s32);
void UiMoveWidgetUniform_290f50(s32, s32, s32, s32, f32, s32);
void UiEntryListSelectByTag_28ea90(Lay *, s32, s32);
void UiFadeWidgetAlpha_290690(s32, s32, f32, f32, f32);
Wnd *UiEntryListFindByTag_28ea40(Lay *, s32);
void GetGridCellPosOffset_28ecd0(u8 *, s32 *, s32 *, s32, s32);
void UiSetWidgetPos_290f60(s32, s32, s32, s32);
Item *MenuGetItemAtCell_2a7000(s32, void *);
void MenuItemInfoWidgetsCache_2a65f0(Buf *);
void MenuItemInfoPopupShow_2a33e0(Menu *, Item *, s32, s32, Buf *, s32, s32, s32, f32);
void UiSelFrameSetGridCell_28db00(void *, s32, s32, s32, s32, s32);
void MenuCageBaitIconUpdate_2a7370(Item *, s32);
s32 MenuGetMode_2a4e30(Menu *);
void UiSetWidgetColor_2905b0(s32, s32, f32, f32, f32, f32);
void MenuItemPageRefresh_2a03d0(Menu *, s32, s32, s32, s32, s32, s32);
s32 MenuGridCursorInput_28e170(Lay *, void *, s32, s32);
Wnd *UiEntryListGetCurrentData_28ec60(Lay *);
s32 MenuWeaponCombineUpdate_362920(Party *, s32);
void UiSelFrameAnimStep_28d820(void *, s32);
void MenuWidgetPulseColor_2b3200(void);
void StateMachineSetState_28ede0(s32, s32, s32);
void MenuWeaponCombineGridRefreshMaybe_3619d0(Party *, s32);
void MenuWeaponCombineGridHighlightMatchingMaybe_361640(Party *, s32);
Flg *MenuGetSelItem_2a02d0(Menu *);
void InvClearNewFlagsMaybe_3c3490(s32);
Item *InvFindByCategoryIndex_3c86e0(s32, s32, s32, s32, s32, s32);
s32 ItemIsInsectFood_3d45b0(Item *);
s32 InvFindInCategoryRange_3c8370(s32, s32, s32, s32, s32, s32);
s32 InvObjCastToItem4B0_3d3cd0(s32, int, int, int);
s32 ItemIsCageBait_3d0cc0(s32, Item *);
void PartyMenuCursorSet_3c0710(s32, s32, s16);
s32 InvMakeIdFromCategory_3c88b0(s32, s32, s32, s32, s32);
s32 InvFindByInvId_3c87d0(s32, s32, s32);
void UiSetWidgetAlpha_2907a0(s32, s32, f32);
void MenuItemSelectLastTab_2b30d0(void);
u8 InvAllItemsUnheldFlaggedMaybe_2a6f80(void);
s32 PadIsTriggered_1839f0(void *, s32);
void MenuSetSelItem_2a02e0(Menu *, Item *);
void UiSetWidgetsVisibleById_291110(s32, s32, s32, s32);
extern s32 D_00465B18[];
extern s32 D_00465B20[];
extern f32 D_0047D76C;
extern f32 D_0047D77C;
extern f32 D_0047D780;
extern f32 D_0047D784;
extern f32 D_0047D788 __attribute__((section(".sdata")));
extern f32 D_0047D78C __attribute__((section(".sdata")));
extern s32 D_0048235C;
extern s32 D_00482360;
extern Lay *D_00482364;
extern Menu *D_00482374;
extern Party *D_00482384;
extern u8 D_004823CC;
extern u8 D_0048241C;
extern s16 D_00482488;
extern u8 D_0048249C;
extern s16 D_004824A0;
extern s16 D_004824A4;
extern s16 D_004824A8;
extern s32 D_004824BC;
extern u8 D_004B2570[];
extern u8 D_004DB430[];


/* ---- invsort (lane invsort 2026-11-09): sort list 0 (the item grid) by category -------------
 * The game's own SELECT sort (MenuItemCmdPopupSelectState_2ac290 -> InvOrganizeMaybe_3c50c0)
 * only permutes the items' list slots (item +0x6) inside list 0 (D_00465A08..D_00465A10)
 * after freeing removed items, merging stacks and compacting.  This does the same: the game's
 * own cleanup (flags 1 merge + 2 compact, no sort mode), then the slots the items hold are
 * handed out again in rank order (rg_invsort_rank: src/game/rg_invsort_tab.c, generated by
 * tools/census/invsort_census.py), ties by item id, then by the old slot (stable).  Nothing
 * else changes: equipment, the Revelation board and the cages refer to items by unique id
 * (item +0x4), never by slot.
 * (sortmenu 2026-11-23) the 16 groups (rank / 4) are ordered by the player's order (the sort
 * menu below, settings gameplay.item_sort_order / item_sort_tabs via src/game/rg_invsort_cfg.c);
 * "separate by tab" (InvSortSlotsNeeded; the characters' equipment counts as one category there,
 * USER 2026-11-23): mode 1 = each category starts on a new page of list 0;
 * mode 2 = a group starts on a new page when it does not fit in the rest of the current one (no
 * group is split, except one bigger than a page); used only when the pages needed are no more than
 * list 0 has (6 x 40 in the US game), else mode 1 falls back to 2, and 2 to 0 (packed). */
typedef struct InvSortDat {
    s16 x0;
    s8 x2;
    s8 x3;
    s16 x4;
    s16 x6;
    s16 x8;
} InvSortDat;
class InvSortItem {
public:
    VC_VPTR_MEMBER;
    u8 pad4[2];
    s16 x6;
    u8 pad8[2];
    u8 xA0 : 1;
    u8 xA1 : 1;
    u8 xA2 : 6;
    u8 padB[5];
    InvSortDat *x10;
};
#define INVSORT_NG 16       /* groups the player orders; rank / 4 == 16 ("other") always sorts last */
extern "C" {
u8 InvOrganizeMaybe_3c50c0(s32, s32, s32, u32);
int rg_invsort_rank(int item_id);
int rg_invsort_cfg_get(int order[INVSORT_NG], int *tabs);       /* src/game/rg_invsort_cfg.c */
int rg_invsort_cfg_set(const int order[INVSORT_NG], int tabs);
unsigned rg_invsort_cfg_field(void);
/* list 0 geometry (InvMakeIdFromCategory_3c88b0): id = A08 + page * A00 + y * 9F0 + x */
extern s32 D_004659E8[];    /* pages */
extern s32 D_004659F0[];    /* cells per row */
extern s32 D_004659F8[];    /* rows */
extern s32 D_00465A00[];    /* ids per page */
extern s32 D_00465A08[];    /* first id */
}

static s32 InvSortGroup(InvSortItem *it)
{
    s32 g;
    if (it->x10 == 0) {
        return INVSORT_NG;
    }
    g = rg_invsort_rank(it->x10->x0) >> 2;
    return (g >= 0 && g < INVSORT_NG) ? g : INVSORT_NG;
}

/* every list-0 item once (page / row / cell order); n <= 0x100 */
static s32 InvSortCollect(s32 inv, InvSortItem **e)
{
    s32 n = 0, p, cx, cy, j;
    for (p = 0; p < D_004659E8[0]; p++) {
        for (cy = 0; cy < D_004659F8[0]; cy++) {
            for (cx = 0; cx < D_004659F0[0]; cx++) {
                InvSortItem *it = (InvSortItem *)InvFindByCategoryIndex_3c86e0(inv, 0, p, cx, cy, 0);
                if (it == 0 || n >= 0x100) {
                    continue;
                }
                for (j = 0; j < n && e[j] != it; j++) {
                }
                if (j == n) {
                    e[n++] = it;
                }
            }
        }
    }
    return n;
}

/* group sizes of list 0 (cnt[INVSORT_NG] = items outside the 16 groups) */
static void InvSortCount(s32 inv, s32 *cnt)
{
    InvSortItem *e[0x100];
    s32 n, i;
    for (i = 0; i <= INVSORT_NG; i++) {
        cnt[i] = 0;
    }
    n = InvSortCollect(inv, e);
    for (i = 0; i < n; i++) {
        cnt[InvSortGroup(e[i])]++;
    }
}

/* the characters' equipment (groups 3 Jaster .. 11 other owners): one block for the tab modes */
static inline s32 InvSortIsEquip(s32 g) { return g >= 3 && g <= 11; }

/* the order the tab modes use (USER 2026-11-23): the player's order, with every equipment group
 * pulled to the place of the first one (keeping their order among themselves), so the equipment
 * is ONE block like "Tab 1 consumables, tab 2 character equipment, ..." */
static void InvSortTabOrder(const s32 *order, s32 *seq)
{
    s32 i, j, n = 0, done = 0;
    for (i = 0; i < INVSORT_NG; i++) {
        if (!InvSortIsEquip(order[i])) {
            seq[n++] = order[i];
        } else if (!done) {
            for (j = i; j < INVSORT_NG; j++) {
                if (InvSortIsEquip(order[j])) {
                    seq[n++] = order[j];
                }
            }
            done = 1;
        }
    }
}

/* THE TAB RULE: the categories (the equipment block counts as one) in the tab order over list
 * 0's cells (C per tab); mode 1 starts every category on a fresh tab, mode 2 only a category that
 * does not fit in what is left of the current tab; a category bigger than a tab just runs on into
 * the next tab(s); mode 0 packs (the player's order as it is).  start[] (optional) gets each
 * group's first cell; returns the cells used up to the last item.  A mode is possible iff that is
 * <= tabs x C (6 x 40).  The menu counts before the game's clean-up merges stacks (conservative:
 * merging only frees cells); the sort counts again after it. */
static s32 InvSortSlotsNeeded(const s32 *cnt, const s32 *order, s32 mode, s32 *start)
{
    s32 seq[INVSORT_NG];
    s32 C = D_004659F0[0] * D_004659F8[0], s = 0, i, k, g, n, f;
    if (C <= 0) {
        return 0x7FFF;
    }
    if (mode != 0) {
        InvSortTabOrder(order, seq);
    } else {
        for (i = 0; i < INVSORT_NG; i++) {
            seq[i] = order[i];
        }
    }
    for (i = 0; i <= INVSORT_NG; i++) {
        g = i < INVSORT_NG ? seq[i] : INVSORT_NG;
        n = cnt[g];
        if (!(InvSortIsEquip(g) && i > 0 && InvSortIsEquip(seq[i - 1]))) {
            /* a category starts: its size (the whole block for the equipment) */
            s32 un = n;
            for (k = i + 1; InvSortIsEquip(g) && k < INVSORT_NG && InvSortIsEquip(seq[k]); k++) {
                un += cnt[seq[k]];
            }
            f = s % C;
            if (un > 0 && f > 0 && (mode == 1 || (mode == 2 && f + un > C))) {
                s += C - f;
            }
        }
        if (start) {
            start[g] = s;
        }
        s += n;
    }
    return s;
}
static inline s32 InvSortModeFits(const s32 *cnt, const s32 *order, s32 mode)
{
    return InvSortSlotsNeeded(cnt, order, mode, 0) <= D_004659E8[0] * D_004659F0[0] * D_004659F8[0];
}
static inline s32 InvSortPagesFor(const s32 *cnt, const s32 *order, s32 mode)
{
    s32 C = D_004659F0[0] * D_004659F8[0];
    return (InvSortSlotsNeeded(cnt, order, mode, 0) + C - 1) / C;
}

static void InvSortByCategory(s32 inv, const s32 *order, s32 mode)
{
    InvSortItem *e[0x100];
    s32 key[0x100];
    s32 slot[0x100];
    s32 grp[0x100];
    s32 pos[INVSORT_NG + 1];
    s32 n;
    s32 i;
    s32 j;
    InvSortItem *te;
    s32 tk;
    s32 ts;
    s32 tg;

    if (inv == 0) {
        return;
    }
    for (i = 0; i <= INVSORT_NG; i++) {
        pos[i] = i;
    }
    {
        s32 seq[INVSORT_NG];
        if (mode != 0) {
            InvSortTabOrder(order, seq);    /* the equipment as one block */
        } else {
            for (i = 0; i < INVSORT_NG; i++) {
                seq[i] = order[i];
            }
        }
        for (i = 0; i < INVSORT_NG; i++) {
            if (seq[i] >= 0 && seq[i] < INVSORT_NG) {
                pos[seq[i]] = i;
            }
        }
    }
    InvOrganizeMaybe_3c50c0(inv, 0, -1, 3);
    n = InvSortCollect(inv, e);
    for (i = 0; i < n; i++) {
        slot[i] = e[i]->x6;
        grp[i] = InvSortGroup(e[i]);
        /* rank = group * 4 + sub: the group's place in the player's order replaces the group */
        key[i] = (e[i]->x10 != 0)
                     ? (pos[grp[i]] * 4 + (rg_invsort_rank(e[i]->x10->x0) & 3)) * 0x10000 + (u16)e[i]->x10->x0
                     : 0x7FFFFFFF;
    }
    /* stable insertion sort by (key, old slot); the slots themselves ascending */
    for (i = 1; i < n; i++) {
        te = e[i];
        tk = key[i];
        ts = slot[i];
        tg = grp[i];
        for (j = i; j > 0 && (key[j - 1] > tk || (key[j - 1] == tk && slot[j - 1] > ts)); j--) {
            e[j] = e[j - 1];
            key[j] = key[j - 1];
            slot[j] = slot[j - 1];
            grp[j] = grp[j - 1];
        }
        e[j] = te;
        key[j] = tk;
        slot[j] = ts;
        grp[j] = tg;
    }
    if (mode == 1 || mode == 2) {
        s32 cnt[INVSORT_NG + 1], start[INVSORT_NG + 1], ord[INVSORT_NG], C = D_004659F0[0] * D_004659F8[0];
        for (i = 0; i < INVSORT_NG; i++) {
            ord[i] = order[i];
        }
        for (i = 0; i <= INVSORT_NG; i++) {
            cnt[i] = 0;
        }
        for (i = 0; i < n; i++) {
            cnt[grp[i]]++;
        }
        if (mode == 1 && !InvSortModeFits(cnt, ord, 1)) {
            mode = 2;
        }
        if (mode == 2 && !InvSortModeFits(cnt, ord, 2)) {
            mode = 0;
        }
        if (mode != 0) {
            InvSortSlotsNeeded(cnt, ord, mode, start);
            for (i = 0; i < n; i++) {
                s32 c = start[grp[i]]++;
                e[i]->x6 = (s16)(D_00465A08[0] + (c / C) * D_00465A00[0] + c % C);
            }
            return;
        }
    }
    for (i = 1; i < n; i++) {
        ts = slot[i];
        for (j = i; j > 0 && slot[j - 1] > ts; j--) {
            slot[j] = slot[j - 1];
        }
        slot[j] = ts;
    }
    for (i = 0; i < n; i++) {
        e[i]->x6 = (s16)slot[i];
    }
}

/* ---- sortmenu (lane sortmenu 2026-11-23): the R2 prompt and the sort menu ------------------
 * Everything is drawn by the item screen's own widgets (D_00482360, UiDrawWidgets_291910), with
 * their textures, font and colours; only their sprite / text arrays are swapped for a while:
 *   prompt: "[r2] Sort" (the gaiji2 R2 glyph, so the device's own button art, docs/PROMPTS.md)
 *     as a text of the item panel 0x65, right of the tabs, while this state runs in the plain
 *     item grid (not the weapon combine / cage bait modes, not under a popup).  0x65 is shared
 *     with the Revelation / Info Edge item pickers, so the text is taken away again from the
 *     panel's own draw callback once this state stops running (SortHintCb).
 *   menu: the SELECT popup's window 0x89 (Itm_01: frame, row backgrounds, separators) laid out
 *     by the game's UiLayoutWindowFrame_28b8e0 with 10 rows, each row split in two cells; its
 *     highlight bar 0x7D under the current cell (the game hides the cell's background, as
 *     MenuPopupFrameLayoutCbMaybe_2ac0e0 does); its hand 0x1A8; the discard dialog's Yes / No
 *     buttons 0xA2 (Itm_05, MenuToggleSpriteApply_2b3ab0's highlighted / plain halves) with the
 *     system message table's own "Yes" / "No" (0x52 / 0x53, as MenuItemDiscardConfirmLayout).
 *   rows 0-7: the 16 groups in two columns (1-8 left, 9-16 right); Cross picks a group up, the
 *     d-pad moves it through the order, Cross / Circle puts it down.  Row 8: "Separate by tab"
 *     (On / Off; "No room" and greyed when the rule above fails) and "Default order".  Row 9:
 *     "Sort with these settings?" Yes / No, Yes preselected (and taken each time the cursor
 *     enters the row; USER play-test 1124a, was No); the menu OPENS with the cursor on Yes
 *     (sortmenu3), Up / Down reach the other rows.  R2 jumps to the row; Circle = No.  Yes stores the settings, sorts and
 *     leaves through the SELECT sort's close state 0x3B; No changes nothing. */
extern "C" {
void rg_layout_popup_top(int y);   /* src/settings/rg_layout.h: the window's corner pieces go with it */
void *UiFindWidget_290460(void *, s32);
void UiLayoutWindowFrame_28b8e0(void *, s32, s32, s32);
f32 UiGetWidgetAlpha_290770(s32, s32);
void UiSetSpritePos_28fd10(s32, s32, s32, s32, s32);
void UiSetSpriteW_28fbf0(s32, s32, s32, s32);
void UiSetSpriteU_28f930(s32, s32, s32, s32);
s32 MsgTableLookup_28aa30(s32, s32);
void PlayMenuSe_289ef0(s32);
f32 PhaseAdvanceWrapPi_28b630(f32 *, f32);
f32 Sinf_128fd0(f32);
extern s32 D_00481BBC;
extern f32 D_0047D6D0;      /* popup fade-in speed (MenuItemCmdPopupOpenState_2ac400) */
extern f32 D_0047D708;      /* popup fade-out speed (MenuItemCmdPopupCloseState_2ac220) */
extern f32 D_0047D3B8;      /* hand bob phase step (MenuItemDiscardConfirmState_2ac750) */
}

typedef struct SmSpr { s16 x, y, w, h, u, v, uw, vh; f32 sx, sy; s16 stx, sty; u16 fl; s16 pad; } SmSpr;
typedef struct SmTxt { s16 x, y; const char *str; u16 attr; s8 font; u8 pad; u32 col; } SmTxt;
typedef void (*SmCb)(s32, void *, s32, s32, s32);
typedef struct SmWid {
    u16 id; u16 parent; char name[0x10]; f32 x; f32 y; s16 flags; s16 p1e;
    SmSpr *spr; void *prim; SmTxt *txt; SmCb cb; f32 col[4];
} SmWid;

enum {
    SM_W = 400, SM_ROWS = 10, SM_PITCH = 27, SM_H = 12 + SM_ROWS * SM_PITCH - 1,  /* q = 26 */
    SM_X = (512 - SM_W) / 2, SM_Y = 44,         /* above the item description panel */
    SM_CW = (SM_W - 12) / 2,                /* cell width (two cells per row) */
    SM_NSPR = 2 * SM_ROWS + 11,             /* UiLayoutWindowFrame's sprites for n rows */
    SM_BTN_X = SM_CW + 6 + 24,              /* Yes button, window-relative; No = +80 */
    /* text colours 0xAABBGGRR (0x30 = the font at full) */
    SM_COL_TEXT = (s32)0xFF303030, SM_COL_HELD = (s32)0xFF083030, SM_COL_GREY = (s32)0xFF181818,
};
static const char *const k_sm_group[INVSORT_NG] = {
    "Key items", "Consumables", "Shields", "Jaster's equipment", "Kisala's equipment",
    "Zegram's equipment", "Simon's equipment", "Steve's equipment", "Lilika's equipment",
    "Jupis's equipment", "Deego's equipment", "Other equipment", "Insectron items",
    "Revelation items", "Materials", "Factory parts",
};

static struct {
    s32 open;               /* 1 open, 2 closing (fading out) */
    s32 apply;              /* closing: sort when the fade ends */
    s32 row, col, list_col; /* cursor: row 0-9, column 0/1 (row 9: 0 Yes, 1 No) */
    s32 held;               /* order index picked up, -1 none */
    s32 order[INVSORT_NG];
    s32 tabs;               /* 0 packed, 1 group per tab, 2 keep groups whole */
    s32 cnt[INVSORT_NG + 1];
    s32 fits[3];
    s32 msg_t;              /* fields left of the "no room" line */
    s32 fade_t;
    f32 phase;
    /* saved widget state */
    SmSpr *spr89; SmTxt *txt89; f32 x89, y89; s16 fl89;
    f32 xA0, yA0, aA0, aA2; s16 flA0; s16 flA2; SmTxt *txtA2;
    /* the prompt */
    unsigned hint_field;
    s32 hint_on;
    SmCb cb65;
} g_sm = { 0, 0, 0, 0, 0, -1 };
/* (sortmenu3) order: 4 edge pieces, SM_ROWS left cells, SM_ROWS right cells, SM_ROWS - 1 separators,
 * 8 frame pieces, end: the right cells drawn BEFORE the separators, as the left ones (were appended
 * after the frame and covered the right column's separators) */
enum { SM_RC = 4 + SM_ROWS, SM_SEP = 4 + 2 * SM_ROWS };
static SmSpr g_sm_spr[SM_NSPR + SM_ROWS + 1];
static SmSpr g_sm_lay[SM_NSPR + 1];            /* UiLayoutWindowFrame's own order */
static s16 g_sm_row_uw;                         /* a row background's uv width */
static SmTxt g_sm_txt[24];
static SmTxt g_sm_txtA2[5];
static SmTxt g_sm_hint[2];
static char g_sm_lab[INVSORT_NG][32];
static char g_sm_why[64];

static const char *const k_sm_tabs[3] = { "Tabs: Packed", "Tabs: One per category", "Tabs: Categories whole" };
static SmWid *SmW(s32 id) { return (SmWid *)UiFindWidget_290460((void *)D_00482360, id); }
static s32 SmOrdIdx(s32 row, s32 col) { return col * 8 + row; }

/* ---- the prompt ---- */
static void SortHintCb(s32 a, void *spr, s32 x, s32 y, s32 ph)
{
    SmWid *w = SmW(0x65);
    if (g_sm.cb65 != 0) {
        g_sm.cb65(a, spr, x, y, ph);
    }
    /* this state did not run in the last fields (a popup, another screen using the panel):
     * the prompt goes, and the panel gets its own callback back */
    if (w != 0 && g_sm.hint_on && rg_invsort_cfg_field() - g_sm.hint_field > 2) {
        w->txt = 0;
        w->cb = g_sm.cb65;
        g_sm.hint_on = 0;
    }
}
static void SortHintShow(s32 on)
{
    SmWid *w = SmW(0x65);
    if (w == 0) {
        return;
    }
    if (!on) {
        if (g_sm.hint_on) {
            w->txt = 0;
            w->cb = g_sm.cb65;
            g_sm.hint_on = 0;
        }
        return;
    }
    g_sm.hint_field = rg_invsort_cfg_field();
    if (g_sm.hint_on) {
        return;
    }
    if (w->txt != 0 && w->txt != g_sm_hint) {
        return;                 /* the panel has texts of its own here: leave it alone */
    }
    g_sm_hint[0].x = 332;       /* right of the SP tab, on the tabs' line (panel-relative) */
    g_sm_hint[0].y = -22;
    g_sm_hint[0].str = "[r2] Sort";
    g_sm_hint[0].attr = 0;
    g_sm_hint[0].font = 2;
    g_sm_hint[0].col = SM_COL_TEXT;
    g_sm_hint[1].x = -1;
    g_sm.cb65 = (w->cb == SortHintCb) ? 0 : w->cb;
    w->txt = g_sm_hint;
    w->cb = SortHintCb;
    g_sm.hint_on = 1;
}

/* ---- the menu ---- */
static void SmText(s32 i, s32 x, s32 y, const char *s, s32 col)
{
    g_sm_txt[i].x = (s16)x;
    g_sm_txt[i].y = (s16)y;
    g_sm_txt[i].str = s;
    g_sm_txt[i].attr = 0;
    g_sm_txt[i].font = 2;
    g_sm_txt[i].col = (u32)col;
}

static void SmRefresh(void)
{
    s32 i, r, c, x0, y0, t = 0;
    /* cell backgrounds (all shown; the current one hidden below) */
    for (r = 0; r < SM_ROWS; r++) {
        SmSpr *a = &g_sm_spr[4 + r];
        SmSpr *b = &g_sm_spr[SM_RC + r];
        a->w = SM_CW;
        a->uw = g_sm_row_uw;                        /* saved uv width of a row */
        *b = *a;
        b->x = (s16)(a->x + SM_CW);
    }
    for (i = 0; i < INVSORT_NG; i++) {
        r = i & 7;
        c = i >> 3;
        x0 = 6 + c * SM_CW;
        y0 = 6 + r * SM_PITCH;
        snprintf(g_sm_lab[i], sizeof g_sm_lab[i], "%d. %s", i + 1, k_sm_group[g_sm.order[i]]);
        SmText(t++, x0 + 10, y0 + 2, g_sm_lab[i], i == g_sm.held ? SM_COL_HELD : SM_COL_TEXT);
    }
    y0 = 6 + 8 * SM_PITCH;
    for (i = 0; i < 3; i++) {
        g_sm.fits[i] = InvSortModeFits(g_sm.cnt, g_sm.order, i);
    }
    while (g_sm.tabs > 0 && !g_sm.fits[g_sm.tabs]) {
        g_sm.tabs = g_sm.tabs == 1 ? 2 : 0;    /* the order changed: the fallback the sort would take */
    }
    SmText(t++, 6 + 10, y0 + 2, k_sm_tabs[g_sm.tabs], (g_sm.fits[1] || g_sm.fits[2]) ? SM_COL_TEXT : SM_COL_GREY);
    SmText(t++, 6 + SM_CW + 10, y0 + 2, "Default order", SM_COL_TEXT);
    y0 = 6 + 9 * SM_PITCH;
    SmText(t++, 6 + 10, y0 + 2, g_sm.msg_t > 0 ? g_sm_why : "Sort with these settings?",
           g_sm.msg_t > 0 ? SM_COL_HELD : SM_COL_TEXT);
    g_sm_txt[t].x = -1;
    /* the current cell: bar under it, its background hidden; row 9 = the Yes / No buttons */
    x0 = 6 + g_sm.col * SM_CW;
    y0 = 6 + g_sm.row * SM_PITCH;
    if (g_sm.row < 9) {
        SmSpr *cell = g_sm.col ? &g_sm_spr[SM_RC + g_sm.row] : &g_sm_spr[4 + g_sm.row];
        cell->w = 0;
        cell->uw = 0;
        UiSetSpritePos_28fd10(D_00482360, 0x7D, SM_X + x0 - 1, SM_Y + y0 - 2, 0);
        UiSetSpriteW_28fbf0(D_00482360, 0x7D, SM_CW + 4, 0);
    } else {
        UiSetSpriteW_28fbf0(D_00482360, 0x7D, 0, 0);
    }
    /* Yes / No: the highlighted half on the selected one (Yes, the default, unless the cursor is on No) */
    {
        s32 sel = (g_sm.row == 9) ? g_sm.col : 0;
        UiSetSpriteU_28f930(D_00482360, 0xA2, 0x4C, sel);
        UiSetSpriteU_28f930(D_00482360, 0xA2, 0x18, !sel);
    }
}

static void SmHand(s32 snap)
{
    s32 hx, hy;
    f32 f;
    PhaseAdvanceWrapPi_28b630(&g_sm.phase, D_0047D3B8);
    f = 4.0f * Sinf_128fd0(g_sm.phase);
    if (g_sm.row == 9) {
        hx = SM_BTN_X + g_sm.col * 80 - 26;
        hy = 6 + 9 * SM_PITCH;
    } else {
        hx = 6 + g_sm.col * SM_CW - 18;
        hy = 6 + g_sm.row * SM_PITCH - 1;
    }
    if (snap) {
        UiSetWidgetPos_290f60(D_00482360, 0x1A8, hx, hy);
    } else {
        UiMoveWidgetUniform_290f50(D_00482360, 0x1A8, (s32)(f + (f32)hx), hy, 0.25f, 0);
    }
}

static s32 SmOpen(s32 inv)
{
    SmWid *w89 = SmW(0x89), *wA0 = SmW(0xA0), *wA2 = SmW(0xA2);
    s32 i, n = 3;
    if (w89 == 0 || wA0 == 0 || wA2 == 0 || w89->spr == 0 || w89->txt == 0 || wA2->txt == 0) {
        return 0;
    }
    rg_invsort_cfg_get(g_sm.order, &g_sm.tabs);
    if (g_sm.tabs < 0 || g_sm.tabs > 2) {
        g_sm.tabs = 0;
    }
    InvSortCount(inv, g_sm.cnt);
    g_sm.msg_t = 0;
    g_sm.row = 9;           /* (sortmenu3, USER) the cursor starts on Yes: Cross sorts at once */
    g_sm.col = 0;
    g_sm.list_col = 0;
    g_sm.held = -1;
    g_sm.apply = 0;
    /* the window: the popup's own sprites, re-laid for SM_ROWS rows (UiLayoutWindowFrame order:
     * 4 edge pieces, n row backgrounds, n - 1 separators, 8 frame pieces) */
    g_sm.spr89 = w89->spr;
    g_sm.txt89 = w89->txt;
    g_sm.x89 = w89->x;
    g_sm.y89 = w89->y;
    g_sm.fl89 = w89->flags;
    for (i = 0; i < 4; i++) {
        g_sm_lay[i] = w89->spr[i];
    }
    for (i = 0; i < SM_ROWS; i++) {
        g_sm_lay[4 + i] = w89->spr[4];
    }
    for (i = 0; i < SM_ROWS - 1; i++) {
        g_sm_lay[4 + SM_ROWS + i] = w89->spr[4 + n];
    }
    for (i = 0; i < 8; i++) {
        g_sm_lay[4 + 2 * SM_ROWS - 1 + i] = w89->spr[4 + 2 * n - 1 + i];
    }
    UiLayoutWindowFrame_28b8e0(g_sm_lay, SM_W, SM_H, SM_ROWS);
    g_sm_row_uw = g_sm_lay[4].uw;                       /* keeps the row's uv width (SmRefresh) */
    for (i = 0; i < SM_RC; i++) {                       /* edges + left cells */
        g_sm_spr[i] = g_sm_lay[i];
    }
    for (i = 0; i < SM_ROWS; i++) {                     /* right cells (placed by SmRefresh) */
        g_sm_spr[SM_RC + i] = g_sm_lay[4 + i];
    }
    for (i = 0; i < SM_ROWS - 1 + 8; i++) {             /* separators + frame */
        g_sm_spr[SM_SEP + i] = g_sm_lay[4 + SM_ROWS + i];
    }
    g_sm_spr[SM_NSPR + SM_ROWS] = g_sm_lay[4];
    g_sm_spr[SM_NSPR + SM_ROWS].x = -1;                 /* ends the list */
    for (i = 0; i < 24; i++) {
        g_sm_txt[i] = w89->txt[0];
    }
    /* the Yes / No buttons: the discard dialog's text widget, its parent placed so that the
     * buttons sit on row 9; the parent itself (the dialog's frame) stays hidden */
    g_sm.xA0 = wA0->x;
    g_sm.yA0 = wA0->y;
    g_sm.aA0 = wA0->col[3];
    g_sm.flA0 = wA0->flags;
    g_sm.flA2 = wA2->flags;
    g_sm.aA2 = wA2->col[3];
    g_sm.txtA2 = wA2->txt;
    for (i = 0; i < 4; i++) {
        g_sm_txtA2[i] = wA2->txt[i];
    }
    g_sm_txtA2[0].str = 0;
    g_sm_txtA2[1].str = 0;
    g_sm_txtA2[2].str = (const char *)MsgTableLookup_28aa30(D_00481BBC, 0x52);
    g_sm_txtA2[3].str = (const char *)MsgTableLookup_28aa30(D_00481BBC, 0x53);
    g_sm_txtA2[4].x = -1;
    wA2->txt = g_sm_txtA2;
    w89->spr = g_sm_spr;
    w89->txt = g_sm_txt;
    SmRefresh();
    UiSetWidgetPos_290f60(D_00482360, 0x89, SM_X, SM_Y);
    UiSetWidgetPos_290f60(D_00482360, 0xA0, SM_X + SM_BTN_X - wA2->spr[0].x, SM_Y + 6 + 9 * SM_PITCH - wA2->spr[0].y);
    wA0->flags |= 1;
    wA0->col[3] = 1.0f;
    UiSetWidgetsVisibleById_291110(D_00482360, 0x89, 1, 1);     /* + the hand 0x1A8 */
    /* sortmenu2 (USER play-test 1124a): as MenuItemCmdPopupOpenState_2ac400 does, the bait bubble
     * 0x140 (Insector traps; drawn after the window) goes, and the bar's widget goes back to the
     * origin (the item command list moves it: the bar was drawn off the window, a blue strip at
     * the right, its cell left as a hole showing the grid's frame) */
    MenuCageBaitIconUpdate_2a7370(0, 0);
    UiSetWidgetPos_290f60(D_00482360, 0x7D, 0, 0);
    UiSetWidgetsVisibleById_291110(D_00482360, 0x7D, 1, 0);
    UiSetWidgetsVisibleById_291110(D_00482360, 0xA2, 1, 0);
    SmHand(1);
    UiFadeWidgetAlpha_290690(D_00482360, 0x89, 1.0f, D_0047D6D0, 0.0f);
    UiFadeWidgetAlpha_290690(D_00482360, 0x7D, 1.0f, D_0047D6D0, 0.0f);
    UiFadeWidgetAlpha_290690(D_00482360, 0xA2, 1.0f, D_0047D6D0, 0.0f);
    UiFadeWidgetAlpha_290690(D_00482360, 0x227, 0.0f, D_0047D78C, -1.0f);     /* the grid's frame */
    rg_layout_popup_top(SM_Y);
    g_sm.open = 1;
    return 1;
}

/* put every widget back as the game left it */
static void SmRestore(void)
{
    SmWid *w89 = SmW(0x89), *wA0 = SmW(0xA0), *wA2 = SmW(0xA2);
    rg_layout_popup_top(0);
    if (w89 != 0) {
        w89->spr = g_sm.spr89;
        w89->txt = g_sm.txt89;
        w89->x = g_sm.x89;
        w89->y = g_sm.y89;
        w89->flags = (s16)(w89->flags | 1);
    }
    if (wA0 != 0) {
        wA0->x = g_sm.xA0;
        wA0->y = g_sm.yA0;
        wA0->col[3] = g_sm.aA0;
        wA0->flags = g_sm.flA0;
    }
    if (wA2 != 0) {
        wA2->txt = g_sm.txtA2;
        wA2->flags = g_sm.flA2;
        /* its alpha (and fade target) as before: the discard dialog only fades its parent in */
        UiFadeWidgetAlpha_290690(D_00482360, 0xA2, g_sm.aA2, 1.0f, g_sm.aA2);
    }
    UiSetWidgetsVisibleById_291110(D_00482360, 0x89, 0, 1);
    UiSetWidgetsVisibleById_291110(D_00482360, 0x7D, 0, 0);
    UiSetWidgetAlpha_2907a0(D_00482360, 0x7D, 0.0f);
    g_sm.open = 0;
}

static void SmClose(s32 apply)
{
    g_sm.open = 2;
    g_sm.apply = apply;
    g_sm.held = -1;
    g_sm.fade_t = 30;
    UiFadeWidgetAlpha_290690(D_00482360, 0x89, 0.0f, D_0047D708, -1.0f);
    UiFadeWidgetAlpha_290690(D_00482360, 0x7D, 0.0f, D_0047D708, -1.0f);
    UiFadeWidgetAlpha_290690(D_00482360, 0xA2, 0.0f, D_0047D708, -1.0f);
}

static s32 SmPad(s32 bit) { return PadIsTriggered_1839f0(D_004B2570, bit) != 0; }

/* one field of the open menu; returns 1 while it owns the item grid */
static s32 SmStep(Game *g)
{
    s32 moved = 0;
    if (g_sm.open == 2) {
        if (--g_sm.fade_t > 0 && UiGetWidgetAlpha_290770(D_00482360, 0x89) > 0.0f) {
            return 1;
        }
        SmRestore();
        if (g_sm.apply) {
            InvSortByCategory(g->f18, g_sm.order, g_sm.tabs);
            StateMachineSetState_28ede0(D_0048235C, 0x3B, 0);   /* the SELECT sort's close: redraws */
        } else {
            UiFadeWidgetAlpha_290690(D_00482360, 0x227, 1.0f, D_0047D77C, -1.0f);
            /* sortmenu2: the bait bubble back (the grid state's entry does it after a sort) */
            MenuCageBaitIconUpdate_2a7370(MenuGetItemAtCell_2a7000(D_00482374->f11,
                                          UiEntryListGetCurrentData_28ec60(D_00482364)), 1);
        }
        return 1;
    }
    if (g_sm.msg_t > 0) {
        g_sm.msg_t--;
    }
    if (g_sm.held >= 0) {
        /* moving a group: up / down = one place, left / right = the other column */
        s32 to = g_sm.held;
        if (SmPad(0x1000)) to--;
        else if (SmPad(0x4000)) to++;
        else if (SmPad(0x8000)) to -= 8;
        else if (SmPad(0x2000)) to += 8;
        if (to != g_sm.held && to >= 0 && to < INVSORT_NG) {
            s32 v = g_sm.order[g_sm.held];
            s32 step = to > g_sm.held ? 1 : -1, k;
            for (k = g_sm.held; k != to; k += step) {
                g_sm.order[k] = g_sm.order[k + step];
            }
            g_sm.order[to] = v;
            g_sm.held = to;
            g_sm.row = to & 7;
            g_sm.col = to >> 3;
            PlayMenuSe_289ef0(4);
        }
        if (SmPad(0x40) || SmPad(0x20)) {
            g_sm.held = -1;
            PlayMenuSe_289ef0(5);
        }
        SmRefresh();
        SmHand(0);
        return 1;
    }
    {
        s32 row = g_sm.row;
        if (SmPad(0x1000)) {
            row = row > 0 ? row - 1 : 9;
        } else if (SmPad(0x4000)) {
            row = row < 9 ? row + 1 : 0;
        } else if (SmPad(0x8000) || SmPad(0x2000)) {
            g_sm.col ^= 1;
            if (g_sm.row != 9) {
                g_sm.list_col = g_sm.col;
            }
            moved = 1;
        } else if (SmPad(0x2) && g_sm.row != 9) {   /* R2: straight to Yes / No */
            row = 9;
        }
        if (row != g_sm.row) {
            g_sm.col = row == 9 ? 0 : g_sm.list_col;   /* Yes, each time the row is entered (sortmenu2) */
            g_sm.row = row;
            moved = 1;
        }
    }
    if (moved) {
        PlayMenuSe_289ef0(4);
    } else if (SmPad(0x20)) {                   /* Circle = No */
        PlayMenuSe_289ef0(6);
        SmClose(0);
        return 1;
    } else if (SmPad(0x40)) {
        if (g_sm.row < 8) {
            g_sm.held = SmOrdIdx(g_sm.row, g_sm.col);
            PlayMenuSe_289ef0(5);
        } else if (g_sm.row == 8 && g_sm.col == 0) {
            /* Packed -> Group per tab -> Keep groups whole -> Packed, skipping what does not fit */
            s32 m = g_sm.tabs, k;
            for (k = 0; k < 3; k++) {
                m = (m + 1) % 3;
                if (g_sm.fits[m]) {
                    break;
                }
                snprintf(g_sm_why, sizeof g_sm_why, "Too many items (%d tabs)",
                         InvSortPagesFor(g_sm.cnt, g_sm.order, m));
                g_sm.msg_t = 150;
            }
            if (m != g_sm.tabs) {
                g_sm.tabs = m;
                PlayMenuSe_289ef0(5);
            } else {
                PlayMenuSe_289ef0(6);
            }
        } else if (g_sm.row == 8) {
            s32 i;
            for (i = 0; i < INVSORT_NG; i++) {
                g_sm.order[i] = i;
            }
            PlayMenuSe_289ef0(5);
        } else if (g_sm.col == 0) {             /* Yes */
            PlayMenuSe_289ef0(5);
            rg_invsort_cfg_set(g_sm.order, g_sm.tabs);
            SmClose(1);
            return 1;
        } else {                                /* No */
            PlayMenuSe_289ef0(6);
            SmClose(0);
            return 1;
        }
    }
    SmRefresh();
    SmHand(0);
    return 1;
}

static inline u8 St2(Party *p) { s32 v = p->f95; return v; }
static inline s32 IsLast(Menu *m) { return m->f10 - 1 == m->f11; }
static inline s32 NotLast(Menu *m) { return m->f10 - 1 != m->f11; }
s32 MenuItemGridState_2b1e10(s32  raw_arg0,s32  raw_first) {
s32 arg0 = raw_arg0;
s32 first = raw_first;
    s32 x;
    s32 y;
    Buf b70 __attribute__((aligned(16)));
    Buf b60 __attribute__((aligned(16)));
    Buf b50 __attribute__((aligned(16)));
    Buf b40 __attribute__((aligned(16)));
    Game *g;
    s32 pos2;
    Wnd *w;
    Item *it;
    s32 pos;
    s32 mode;
    s32 sel;
    s32 r;
    u8 rr;
    u8 k;
    Item *x2;
    s32 y2;
    s32 z2;
    Game *g2;
    s32 i;
    s32 n;
    s32 t;

    g = GetGameData_1fede0();
    /* sortmenu: while the sort menu is up it owns the grid (SmStep) */
    if (first != 0 && g_sm.open != 0) {
        SmRestore();
    }
    if (g_sm.open != 0) {
        SortHintShow(0);
        return SmStep(g);
    }
    SortHintShow(D_004823CC == 0 && D_00482488 == 0);
    UiHideWidgetIfFaded_2a59e0(D_00482374, 0x7B);
    UiHideWidgetIfFaded_2a59e0(D_00482374, 0x151);
    UiHideWidgetIfFaded_2a59e0(D_00482374, 0x36);
    UiHideWidgetIfFaded_2a59e0(D_00482374, 0x89);
    if (first != 0) {
        if (D_004823CC != 0 || D_004824BC != 0) {
            UiMoveWidgetUniform_290f50(D_00482360, 0x36, 0x50, 0xA, 0.25f, 0);
        } else {
            UiEntryListSelectByTag_28ea90(D_00482364, 3, 0);
            UiFadeWidgetAlpha_290690(D_00482360, 0x227, 1.0f, D_0047D77C, -1.0f);
            UiFadeWidgetAlpha_290690(D_00482360, 0x78, 1.0f, D_0047D77C, -1.0f);
            GetGridCellPosOffset_28ecd0(UiEntryListFindByTag_28ea40(D_00482364, 3)->body, &x, &y, -14, 0x1C);
            UiSetWidgetPos_290f60(D_00482360, 0x227, x, y);
            UiMoveWidgetUniform_290f50(D_00482360, 0x36, 0x50, -0x26, D_0047D780, 0);
        }
        w = UiEntryListFindByTag_28ea40(D_00482364, 3);
        it = MenuGetItemAtCell_2a7000(D_00482374->f11, w->body);
        pos = w->f14 + w->f16 * 8;
        MenuItemInfoWidgetsCache_2a65f0(&b70);
        MenuItemInfoPopupShow_2a33e0(D_00482374, it, 0x1AA, 0x1A9, &b70, 0x68, 0x15E, pos, 2.0f);
        UiSelFrameSetGridCell_28db00(D_004DB430, 0x78, w->f14, w->f16, 0x62, 0x49);
        MenuCageBaitIconUpdate_2a7370(it, 1);
        if (MenuGetMode_2a4e30(D_00482374) != 9) {
            UiSetWidgetColor_2905b0(D_00482360, 0x65, 1.0f, 1.0f, 1.0f, 1.0f);
            UiSetWidgetColor_2905b0(D_00482360, 0x76, 1.0f, 1.0f, 1.0f, 1.0f);
        }
        MenuItemPageRefresh_2a03d0(D_00482374, 0x67, 0x76, 0x74, 0x77, 0x31, 0x30);
        goto end;
    }
    mode = 6;
    if (D_004823CC != 0 && D_00482384->f95 == 6) {
        mode |= 1;
    }
    sel = MenuGridCursorInput_28e170(D_00482364, D_004B2570, mode, 0);
    w = UiEntryListGetCurrentData_28ec60(D_00482364);
    if (D_004823CC != 0) {
        r = MenuWeaponCombineUpdate_362920(D_00482384, sel);
        k = D_00482384->f95;
        if (k == 6) {
            UiEntryListSelectByTag_28ea90(D_00482364, 0x26, 0);
            UiFadeWidgetAlpha_290690(D_00482360, 0x227, 0.0f, D_0047D784, -1.0f);
            if (D_00482384->f74 == 0) {
                UiFadeWidgetAlpha_290690(D_00482360, 0x78, 0.0f, D_0047D784, -1.0f);
                MenuItemInfoWidgetsCache_2a65f0(&b60);
                MenuItemInfoPopupShow_2a33e0(D_00482374, 0, 0x1AA, 0x1A9, &b60, 0x68, 0x15E, -1, 2.0f);
            }
            UiSelFrameAnimStep_28d820(D_004DB430, 0x78);
            MenuWidgetPulseColor_2b3200();
        } else if (k == 7) {
            UiEntryListSelectByTag_28ea90(D_00482364, 0xD, 1);
            StateMachineSetState_28ede0(D_0048235C, 0x26, 0);
        }
        rr = r;
        if (rr == 7) {
            UiEntryListSelectByTag_28ea90(D_00482364, 0x27, 0);
            UiFadeWidgetAlpha_290690(D_00482360, 0x227, 0.0f, D_0047D784, -1.0f);
            UiFadeWidgetAlpha_290690(D_00482360, 0x78, 0.0f, D_0047D784, -1.0f);
            MenuItemInfoWidgetsCache_2a65f0(&b50);
            MenuItemInfoPopupShow_2a33e0(D_00482374, 0, 0x1AA, 0x1A9, &b50, 0x68, 0x15E, -1, 2.0f);
        } else if (rr == 2 || rr == 4 || rr == 3) {
            UiEntryListSelectByTag_28ea90(D_00482364, 3, 0);
            D_00482364->f22 = 2;
            UiFadeWidgetAlpha_290690(D_00482360, 0x227, 1.0f, D_0047D788, -1.0f);
            UiFadeWidgetAlpha_290690(D_00482360, 0x78, 1.0f, *(f32 *)&D_0047D788, -1.0f);
            if (D_00482384->f95 == 1 || St2(D_00482384) == 8) {
                MenuWeaponCombineGridRefreshMaybe_3619d0(D_00482384, 1);
            } else if (St2(D_00482384) == 2 || St2(D_00482384) == 4) {
                MenuWeaponCombineGridHighlightMatchingMaybe_361640(D_00482384, 1);
            }
            if (rr == 3) {
                MenuGetSelItem_2a02d0(D_00482374)->b0 = 0;
                InvClearNewFlagsMaybe_3c3490(g->f18);
                D_00482374->f2C = -1;
                D_00482374->f30 = -1;
                MenuItemPageRefresh_2a03d0(D_00482374, 0x67, 0x76, 0x74, 0x77, 0x31, 0x30);
            }
            w = UiEntryListFindByTag_28ea40(D_00482364, 3);
            it = InvFindByCategoryIndex_3c86e0(g->f18, 0, D_00482374->f11, w->f14, w->f16, 0);
            pos2 = w->f14 + w->f16 * 8;
            MenuItemInfoWidgetsCache_2a65f0(&b40);
            MenuItemInfoPopupShow_2a33e0(D_00482374, it, 0x1AA, 0x1A9, &b40, 0x68, 0x15E, pos2, 2.0f);
        }
        goto end;
    }
    if (D_00482488 != 0) {
        if (sel == 1) {
            x2 = InvFindByCategoryIndex_3c86e0(g->f18, 0, D_00482374->f11, w->f10, w->f12, 0);
            if (x2 == 0) {
                goto end;
            }
            if (((unsigned char)ItemIsInsectFood_3d45b0(x2)) == 0) {
                goto end;
            }
            y2 = InvFindInCategoryRange_3c8370(g->f18, D_00482374->f6C, 0, -1, 0, 0);
            if (y2 == 0) {
                goto end;
            }
            z2 = InvObjCastToItem4B0_3d3cd0(y2, 0, 0, 0);
            if (z2 == 0) {
                goto end;
            }
            if (ItemIsCageBait_3d0cc0(z2, x2) == 0) {
                goto end;
            }
            StateMachineSetState_28ede0(D_0048235C, 0xB0, 0);
        } else if (sel == 2) {
            StateMachineSetState_28ede0(D_0048235C, 0xB1, 0);
        }
        goto end;
    }
    it = MenuGetItemAtCell_2a7000(D_00482374->f11, w);
    if (sel == 1) {
        if (it != 0) {
            StateMachineSetState_28ede0(D_0048235C, 0x11, 0);
        }
        goto end;
    }
    if (sel == 2) {
        D_004824A0 = w->f10;
        D_004824A4 = w->f12;
        D_004824A8 = D_00482374->f11;
        g2 = GetGameData_1fede0();
        if (g2->fC->f26 == 1) {
            PartyMenuCursorSet_3c0710(g2->f18, 0, D_004824A0);
            PartyMenuCursorSet_3c0710(g2->f18, 1, D_004824A4);
            PartyMenuCursorSet_3c0710(g2->f18, 2, D_004824A8);
        }
        if (D_0048241C == 0) {
            goto a;
        }
        i = InvMakeIdFromCategory_3c88b0(g2->f18, 9, 0, 0, 0);
        n = InvMakeIdFromCategory_3c88b0(g2->f18, 9, 0, D_00465B18[0] - 1, D_00465B20[0] - 1);
        for (;; i++) {
            if (!InvFindByInvId_3c87d0(g2->f18, i, 0)) {
                goto next;
            }
            {
                Menu *menu=D_00482374;s8 count=*(volatile s8 *)&menu->f10;s8 index=*(volatile s8 *)&menu->f11;if(count-1 != index) {
                    UiSetWidgetAlpha_2907a0(D_00482360, 0x227, 0.0f);
                    MenuItemSelectLastTab_2b30d0();
                } else {
                    UiFadeWidgetAlpha_290690(D_00482360, 0x227, 0.0f, D_0047D78C, -1.0f);
                }
                if (InvAllItemsUnheldFlaggedMaybe_2a6f80() != 0) {
                    D_0048249C = 1;
                    StateMachineSetState_28ede0(D_0048235C, 0x33, 0);
                } else {
                    StateMachineSetState_28ede0(D_0048235C, 0xC, 0);
                }
                goto end;
            }
        next:
            if (i == n) {
                D_004824A0 = 0;
                D_004824A4 = 0;
                D_004824A8 = 0;
                g2 = GetGameData_1fede0();
                if (g2->fC->f26 == 1) {
                    PartyMenuCursorSet_3c0710(g2->f18, 0, D_004824A0);
                    PartyMenuCursorSet_3c0710(g2->f18, 1, D_004824A4);
                    PartyMenuCursorSet_3c0710(g2->f18, 2, D_004824A8);
                }
                StateMachineSetState_28ede0(D_0048235C, 0xA, 0);
                goto end;
            }
        }
a:
        StateMachineSetState_28ede0(D_0048235C, 0xA, 0);
        goto end;
    }
    if (PadIsTriggered_1839f0(D_004B2570, 0x10) != 0) {
        if (it == 0) {
            goto end;
        }
        MenuSetSelItem_2a02e0(D_00482374, it);
        D_00482374->f3C = it->Get();
        StateMachineSetState_28ede0(D_0048235C, 0xD, 0);
        goto end;
    }
    if (PadIsTriggered_1839f0(D_004B2570, 0x80) != 0) {
        if (it == 0) {
            goto end;
        }
        MenuSetSelItem_2a02e0(D_00482374, it);
        D_00482374->f40 = 2;
        UiFadeWidgetAlpha_290690(D_00482360, 0x227, 0.0f, D_0047D78C, -1.0f);
        StateMachineSetState_28ede0(D_0048235C, 0x36, 0);
        goto end;
    }
    if (PadIsTriggered_1839f0(D_004B2570, 0x2) != 0) {
        /* invsort / sortmenu: R2 opens the sort menu (SmOpen); its Yes sorts (InvSortByCategory) */
        if (SmOpen(g->f18)) {
            PlayMenuSe_289ef0(5);
            SortHintShow(0);
        }
        goto end;
    }
    if (PadIsTriggered_1839f0(D_004B2570, 0x100) != 0) {
        UiSetWidgetsVisibleById_291110(D_00482360, 0x7D, 1, 1);
        UiSetWidgetAlpha_2907a0(D_00482360, 0x7D, 0.0f);
        UiFadeWidgetAlpha_290690(D_00482360, 0x227, 0.0f, D_0047D78C, -1.0f);
        UiFadeWidgetAlpha_290690(D_00482360, 0x7D, 1.0f, D_0047D76C, -1.0f);
        StateMachineSetState_28ede0(D_0048235C, 0x39, 0);
    }
end:
    return 1;
}
}
