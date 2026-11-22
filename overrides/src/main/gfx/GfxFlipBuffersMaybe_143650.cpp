/* rg-override: replaces game/src/main/gfx/GfxFlipBuffersMaybe_143650.cpp sha256 f4658809b59160fee3e9a8473aad627a1691bd8022dd3ca9ff715fd38be820ea
 * why: (emufinal lane flist, finish r2; CENSUS R1 / R12) the frame -> display copy without a GIF chain or DMA channel: the
 * copy's register list is kept as (value, register) pairs in the game's packet memory D_00490600 (rebuilt when the
 * game rebuilt its packet, and when the memory holds no pair list: an old save state) and handed to the GS input with
 * port/rg_disp.h rg_disp_copy; the draw environments go through rg_draw_env.  No libpkt, libdma or cache call.
 * The vsync pacing (GetVsyncCount_15df00 / WaitVsyncCount_15de90, the game's own frame-driver functions) is unchanged. */
/* rgp:hwaccess */ #include "port/hwaccess.h"
#line 1
/* rgp:protos */
#line 1
#include "types.h"

typedef rg_u128 u128;

typedef struct GsFrame {
    __extension__ unsigned short FBP:9;
    unsigned short p0:7;
    unsigned char FBW:6;
    unsigned char p1:2;
    unsigned char  : 0, PSM:6;
    unsigned char p2:2;
    unsigned int FBMSK:32;
} __attribute__((aligned(8))) GsFrame;

typedef struct GsZbuf {
    __extension__ unsigned int ZBP:9;
    unsigned int p0:15;
    unsigned int PSM:4;
    unsigned int p1:4;
    unsigned int  : 0, ZMSK:1;
    unsigned int p2:31;
} __attribute__((aligned(8))) GsZbuf;

typedef struct GsXy {
    __extension__ unsigned short OFX:16;
    unsigned short  : 0, p0:16;
    unsigned short  : 0, OFY:16;
    unsigned short  : 0, p1:16;
} __attribute__((aligned(8))) GsXy;

typedef struct GsSc {
    __extension__ unsigned short SCAX0:11;
    unsigned short p0:5;
    unsigned short  : 0, SCAX1:11;
    unsigned short p1:5;
    unsigned short  : 0, SCAY0:11;
    unsigned short p2:5;
    unsigned short  : 0, SCAY1:11;
    unsigned short p3:5;
} __attribute__((aligned(8))) GsSc;

typedef struct GsTex0 {
    u64 TBP0:14;
    u64 TBW:6;
    u64 PSM:6;
    u64 TW:4;
    u64 TH:4;
    u64 TCC:1;
    u64 TFX:2;
    u64 CBP:14;
    u64 CPSM:4;
    u64 CSM:1;
    u64 CSA:5;
    u64 CLD:3;
} GsTex0;

typedef struct GsTex1 {
    u64 LCM:1;
    u64 p0:1;
    u64 MXL:3;
    u64 MMAG:1;
    u64 MMIN:3;
    u64 MTBA:1;
    u64 p1:9;
    u64 L:2;
    u64 p2:11;
    u64 K:12;
    u64 p3:20;
} GsTex1;

typedef struct Dispfb {
    __extension__ unsigned int FBP:9;
    unsigned int FBW:6;
    unsigned int PSM:5;
    unsigned int p0:12;
    unsigned int  : 0, DBX:11;
    unsigned int DBY:11;
    unsigned int p1:10;
} __attribute__((aligned(4))) Dispfb;

typedef struct Env40 {
    u32 pmode[2];
    u32 smode2[2];
    Dispfb dispfb;      /* 0x54 */
    u32 display[2];
    u32 bgcolor[2];
} Env40;

typedef struct GifTag {
    u64 a;
    u64 b;
} GifTag;

