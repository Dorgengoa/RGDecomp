/* rg-override: replaces game/src/main/ui/MenuWinDraw_26b840.c sha256 3e4ae256c6b21f0ee7957c0d92c21c542e109193e0b74d25f6e9ea8104a10cd9
 * why: emufinal lane ui2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_MenuWinDraw_26b840 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

typedef struct Alpha {
    u8 a : 2;
    u8 b : 2;
    u8 c : 2;
    u8 d : 2;
    u8 pad1[3];
    u8 fix;
} Alpha;

typedef struct {
    s32 x0;                             /* 0x00 */
    s32 mode;                           /* 0x04 */
    u8 pad8[0xC - 0x8];
    char name[0x2C - 0xC];              /* 0x0C */
    s32 x2C;                            /* 0x2C */
    s32 x30;                            /* 0x30 */
    u8 pad34[0x40 - 0x34];
    f32 x40;                            /* 0x40 */
    f32 x44;                            /* 0x44 */
    u8 pad48[0x4C - 0x48];
    f32 x4C;                            /* 0x4C */
    u8 x50[0x5C - 0x50];                /* 0x50 */
    f32 alpha;                          /* 0x5C */
    f32 angle;                          /* 0x60 */
    s32 w;                              /* 0x64 */
    s32 h;                              /* 0x68 */
    s32 u;                              /* 0x6C */
    s32 v;                              /* 0x70 */
    s32 uw;                             /* 0x74 */
    s32 vh;                             /* 0x78 */
    f32 sx;                             /* 0x7C */
    f32 sy;                             /* 0x80 */
    u8 pad84[0xB8 - 0x84];
    s32 xB8;                            /* 0xB8 */
    u8 padBC[0xC0 - 0xBC];
    s32 xC0;                            /* 0xC0 */
    u8 padC4[0xD0 - 0xC4];
    s32 xD0;                            /* 0xD0 */
    s32 xD4;                            /* 0xD4 */
    s32 xD8;                            /* 0xD8 */
    s32 xDC;                            /* 0xDC */
} Spr_0026b840;

extern f32 D_0047D24C;
extern char D_0045F1F8[];

/*rgp*/
/*rgp*/
extern s32 strcmp(const char *, const char *);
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

