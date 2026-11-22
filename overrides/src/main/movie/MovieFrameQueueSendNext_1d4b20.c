/* rg-override: replaces game/src/main/movie/MovieFrameQueueSendNext_1d4b20.c sha256 99923581f8fe1892f379597bb4bd0a957c63b64e6a872c3f77b790104da02b96
 * why: movie layer replaced by the port's movie service (docs/MOVIE.md "Override list"): the frame
 *      due now (rg_movie_g_take_frame_rgba: linear RGBA8 rows, alpha 0x80) goes to the movie's native
 *      texture (contract C4: nr_tex_update, stream ordered); MovieDrawFrame_1d5870 (override) draws
 *      that texture through rg2d_texture_handle (C1).  (emufinal av, R19) the VoBuf slot in GS block
 *      layout, its prebuilt GIF upload packet (896 tiles to page 336), the channel-2 DMA send / sync
 *      and nr_api_movie_frame / nr_api_movie_tail are gone.  The game's own state at a frame hand-over
 *      stays: no new frame -> D_004817A0 counts it; a new frame -> the VIF1 handler stop
 *      (DrawCtxVif1HandlerStop_15dc40: its flag) and D_004817D8 back to 0. */
/* rgp:protos */
#define RGP_SELF_MovieFrameQueueSendNext_1d4b20 1
#include "port/game_protos.h"
#line 1
#include "types.h"

/* src/movie/movie_game.h (CC0 port service) */
extern const void *rg_movie_g_take_frame_rgba(void);
extern unsigned rg_movie_g_tex(void);
extern void rg_movie_g_set_tex(unsigned h);
/* src/native/render/nr_tex.h (contract C4) */
extern unsigned int nr_tex_create(int w, int h, int fmt, const char *name);
extern void nr_tex_update(unsigned int h, const void *pixels, int stride, int x, int y, int w, int hgt);
extern void nr_tex_release(unsigned int h);
extern int nr_tex_info(unsigned int h, int *w, int *hgt, int *fmt);
#define RG_NR_TEX_RGBA8 1

extern u8 D_004B3210[0x400]; /* +0 / +4: picture width / height */
extern s32 D_004817A0;
extern volatile u8 D_004817D8;

void MovieFrameQueueSendNext_1d4b20(void)
{
    const void *px;
    unsigned t;
    s32 w;
    s32 h;
    int tw;
    int th;
    int tf;

    px = rg_movie_g_take_frame_rgba();
    if (px == NULL) {
        D_004817A0 += 1; /* no new frame: the one on the texture stays */
        return;
    }
    w = *(s32 *)(D_004B3210 + 0);
    h = *(s32 *)(D_004B3210 + 4);
    DrawCtxVif1HandlerStop_15dc40();
    t = rg_movie_g_tex();
    if (t != 0 && (!nr_tex_info(t, &tw, &th, &tf) || tw != w || th != h)) {
        nr_tex_release(t);
        t = 0;
    }
    if (t == 0) {
        t = nr_tex_create(w, h, RG_NR_TEX_RGBA8, "movie");
        rg_movie_g_set_tex(t);
    }
    if (t != 0) {
        nr_tex_update(t, px, w * 4, 0, 0, w, h);
    }
    D_004817D8 = 0;
}
