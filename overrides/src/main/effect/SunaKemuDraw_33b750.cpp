/* rg-override: replaces game/src/main/effect/SunaKemuDraw_33b750.cpp sha256 5795428b0f191b7a30868044e6cba8d2fb4c56accc20f46cca82c87656fcd203
 * why: emufinal lane world2d: GsPkt builder calls rewritten on the native 2D API rg2d (contract C1) */
/* rgp:protos */
#line 1
#include "types.h"
#include "port/rg2d.h"

#define S32(p, o) (*(s32 *)((u8 *)(p) + (o)))
#define S16(p, o) (*(s16 *)((u8 *)(p) + (o)))
#define F32(p, o) (*(f32 *)((u8 *)(p) + (o)))

class Camera {
public:
    u8 pad000[0xC0];
    VC_VPTR_MEMBER;
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    void act(void *buf) { VCM(void, (void *, void *), 0xA4, buf); }
};

extern "C" {
extern void DrawListAddTexLoad_1418c0(s32, s32, f32);
extern void DrawListEndPrim_141a20(s32);
extern s32 DrawListBeginPrim_141b00(s32);
extern s32 GetDrawCtx_15de80(void);
extern void *ObjRecGetLiveObject_1c3bc0(void *, s32);
extern s32 GetCurrentScene_1f5be0(void);
extern void SunaKemuParticleDraw_33b8d0(void *, void *, s32);
}


extern "C" void SunaKemuDraw_33b750(void *arg0)
{
    u8 sp60[0x10] __attribute__((aligned(16)));
    s32 temp_2_3;
    s32 temp_2_4;
    void *var_16;
    s32 var_20;
    void *temp_2;
    Camera *temp_2_2;
    f32 zz;

    zz = 0.0f;
    if (F32(arg0, 0xE0) != zz) {
        temp_2 = (void *)(u32)GetCurrentScene_1f5be0();
        if (temp_2 != NULL) {
            temp_2_2 = (Camera *)ObjRecGetLiveObject_1c3bc0(temp_2, S32(temp_2, 0x4344));
            if (temp_2_2 != NULL) {
                temp_2_2->act(sp60);
                temp_2_3 = GetDrawCtx_15de80();
                DrawListAddTexLoad_1418c0(temp_2_3, S32(arg0, 0x14), 1.0f);
                temp_2_4 = DrawListBeginPrim_141b00(temp_2_3);
                rg2d_origin_mode(RG2D_H(temp_2_4), 1);
                rg2d_textured(RG2D_H(temp_2_4), 1);
                rg2d_blend_on(RG2D_H(temp_2_4), 1);
                rg2d_blend_mode(RG2D_H(temp_2_4), 1);
                rg2d_atest_on(RG2D_H(temp_2_4), 0);
                rg2d_gouraud(RG2D_H(temp_2_4), 1);
                rg2d_filter(RG2D_H(temp_2_4), 1);
                rg2d_zwrite_mask(RG2D_H(temp_2_4), 1);
                rg2d_frame_mask(RG2D_H(temp_2_4), -1);
                rg2d_ztest_on(RG2D_H(temp_2_4), 0);
                rg2d_use_uv(RG2D_H(temp_2_4), 1);
                var_16 = (u8 *)arg0 + 0x18;
                var_20 = 0;
                do {
                    if (S16(var_16, 0x10) > 0) {
                        SunaKemuParticleDraw_33b8d0(arg0, var_16, temp_2_4);
                    }
                    var_20 += 1;
                    var_16 = (u8 *)var_16 + 0x14;
                } while (var_20 < 0xA);
                DrawListEndPrim_141a20(temp_2_3);
            }
        }
    }
}
