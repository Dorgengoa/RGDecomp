/* rg-override: replaces game/src/main/map/SunLightDraw_293410.cpp sha256 151e46e9c28da8b728b466f682281b71cbb2772bd1f029aa2afe4f020fd0437f
 * why: emufinal lane world2d: GsPkt builder calls rewritten on the native 2D API rg2d (contract C1) */
/* started from the vu0plain translation of game/src/main/map/SunLightDraw_293410.cpp (plain math; RG_VU0_PLAIN no longer swaps this file:
 * its vu0plain/MANIFEST.tsv row is dropped, out/emufinal/world2d/vu0plain_req.tsv) */
#pragma optimization_level 3
#include "types.h"
#include "port/rg2d.h"

typedef rg_u128 u128;
typedef struct Vec4 { f32 x; f32 y; f32 z; f32 w; } __attribute__((aligned(16))) Vec4;
typedef struct V4 { f32 x; f32 y; f32 z; f32 w; } V4;
typedef struct Tri6 { V4 v[6]; } Tri6;
typedef struct Mtx4 { Vec4 r[4]; } Mtx4;

class Cam {
public:
    u8 pad0[0xC0];
    VC_VPTR_MEMBER;
    
    
    
    void GetMtx(void * a0) { VCM(void, (void *, void *), 0x18, a0); }
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    void GetPos(Vec4 * a0) { VCM(void, (void *, Vec4 *), 0xA4, a0); }
    void GetAt(Vec4 * a0) { VCM(void, (void *, Vec4 *), 0xA8, a0); }
};

typedef struct Ray {
    f32 f50;
    f32 f54;
    f32 f58;
    f32 f5C;
} Ray;

typedef struct Halo {
    u8 b0;
    u8 b1;
    u8 b2;
    u8 pad3[0xD];
    Vec4 v10;
    Vec4 v20;
    Vec4 v30;
    f32 f40;
    s32 w44;
    f32 f48;
    s32 w4C;
    Ray rays[16];
    u8 pad150[0x18];
    f32 f168;
    f32 f16C;
} Halo;