typedef struct Regs {
    GsFrame frame;      /* 0x80 */
    u64 frameaddr;
    GsZbuf zbuf;        /* 0x90 */
    u64 zbufaddr;
    GsXy xyoffset;      /* 0xA0 */
    u64 xyoffsetaddr;
    GsSc scissor;       /* 0xB0 */
    u64 scissoraddr;
    u64 r[8];           /* 0xC0 */
} Regs;

typedef struct Clear {
    u64 r[12];
} Clear;

typedef struct DrawEnv {
    GifTag tag;         /* 0x70 */
    Regs r;             /* 0x80 */
} DrawEnv;

typedef struct F2 {
    f32 a, b;
} F2;

typedef struct F4 {
    f32 x, y, z, w;
} F4;

typedef struct Db {
    s32 f0;
    s32 w;              /* 0x04 */
    s32 h;              /* 0x08 */
    s32 cx;             /* 0x0C */
    s32 cy;             /* 0x10 */
    s32 vw;             /* 0x14 */
    s32 vh;             /* 0x18 */
    s32 f1C;
    s32 f20;
    s32 wait;           /* 0x24 */
    s32 sync;           /* 0x28 */
    s32 f2C;
    s32 f30;
    s32 f34;
    s32 f38;
    F2 f3C;
    Env40 env;          /* 0x44 */
    GifTag tag;         /* 0x70 */
    Regs r;             /* 0x80 */
    Clear clear;        /* 0x100 */
    F4 col;             /* 0x160 */
    s32 f170;
    s32 f174;
    s32 f178;
    s32 f17C;
    s32 f180;
    s32 f184;
    s32 f188;
} Db;

typedef struct Tex {
    u8 pad[0x38];
    GsTex0 tex0;        /* 0x38 */
    GsTex1 tex1;        /* 0x40 */
    u8 pad48[0x28];
} Tex;

/* [port] (finish r2) the copy's register list in the packet memory (0xC80 bytes, as before): a header qword, then pairs */
typedef struct FlipCopy {
    u32 magic;          /* FLIPCOPY_MAGIC: the memory holds a pair list */
    s32 n;              /* pairs */
    u32 pad[2];
    u64 ad[2 * 199];    /* (value, register) */
} FlipCopy;
#define FLIPCOPY_MAGIC 0x50434C46u   /* 'FLCP' */
#define FLIPCOPY_MAX 199
/* GS registers of the copy (the A+D list the game built) */
enum { R_PRIM = 0x00, R_RGBAQ = 0x01, R_UV = 0x03, R_XYZ2 = 0x05, R_TEX0_1 = 0x06, R_TEX1_1 = 0x14, R_XYOFFSET_1 = 0x18,
       R_PRMODE = 0x1B, R_TEXA = 0x3B, R_TEXFLUSH = 0x3F, R_SCISSOR_1 = 0x40, R_ALPHA_1 = 0x42, R_TEST_1 = 0x47 };

typedef struct Obj {
    u8 pad0[0x270];
    Db *db;             /* 0x270 */
    u8 pad274[0xF00 - 0x274];
    s32 last;           /* 0xF00 */
    s32 late;           /* 0xF04 */
    u8 padF08[0xC];
    s32 dirty;          /* 0xF14 */
    s32 padF18;
    s32 busy;           /* 0xF1C */
    u8 padF20[0x3D2C - 0xF20];
    s32 skip;           /* 0x3D2C */
} Obj;

extern "C" {
s32 GetVsyncCount_15df00(void);
void WaitVsyncCount_15de90(s32, s32);
void NameTableNodeCtor_15ae50(Tex *);
void DrawEnvGetFrameTexDesc_144cc0(Obj *, Tex *);
void GsDbufPutEnv_144150(Obj *);
extern u64 D_0047DE30;
extern u64 D_0047DE38;
extern u8 D_00490600[];
extern s32 D_00481080;
extern s32 D_00481084;
extern s32 D_00481088;
extern s32 D_0048108C;

}
#include "port/rg_disp.h"   /* [port] (finish r2) */

