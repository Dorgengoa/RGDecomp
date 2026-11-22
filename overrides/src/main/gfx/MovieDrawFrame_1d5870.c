/* rg-override: replaces game/src/main/gfx/MovieDrawFrame_1d5870.c sha256 f5050deaf3ac9973561eb7b3d7b141b76cb45a59b67bf6472de14b455b14231e
 * why: emufinal lane av (R19): the movie frame drawn from its native texture (contract C4 handle,
 *      rg2d_texture_handle) on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py
 *      did the 1:1 GsPkt renames); the texture load of the movie's node (DrawListAddTexLoad_1418c0) stays. */
/* rgp:protos */
#define RGP_SELF_MovieDrawFrame_1d5870 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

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
/*rgp*/        /* extern */
/*rgp*/                 /* extern */
/*rgp*/                 /* extern */
/*rgp*/                 /* extern */
/*rgp*/                   /* extern */
/*rgp*/                /* extern */
/*rgp*/ /* extern */
/*rgp*/       /* extern */
/*rgp*/                          /* extern */
/*rgp*/                 /* extern */
/*rgp*/            /* extern */
/*rgp*/                          /* extern */
/*rgp*/                              /* extern */
/*rgp*/                                 /* extern */
/*rgp*/                       /* extern */
extern s16 *D_004817A8;
extern unsigned rg_movie_g_tex(void); /* src/movie/movie_game.h: the movie's native texture (C4) */
extern u8 D_004B3210[4];
extern u8 D_004B3214[0x400];

typedef struct { u8 pad[0x17920]; u8 m17920[0x50]; s32 m17970; s32 m17974; } O001d5870;

void MovieDrawFrame_1d5870(O001d5870 *arg0) {
        s16 arg_h0;

    s32 temp_2_4;
    s32 temp_2;
    s32 temp_2_2;
    s32 var_21;
    s32 temp_2_3;
    s32 var_17;
    s32 temp_17;
    s32 temp_16;
    s32 var_16;
    s32 var_22;

    if (D_004817A8 != NULL) {
        temp_2 = GetDrawCtx_15de80();
        DrawListAddTexLoad_1418c0(temp_2, *D_004817A8, 1.0f);
        temp_2_2 = ((s32)DrawListBeginPrim_141b00(temp_2));
        rg2d_blend_on(temp_2_2, 1);
        rg2d_blend_mode(temp_2_2, 1);
        rg2d_atest_on(temp_2_2, 1);
        rg2d_atest(temp_2_2, 1, 0);
        rg2d_ztest_on(RG2D_H(temp_2_2), 0);
        rg2d_zwrite_mask(temp_2_2, 1);
        rg2d_filter(temp_2_2, 0);
        rg2d_blend_on(temp_2_2, 0);
        rg2d_textured(temp_2_2, 0);
        rg2d_prims(temp_2_2, RG2D_SPRITE);
        rg2d_rgbaq(temp_2_2, 0, 0, 0, 0x80);
        var_17 = 0;
        do {
            var_16 = 0;
loop_3:
            rg2d_xy(temp_2_2, var_17, var_16, 0);
            rg2d_xy(temp_2_2, var_17 + 0x20, var_16 + 0x20, 0);
            var_16 += 0x20;
            if (var_16 < 0x1C0) {
                goto loop_3;
            }
            var_17 += 0x20;
        } while (var_17 < 0x200);
        rg2d_flush(temp_2_2);
        temp_17 = (*(s32 *)D_004B3210);
        temp_16 = (*(s32 *)D_004B3214);
        var_21 = (0x200 - temp_17) / 2;
        var_22 = (0x1C0 - temp_16) / 2;
        rg2d_filter(temp_2_2, 0);
        rg2d_textured(temp_2_2, 1);
        rg2d_prims(temp_2_2, RG2D_SPRITE);
        rg2d_texture_handle(RG2D_H(temp_2_2), rg_movie_g_tex()); /* (emufinal av, R19) the movie texture (C4) */
        rg2d_rgbaq(temp_2_2, 0x80, 0x80, 0x80, 0x80);
        rg2d_uv16(temp_2_2, 8, 8);
        rg2d_xy(temp_2_2, var_21 + arg0->m17970, var_22 + arg0->m17974, 0);
        rg2d_uv16(temp_2_2, ((temp_17 - 1) * 0x10) + 8, ((temp_16 - 1) * 0x10) + 8);
        rg2d_xy(temp_2_2, (arg0->m17970 + (var_21 + temp_17)) - 1, (arg0->m17974 + (var_22 + temp_16)) - 1, 0);
        rg2d_flush(temp_2_2);
        DrawListEndPrim_141a20(temp_2);
        ScreenFadeBlockDraw_177540((s8 *)arg0->m17920);
    }
}
