/* rg-override: replaces game/src/main/ui/TopMenuLayoutRows_296790.c sha256 628f584fe4fa9f2132e87d93901d98276cf0b6e241ab4151efa151f3765f82fb
 * why: cheats (docs/SETTINGS.md "Cheats"): the 9th main-menu row "Cheats" while cheats.enabled is on (src/game/rg_cheats_game.c rg_menu9_*); off = 8 rows, the generated body */
/* rgp:protos */
#define RGP_SELF_TopMenuLayoutRows_296790 1
#include "port/game_protos.h"
#line 1
#include "types.h"

/* MAIN TopMenuLayoutRows_296790 -- lays out eight rows of the D_004DB1B0 dialogue plus
   two fixed items.  `$17 = ((i*5)<<3) - i` is the *39 strength reduction of
   the row pitch and `$f20` is the row's y, live across both calls.

   THE WHOLE RESIDUE WAS ONE PRAGMA.  Without it mwcc contracts
   `D_0047D4CC + D_0047D580 * (f32)i` through the float ACC and emits
   `mtc1 $zero,$f0 / adda.s / madd.s` -- one word LONGER than retail's
   `mul.s` + `add.s` -- and no source spelling reaches it: naming the product
   in a local (the settled NORMAL lever), reassociating, `i <= 7` for `i < 8`,
   moving the float parameter to position one and hoisting the shared 1 all
   give the IDENTICAL object 8aa2d56d.  `usefloatacc off` closes it, and the
   named-product arm stays inert UNDER the pragma (same object 4ef6d640), so
   the pragma is the entire lever and the source axis measured nothing.

   The floats are .lit4 pool addresses resolved BY GP OFFSET:
   D_0047D4CC = gp-0x7CA4, D_0047D580 = gp-0x7BF0, D_0047D798 = gp-0x79D8.  */

#pragma usefloatacc off

/*rgp*/
/*rgp*/

extern u8 D_004DB1B0[];
extern f32 D_0047D4CC;
extern f32 D_0047D580;
extern f32 D_0047D798;

int rg_menu9_rows(void);   /* (cheats) 8, or 9 with the Cheats row (src/game/rg_cheats_game.c) */
int rg_menu9_bar(int i);
int rg_menu9_frame(int i);
int rg_menu9_word(int i);
int rg_menu9_icon(int i);
int rg_menu9_art(int i);
s32 TopMenuLayoutRows_296790(void)
{
    s32 i;
    s32 t;
    f32 f;

    for (i = 0; i < rg_menu9_rows(); i++) {
        f = D_0047D4CC + D_0047D580 * (f32)i;
        t = i * 39;
        UiMoveWidgetUniform_290f50(D_004DB1B0, (u16)rg_menu9_bar(i), -0x4A, t + 0x50, f, 0);
        UiMoveWidgetUniform_290f50(D_004DB1B0, (u16)rg_menu9_frame(i), -0x47, t + 0x53, f, 0);
        UiSetWidgetsVisibleById_291110(D_004DB1B0, (u16)rg_menu9_word(i), 1, 1);
    }
    UiMoveWidgetUniform_290f50(D_004DB1B0, 0x33, 0x9A, -0x3C, D_0047D798, 0);
    UiMoveWidgetUniform_290f50(D_004DB1B0, 0x32, 0x9D, -0x39, D_0047D798, 0);
    return 0;
}
