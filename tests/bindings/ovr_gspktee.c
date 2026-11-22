/* Bindings test for the gspktee lane: Level-5's GS packet builder (MAIN
 * 0x13E520..0x140000, linked in the SDK address band) and a few small
 * game-scope asm functions, ported as overrides.  Self-contained functions
 * only (no calls out to other game functions), checked against hand-computed
 * values.  This file is derived from the game's behaviour and, like
 * overrides/, is not covered by the repository's CC0 dedication. */
#include "types.h"
#include "bt.h"

extern void *DListNodeAdvance_42eb00(void *list, s32 n);
extern s32 MotionListIsFinished_171d90(void *list, s32 id);
extern void *MotionListFindSubEntry_172430(void *list, s32 id, s32 id2);
extern s32 EventVoicePendingPop_24e6b0(void *self);
extern s32 CharaTableEntryGetWaitFrameParam_2260c0(void *o, s32 n);
extern void MesWinAddCharY_274d10(void *base, s32 idx, s16 delta);
extern void MotionPlayerGetBlendMaybe_172ce0(void *player, void *out);
extern void *SurfaceParamFindByTriAttr_23a2b0(void *table, void *tri);
extern void VecCopy_1cbe30(void *dst, const void *src);

#define W32(b, o) (*(s32 *)((u8 *)(b) + (o)))
#define U32(b, o) (*(u32 *)((u8 *)(b) + (o)))
#define U64(b, o) (*(u64 *)((u8 *)(b) + (o)))
#if defined(_WIN64)
#define PTR(b, o) (*(u8 * RG_P32 *)((u8 *)(b) + (o))) /* x64: 4-byte pointer words in game objects (docs/X64-PLAN.md 0.8) */
#else
#line 32
#define PTR(b, o) (*(u8 **)((u8 *)(b) + (o)))
#endif
#line 33
#define F32(b, o) (*(f32 *)((u8 *)(b) + (o)))


