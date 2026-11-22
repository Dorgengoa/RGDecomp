/* rg-override: replaces game/src/main/gs/DrawEnvSetFrameFromDesc_144fe0.c sha256 55d4c11c83d0561374984c890e913788662c437ea7f7c3105232ae91a43c990b
 * why: native renderer "API cut" step 4 (docs/NATIVE-RENDER.md "Targets", lane tgt4 2026-11-14;
 * RG_NR_TGT >= 1, default off): a name-table buffer bound as a draw environment's colour buffer creates / places
 * its named target (nr_target_from_node does nothing at level 0); otherwise unchanged. */
/* rgp:protos */
#define RGP_SELF_DrawEnvSetFrameFromDesc_144fe0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"
#define TEXA_SHUF_MARK 0x10000   /* [port] (flist finish r2) bit 16 of the TEXA word: the shuffle marker (passed in ta0's place) */

/* 0x38 is read two ways: an explicit (u32)(h38 & 0x3FFF) >> 5 off a u16
   (andi/srl -- the (u32) is what makes it srl and not sra), and u64
   bitfields (dsll32/dsrl32 pairs; ld for the field that straddles bit 16,
   lhu 0x3A for the one that does not). */
struct Bits {
    __extension__ unsigned int b00 : 14;
    unsigned int b14 : 6;
    unsigned int b20 : 6;
} __attribute__((aligned(8)));

union U38 {
    u16 h38;
    struct Bits f;
};

struct Obj1 {
    u8  pad000[4];
    s16 m04;
    u8  pad006[0x32];
    union U38 u38;
};

struct Obj0 {
    u8   pad000[0x270];
    void *m270;
};

/*rgp*/

extern unsigned int nr_target_from_node(const void *node, int depth);   /* src/native/render/nr_target.h */
extern int nr_tgt_level(void);

void DrawEnvSetFrameFromDesc_144fe0(struct Obj0 *p0, struct Obj1 *p1, s32 p2)
{
    if (p1 != 0) {
        unsigned int t = nr_target_from_node(p1, 0);   /* [port] the game's buffer object bound as a colour target: a named target */
        DrawEnvSetFrame_1575e0(p0->m270, ((u32)p1->u38.h38 & 0x3FFF) >> 5,
                     p1->u38.f.b14 << 6, p1->m04, p1->u38.f.b20, p2);
        if (nr_tgt_level() >= 3) {
            /* [port] (lane tgt5, RG_NR_TGT >= 3) the draw state names the target: its id in the frame word's
             * unused bits 9-15 (the environment's FRAME at +0x80; DrawEnvSetFrame keeps those bits) */
            u16 *fw = (u16 *)((u8 *)p0->m270 + 0x80);
            *fw = (u16)((*fw & 0x1FF) | ((t & 0x7F) << 9));
        }
    }
}

/* [port] (lane tgt6, RG_NR_TGT >= 4; docs/NATIVE-RENDER.md "Target operations") the classic CT16 channel shuffle
 * of a CT32 work buffer as ONE operation on the buffer: called by DrawListEndPlaneShadowPass_146cc0,
 * FocusFilterDrawMaybe_17c000 and CBlurTexBlurMaybe_1789e0 in place of their CT16 view (the buffer bound as 16-bit,
 * twice the height) and its 8-pixel column strips under the frame mask 0000FFFF.  The operation is one sprite over
 * the buffer, textured with the buffer itself 1:1, writing alpha only; the TEXA word names it (NR_TOP_SHUF in bits
 * 16-23, nr_target.h): per pixel alpha bits 2-7 = green bits 2-7.  TEXA is left as the strips left it. */
void nr_game_target_shuffle(void *ctx, void *node)
{
    u8 tmp[0x80] __attribute__((aligned(16)));
    void *d;
    s32 w = *(s16 *)((u8 *)node + 2), h = *(s16 *)((u8 *)node + 4);
    NameTableNodeCtor_15ae50(tmp);
    NameTableCopyNode_15ad70(tmp, node);
    GsTex1SetFilter_15ac10(tmp, 0);
    DrawEnvSetFrameFromDesc_144fe0(ctx, node, 0);
    DrawListAddEnv_1421d0(ctx);
    d = DrawListBeginPrim_141b00(ctx);
    rg2d_origin_mode(d, 0);
    rg2d_disable_tests(d);
    rg2d_filter(d, 0);
    rg2d_textured(d, 1);
    rg2d_frame_mask(d, 2);
    rg2d_prims(d, RG2D_SPRITE);
    rg2d_texa(RG2D_H(d), TEXA_SHUF_MARK, 0, 0x80);   /* [port] (flist finish r2) the same word as before: ta1 0x80, and bit 16 = the renderer's shuffle marker (NR_TOP_TEXA(NR_TOP_SHUF), nr_target.h), not a TEXA field */
    rg2d_texture_node(d, tmp);
    rg2d_rgbaq(d, 0x80, 0x80, 0x80, 0x80);
    rg2d_uv16(d, 8, 8);
    rg2d_xy(d, 0, 0, 0);
    rg2d_uv16(d, (w << 4) + 8, (h << 4) + 8);
    rg2d_xy(d, w, h, 0);
    rg2d_texa(d, 0x0, 0, 0x80);
    rg2d_flush(d);
    DrawListEndPrim_141a20(ctx);
}
