/* rg-override: replaces game/src/main/menu/InsectCageUnitMarkersDraw_3888e0.cpp sha256 fe3be31e22ec395d4bbfc0d741935bda8e488fa6006bb577c200f98ed538af5a
 * why: emufinal lane ui2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#line 1
#include "types.h"
#include "port/rg2d.h"

typedef rg_u128 u128;

union Vec4 {
    u128 q;
    struct { f32 x, y, z, w; } f;
};

struct Unit {
    u8 pad0[0x180];
    Vec4 pos;           /* +0x180 */
    u8 pad190[0x7F4];
    s8 flag984;         /* +0x984 */
    s8 active;          /* +0x985 */
    u8 name[1];         /* +0x986 */
};

struct Slot {
    Unit *unit;
    f32 dist;
};

struct CamBase { u8 pad0[0xC0]; };
class Cam : public CamBase {
public:
    VC_VPTR_MEMBER;
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    void GetPos(Vec4 * a0) { VCM(void, (void *, Vec4 *), 0xA4, a0); }
};

extern "C" {
s32 BitArrayTest_384320(void *, s32);
s32 GetDrawCtxNameTable_15de40(void);
s16 *NameTableFindByName_159fb0(s32, void *, s32);
s32 GetDrawCtx_15de80(void);
Cam *GetCurrentSceneCamera_389d40(void);
f32 VecDistance_13d3d0(Vec4 *, Vec4 *);
void Qsort_132d08(void *, s32, s32, void *);
f32 Sinf_128fd0(f32);
void DrawListAddTexLoad_1418c0(s32, s16, f32);
s32 DrawListBeginPrim_141b00(s32);
void GsPktSetup2DState_3892a0(s32);
f32 MenuObjGetMarkerHeight_387170(Unit *);
s32 ProjectToScreen_15d340(s32 *, Vec4 *);
s32 MenuObjInsectIsAdult_386c90(Unit *, int, int, int);
s32 MenuObjInsectGetSex_386cf0(Unit *, int, int, int);
s32 MenuObjInsectGetSatiety_386c00(Unit *, int, int, int);
s32 MenuObjInsectSatietyUnderCap_386bd0(Unit *, int, int, int);
void DrawListEndPrim_141a20(s32);
s32 InsectCageMarkerCompareByDist_388ea0(const void *, const void *);
}
extern "C" s32 D_0048335C;
extern "C" s8 D_004833F8;
extern "C" u8 D_00463F40[];
extern "C" u8 *D_004832AC;
extern "C" f32 D_004832E0;
extern "C" s16 D_0047FCA0[2][2];
extern "C" s16 D_0047FCA8[2][2];