extern "C" {

extern V4 D_0044F9E0[6];
extern V4 D_0044FA40[6];
extern volatile f32 D_0047D288;
extern f32 D_0047D53C;
extern f32 D_0047D5D0;
extern f32 D_0047D7C4 __attribute__((section(".sdata")));
extern f32 D_0047D804;
extern f32 D_0047D840;
extern f32 D_0047D844;

extern f32 sqrtf(f32);
extern f32 Cosf_128d30(f32);
extern f32 Sinf_128fd0(f32);
extern f32 Vu0InnerProduct_13bd60(Vec4 *, Vec4 *);
extern void VecNormalize_13bd90(Vec4 *, Vec4 *);
extern void VecScale_13be00(void *, void *, f32);
extern void VecAdd_13be20(void *, void *, void *);
extern void VecSub_13be40(Vec4 *, Vec4 *, Vec4 *);
extern f32 WrapAngle_13c050(f32);
extern void MtxMulPoint_13c890(Vec4 *, Mtx4 *, Vec4 *);
extern void MtxMulVec4_13c900(V4 *, Mtx4 *, V4 *);
extern void MtxRotZ_13cdb0(Mtx4 *, f32);
extern void DrawListEndPrim_141a20(s32);
extern s32 DrawListBeginPrim_141b00(s32);
extern s32 DrawEnvGetHeight_1451d0(s32);
extern s32 DrawEnvGetWidth_1451e0(s32);
extern s32 GetDrawCtx_15de80(void);



void SunLightDraw_293410(Halo *o, Cam *cam)
{ 
    Mtx4 m __attribute__((aligned(16)));
    Vec4 pos __attribute__((aligned(16)));
    Vec4 at __attribute__((aligned(16)));
    Vec4 d __attribute__((aligned(16)));
    Vec4 n __attribute__((aligned(16)));
    Vec4 s __attribute__((aligned(16)));
    Vec4 e __attribute__((aligned(16)));
    Vec4 ctr __attribute__((aligned(16)));
    Vec4 c __attribute__((aligned(16)));
    Vec4 w __attribute__((aligned(16)));
    s32 gp;
    f32 rstep;
    f32 ang;
    f32 sw;
    f32 sh;
    f32 dot;
    f32 a;
    s32 b;
    s32 i;
    f32 sn;
    f32 cs;
    s32 r;
    f32 hh;
    f32 sz;
    f32 yk;
    s32 j;
    V4 *v;
    s32 scr;

    if (o->b0 == 0) {
        return;
    }
    if (o->f48 == 0.0f) {
        return;
    }
    scr = GetDrawCtx_15de80();
    rstep = D_0047D804 / (f32)o->w44;
    ang = 0.0f;
    sw = (f32)DrawEnvGetWidth_1451e0(scr);
    sh = (f32)DrawEnvGetHeight_1451d0(scr);
    {
        u8 *p_ = (u8 *)&ctr;
        u32 n_ = 0x10;
        if (p_) {
            while (n_) {
                *p_ = 0;
                n_--;
                p_++;
            }
        }
    }
    ctr.y = sh / 2.0f;
    ctr.x = sw / 2.0f;
    cam->GetMtx(&m);
    cam->GetPos(&pos);
    cam->GetAt(&at);
    pos.y -= at.y;
    at.y -= at.y;
    if (o->b1 != 0) {
        VecScale_13be00(&o->v30, &o->v30, (f32)5000);
        if (o->v30.y < 8000.0f) {
            o->v30.y = 8000.0f;
        }
        o->b1 = 0;
    }
    VecAdd_13be20(&w, &o->v30, &at);
    VecSub_13be40(&d, &w, &pos);
    MtxMulPoint_13c890(&d, &m, &d);
    *(u128 *)&n = *(u128 *)&d;
    VecNormalize_13bd90(&n, &n);
    n.x *= -1.0f;
    n.z *= -1.0f;
    e.x = n.x;
    e.y = -n.y;
    e.z = 0.0f;
    e.w = 0.0f;
    VecNormalize_13bd90(&e, &e);
    VecScale_13be00(&s, &e, sw);
    VecAdd_13be20(&s, &ctr, &s);
    if (o->w4C == 0) {
        Vec4 up __attribute__((aligned(16))) = {0.0f, 1.0f, 0.0f, 0.0f};
        dot = Vu0InnerProduct_13bd60(&m.r[2], (Vec4 *)(u32)&up);
        if (!((dot < 0.0f ? -dot : dot) <= 0.6000000238f)) {
            return;
        }
        if (!((dot < 0.0f ? -dot : dot) <= 0.3000000119f)) {
            a = dot < 0.0f ? -dot : dot;
            o->f48 = 0.6000000238f - a;
            o->f48 = o->f48 / 0.3000000119f;
        }
    }
    gp = DrawListBeginPrim_141b00(scr);
    rg2d_gouraud(RG2D_H(gp), 1);
    rg2d_blend_on(RG2D_H(gp), 1);
    rg2d_blend_mode(RG2D_H(gp), 2);
    rg2d_atest_on(RG2D_H(gp), 1);
    rg2d_frame_mask(RG2D_H(gp), 1);
    rg2d_atest(RG2D_H(gp), 1, 0);
    rg2d_ztest_on(RG2D_H(gp), 0);
    rg2d_zwrite_mask(RG2D_H(gp), 1);
    rg2d_filter(RG2D_H(gp), 1);
    rg2d_textured(RG2D_H(gp), 0);
    rg2d_origin_mode(RG2D_H(gp), 0);
    rg2d_prims(RG2D_H(gp), RG2D_TRIFAN);
    rg2d_texture_node(RG2D_H(gp), (void *)(uintptr_t)(0));
    {
        f32 col[2] = {1.0f, 1.8f};
        VecScale_13be00(&c, &o->v10, o->f48 * (o->f168 * col[0]));
    }
    for (i = 0; i < 4; i++) {
        if (!((&c.x)[i] <= 255.0f)) {
            (&c.x)[i] = 255.0f;
        }
    }
    rg2d_rgbaq(RG2D_H(gp), (s32)c.x, (s32)c.y, (s32)c.z, (s32)c.w);
    rg2d_xyf(RG2D_H(gp), s.x, s.y, 0.0f);
    VecScale_13be00(&c, &o->v20, o->f48);
    rg2d_rgbaq(RG2D_H(gp), (s32)c.x, (s32)c.y, (s32)c.z, (s32)c.w);
    for (i = 0; i < o->w44 + 1; i++) {
        f32 kk[2] = {1.0f, 0.65f};
        sn = Cosf_128d30(ang);
        cs = sqrtf(1.0f - sn * sn);
        rg2d_xyf(RG2D_H(gp), s.x + (sn * o->f40) * *(f32 *)(s32)&kk[i - i], s.y + (cs * o->f40) * *(f32 *)(s32)&kk[i - i], 0.0f);
        ang = WrapAngle_13c050(ang + rstep);
    }
    rg2d_flush(RG2D_H(gp));
    if (o->b2 != 0) {
        o->f16C = WrapAngle_13c050(D_0047D840 + o->f16C);
    }
    rg2d_prims(RG2D_H(gp), RG2D_TRI);
    for (r = 0; r < 16; r++) {
        Mtx4 rm __attribute__((aligned(16)));
        Tri6 A __attribute__((aligned(16))) = *(Tri6 *)D_0044F9E0;
        Tri6 B __attribute__((aligned(16))) = *(Tri6 *)D_0044FA40;
        MtxRotZ_13cdb0(&rm, WrapAngle_13c050(o->rays[r].f54 + o->f16C));
        hh = 0.5f * (1.0f + Sinf_128fd0(o->rays[r].f5C));
        sz = 48.0f * hh;
        yk = D_0047D53C + D_0047D5D0 * hh;
        for (j = 0; j < 6; j++) {
            v = &A.v[j];
            v->x = v->x * o->rays[r].f58;
            v->y = v->y * o->rays[r].f50;
            v->y = v->y * yk;
            MtxMulVec4_13c900(v, &rm, v);
            VecAdd_13be20(v, &s, v);
            VecScale_13be00(&B.v[j], &B.v[j], sz * o->f48);
        }
        for (b = 0; b < 4; b++) {
            for (i = 0; i < 3; i++) {
                j = b + i;
                rg2d_rgbaq(RG2D_H(gp), (s32)B.v[j].x, (s32)B.v[j].y, (s32)B.v[j].z, 0x80);
                rg2d_xyf(RG2D_H(gp), A.v[j].x, A.v[j].y, 0.0f);
            }
        }
        if (o->b2 != 0) {
            o->rays[(u32)r].f5C = WrapAngle_13c050(D_0047D844 + o->rays[(u32)r].f5C);
        }
    }
    rg2d_flush(RG2D_H(gp));
    DrawListEndPrim_141a20(scr);
    o->b2 = 0;
}

}
