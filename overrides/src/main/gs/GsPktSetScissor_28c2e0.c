/* rg-override: replaces game/src/main/gs/GsPktSetScissor_28c2e0.c sha256 9d98ced583eb74e617800c271478d5b12631eb38ce4dd2705c8ca497c2ac01c4
 * why: emufinal lane api2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_GsPktSetScissor_28c2e0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

/* The 64-bit argument is a packed (x, x+w, y, y+h) quad of 16-bit fields. */

typedef struct Rect {
    s32 x;
    s32 y;
    s32 w;
    s32 h;
} Rect;

/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/

void GsPktSetScissor_28c2e0(void *a, Rect *r, s32 use, Rect *off)
{
    s32 x;
    s32 y;
    s32 w;
    s32 h;
    void *p;

    if (use) {
        if (a == 0) {
            return;
        }
        rg2d_prims(a, RG2D_SPRITE);
        x = r->x;
        y = r->y;
        w = r->w;
        h = r->h;
        if (off != 0) {
            x += off->x;
            y += off->y;
            w += off->w;
            h += off->h;
        }
        rg2d_scissor(a, x, y, x + w, y + h);
        rg2d_flush(a);
    } else {
        if (a == 0) {
            return;
        }
        p = GetDrawCtx_15de80();
        w = DrawEnvGetWidth_1451e0(p);
        h = DrawEnvGetHeight_1451d0(p);
        rg2d_prims(a, RG2D_SPRITE);
        rg2d_scissor(a, 0, 0, w - 1, h - 1);
        rg2d_flush(a);
    }
}
