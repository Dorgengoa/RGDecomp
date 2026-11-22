/* rg-override: replaces game/src/main/gfx/ScreenTexOverlayWriteSpriteMaybe_16a890.c sha256 1ed2855a2be42f1830a37f7b6040fe949e866537fd240e238940d779c0adfb24
 * why: native renderer (docs/NATIVE-RENDER.md "Offscreen composite"): the composite sprite is built by the semantics
 * of its VU1 program (nr_comp_sprite_raw: its strips as typed items of the raw session the caller opened with
 * rg2d_raw_open).  (emufinal lane fx2d) hand-final, no longer generated: the packet form (GsPktReserveQwords, the
 * VU1 upload + MSCAL fall-back, RG_NR_COMP_STALE0) is deleted; a sprite the native path refuses (no raw journal,
 * clip box unknown, emulated render mode) is not drawn and is counted (nr_comp sprites_vu; 0 on every route). */
/* rgp:protos */
#define RGP_SELF_ScreenTexOverlayWriteSpriteMaybe_16a890 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"
#pragma opt_propagation off

/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/

/* the composite sprite without VU1 (src/native/render/nr_scene.c): the floats the original uploaded to VU qw140-143
 * (z / w lanes 0: no packet buffer) go to nr_comp_sprite_raw, which adds the strips the VU program 0x445C60 would
 * kick to the builder's raw session; -1 = not drawn (counted there) */
int nr_comp_sprite_raw(u32 ctx, const f32 *r, void *pkt);
void ScreenTexOverlayWriteSpriteMaybe_16a890(s32 arg0, s32 *arg1, s32 *arg2)
{
    s32 sess = GetDrawCtx_15de80();
    s32 dxW = DrawEnvGetCenterX_145130(sess) * 16;
    s32 dxH = DrawEnvGetCenterY_145120(sess) * 16;
    s32 dyW = -dxW + DrawEnvGetWidth_1451e0(sess) * 8;
    s32 dyH = -dxH + DrawEnvGetHeight_1451d0(sess) * 8;
    f32 r[16];
    r[0] = (f32)(arg1[1] + dxW) / 16.0f; r[1] = (f32)(arg1[0] + dxH) / 16.0f; r[2] = 0.0f; r[3] = 0.0f;
    r[4] = (f32)(arg1[3] + dxW) / 16.0f; r[5] = (f32)(arg1[2] + dxH) / 16.0f; r[6] = 0.0f; r[7] = 0.0f;
    r[8] = (f32)dyW / 16.0f; r[9] = (f32)dyH / 16.0f; r[10] = 0.0f; r[11] = 0.0f;
    r[12] = (f32)arg2[0] / 16.0f; r[13] = (f32)arg2[1] / 16.0f; r[14] = 0.0f; r[15] = 0.0f;
    nr_comp_sprite_raw((u32)sess, r, RG2D_H((u32)arg0));   /* (the builder; zero-extended in the x64 exe) */
}
