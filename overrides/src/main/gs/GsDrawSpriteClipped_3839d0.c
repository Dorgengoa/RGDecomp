/* rg-override: replaces game/src/main/gs/GsDrawSpriteClipped_3839d0.c sha256 aa4288c2a961e0d88b9f75916ddd99ce46bd414d8deb29cac819e4099f7500cb
 * why: emufinal lane api2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_GsDrawSpriteClipped_3839d0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

typedef struct Rect {
    f32 x0;
    f32 y0;
    f32 x1;
    f32 y1;
} Rect;

/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/

void GsDrawSpriteClipped_3839d0(s32 ctx, Rect *r, Rect *uv, s32 tex)
{
    s32 scr;
    f32 w;
    f32 h;
    f32 t;

    scr = GetDrawCtx_15de80();
    w = (f32)DrawEnvGetWidth_1451e0(scr);
    h = (f32)DrawEnvGetHeight_1451d0(scr);
    if (!(r->x0 < r->x1)) {
        return;
    }
    if (!(r->y0 < r->y1)) {
        return;
    }
    if (r->x1 < 0.0f) {
        return;
    }
    if (r->y1 < 0.0f) {
        return;
    }
    if (!(r->x0 <= w)) {
        return;
    }
    if (!(r->y0 <= h)) {
        return;
    }
    if (r->x0 < 0.0f) {
        t = -r->x0 / (r->x1 - r->x0);
        uv->x0 = uv->x0 + t * (uv->x1 - uv->x0);
        r->x0 = 0.0f;
    }
    if (r->y0 < 0.0f) {
        t = -r->y0 / (r->y1 - r->y0);
        uv->y0 = uv->y0 + t * (uv->y1 - uv->y0);
        r->y0 = 0.0f;
    }
    if (!(r->x1 <= w)) {
        uv->x1 = uv->x0 + (uv->x1 - uv->x0) * ((w - r->x0) / (r->x1 - r->x0));
        r->x1 = w;
    }
    if (!(r->y1 <= h)) {
        uv->y1 = uv->y0 + (uv->y1 - uv->y0) * ((h - r->y0) / (r->y1 - r->y0));
        r->y1 = h;
    }
    rg2d_rgbaq_v(ctx, (const float *)(tex));
    rg2d_uv(ctx, (s32)uv->x0, (s32)uv->y0);
    rg2d_xyf(ctx, r->x0, r->y0, 0.0f);
    rg2d_uv(ctx, (s32)uv->x1, (s32)uv->y1);
    rg2d_xyf(ctx, r->x1, r->y1, 0.0f);
}
