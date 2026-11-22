/* rg-override: replaces game/src/main/gs/GsDbufPutEnv_144150.c sha256 cd6fbd9825474a08ffa2439d549f534fc1b00c28895efb6bba72e1f988aa1769
 * why: native renderer "API cut" step 4 (docs/NATIVE-RENDER.md "Targets", lane tgt4 2026-11-14;
 * RG_NR_TGT >= 1, default off; src/native/render/nr_target.h): the frame / depth / display buffers become named
 * targets and the display a present description instead of PMODE / DISPFB1 / DISPLAY1 words; otherwise unchanged. */
/* rgp:hwaccess */ #include "port/hwaccess.h"
#line 1
/* rgp:protos */
#define RGP_SELF_GsDbufPutEnv_144150 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_loop.h" /* rg-override: C2 kernel boundary */

typedef struct Dispfb {
    __extension__ unsigned int FBP:9;
    unsigned int FBW:6;
    unsigned int PSM:5;
    unsigned int p0:12;
    unsigned int  : 0, DBX:11;
    unsigned int DBY:11;
    unsigned int p1:10;
} __attribute__((aligned(4))) Dispfb;

typedef struct Display {
    __extension__ unsigned int DX:12;
    unsigned int DY:11;
    unsigned int MAGH:4;
    unsigned int MAGV:2;
    unsigned int p0:3;
    unsigned int  : 0, DW:12;
    unsigned int DH:11;
    unsigned int p1:9;
} __attribute__((aligned(4))) Display;

typedef struct DispEnv {
    u64 pmode;
    u64 smode2;
    Dispfb dispfb;
    Display display;
    u64 bgcolor;
} DispEnv;

typedef struct Env40 {
    u32 w[10];
} Env40;

typedef struct Db {
    u8 pad0[0x1C];
    s32 interlace;      /* 0x1C */
    u8 pad20[0x24];
    Env40 env;          /* 0x44 */
    u8 pad6C[4];
    u8 draw[1];         /* 0x70 */
} Db;

typedef struct Obj {
    u8 pad0[0x270];
    Db *db;             /* 0x270 */
    u8 pad274[0xF08 - 0x274];
    u16 ox;             /* 0xF08 */
    u8 padF0A[2];
    s32 oy;             /* 0xF0C */
} Obj;

#include "port/rg_disp.h"   /* [port] (emufinal lane flist, finish r2) the display description / draw environment */
/*rgp*/

extern void nr_target_scene_set(u32 fbp, u32 fbw, int fpsm, int w, int h, u32 zbp, int zpsm, u32 dbp, u32 dbw, int dpsm, int dw,
                                int dh);
extern int nr_present_antiflicker(u64 buffer, u64 window);
extern int nr_present_single(void);

void GsDbufPutEnv_144150(Obj *o)
{
    Db *db;
    DispEnv env __attribute__((aligned(16)));
    Display d __attribute__((aligned(16)));

    db = o->db;
    *(Env40 *)&env = db->env;
    env.display.DX += (u32)o->ox;
    env.display.DY += o->oy;
    rg_loop_wait_fields(1);
    rg_disp_show(&env);
    rg_draw_env(db->draw);   /* [port] (emufinal) a typed GIF block, done at the call: no channel wait */
    {
        /* [port] the scene's buffer set as named targets, the display as a description: the shown buffer
         * (sceGsPutDispEnv above) alone, or with the same buffer one row lower blended over it (anti-flicker) */
        const u8 *b = (const u8 *)db;
        u64 fr = *(const u64 *)(b + 0x80), zb = *(const u64 *)(b + 0x90);
        nr_target_scene_set((u32)(fr & 0x1FF), (u32)((fr >> 16) & 0x3F), (int)((fr >> 24) & 0x3F), *(const s32 *)(b + 4),
                            *(const s32 *)(b + 8), (u32)(zb & 0x1FF), (int)((zb >> 24) & 0xF), env.dispfb.FBP, env.dispfb.FBW,
                            env.dispfb.PSM, *(const s32 *)(b + 0x14), *(const s32 *)(b + 0x18));
        if (db->interlace != 0) {
            d.DX = env.display.DX;
            d.DY = env.display.DY;
            d.MAGH = env.display.MAGH;
            d.MAGV = env.display.MAGV;
            d.p0 = env.display.p0;
            d.DW = env.display.DW;
            d.DH = env.display.DH - 1;
            d.p1 = env.display.p1;
            nr_present_antiflicker((u64)env.dispfb.FBP | ((u64)env.dispfb.FBW << 9) | ((u64)env.dispfb.PSM << 15) | ((u64)0x800 << 32),
                                   *(u64 *)&d);
        } else {
            nr_present_single();
        }
    }
}
