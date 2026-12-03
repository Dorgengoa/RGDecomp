/* rg-override: replaces game/src/main/ui/MinimapDrawTile_328f10.c sha256 cdb34ac394a87ad5dc1ab68ed32a26ea4a60294fba48827cc8429d21643e0801
 * why: the big map's tiles turned a quarter (cases 1-3: triangles) give their texel coordinates on texel EDGES (and the
 * game's own `sz - 1` ends); the edge pixels then took the texel outside the tile: dark seams between the map's tiles at
 * 90 / 180 / 270 degrees that retail (PCSX2) does not show (play-test 1122a, 2026-11-23).  Here those coordinates are
 * given on the edge texels' CENTRES (10.4: low end + 8, high end - 8); the unturned sprite (case 0) is unchanged. */
/* rgp:protos */
#define RGP_SELF_MinimapDrawTile_328f10 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"
#pragma opt_propagation off
#pragma opt_common_subs off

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

/* (port) a turned tile's texel coordinate on the texel centre: t is the tile's low end (b) or its high end (b + sz,
 * or the game's b + sz - 1) */
static s32 rg_tile_c16(s32 t, s32 b, s32 sz) { return t == b ? b * 16 + 8 : (b + sz) * 16 - 8; }
#define RG_UVC(h, u, v) rg2d_uv16(RG2D_H(h), rg_tile_c16((u), sp8C, sz), rg_tile_c16((v), sp88, sz))

s32 MinimapDrawTile_328f10(u8 *self, s32 arg1, s32 arg2, s32 tgt, s8 *info, s32 x, s32 y) {
    u8 *w; u8 *tex; s32 sz; s32 sp8C; s32 sp88; s32 a; s32 b; s32 c; s32 d; s32 b1; s32 a1; s32 c1; s32 d1;

    if (info == 0) return 0;
    if (tgt == 0) return 0;
    if (arg1 == 0) return 0;
    w = self + 0x12C;
    if (w == 0) return 0;
    sz = EntryGetTileSize_323ad0(arg1);
    if (info[0] < 0) return 0;
    if (GetDrawCtxNameTable_15de40() == 0) return 0;
    tex = ((u8 **)(self + 0x84))[info[0]];
    if (tex == 0) return 0;
    EntryListSetTexSize_323350(w, *(s16 *)(tex + 2), *(s16 *)(tex + 4));
    MinimapTileIndexToXY_323290(w, ((u8 *)info)[1], &sp8C, &sp88);
    if (((u8 *)info)[2] == 0) {
        rg2d_prims(tgt, RG2D_SPRITE);
    } else {
        rg2d_prims(tgt, RG2D_TRI);
    }
    rg2d_texture_node(tgt, tex);
    { s32 k = 0x80; s32 t = tgt; rg2d_rgbaq(t, k, k, k, 0x82); }
    switch (((u8 *)info)[2]) {
    case 0:
        rg2d_uv(tgt, sp8C, sp88);
        rg2d_xy(tgt, sz * x, sz * y, 0);
        rg2d_uv(tgt, sp8C + sz, sp88 + sz);
        rg2d_xy(tgt, sz * (x + 1), sz * (y + 1), 0);
        break;
    case 1:
        RG_UVC(tgt, sp8C + sz - 1, sp88);
        b1 = sz * y; a1 = sz * x;
        rg2d_xy(tgt, a1, b1, 0);
        RG_UVC(tgt, sp8C + sz, sp88 + sz);
        c1 = sz * (x + 1);
        rg2d_xy(tgt, c1, b1, 0);
        RG_UVC(tgt, sp8C, sp88);
        d1 = sz * (y + 1);
        rg2d_xy(tgt, a1, d1, 0);
        RG_UVC(tgt, sp8C, sp88);
        rg2d_xy(tgt, a1, d1, 0);
        RG_UVC(tgt, sp8C + sz - 1, sp88 + sz);
        rg2d_xy(tgt, c1, b1, 0);
        RG_UVC(tgt, sp8C, sp88 + sz);
        rg2d_xy(tgt, c1, d1, 0);
        break;
    case 2:
        RG_UVC(tgt, sp8C + sz - 1, sp88 + sz - 1);
        b1 = sz * y; a1 = sz * x;
        rg2d_xy(tgt, a1, b1, 0);
        RG_UVC(tgt, sp8C, sp88 + sz - 1);
        c1 = sz * (x + 1);
        rg2d_xy(tgt, c1, b1, 0);
        RG_UVC(tgt, sp8C + sz - 1, sp88);
        d1 = sz * (y + 1);
        rg2d_xy(tgt, a1, d1, 0);
        RG_UVC(tgt, sp8C + sz - 1, sp88);
        rg2d_xy(tgt, a1, d1, 0);
        RG_UVC(tgt, sp8C, sp88 + sz - 1);
        rg2d_xy(tgt, c1, b1, 0);
        RG_UVC(tgt, sp8C, sp88);
        rg2d_xy(tgt, c1, d1, 0);
        break;
    case 3:
        RG_UVC(tgt, sp8C, sp88 + sz - 1);
        b1 = sz * y; a1 = sz * x;
        rg2d_xy(tgt, a1, b1, 0);
        RG_UVC(tgt, sp8C, sp88);
        c1 = sz * (x + 1);
        rg2d_xy(tgt, c1, b1, 0);
        RG_UVC(tgt, sp8C + sz, sp88 + sz - 1);
        d1 = sz * (y + 1);
        rg2d_xy(tgt, a1, d1, 0);
        RG_UVC(tgt, sp8C + sz, sp88 + sz - 1);
        rg2d_xy(tgt, a1, d1, 0);
        RG_UVC(tgt, sp8C, sp88);
        rg2d_xy(tgt, c1, b1, 0);
        RG_UVC(tgt, sp8C + sz, sp88);
        rg2d_xy(tgt, c1, d1, 0);
        break;
    }
    rg2d_flush(tgt);
    return 1;
}
