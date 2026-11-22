/* rg-override: replaces game/src/main/sys/LoadingScreenFrame_3435d0.c sha256 1b1716f8d773de788e4c139545dd25d1d06bb4fa76f1a9e5178033e17fca2078
 * why: emufinal lane fx2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_LoadingScreenFrame_3435d0 1
#define RGP_SELF_Rot 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

typedef struct V2 {
    f32 x;
    f32 y;
} V2;

typedef struct V9 {
    V2 v[9];
} V9;

typedef struct Title {
    u8 pad0[0xC];
    s32 tex;
    u8 pad10[8];
    f32 x18;
    f32 x1C;
    f32 x20;
    f32 x24;
    f32 fade;
    s32 x2C;
    s32 cur;
    char names[14][0x40];
    f32 alpha[14];
    s32 x3EC[14];
    s32 n;
    s32 x428;
    s32 pad42C;
    s32 x430;
    f32 x434;
} Title;

typedef struct Game {
    u8 pad0[0x3BA0];
    s32 mgr;
} Game;

extern Title D_004E8960;
extern f32 D_0045B078[];
extern f32 D_00453840[];
extern u8 D_004B2570[];
extern char D_004627F0[];
extern char D_00462810[];
extern char D_00462828[];
extern f32 D_0047D1FC;
extern f32 D_0047D904;
extern f32 D_0047DA38;
extern f32 D_0047DC98;
extern f32 D_0047DCD4;
extern f32 D_0047DCD8;
extern f32 D_0047DCDC;
extern u8 D_0047F654;
extern f32 D_0047F658;
extern u8 D_0047F65C;
extern s32 D_00482D78;
extern f32 D_00482D7C;
extern f32 D_00482D80;
extern f32 D_00482D84;
extern f32 D_00482D88;
extern char *D_00482D8C;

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

inline static void Rot(f32 *ox, f32 *oy, f32 y, f32 x)
{
    f32 s, c;
    s = Sinf_128fd0(D_0047F658);
    c = Cosf_128d30(D_0047F658);
    *ox = x * c - y * s;
    s = Sinf_128fd0(D_0047F658);
    c = Cosf_128d30(D_0047F658);
    *oy = y * c + x * s;
    *ox = *ox + 256.0f;
    *oy = *oy + 224.0f;
}

s32 LoadingScreenFrame_3435d0(void)
{
    Game *g;
    s32 mgr;
    s32 t1, t2, t3, t4;
    s32 d;
    s32 a;
    V9 base __attribute__((aligned(16)));
    V2 pt[9] __attribute__((aligned(16)));
    s32 i;
    f32 y0, y1, x1, y2, x2, y4, x4, y3, x3, y5, x5, y6, x6, y7, x7, y8, x8;
    s32 y;
    s32 v;
    s32 m;
    s32 x;

    g = ((Game *)GetDrawCtx_15de80());
    if (((unsigned char)GetLoadingResReady_1f69c0()) != 0) {
        PadUpdateVibration_184250(D_004B2570, 0);
        PadUpdate_1843a0(D_004B2570);
        if (D_0047F65C != 0) {
            if (((unsigned char)PadIsAnalogMode_184960(D_004B2570)) == 0) D_0047F65C = 0;
        }
        if (D_0047F65C == 0) {
            if (((unsigned char)PadIsAnalogMode_184960(D_004B2570)) != 0 && PadIsTriggered_1839f0(D_004B2570, 0x40) != 0) D_0047F65C = 1;
        }
        if (D_0047F65C == 0) {
            PauseReasonDrawMaybe_2f5c40(4);
            return 0;
        }
    }
    if (D_00482D78 == 5) {
        if ((PadIsTriggered_1839f0(D_004B2570, 0x40) != 0 || PadIsTriggered_1839f0(D_004B2570, 0x800) != 0) && LoadingScreenTryFinish_3430c0() != 0) {
            SoundPlayScaledVolume_1b9520(SceneSoundGetSlot0HandleCur_207df0(), 5, 0, 1.0f);
        }
    }
    switch (D_00482D78) {
    case 0:
        D_004E8960.fade = 0.0f;
        D_00482D78 = 1;
        break;
    case 1:
        { f32 dd = D_0045B078[0]; D_004E8960.fade = D_004E8960.fade + 1.0f / dd; }
        if (!(D_004E8960.fade <= 1.0f)) {
            D_004E8960.fade = 1.0f;
            if (D_004E8960.x430 == 0) {
                D_00482D78 = 3;
            } else {
                D_00482D78 = 4;
            }
        }
        break;
    case 3:
    case 4:
        D_004E8960.x1C = D_004E8960.x1C + D_004E8960.x24;
        if (!(D_004E8960.x1C < D_004E8960.x20)) {
            D_004E8960.x1C = D_004E8960.x20;
        }
        if (D_00482D78 == 3) {
            if (PadIsTriggered_1839f0(D_004B2570, 0x840) != 0) {
                D_00482D88 = 0.0f;
                D_00482D78 = 4;
            }
        }
        if (D_00482D78 == 4) {
            { f32 dd = D_0045B078[0]; D_00482D88 = D_00482D88 + 1.0f / dd; }
            if (!(D_00482D88 <= 1.0f)) {
                D_00482D88 = 1.0f;
            }
        }
        break;
    case 5:
    case 6:
        if (!(D_00482D88 <= 0.0f)) {
            D_00482D88 = D_00482D88 - 1.0f / D_0045B078[0];
        } else {
            { f32 dd = D_0045B078[0]; D_004E8960.x434 = D_004E8960.x434 + 1.0f / dd; }
        }
        break;
    case 7:
        D_004E8960.fade = D_004E8960.fade - 3.0f * (1.0f / D_0045B078[0]);
        if (D_004E8960.fade < 0.0f) {
            D_004E8960.fade = 0.0f;
            D_00482D78 = 8;
        }
        for (i = 0; i < 14; i++) {
            D_004E8960.alpha[i] = D_004E8960.fade;
        }
        break;
    case 2:
    case 8:
        break;
    }
    D_0047F658 = D_0047F658 + D_0047DCD4;
    if (!(D_0047F658 <= D_0047DCD8)) {
        D_0047F658 = D_0047F658 - D_0047DCD8;
    }
    D_004E8960.x18 = D_004E8960.x18 + D_0047DCDC;
    if (((unsigned char)DoubleGreaterEqual_100230(D_004E8960.x18, 0.5))) {
        D_004E8960.x18 = 0.5f;
    }
    if (D_00482D78 == 4) D_00482D84 = 1.0f;
    if (D_00482D78 == 6) D_00482D84 = 1.0f;
    if (D_00482D84 < 1.0f) {
        { f32 dd = D_0045B078[0]; D_00482D84 = D_00482D84 + 1.0f / dd; }
        if (!(D_00482D84 <= 1.0f)) {
            D_00482D84 = 1.0f;
        }
    }
    DrawListAddTexLoad_1418c0(g, D_004E8960.tex, 1.0f);
    mgr = g->mgr;
    t1 = ((s32)NameTableFindByName_159fb0(mgr, D_004627F0, D_004E8960.tex));
    t2 = ((s32)NameTableFindByName_159fb0(mgr, D_00462810, D_004E8960.tex));
    t3 = ((s32)NameTableFindByName_159fb0(mgr, D_00462828, D_004E8960.tex));
    t4 = 0;
    if (D_00482D8C != 0) {
        t4 = ((s32)NameTableFindByName_159fb0(mgr, D_00482D8C, D_004E8960.tex));
    }
    d = ((s32)DrawListBeginPrim_141b00(g));
    a = 128.0f * D_004E8960.fade;
    rg2d_origin_mode(d, 0);
    rg2d_textured(d, 1);
    rg2d_blend_on(d, 1);
    rg2d_blend_mode(d, 1);
    rg2d_atest_on(d, 1);
    rg2d_filter(d, 1);
    rg2d_zwrite_mask(d, 0);
    rg2d_ztest_on(RG2D_H(d), 0);
    if (D_0047F654 != 0) {
        base = *(V9 *)D_00453840;
        for (i = 0; i < 9; i++) {
            f32 y = base.v[i].y, x = base.v[i].x, s, c;
            V2 *p = &pt[i];
            f32 *q;
            s = Sinf_128fd0(D_0047F658);
            c = Cosf_128d30(D_0047F658);
            p->x = x * c - y * s;
            q = &p->y;
            s = Sinf_128fd0(D_0047F658);
            c = Cosf_128d30(D_0047F658);
            *q = x * s + y * c;
            p->x = p->x + 256.0f;
            *q = *q + 224.0f;
        }
        rg2d_prims(d, RG2D_TRISTRIP);
        rg2d_texture_node(d, t2);
        rg2d_rgbaq(d, a, a, a, 0x80);
        rg2d_uv(d, 0, 0);
        y0 = pt[0].y;
        rg2d_xyf(d, pt[0].x, y0, 0.0f);
        rg2d_uv(d, 0xFF, 0);
        y2 = pt[2].y;
        x2 = pt[2].x;
        rg2d_xyf(d, x2, y2, 0.0f);
        rg2d_uv(d, 0, 0xFF);
        y6 = pt[6].y;
        x6 = pt[6].x;
        rg2d_xyf(d, x6, y6, 0.0f);
        rg2d_uv(d, 0xFF, 0xFF);
        y8 = pt[8].y;
        x8 = pt[8].x;
        rg2d_xyf(d, x8, y8, 0.0f);
        rg2d_flush(d);
        rg2d_prims(d, RG2D_TRISTRIP);
        rg2d_texture_node(d, t1);
        rg2d_rgbaq(d, a, a, a, 0x80);
        rg2d_uv(d, 0, 0);
        rg2d_xyf(d, pt[0].x, y0, 0.0f);
        rg2d_uv(d, 0x17F, 0);
        y1 = pt[1].y;
        x1 = pt[1].x;
        rg2d_xyf(d, x1, y1, 0.0f);
        rg2d_uv(d, 0, 0x17F);
        y3 = pt[3].y;
        x3 = pt[3].x;
        rg2d_xyf(d, x3, y3, 0.0f);
        rg2d_uv(d, 0x17F, 0x17F);
        y4 = pt[4].y;
        x4 = pt[4].x;
        rg2d_xyf(d, x4, y4, 0.0f);
        rg2d_flush(d);
        rg2d_prims(d, RG2D_TRISTRIP);
        rg2d_uv(d, 0, 0);
        rg2d_xyf(d, x1, y1, 0.0f);
        rg2d_uv(d, 0x17F, 0);
        rg2d_xyf(d, x2, y2, 0.0f);
        rg2d_uv(d, 0, 0x17F);
        rg2d_xyf(d, x4, y4, 0.0f);
        rg2d_uv(d, 0x17F, 0x17F);
        y5 = pt[5].y;
        x5 = pt[5].x;
        rg2d_xyf(d, x5, y5, 0.0f);
        rg2d_flush(d);
        rg2d_prims(d, RG2D_TRISTRIP);
        rg2d_uv(d, 0, 0);
        rg2d_xyf(d, x3, y3, 0.0f);
        rg2d_uv(d, 0x17F, 0);
        rg2d_xyf(d, x4, y4, 0.0f);
        rg2d_uv(d, 0, 0x17F);
        rg2d_xyf(d, x6, y6, 0.0f);
        rg2d_uv(d, 0x17F, 0x17F);
        y7 = pt[7].y;
        x7 = pt[7].x;
        rg2d_xyf(d, x7, y7, 0.0f);
        rg2d_flush(d);
        rg2d_prims(d, RG2D_TRISTRIP);
        rg2d_uv(d, 0, 0);
        rg2d_xyf(d, x4, y4, 0.0f);
        rg2d_uv(d, 0x17F, 0);
        rg2d_xyf(d, x5, y5, 0.0f);
        rg2d_uv(d, 0, 0x17F);
        rg2d_xyf(d, x7, y7, 0.0f);
        rg2d_uv(d, 0x17F, 0x17F);
        rg2d_xyf(d, x8, y8, 0.0f);
        rg2d_flush(d);
    }
    if (t4 != 0) {
        rg2d_prims(d, RG2D_SPRITE);
        rg2d_texture_node(d, t4);
        rg2d_rgbaq(d, 0x80, 0x80, 0x80, a);
        rg2d_uv(d, 0, 0);
        rg2d_xy(d, 0, 0, 0);
        rg2d_uv(d, 0x1FF, 0x1BF);
        rg2d_xy(d, 0x1FF, 0x1BF, 0);
        rg2d_flush(d);
    }
    if (D_004E8960.x430 == 0 && !(D_00482D84 <= 0.0f)) {
        rg2d_filter(d, 1);
        rg2d_prims(d, RG2D_SPRITE);
        rg2d_texture_node(d, t3);
        rg2d_rgbaq(d, a, a, a, 128.0f * D_00482D84);
        rg2d_uv(d, 0x18, 0);
        rg2d_xy(d, 0xCC, 0x28, 0);
        rg2d_uv(d, 0x7F, 0x1B);
        rg2d_xy(d, 0x133, 0x43, 0);
        rg2d_flush(d);
    }
    if (!(D_00482D88 <= 0.0f)) {
        y = 0x188;
        if (IsTgsDemoBuild_207f20() != 0) y += 6;
        rg2d_filter(d, 1);
        rg2d_prims(d, RG2D_SPRITE);
        rg2d_texture_node(d, t3);
        rg2d_rgbaq(d, a, a, a, 128.0f * D_00482D88);
        rg2d_uv(d, 0, 0);
        rg2d_xy(d, 0x80, y, 0);
        rg2d_uv(d, 7, 0x11);
        rg2d_xy(d, 0x88, y + 0x11, 0);
        rg2d_uv(d, 8, 0);
        rg2d_xy(d, 0x88, y, 0);
        rg2d_uv(d, 0x10, 0x11);
        rg2d_xy(d, 0x178, y + 0x11, 0);
        rg2d_uv(d, 0x10, 0);
        rg2d_xy(d, 0x178, y, 0);
        rg2d_uv(d, 0x17, 0x11);
        rg2d_xy(d, 0x180, y + 0x11, 0);
        rg2d_uv(d, 0, 0x22);
        rg2d_xy(d, 0x86, y + 6, 0);
        rg2d_uv(d, 0x3F, 0x28);
        rg2d_xy(d, (s32)(246.0f * D_004E8960.x1C) + 0x86, y + 0xC, 0);
        rg2d_flush(d);
    }
    if ((u32)(D_00482D78 - 5) < 2) {
        if (D_004E8960.cur == D_004E8960.n) {
            D_00482D80 = D_00482D80 + D_0047D904;
            if (!(D_00482D80 <= 1.0f)) {
                D_00482D80 = 1.0f;
                D_00482D7C = D_00482D7C + D_0047DC98;
                if (!(D_00482D7C <= D_0047D1FC)) {
                    D_00482D7C = D_00482D7C - D_0047D1FC;
                }
            }
            { f32 w = (f32)(s32)(64.0f + 64.0f * Sinf_128fd0(D_00482D7C)); v = w * D_00482D80; }
            rg2d_filter(d, 1);
            rg2d_prims(d, RG2D_SPRITE);
            rg2d_texture_node(d, t3);
            rg2d_rgbaq(d, v, v, v, v);
            rg2d_uv(d, 0, 0x28);
            rg2d_xy(d, 0xC0, 0x188, 0);
            rg2d_uv(d, 0x7F, 0x3F);
            rg2d_xy(d, 0x13F, 0x19F, 0);
            rg2d_flush(d);
        }
    }
    DrawListEndPrim_141a20(g);
    if (D_004E8960.x430 == 0) {
        m = ((s32)GetSysTextStyle_313570());
        if (m == 0) goto ret;
    } else {
        return 0;
    }
    if (D_004E8960.x2C != 0 && D_004E8960.n > 0 && !(D_00482D84 < 1.0f)) {
        { s32 t_bt = DrawEnvGetWidth_1451e0(g); x = t_bt; }
        DrawEnvGetHeight_1451d0(g);
        x = (x - D_004E8960.x428) / 2;
        TextStyleInit_26c610(m);
        TextStyleSetFontType_26edf0(m, 1);
        TextStyleAddSpacing_26f2b0(m, 3, 0);
        TextStyleSetRgbaU32_26f210(m, 0x80686A6B);
        TextStyleSetGradRgbaU32_26f170(m, 0x80686A6B);
        DrawListAddTexLoad_1418c0(g, 0x338, 1.0f);
        for (i = 0; i < D_004E8960.n; i++) {
            if (D_004E8960.alpha[i] <= 0.0f) continue;
            TextStyleSetAlpha_26dd40(m, 96.0f * D_004E8960.alpha[i]);
            FontDrawText_26cdc0(m, D_004E8960.names[i], x, D_004E8960.x3EC[i]);
        }
        if (D_004E8960.cur < D_004E8960.n) {
            D_004E8960.alpha[D_004E8960.cur] = D_004E8960.alpha[D_004E8960.cur] + D_0047DA38;
            if (!(D_004E8960.alpha[D_004E8960.cur] < 1.0f)) {
                D_004E8960.alpha[D_004E8960.cur] = 1.0f;
                D_004E8960.cur++;
            }
        }
    }
ret:
    return 0;
}