int bt_ovr_gspktee(void)
{
    int fails = 0;

    /* 1-5 (RGBAQ, UV, XYZ pixel / float, RGBAQ vector) and 7 (BeginPrimAD + the tag patch): (emufinal fix r1) those
       builder functions are wrappers on the native 2D API now (rg2d.c, typed journal only, no packet bytes), so
       their packet-byte checks are gone; OpenGifTag and WriteAD still write the packet outside a typed segment */
    /* 6. OpenGifTag + 3 A+D qwords:
          prim word 0x156 -> PRIM bits 0x156 << 15 = 0xAB0000;
          tag hi = 3 << 28 | 0xAB0000 | 0x4000 (PRE) = 0x30AB4000;
          (the tag patch at the end is rg2d's now: not checked here) */
    /* (emufinal api2d r4) check 6 is gone too: GsPktOpenGifTag_13f3b0 / GsPktWriteAD_13ec80 were deleted with the
       GsPkt builder (include/port/rg2d.h replaces it; no compiled caller) */

    /* 8. DListNodeAdvance: a -> b -> c via +0x4 */
    {
        u8 a[8], b[8], c[8];
        PTR(a, 4) = b; PTR(b, 4) = c; PTR(c, 4) = 0;
        BT_EQ(fails, (u8 *)DListNodeAdvance_42eb00(a, 2) == c, 1);
        BT_EQ(fails, (u8 *)DListNodeAdvance_42eb00(a, 0) == a, 1);
        BT_EQ(fails, DListNodeAdvance_42eb00(a, 5) == 0, 1);
        BT_EQ(fails, DListNodeAdvance_42eb00(0, 3) == 0, BT_WRONG(1));   /* (api2d r4: the lane's control, was check 6) */
    }

    /* 9. motion list: list +4 -> n1 (id 3) -> n2 (id 9); entry = node + 0x10;
          state at entry +0x24; sub-list head at entry +0x48 */
    {
        u8 list[8], n1[0x80], n2[0x80], s1[0x20], s2[0x20];
        __builtin_memset(n1, 0, sizeof(n1));
        __builtin_memset(n2, 0, sizeof(n2));
        __builtin_memset(s1, 0, sizeof(s1));
        __builtin_memset(s2, 0, sizeof(s2));
        PTR(list, 4) = n1;
        PTR(n1, 0) = n2; W32(n1, 0xC) = 3; W32(n1, 0x10 + 0x24) = 4;
        PTR(n2, 0) = 0;  W32(n2, 0xC) = 9; W32(n2, 0x10 + 0x24) = 2;
        PTR(n2, 0x10 + 0x48) = s1;
        PTR(s1, 0) = s2; W32(s1, 0xC) = 100;
        PTR(s2, 0) = 0;  W32(s2, 0xC) = 200;
        BT_EQ(fails, MotionListIsFinished_171d90(list, 3), 1);
        BT_EQ(fails, MotionListIsFinished_171d90(list, -1), 1); /* -1 = first */
        BT_EQ(fails, MotionListIsFinished_171d90(list, 9), 0);
        BT_EQ(fails, MotionListIsFinished_171d90(list, 7), 0);
        BT_EQ(fails, (u8 *)MotionListFindSubEntry_172430(list, 9, 200) == s2 + 0x10, 1);
        BT_EQ(fails, MotionListFindSubEntry_172430(list, 9, 300) == 0, 1);
        BT_EQ(fails, MotionListFindSubEntry_172430(list, 3, 100) == 0, 1); /* empty sub-list */
    }

    /* 10. EventVoicePendingPop: queue [7, 8, 9] -> 7, [8, 9, -1], count 2 */
    {
        u8 q[0x48];
        __builtin_memset(q, 0, sizeof(q));
        W32(q, 0x44) = 3;
        W32(q, 0x24) = 7; W32(q, 0x28) = 8; W32(q, 0x2C) = 9;
        BT_EQ(fails, EventVoicePendingPop_24e6b0(q), 7);
        BT_EQ(fails, W32(q, 0x44), 2);
        BT_EQ(fails, W32(q, 0x24), 8);
        BT_EQ(fails, W32(q, 0x28), 9);
        BT_EQ(fails, W32(q, 0x2C), -1);
        W32(q, 0x44) = 0;
        BT_EQ(fails, EventVoicePendingPop_24e6b0(q), -1);
    }

    /* 11. CharaTableEntryGetWaitFrameParam: +0x3C + n*4, n in 0..1 */
    {
        u8 e[0x48];
        W32(e, 0x3C) = 11; W32(e, 0x40) = 22;
        BT_EQ(fails, CharaTableEntryGetWaitFrameParam_2260c0(e, 1), 22);
        BT_EQ(fails, CharaTableEntryGetWaitFrameParam_2260c0(e, 2), 0);
        BT_EQ(fails, CharaTableEntryGetWaitFrameParam_2260c0(e, -1), 0);
    }

    /* 12. MesWinAddCharY: s16 at +0xC8 + idx*8 */
    {
        u8 w[0x100];
        __builtin_memset(w, 0, sizeof(w));
        *(s16 *)(w + 0xC8 + 16) = 100;
        MesWinAddCharY_274d10(w, 2, -5);
        BT_EQ(fails, *(s16 *)(w + 0xC8 + 16), 95);
        MesWinAddCharY_274d10(w, 0x300, 1); /* out of range: no write */
        MesWinAddCharY_274d10(w, -1, 1);
        BT_EQ(fails, *(s16 *)(w + 0xC8), 0);
    }

    /* 13. MotionPlayerGetBlendMaybe: blend 0.25 -> 1 - 0.75^2 = 0.4375;
           node A key 1 of 2 (48-byte keys, +0x24) = 0.25, frame 1.5 -> 1.75 */
    {
        u8 p[0x40], out[0x18], na[0x20];
        u8 keys[96];
        __builtin_memset(p, 0, sizeof(p));
        __builtin_memset(out, 0xEE, sizeof(out));
        __builtin_memset(na, 0, sizeof(na));
        W32(p, 0x28) = 77;
        F32(p, 0x34) = 0.25f;
        PTR(p, 0xC) = na;
        W32(p, 0x14) = 1;
        F32(p, 0x18) = 1.5f;
        PTR(p, 0x10) = 0;
        PTR(na, 0x18) = keys;
        W32(na, 0x14) = 2;
        F32(keys, 48 + 0x24) = 0.25f;
        MotionPlayerGetBlendMaybe_172ce0(p, out);
        BT_EQ(fails, W32(out, 0x0), 77);
        BT_FBITS(fails, F32(out, 0x4), 0.4375f);
        BT_EQ(fails, PTR(out, 0x8) == na + 0x10, 1);
        BT_FBITS(fails, F32(out, 0xC), 1.75f);
        BT_EQ(fails, PTR(out, 0x10) == 0, 1);
        BT_EQ(fails, U32(out, 0x14), 0xEEEEEEEEu); /* untouched without node B */
    }

    /* 14. SurfaceParamFindByTriAttr: keys 3, 5, then terminator -1 */
    {
        u8 tab[0x30], tri[0x44];
        W32(tab, 0x00) = 3; W32(tab, 0x10) = 5; W32(tab, 0x20) = -1;
        *(s16 *)(tri + 0x42) = 5;
        BT_EQ(fails, (u8 *)SurfaceParamFindByTriAttr_23a2b0(tab, tri) == tab + 0x10, 1);
        *(s16 *)(tri + 0x42) = 4; /* miss: the terminator record (retail quirk) */
        BT_EQ(fails, (u8 *)SurfaceParamFindByTriAttr_23a2b0(tab, tri) == tab + 0x20, 1);
        *(s16 *)(tri + 0x42) = -2;
        BT_EQ(fails, SurfaceParamFindByTriAttr_23a2b0(tab, tri) == 0, 1);
        BT_EQ(fails, SurfaceParamFindByTriAttr_23a2b0(tab, 0) == 0, 1);
    }

    /* 15. VecCopy: 16 bytes */
    {
        u32 s[4] __attribute__((aligned(16))) = { 1, 2, 3, 0xDEADBEEF };
        u32 d[4] __attribute__((aligned(16))) = { 0, 0, 0, 0 };
        VecCopy_1cbe30(d, s);
        BT_EQ(fails, d[3], 0xDEADBEEFu);
        BT_EQ(fails, d[0] + d[1] + d[2], 6);
    }

    return fails;
}
