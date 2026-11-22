/* rg-override: replaces game/src/main/gfx/LetterboxDraw_277ff0.c sha256 3e6e64e39c7f4f347c4b04b96fbfb9745cb43505eb32a94d8eb5c3f542e99e27
 * why: emufinal lane fx2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_LetterboxDraw_277ff0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"
#pragma optimization_level 3
#pragma opt_common_subs off
#pragma opt_propagation off

/* ---- mechanical m2c draft (lane u31) -------------------------------------
   Produced by build/u31/gendraft.py from m2c --valid-syntax.  This is a
   STARTING POINT, not a match: every M2C_* macro below marks something m2c
   could not type or could not translate.  Replace them as the unit is worked.
   -------------------------------------------------------------------- */
typedef rg_u128 u128;
typedef rg_s128 s128;
typedef s32 M2C_UNK;
typedef s8  M2C_UNK8;
typedef s16 M2C_UNK16;
typedef s32 M2C_UNK32;
typedef s64 M2C_UNK64;
#define M2C_FIELD(expr, type_ptr, offset) (*(type_ptr)((s8 *)(expr) + (offset)))
#define M2C_BITWISE(type, expr) ((type)(expr))
#define M2C_LWL(expr) (expr)
#define M2C_FIRST3BYTES(expr) (expr)
#define M2C_UNALIGNED32(expr) (expr)
#define M2C_ERROR(desc) (0)
#define M2C_TRAP_IF(cond) (0)
#define M2C_BREAK(x) (0)
#define M2C_SYNC() (0)
#define GLUE_F64(a, b) (0.0)
#define MULT_HI(a, b) (0)
#define MULTU_HI(a, b) (0)
#define DMULT_HI(a, b) (0)
#define DMULTU_HI(a, b) (0)
#define CLZ(x) (0)
#define REVERSE_BITS(x) (0)
#define ROTATE_RIGHT(x, shift) (0)
#define BSWAP32(x) (0)
#define BSWAP16(x) (0)
#define BSWAP16X2(x) (0)
#define M2C_CARRY 0
#define M2C_OVERFLOW(a) (0)
#define M2C_MEMCPY_ALIGNED memcpy
#define M2C_MEMCPY_UNALIGNED memcpy
#define M2C_STRUCT_COPY memcpy

/*rgp*/                 /* extern */
/*rgp*/                 /* extern */
/*rgp*/                 /* extern */
/*rgp*/                 /* extern */
/*rgp*/                 /* extern */
/*rgp*/                 /* extern */
/*rgp*/                 /* extern */
/*rgp*/                 /* extern */
/*rgp*/               /* extern */
/*rgp*/                /* extern */
/*rgp*/ /* extern */
/*rgp*/       /* extern */
/*rgp*/                          /* extern */
/*rgp*/                 /* extern */
/*rgp*/                          /* extern */
/*rgp*/                              /* extern */
/*rgp*/               /* extern */
/*rgp*/                              /* extern */
/*rgp*/                              /* extern */
/*rgp*/                    /* extern */
/*rgp*/                                 /* extern */
/*rgp*/                                 /* extern */

void LetterboxDraw_277ff0(s8 *arg0) {
    s32 temp_20;
    s32 temp_16;
    s32 temp_17;
    s32 temp_19;
    __attribute__((aligned(16))) unsigned char rgp_blk1[sizeof(union { char m0[0x0 + sizeof(M2C_UNK[25])]; char m1[0x68]; char m2[0x8]; })];
    s32 temp_2;
    s32 c;

    if ((((unsigned char)LetterboxIsEnabled_277fe0((void *)arg0)) != 0) && !(M2C_FIELD(arg0, f32 *, 0xC) <= 0.0f)) {
        temp_20 = GetDrawCtx_15de80();
        temp_19 = (s32) ((f32) M2C_FIELD(arg0, s32 *, 0x18) * M2C_FIELD(arg0, f32 *, 0xC));
        NameTableNodeCtor_15ae50((*(M2C_UNK (*)[25])(rgp_blk1 + 0x0)));
        if (temp_19 != 0) {
            DrawEnvGetFrameTexDesc_144cc0(temp_20, (*(M2C_UNK (*)[25])(rgp_blk1 + 0x0)));
        }
        temp_17 = DrawEnvGetWidth_1451e0(temp_20);
        temp_16 = DrawEnvGetHeight_1451d0(temp_20);
        temp_2 = ((s32)DrawListBeginPrim_141b00(temp_20));
        rg2d_origin_mode(temp_2, 0);
        rg2d_textured(temp_2, 0);
        rg2d_zwrite_mask(temp_2, 1);
        rg2d_blend_on(temp_2, 0);
        rg2d_atest_on(temp_2, 0);
        rg2d_ztest_on(RG2D_H(temp_2), 0);
        if (temp_19 != 0) {
            rg2d_filter(temp_2, 0);
            rg2d_textured(temp_2, 1);
            rg2d_use_uv(temp_2, 1);
            rg2d_prims(temp_2, RG2D_SPRITE);
            rg2d_texture_node(temp_2, (*(M2C_UNK (*)[25])(rgp_blk1 + 0x0)));
            c = 0x80;
            rg2d_rgbaq(temp_2, c, c, c, c);
            c = 8;
            rg2d_uv16(temp_2, c, c);
            rg2d_xy(temp_2, 0, temp_19, 0);
            rg2d_uv16(temp_2, ((temp_17 - 1) * 0x10) + 8, ((temp_16 - 1) * 0x10) + 8);
            rg2d_xy(temp_2, temp_17 - 1, temp_16 - 1 + temp_19, 0);
            rg2d_flush(temp_2);
        }
        rg2d_textured(temp_2, 0);
        rg2d_filter(temp_2, 0);
        rg2d_prims(temp_2, RG2D_SPRITE);
        rg2d_rgbaq(temp_2, 0, 0, 0, 0x80);
        rg2d_xy(temp_2, 0, 0, 0);
        rg2d_xy(temp_2, temp_17 - 1, temp_19 + (s32) (M2C_FIELD(arg0, f32 *, 0xC) * M2C_FIELD(arg0, f32 *, 0)), 0);
        rg2d_xy(temp_2, 0, temp_19 + (temp_16 - (s32) (M2C_FIELD(arg0, f32 *, 0xC) * M2C_FIELD(arg0, f32 *, 4))), 0);
        rg2d_xy(temp_2, temp_17 - 1, temp_16 - 1, 0);
        rg2d_flush(temp_2);
        DrawListEndPrim_141a20(temp_20);
    }
}