extern "C" void InsectCageUnitMarkersDraw_3888e0(void)
{
    Vec4 cam __attribute__((aligned(16)));
    Slot tbl[5] __attribute__((aligned(16)));
    Vec4 v __attribute__((aligned(16)));
    Vec4 pos __attribute__((aligned(16)));
    s32 scr[4] __attribute__((aligned(16)));
    s32 alpha;
    s32 c;
    s16 *res;
    s32 g;
    s32 count;
    s32 i;
    Unit *p;
    s32 w;
    s32 k;
    Unit *e;
    s32 a;
    s32 b;
    s32 x;
    s32 y;
    s32 u0;
    s32 u1;
    s32 y2;
    f32 r;

    if (BitArrayTest_384320(&D_0048335C, 1) == 0) {
        return;
    }
    if (D_004833F8 == 0) {
        return;
    }
    res = NameTableFindByName_159fb0(GetDrawCtxNameTable_15de40(), D_00463F40, -1);
    if (res == 0) {
        return;
    }
    g = GetDrawCtx_15de80();
    GetCurrentSceneCamera_389d40()->GetPos(&cam);
    count = 0;
    for (i = 0; i < 5; i++) {
        tbl[i].unit = 0;
        tbl[i].dist = 0;
        p = (Unit *)D_004832AC;
        p = (Unit *)((u8 *)p + i * 0x9D0);
        if (p->active != 0) {
            tbl[i].unit = p;
            v.q = p->pos.q;
            tbl[i].dist = VecDistance_13d3d0(&v, &cam);
            count++;
        }
    }
    if (count <= 0) {
        return;
    }
    Qsort_132d08(tbl, count, 8, (void *)InsectCageMarkerCompareByDist_388ea0);
    alpha = (s32)(64.0f * Sinf_128fd0(D_004832E0)) + 0x80;
    DrawListAddTexLoad_1418c0(g, *res, 1.0f);
    w = DrawListBeginPrim_141b00(g);
    GsPktSetup2DState_3892a0(w);
    k = 4;
    do {
        e = tbl[k].unit;
        if (e == 0 || e->active == 0 || BitArrayTest_384320(e->name, 7) != 0) {
            continue;
        }
        pos.q = e->pos.q;
        pos.f.y = pos.f.y + MenuObjGetMarkerHeight_387170(e);
        if (e->flag984 != 0) {
            pos.f.y = pos.f.y + 1.0f;
        }
        if (ProjectToScreen_15d340(scr, &pos) == 0) {
            continue;
        }
        a = MenuObjInsectIsAdult_386c90(e, 0, 0, 0);
        b = MenuObjInsectGetSex_386cf0(e, 0, 0, 0);
        c = MenuObjInsectGetSatiety_386c00(e, 0, 0, 0);
        x = scr[0] - 0x150;
        y = scr[1] - 0xB0;
        if (D_004833F8 == 1) {
            rg2d_filter(RG2D_H(w), 1);
            rg2d_prims(RG2D_H(w), RG2D_SPRITE);
            rg2d_texture_node(RG2D_H(w), res);
            u0 = D_0047FCA8[b][0];
            u1 = D_0047FCA8[b][1];
            rg2d_rgbaq(RG2D_H(w), 0x80, 0x80, 0x80, 0x80);
            rg2d_uv(RG2D_H(w), u0, u1);
            rg2d_xy16(RG2D_H(w), x, y, 0);
            rg2d_uv(RG2D_H(w), u0 + 0x2A, u1 + 0x16);
            rg2d_xy16(RG2D_H(w), x + 0x2A0, y + 0x160, 0);
            u0 = D_0047FCA0[a][0];
            u1 = D_0047FCA0[a][1];
            rg2d_uv(RG2D_H(w), u0, u1);
            rg2d_xy16(RG2D_H(w), x, y + 0x140, 0);
            rg2d_uv(RG2D_H(w), u0 + 0x2A, u1 + 0x16);
            rg2d_xy16(RG2D_H(w), x + 0x2A0, y + 0x2A0, 0);
            rg2d_flush(RG2D_H(w));
        } else if (D_004833F8 == 2) {
            x = (u32)x - 0x40;
            rg2d_filter(RG2D_H(w), 1);
            rg2d_prims(RG2D_H(w), RG2D_SPRITE);
            rg2d_texture_node(RG2D_H(w), res);
            if (MenuObjInsectSatietyUnderCap_386bd0(e, 0, 0, 0) != 0) {
                rg2d_rgbaq(RG2D_H(w), (s32)(100.0f * Sinf_128fd0(D_004832E0)) + 0x80, 0x80, 0x80, 0x80);
            } else {
                rg2d_rgbaq(RG2D_H(w), 0x80, 0x80, 0x80, 0x80);
            }
            rg2d_uv(RG2D_H(w), 0x54, 0x22);
            rg2d_xy16(RG2D_H(w), x, y, 0);
            rg2d_uv(RG2D_H(w), 0x86, 0x34);
            rg2d_xy16(RG2D_H(w), x + 0x320, y + 0x120, 0);
            rg2d_uv(RG2D_H(w), 0xA8, 0xAE);
            rg2d_xy16(RG2D_H(w), x, y + 0x120, 0);
            rg2d_uv(RG2D_H(w), 0xDA, 0xB8);
            rg2d_xy16(RG2D_H(w), x + 0x320, y + 0x1C0, 0);
            if (MenuObjInsectSatietyUnderCap_386bd0(e, 0, 0, 0) != 0) {
                rg2d_rgbaq(RG2D_H(w), 0x80, 0x80, 0x80, alpha);
            }
            x = (u32)x + 0x20;
            y2 = y + 0x140;
            r = (f32)c / 100.0f;
            if (1.0f <= r) {
                r = 1.0f;
            }
            rg2d_uv(RG2D_H(w), 0xAA, 0xBC);
            rg2d_xy16(RG2D_H(w), x, y2, 0);
            rg2d_uv(RG2D_H(w), 0xD8, 0xC2);
            rg2d_xy16(RG2D_H(w), x + ((s32)(47.0f * r) << 4), y2 + 0x60, 0);
            rg2d_flush(RG2D_H(w));
        }
    } while (--k >= 0);
    DrawListEndPrim_141a20(g);
}