void MenuWinDraw_26b840(Spr_0026b840 *s, s32 id)
{
    s32 gp;
    s32 tb;
    s16 *tex;
    s32 pk;
    __attribute__((aligned(16))) unsigned char rgp_blk1[sizeof(union { char m0[0x8 + sizeof(Alpha)]; char m1[0x10]; })];
    f32 hw;
    f32 hh;
    f32 x0;
    f32 y0;
    f32 x1;
    f32 y1;
    f32 x2;
    f32 y2;
    f32 x3;
    f32 y3;
    f32 nw;
    f32 nh;
    s32 mode;
    s32 p0[4] __attribute__((aligned(16)));
    s32 p1[4] __attribute__((aligned(16)));

    gp = GetDrawCtx_15de80();
    tb = *(s32 *)(gp + 0x3BA0);
    if (s->alpha < D_0047D24C) {
        return;
    }
    if (s->xB8 != 0) {
        tex = ((s16 *)ScreenFadeGetCaptureObj_1cf520(id));
    } else if (strcmp(s->name, D_0045F1F8) == 0) {
        tex = 0;
    } else {
        tex = ((s16 *)NameTableFindByName_159fb0(tb, s->name, -1));
    }
    if (tex != 0) {
        DrawListAddTexLoad_1418c0(gp, *tex, 1.0f);
    }
    pk = ((s32)DrawListBeginPrim_141b00(gp));
    rg2d_ztest_on(RG2D_H(pk), 1);
    rg2d_ztest(pk, 0);
    if (s->xDC != 0) {
        (*(Alpha *)(rgp_blk1 + 0x8)).a = 0;
        (*(Alpha *)(rgp_blk1 + 0x8)).b = 1;
        (*(Alpha *)(rgp_blk1 + 0x8)).c = 2;
        (*(Alpha *)(rgp_blk1 + 0x8)).d = 2;
        (*(Alpha *)(rgp_blk1 + 0x8)).fix = 0x80;
        rg2d_blend_on(pk, 1);
        rg2d_blend_data(pk, &(*(Alpha *)(rgp_blk1 + 0x8)));
    } else {
        rg2d_blend_on(pk, s->x30);
        rg2d_blend_mode(pk, s->x2C);
    }
    rg2d_atest_on(pk, s->xD0);
    rg2d_atest(pk, s->xD4, s->xD8);
    rg2d_ztest_on(RG2D_H(pk), 0);
    rg2d_zwrite_mask(pk, 1);
    rg2d_filter(pk, s->xC0);
    if (tex != 0) {
        rg2d_textured(pk, 1);
    } else {
        rg2d_textured(pk, 0);
    }
    hw = (f32)s->w * s->sx;
    hh = (f32)s->h * s->sy;
    mode = s->mode;
    switch (mode) {
    case 0:
        rg2d_origin_mode(pk, 0);
        hw /= 2.0f;
        hh /= 2.0f;
        if (s->angle != 0.0f) {
            nh = -hh;
            nw = -hw;
            x0 = nw * Cosf_128d30(s->angle) - nh * Sinf_128fd0(s->angle);
            y0 = nw * Sinf_128fd0(s->angle) + nh * Cosf_128d30(s->angle);
            x1 = hw * Cosf_128d30(s->angle) - nh * Sinf_128fd0(s->angle);
            y1 = hw * Sinf_128fd0(s->angle) + nh * Cosf_128d30(s->angle);
            x2 = nw * Cosf_128d30(s->angle) - hh * Sinf_128fd0(s->angle);
            y2 = nw * Sinf_128fd0(s->angle) + hh * Cosf_128d30(s->angle);
            x3 = hw * Cosf_128d30(s->angle) - hh * Sinf_128fd0(s->angle);
            y3 = hw * Sinf_128fd0(s->angle) + hh * Cosf_128d30(s->angle);
            rg2d_prims(pk, RG2D_TRISTRIP);
            if (tex != 0) {
                rg2d_texture_node(pk, tex);
                rg2d_rgbaq_v(pk, (const float *)(s->x50));
                rg2d_uv16(pk, s->u * 16 + 8, s->v * 16 + 8);
                rg2d_xyf(pk, s->x40 + x0, s->x44 + y0, 0.0f);
                rg2d_uv16(pk, (s->u + s->uw) * 16 + 8, s->v * 16 + 8);
                rg2d_xyf(pk, s->x40 + x1, s->x44 + y1, 0.0f);
                rg2d_uv16(pk, s->u * 16 + 8, (s->v + s->vh) * 16 + 8);
                rg2d_xyf(pk, s->x40 + x2, s->x44 + y2, 0.0f);
                rg2d_uv16(pk, (s->u + s->uw) * 16 + 8, (s->v + s->vh) * 16 + 8);
                rg2d_xyf(pk, s->x40 + x3, s->x44 + y3, 0.0f);
            } else {
                rg2d_rgbaq_v(pk, (const float *)(s->x50));
                rg2d_xyf(pk, s->x40 + x0, s->x44 + y0, 0.0f);
                rg2d_xyf(pk, s->x40 + x1, s->x44 + y1, 0.0f);
                rg2d_xyf(pk, s->x40 + x2, s->x44 + y2, 0.0f);
                rg2d_xyf(pk, s->x40 + x3, s->x44 + y3, 0.0f);
            }
            rg2d_flush(pk);
        } else {
            rg2d_prims(pk, RG2D_SPRITE);
            if (tex != 0) {
                rg2d_texture_node(pk, tex);
                rg2d_rgbaq_v(pk, (const float *)(s->x50));
                rg2d_uv16(pk, s->u * 16 + 8, s->v * 16 + 8);
                rg2d_xyf(pk, s->x40 - hw, s->x44 - hh, 0.0f);
                rg2d_uv16(pk, (s->u + s->uw - 1) * 16 + 8, (s->v + s->vh - 1) * 16 + 8);
                rg2d_xyf(pk, s->x40 + hw - 1.0f, s->x44 + hh - 1.0f, 0.0f);
            } else {
                rg2d_rgbaq_v(pk, (const float *)(s->x50));
                rg2d_xyf(pk, s->x40 - hw, s->x44 - hh, 0.0f);
                rg2d_xyf(pk, s->x40 + hw, s->x44 + hh, 0.0f);
            }
        }
        rg2d_flush(pk);
        break;
    case 1:
        rg2d_ztest_on(RG2D_H(pk), 1);
        rg2d_ztest(pk, 2);
        rg2d_zwrite_mask(pk, 1);
        rg2d_filter(pk, 0);
        rg2d_origin_mode(pk, 1);
        s->x4C = 1.0f;
        if (CameraProjectBillboardRect_15cde0(p0, p1, hw, hh, &s->x40) != 0) {
            rg2d_prims(pk, RG2D_SPRITE);
            if (tex != 0) {
                rg2d_texture_node(pk, tex);
                rg2d_rgbaq_v(pk, (const float *)(s->x50));
                rg2d_uv(pk, s->u, s->v);
                rg2d_xy_vi(pk, (const int32_t *)(p0));
                rg2d_uv(pk, s->u + s->uw, s->v + s->vh);
                rg2d_xy_vi(pk, (const int32_t *)(p1));
            } else {
                rg2d_rgbaq_v(pk, (const float *)(s->x50));
                rg2d_xy_vi(pk, (const int32_t *)(p0));
                rg2d_xy_vi(pk, (const int32_t *)(p1));
            }
            rg2d_flush(pk);
        }
        break;
    default:
        s->x0 = 0;
        break;
    }
    DrawListEndPrim_141a20(gp);
}
