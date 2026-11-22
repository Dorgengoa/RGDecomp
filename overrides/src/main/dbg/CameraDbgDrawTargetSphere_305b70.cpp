/* rg-override: replaces game/src/main/dbg/CameraDbgDrawTargetSphere_305b70.cpp sha256 2f7ecae849ed35646e1f709eeb62808793fbc5b2b32bba4bae8560c575e9a779
 * why: emufinal lane fx2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
#include "types.h"
#include "port/rg2d.h"

struct C192 {
    u8 pad000[0xC0];
    VC_VPTR_MEMBER;
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    s32 v40(void * a0) { return VCM(s32, (void *, void *), 0xA8, a0); }
};

extern "C" void * GetCurrentScene_1f5be0(void);
extern "C" s32 GetDrawCtx_15de80(void);
extern "C" s32 DrawListBeginPrim_141b00(s32);
extern "C" void DbgDrawSphere_1cc7e0(s32, void *, s32, f32);
extern "C" void DrawListEndPrim_141a20(s32);
typedef rg_u128 u128;

/* Decoded by the pass-11 symbolic executor (build/w1_gen11.py):
   stores in listing order, return value read off $v0 at the jr,
   field types by ACCESS WIDTH.  The BUILD arbitrates -- this unit
   is here because its bytes are retail's bytes. */

struct Obj0;

struct Obj0 {
    u8 pad000[0x4344];
    s32 m4344;
};

extern "C" void CameraDbgDrawTargetSphere_305b70(s32 p0, s32 p1, f32 fa0)
{
    u128 v50;
    struct Obj0 *r0;
    s32 t0;
    s32 r2;
    s32 r3;

    r0 = (struct Obj0 *)GetCurrentScene_1f5be0();
    t0 = r0->m4344;
    if (t0 == 0) {
        ((struct C192 *)p0)->v40(&v50);
        r2 = GetDrawCtx_15de80();
        r3 = DrawListBeginPrim_141b00(r2);
        rg2d_textured(RG2D_H(r3), 0);
        rg2d_origin_mode(RG2D_H(r3), 1);
        rg2d_blend_on(RG2D_H(r3), 1);
        rg2d_blend_mode(RG2D_H(r3), 1);
        rg2d_atest_on(RG2D_H(r3), 1);
        rg2d_zwrite_mask(RG2D_H(r3), 0);
        rg2d_ztest_on(RG2D_H(r3), 1);
        DbgDrawSphere_1cc7e0(r3, &v50, p1, fa0);
        DrawListEndPrim_141a20(r2);
        return;
    }
}
