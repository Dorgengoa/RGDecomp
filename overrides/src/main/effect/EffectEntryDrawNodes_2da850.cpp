/* rg-override: replaces game/src/main/effect/EffectEntryDrawNodes_2da850.cpp sha256 92e5f44661d6161852a78fafaebcbaa35122e1bd8119d340df775ec7078651d0
 * why: emufinal lane world2d: GsPkt builder calls rewritten on the native 2D API rg2d (contract C1) */
/* rgp:protos */
#line 1
#include "types.h"
#include "port/rg2d.h"
#undef NULL
#define NULL 0

class O {
public:
    u8 pad[0x190];
    VC_VPTR_MEMBER;
    
    void f10() { VCM0(void, 0x10); }
    void f14(s32 a0, u8 * a1, s32 a2) { VCM(void, (void *, s32, u8 *, s32), 0x14, a0, a1, a2); }
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    s32 f60() { return VCM0(s32, 0x60); }
    s16 f64() { return VCM0(s16, 0x64); }
};

typedef struct Node {
    struct Node *next;
    u8 pad4[0xC];
    O *obj;
} Node;

extern "C" {
extern void DrawListAddTexLoad_1418c0(s32, s32, f32);
extern void DrawListEndPrim_141a20(s32);
extern s32 DrawListBeginPrim_141b00(s32);
extern void DrawListGetStats_148940(s32, s32 *, s32 *, s32 *, s32 *);
extern s32 NameTableFindByName_159fb0(s32, u8 *, s32);
extern s32 GetDrawCtxNameTable_15de40();
extern s32 GetDrawCtx_15de80(void);
extern f32 D_0047D288;
}

static inline O **next(u8 *a)
{
    Node *c;
    Node *nx;
    O **e;

    c = *(Node **)(a + 4);
    if (c == NULL) {
        e = NULL;
    } else {
        e = &c->obj;
        nx = c->next;
        *(Node **)(a + 4) = nx;
        if (nx == NULL) {
            *(s32 *)(a + 8) = 1;
        }
    }
    return e;
}

extern "C" void EffectEntryDrawNodes_2da850(u8 *a)
{
    s32 n;
    Node *p;
    s32 h;
    s32 r20;
    s32 r19;
    s16 mode;
    O **e;
    s32 x6C;
    s32 x68;
    s32 x64;
    s32 x60;

    if (*(s16 *)(a + 0xBA) & 2) {
        return;
    }
    p = *(Node **)a;
    if (p == NULL) {
        n = 0;
    } else {
        n = 1;
        for (p = p->next; p != NULL; p = p->next) {
            n++;
        }
    }
    if (n <= 0) {
        return;
    }
    h = GetDrawCtx_15de80();
    DrawListAddTexLoad_1418c0(h, *(s16 *)(a + 0x14), 1.0f);
    if (*(Node **)(a + 4) == NULL) {
        *(Node **)(a + 4) = *(Node **)a;
        *(s32 *)(a + 8) = 0;
    }
    mode = *(s16 *)(a + 0xC);
    if (mode == 0) {
        for (;;) {
            e = next(a);
            if (e == NULL) {
                break;
            }
            DrawListGetStats_148940(h, &x6C, &x68, &x64, &x60);
            if (!((f32)x68 < D_0047D288 * (f32)x60)) {
                break;
            }
            if (*e != NULL) {
                (*e)->f10();
            }
        }
    } else if (mode == 1) {
        r20 = NameTableFindByName_159fb0(GetDrawCtxNameTable_15de40(), a + 0x5E, *(s16 *)(a + 0x14));
        if (*(s32 *)(a + 0x94) & 2) {
            return;
        }
        for (;;) {
            e = next(a);
            if (e == NULL) {
                break;
            }
            DrawListGetStats_148940(h, &x6C, &x68, &x64, &x60);
            if (!((f32)x68 < D_0047D288 * (f32)x60)) {
                break;
            }
            if (*e != NULL && !(*(s32 *)(a + 0x94) & 0x10) && (*e)->f60() != 0 && (*e)->f64() > 0) {
                r19 = DrawListBeginPrim_141b00(h);
                if (*(s32 *)(a + 0x94) & 4) {
                    rg2d_blend_on(RG2D_H(r19), 0);
                } else {
                    rg2d_blend_on(RG2D_H(r19), 1);
                    rg2d_blend_mode(RG2D_H(r19), *(s32 *)(a + 0x98));
                    rg2d_atest_on(RG2D_H(r19), 0);
                }
                if (*(s32 *)(a + 0x94) & 8) {
                    rg2d_zwrite_mask(RG2D_H(r19), 0);
                } else {
                    rg2d_zwrite_mask(RG2D_H(r19), 1);
                }
                rg2d_zwrite_mask(RG2D_H(r19), 1);
                rg2d_frame_mask(RG2D_H(r19), 1);
                rg2d_filter(RG2D_H(r19), 1);
                rg2d_textured(RG2D_H(r19), 1);
                if (*(s32 *)(a + 0x94) & 8) {
                    rg2d_ztest_on(RG2D_H(r19), 0);
                } else {
                    rg2d_ztest_on(RG2D_H(r19), 1);
                }
                (*e)->f14(r19, a + 0xC, r20);
                rg2d_flush(RG2D_H(r19));
                DrawListEndPrim_141a20(h);
            }
        }
    }
    *(Node **)(a + 4) = NULL;
    *(s32 *)(a + 8) = 0;
}
