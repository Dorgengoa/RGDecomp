/* rg-override: replaces game/src/main/gfx/DrawListBeginPlaneShadowPass_147b80.c sha256 911e6594ad3baa2728b0ef15298c7f3d5e62f1919317df9108c6d5a4042e72e8
 * why: emufinal lane api2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_DrawListBeginPlaneShadowPass_147b80 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"


typedef struct {
    f32 x;
    f32 y;
    f32 z;
    f32 w;
} V4_147;

typedef struct {
    V4_147 r[3];
} M34_147;

typedef struct {
    s32 a50;
    s32 a54;
    s32 a58;
    s32 a5C;
    s32 a60;
    s32 a64;
    s32 a68;
    s32 a6C;
    s32 a70;
    s32 a74;
    s32 a78;
    s32 a7C;
    s32 a80;
} P147;

typedef struct {
    __extension__ unsigned short lo : 4;
    unsigned short mid : 6;
    unsigned short hi : 6;
} __attribute__((aligned(2))) BF147;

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

void DrawListBeginPlaneShadowPass_147b80(u8 *arg0, u8 *arg1)
{
    P147 prm __attribute__((aligned(16)));
    u8 *h;
    s32 cnt;
    s32 n;
    s32 flag;
    s32 obj;
    u16 old;

    h = ((u8 *)DrawListGetCurBuf_142790((void *)arg0));
    if (h == 0) {
        return;
    }
    cnt = *(s32 *)(h + 0x28) + (*(s32 *)(h + 0x2C) << 4);
    if (cnt == 0) {
        return;
    }
    n = DrawPktBuildPlaneShadowMtx_147eb0(arg0, cnt, arg1, 1);
    if (n <= 0) {
        return;
    }
    MemStackAllocQw_14d950(h, n);
    rg_fl_sub_next(arg0, (u32)(cnt));
    *(s32 *)(arg0 + 0x3890) = 1;
    ((V4_147 *)(arg0 + 0x38A0))[0] = ((V4_147 *)arg1)[0];
    ((V4_147 *)(arg0 + 0x38A0))[1] = ((V4_147 *)arg1)[1];
    ((V4_147 *)(arg0 + 0x38A0))[2] = ((V4_147 *)arg1)[2];
    NameTableCopyNode_15ad70(arg0 + 0x38D0, arg1 + 0x30);
    NameTableCopyNode_15ad70(arg0 + 0x3938, arg1 + 0x98);
    *(s32 *)(arg0 + 0x39A0) = *(s32 *)(arg1 + 0x100);
    *(s32 *)(arg0 + 0x39A4) = *(s32 *)(arg1 + 0x104);
    *(s32 *)(arg0 + 0x39A8) = *(s32 *)(arg1 + 0x108);
    NameTableCopyNode_15ad70(arg0 + 0x39B0, arg1 + 0x110);
    *(f32 *)(arg0 + 0x3A18) = *(f32 *)(arg1 + 0x178);
    *(V4_147 *)(arg0 + 0x3A20) = *(V4_147 *)(arg1 + 0x180);
    flag = 0;
    if (*(s16 *)(arg1 + 0x32) != DrawEnvGetWidth_1451e0(arg0) || *(s16 *)(arg1 + 0x34) != DrawEnvGetHeight_1451d0(arg0)) {
        flag = 1;
    }
    DrawEnvPush_144830(arg0);
    DrawEnvSetFrameFromDesc_144fe0(arg0, arg1 + 0x30, 0);
    if (flag != 0) {
        old = *(u16 *)(arg1 + 0xD2);
        ((BF147 *)(arg1 + 0xD2))->mid = 0x31;
        DrawEnvSetZbufFromDesc_144f70(arg0, arg1 + 0x98);
    }
    ViewReapplyCameraRec_142e90(arg0);
    DrawListAddEnv_1421d0(arg0);
    obj = ((s32)DrawListBeginPrim_141b00(arg0));
    rg2d_zwrite_mask(obj, 1);
    rg2d_ztest(obj, 0);
    rg2d_atest_on(obj, 0);
    rg2d_blend_on(obj, 0);
    rg2d_textured(obj, 0);
    rg2d_raw_open(obj);
    prm.a60 = 0;
    prm.a80 = 1;
    prm.a70 = *(s16 *)(arg1 + 0x32) << 4;
    prm.a64 = 0;
    prm.a74 = *(s16 *)(arg1 + 0x34) << 4;
    prm.a58 = prm.a54 = prm.a50 = 0x80;
    prm.a68 = 0;
    prm.a78 = 0;
    prm.a6C = 0;
    prm.a7C = 0;
    prm.a5C = 0;
    rg2d_sprite(obj, &prm);
    rg2d_raw_commit(obj);
    DrawListEndPrim_141a20(arg0);
}