static inline void fc_reset(FlipCopy *f)
{
    f->magic = FLIPCOPY_MAGIC;
    f->n = 0;
}
static inline void fc_add(FlipCopy *f, u32 reg, u64 v)   /* (one pair of the list; the game added it to its GIF packet) */
{
    if (f->n < FLIPCOPY_MAX) {
        f->ad[2 * f->n] = v;
        f->ad[2 * f->n + 1] = reg;
        f->n++;
    }
}

#pragma optimization_level 3
#pragma opt_dead_assignments off
/* [port] (emurt kern request) the flip's pacing as its own step (E2: the end of frame splits around the wait) */
extern "C" int rg_flip_pacing(void *vo, s32 *a, s32 *b)
{
    Obj *o = (Obj *)vo;
    Db *db;
    s32 now;

    db = o->db;
    now = GetVsyncCount_15df00();
    o->late = 0;
    if (now - o->last >= db->wait) {
        o->late = 1;
    }
    if (o->skip == 0) {
        if (o->late != 0 && db->sync != 0) {
            *a = now;
            *b = 1;
        } else {
            *a = o->last;
            *b = db->wait;
        }
        return 1;
    }
    return 0;
}
extern "C" void rg_flip_after_pacing(void *vo);
extern "C" void GfxFlipBuffersMaybe_143650(Obj *o)
{
    s32 a;
    s32 b;

    if (rg_flip_pacing(o, &a, &b))
        WaitVsyncCount_15de90(a, b);
    rg_flip_after_pacing(o);
}
extern "C" void rg_flip_after_pacing(void *vo)
{
    Obj *o = (Obj *)vo;
    Db *d2;
    s32 u;
    s32 now;
    s32 x0;
    s32 x1;
    s32 y0;
    s32 y1;
    s32 hx;
    s32 hy;
    Db *db;
    s32 hh;
    u64 v0;
    u64 v1;
    u64 vh;
    s32 t;
    s32 vw;
    s32 cx;
    s32 cy;
    u64 *p64;

    db = o->db;
    o->last = GetVsyncCount_15df00();
    o->busy = 1;
    FlipCopy *fc = (FlipCopy *)D_00490600;
    Db da __attribute__((aligned(16)));
    Tex ta __attribute__((aligned(16)));
    Db dbb __attribute__((aligned(16)));
    Tex tb __attribute__((aligned(16)));
    if (db->h == db->vh) {
        da = *db;
        da.r.frame.FBP = db->env.dispfb.FBP;
        da.r.frame.PSM = db->env.dispfb.PSM;
        da.r.zbuf.ZMSK = 1;
        rg_draw_env(&da.tag);
        NameTableNodeCtor_15ae50(&ta);
        DrawEnvGetFrameTexDesc_144cc0(o, &ta);
        ta.tex1.MMAG = 0;
        ta.tex1.MMIN = 0;
        ta.tex0.TFX = 1;
        d2 = o->db;
        hx = -(d2->h / 2);
        hy = -(d2->w / 2);
        x1 = hx + d2->h;
        y1 = hy + d2->w;
        ((u32)rg_logic_t0_count());
        x0 = hy + d2->cx;
        y0 = y1 + d2->cx;
        u = hx + d2->cy;
        hh = x1 + d2->cy;
        if (D_00481080 != y0 - x0 || D_00481084 != hh - u || fc->magic != FLIPCOPY_MAGIC) {
            D_00481080 = y0 - x0;
            D_00481084 = t = hh - u;
            fc_reset(fc);
            fc_add(fc, R_ALPHA_1, 0x64 | ((u64)0x80 << 32));
            fc_add(fc, R_TEST_1, 0x20002);
            fc_add(fc, R_TEXA, 0x80 | ((u64)0x80 << 32));
            fc_add(fc, R_TEX0_1, *(u64 *)&ta.tex0);
            fc_add(fc, R_TEX1_1, *(u64 *)&ta.tex1);
            fc_add(fc, R_PRMODE, 0x110);
            fc_add(fc, R_PRIM, 6);
            fc_add(fc, R_RGBAQ, ((u64)0x8080 << 16) | 0x8080);
            v0 = (u64)(u << 4) << 16;
            vh = (u64)(t << 4) << 16;
            v1 = (u64)(hh << 4) << 16;
            for (u = 0; x0 < y0; x0 += 16, u += 16) {
                fc_add(fc, R_UV, u << 4);
                fc_add(fc, R_XYZ2, (x0 << 4) | v0);
                fc_add(fc, R_UV, ((u + 16) << 4) | vh);
                fc_add(fc, R_XYZ2, ((x0 + 16) << 4) | v1);
            }
        }
        rg_disp_copy(fc->ad, fc->n);   /* [port] (finish r2) the copy (was the GIF chain's channel-2 send + syncs) */
        rg_draw_env(&db->tag);
    } else {
        dbb = *db;
        dbb.r.frame.FBP = db->env.dispfb.FBP;
        dbb.r.frame.PSM = db->env.dispfb.PSM;
        dbb.r.zbuf.ZMSK = 1;
        rg_draw_env(&dbb.tag);
        NameTableNodeCtor_15ae50(&tb);
        DrawEnvGetFrameTexDesc_144cc0(o, &tb);
        tb.tex1.MMAG = 1;
        tb.tex1.MMIN = 1;
        tb.tex0.TFX = 1;
        d2 = o->db;
        vw = db->vw;
        u = db->w;
        cx = d2->cx;
        cy = d2->cy;
        hh = db->h;
        x0 = cx - vw / 2;
        x1 = cx + vw / 2;
        y0 = cy - db->vh / 2;
        y1 = cy + db->vh / 2;
        ((u32)rg_logic_t0_count());
        if (D_00481080 != u || D_00481084 != hh || D_00481088 != db->vw || D_0048108C != db->vh || fc->magic != FLIPCOPY_MAGIC) {
            D_00481080 = u;
            D_00481084 = hh;
            D_00481088 = db->vw;
            D_0048108C = db->vh;
            fc_reset(fc);
            y0 <<= 4;
            x0 <<= 4;
            fc_add(fc, R_XYOFFSET_1, x0 | ((u64)y0 << 32));
            fc_add(fc, R_SCISSOR_1, ((u64)db->vw << 16) | ((u64)db->vh << 48));
            fc_add(fc, R_ALPHA_1, 0x64 | ((u64)0x80 << 32));
            fc_add(fc, R_TEST_1, 0x20002);
            fc_add(fc, R_TEXA, 0x80 | ((u64)0x80 << 32));
            fc_add(fc, R_TEX0_1, *(u64 *)&tb.tex0);
            fc_add(fc, R_TEX1_1, *(u64 *)&tb.tex1);
            fc_add(fc, R_PRMODE, 0x110);
            fc_add(fc, R_PRIM, 6);
            fc_add(fc, R_RGBAQ, ((u64)0x8080 << 16) | 0x8080);
            fc_add(fc, R_UV, 0);
            fc_add(fc, R_XYZ2, x0 | ((u64)y0 << 16));
            fc_add(fc, R_UV, (u << 4) | ((u64)(hh << 4) << 16));
            fc_add(fc, R_XYZ2, (x1 << 4) | ((u64)(y1 << 4) << 16));
            fc_add(fc, R_TEXFLUSH, 0);
            p64 = (u64 *)((u32)&dbb.r.scissor);
            fc_add(fc, R_SCISSOR_1, *p64);
            p64 = (u64 *)((u32)&dbb.r.xyoffset);
            fc_add(fc, R_XYOFFSET_1, *p64);
        }
        rg_disp_copy(fc->ad, fc->n);   /* [port] (finish r2) the copy (was the GIF chain's channel-2 send + syncs) */
        rg_draw_env(&db->tag);
    }
    if (o->dirty != 0) {
        GsDbufPutEnv_144150(o);
        o->dirty = 0;
    }
    o->busy = 0;
}
