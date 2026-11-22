/* rg-override: replaces game/src/main/gfx/FixedTexUploadImpl_15d680.c sha256 58e83cd38350ccf367c763f7e7ea19495d1bbbf2ab9d745e02a602dfbfbc7705
 * why: native renderer "API cut" level 4 (docs/NATIVE-RENDER.md "API cut 5", lane apicut5 2026-11-15; RG_NR_API >= 4,
 * default off; src/native/render/nr_api.h "level 4"): the message font's texels and palettes go to the renderer as
 * uploads (nr_api_tex_now) instead of IMAGE packets on the GIF channel; otherwise the generated file unchanged.
 * emufinal lane tex (finisher r2): no packet at all; the GIF packet (sceGifPk*), the GIF channel send (sceDmaGetChan /
 * sceDmaSend), its TEXFLUSH (no effect natively), FlushCache and sceGsSyncPath are gone.
 * emurt lane tex: the texels and palettes go to the native texture store by their typed reference (include/port/
 * rg_texstore.h, contract E1: nr_texstore_upload_game; the area from the node's block / width / format numbers at the
 * data boundary) and the transfer's end is nr_texstore_upload_end (its completion event). */
/* rgp:protos */
#define RGP_SELF_FixedTexUploadImpl_15d680 1
#include "port/game_protos.h"
#line 1
#include "types.h"

typedef struct Tex {
    s16 id;         /* 00 */
    s16 w;          /* 02 */
    s16 h;          /* 04 */
    s16 bpp;        /* 06 */
    char name[0x20];/* 08 */
    u8 pad28[0xA];
    u8 count;       /* 32 */
    u8 pad33;
    s16 cbp;        /* 34 */
    u8 pad36[2];
    u64 tex0;       /* 38 */
    u64 tex1;       /* 40 */
    u8 pad48[0x20];
} Tex;

typedef struct Hdr { u8 pad0[8]; s32 i8; u16 uC; u8 padE[5]; u8 kind; } Hdr;
typedef struct Img { u8 pad0[0x10]; Hdr hdr; u16 w; u16 h; } Img;
typedef struct G { u8 pad[0x178]; s32 i178; s32 i17C; } G;
typedef struct Ctx { u8 pad[0x270]; G *g; } Ctx;

#define SET_TEX0(tbp, tbw, psm, tw, th, tcc, tfx, cbp, cpsm, csm, csa, cld) \
    ((u64)(tbp) | ((u64)(tbw) << 14) | ((u64)(psm) << 20) | ((u64)(tw) << 26) | \
     ((u64)(th) << 30) | ((u64)(tcc) << 34) | ((u64)(tfx) << 35) | ((u64)(cbp) << 37) | \
     ((u64)(cpsm) << 51) | ((u64)(csm) << 55) | ((u64)(csa) << 56) | ((u64)(cld) << 61))

#include "port/rg_texstore.h"   /* (emurt tex) contract E1 */
char *strcpy(char *, const char *);
extern char D_00458B38[];
extern Ctx *D_004810A4;
extern Tex D_00495CD0[];
extern Tex D_00495DA0[];

void FixedTexUploadImpl_15d680(s32 slot, Img *img, u8 *pal, s32 n, u8 flag) {
    Ctx *ctx;
    G *g;
    s32 maxw;
    s32 maxh;
    s32 w;
    s32 h;
    Hdr *hdr;
    s32 kind;
    s32 stride;
    s32 v;
    s32 i;
    s32 tw;
    s32 th;
    s32 p;
    s32 bpp;
    s32 psm;
    Tex *tex;
    u8 *data;
    u8 *clut;
    u8 *src;
    s32 base;
    s32 cbp;

    ctx = D_004810A4;
    g = ctx->g;
    maxw = DrawEnvGetWidth_1451e0(ctx);
    maxh = DrawEnvGetHeight_1451d0(ctx);
    w = img->w;
    h = img->h;
    hdr = &img->hdr;
    if (w > maxw) return;
    if (h > maxh) return;
    kind = hdr->kind;
    if (kind == 5) {
        if (slot != 0) return;
        if (n > 4) n = 4;
        stride = 0x400;
    } else if (kind == 4) {
        if (slot < 0 || slot >= 2) return;
        if (n > 16) n = 0x10;
        stride = 0x40;
    } else {
        return;
    }
    if (n == 0) n = 1;
    p = w;
    tw = 0;
    while (p >= 2) { p /= 2; tw++; }
    p = 1;
    for (i = 0; i < tw; i++) p *= 2;
    v = h;
    th = 0;
    while (v >= 2) { v /= 2; th++; }
    p = 1;
    for (i = 0; i < th; i++) p *= 2;
    if (h != p) th++;
    bpp = 8;
    psm = 0x1B;
    switch (kind) {
    case 5:
        goto c5;
    case 4:
        bpp = 4;
        if (slot) psm = 0x2C;
        else psm = 0x24;
        goto c5;
    }
    return;
c5:
    tex = &D_00495CD0[slot];
    if (!flag) tex = &D_00495DA0[slot];
    NameTableNodeReset_15ada0(tex);
    data = (u8 *)hdr + hdr->uC;
    clut = data + hdr->i8;
    if (pal != 0) clut = pal;
    strcpy(tex->name, D_00458B38);
    tex->w = w;
    tex->h = h;
    tex->bpp = bpp;
    tex->id = 0;
    if (flag) {
        base = (*((u16 *)DrawEnvGetZbufRegPtr_157760(g)) & 0x1FF) << 5;
        cbp = g->i178 + slot * 16;
    } else {
        base = g->i17C << 5;
        cbp = g->i178 + (slot + 2) * 16;
    }
    tex->tex0 = SET_TEX0(base, 8, psm, 9, th, 1, 0, cbp, 0, 0, 0, 1);
    tex->tex1 = 0x261;
    {
        nr_texref a = rg_texstore_area((u32)base, 8, (u32)psm);
        nr_texstore_upload_game(&a, 0, 0, w, h, (u32)(uintptr_t)data);
    }
    tex->cbp = cbp;
    tex->count = n;
    for (i = 0; i < n; i++) {
        src = clut + stride * i;
        {
            nr_texref pa = rg_texstore_area((u32)cbp, 1, 0);   /* (a palette: 32-bit colours) */
            if (psm == 0x1B) {
                nr_texstore_upload_game(&pa, 0, 0, 0x10, 0x10, (u32)(uintptr_t)src);
                cbp += 4;
            } else {
                nr_texstore_upload_game(&pa, 0, 0, 8, 2, (u32)(uintptr_t)src);
                cbp += 1;
            }
        }
    }
    TexSetClutIndex_15a5b0(tex, 0);
    if (data != 0) nr_texstore_upload_end();
}
