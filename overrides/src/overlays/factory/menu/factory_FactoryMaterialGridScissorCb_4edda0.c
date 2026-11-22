/* rg-override: replaces game/src/overlays/factory/menu/factory_FactoryMaterialGridScissorCb_4edda0.c sha256 6a1a0ae04d66247a12cc2e91ac68c6458c75b61612791240416a8167730a5c28
 * why: emufinal lane world2d: GsPkt builder calls rewritten on the native 2D API rg2d (contract C1) */
/* rgp:protos */
#define RGP_SELF_factory_FactoryMaterialGridScissorCb_4edda0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

/* factory.bin overlay, 0x004EDDA0 -- set the scissor rect, clipped or full.
 *
 * ⚠ The guard tests `$8`, the FIFTH integer parameter, and `$5`/`$6`/`$7` are
 * never read: this is the unused-parameter shape recorded in
 * `levers.d/factory-unused-first-parameter.md` seen from the middle of the
 * list.  The arity is fixed by the register the guard reads, not by the body.
 * ⚠ m2c gives `func_13EC80` seven arguments because `$7`..`$10` still hold the
 * rect's own intermediates at the call; the else arm marshals only `$4`/`$5`/
 * `$6`, so the real arity is three.
 *
 * ★ `dsll32 rX, rY, 0` + `dsra32 rX, rX, 0` is the s32 -> s64 sign extension,
 * so the third argument is a 64-bit value assembled with shifts and `|` in the
 * source -- not a by-value struct built on the stack.
 *
 * ⚠⚠ PARKED -- RIGHT LENGTH, ONE BAD WORD, deliberately NOT in
 * `config/ocunits/factory.txt`.  The residue is 0x004EDE58: retail
 * `or $6, $3, $2` against our `or $6, $2, $3` -- the same two registers, the
 * final `|`'s operands swapped.  Eleven groupings measured (both associations
 * of the four terms, four term orders, the balanced 2+2 form -- which is 22
 * words, so grouping DOES reach the code -- a named `s64` local for the high
 * term, and `(s64)(y1 << 16) << 32`, which is one word SHORT).  The floor is 1.
 * This is the commutative-canonicalisation class from [[subsystem-decomp-track]]
 * met on an integer `or`; do not spend more spellings.
 */

typedef struct View {
    u8    pad00[0x40];
    void *f40;
    u8    pad44[0x1C];
    s32   f60;
    s32   f64;
    s32   f68;
    s32   f6C;
} View;

extern View *D_00484A58;                        /* _gp - 0x718 */

/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/

s32 factory_FactoryMaterialGridScissorCb_4edda0(void *g, s32 b, s32 c, s32 d, s32 clip)
{
    s32 sx;
    s32 sy;
    s32 x0;
    s32 y0;
    s32 x1;
    s32 y1;
    s32 h;
    s32 w;
    s32 ht;

    if (clip != 0) {
        rg2d_prims(g, RG2D_SPRITE);
        UiGetWidgetAbsPos_290fc0(D_00484A58->f40, 0x5D, &sx, &sy);
        x0 = D_00484A58->f60 - 0x11 + sx;
        y0 = D_00484A58->f64 - 0x14 + sy;
        x1 = x0 + (D_00484A58->f68 + 1);
        y1 = y0 + (D_00484A58->f6C + 1);
        rg2d_scissor(g, x0, y0, x1, y1);
        rg2d_flush(g);
    } else {
        h = GetDrawCtx_15de80();
        w = DrawEnvGetWidth_1451e0(h);
        ht = DrawEnvGetHeight_1451d0(h);
        rg2d_prims(g, RG2D_SPRITE);
        rg2d_scissor(g, 0, 0, w - 1, ht - 1);
        rg2d_flush(g);
    }
    return 1;
}
