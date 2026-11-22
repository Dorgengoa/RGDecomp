/* rg-override: replaces game/src/main/ui/LoadingScreenThread_343510.c sha256 e1cd934efcde98b57f1db3a352c92f4a653dd91c39a2760e55f0601ef50fd140
 * why: widescreen stage 3 (docs/WIDESCREEN.md "Stage 3", no aspect switch for menus): the loading screen (the INSMENU 'INSECTRON BATTLE / Press X' splash, the story screens) is drawn on the loading thread outside the task table, so its picture was stretched over the wide canvas; each frame is bracketed (rg_layout_loading_begin / _end: one centred pseudo task; a covering indexed picture is then a menu background: squeezed to 4:3 in the middle, black at the sides); the frame begin / end (clear, flip) stay outside; layout state only (no effect at 4:3 / Original or with RG_LAYOUT_LOADING_WIDE=0)
 * (emurt kern) the native game loop has one flow (main): the thread's loop is a STEP MACHINE (port/rg_loop.h
 * rg_loop_task_steps) with the thread's waits as parking points -- PadWaitReady_1849e0's field waits and the end of
 * frame's pacing wait (WaitVsyncCount_15de90 inside the flip: port/rg_fl.h rg_gfx_end_frame_pacing / _finish, E2).
 * The thread function runs the same machine to its end (the oracle twin, whose parking points wait). */
/* rgp:protos */
#define RGP_SELF_LoadingScreenThread_343510 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_loop.h"          /* rg-override (emurt kern): step machine, parking points */
#include "port/native_threads.h"   /* rg-override: rg_frame_point / rg_frame_frame_wait */
/* rg-override: widescreen stage 3 (src/settings/rg_layout.h) */
extern int rg_layout_capture_wide(const u8 *src, u8 *dst);
extern void rg_layout_card_bg_begin(float alpha);
extern void rg_layout_card_bg_end(void);
extern void rg_layout_task_begin(const void *fn);
extern void rg_layout_task_end(void);
extern void rg_layout_loading_begin(void);
extern void rg_layout_loading_end(void);
/* rg-override (emurt kern): the end of frame in its three parts (port/rg_fl.h, E2) */
extern void rg_gfx_end_frame_submit(void *ctx, int flag);
extern int rg_gfx_end_frame_pacing(void *ctx, int *a, int *b);
extern void rg_gfx_end_frame_finish(void *ctx);
#include "port/rg_pad.h"   /* rg-override (emurt integ): the game pad record (lane dev) */
/* PadWaitReady_1849e0's give-up test (lane dev): the open, reported port has no controller */
static int ls_pad_gone(int port)
{
    const rg_gamepad *g = rg_gamepad_port(port);
    return g && g->open && !g->fresh && !g->connected;
}

/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/

extern s32 D_00482D70;
extern s32 D_00482D74;
extern u8 D_004B2570[];
extern s32 D_004810C0;   /* WaitVsyncCount_15de90: "signal on the next VBlank" request */
extern s32 D_004810C4;   /* the VBlank counter */
extern s32 D_0047DF18;   /* its semaphore */

/* rg-override (emurt kern): the loop's state between parking points (game memory: a save state keeps it) */
enum { LS_START = 0, LS_TOP, LS_PAD_FIRST, LS_PAD_CHECK, LS_PAD_WAITED, LS_DRAW, LS_FLIP_WAIT, LS_FINISH, LS_END };
static struct {
    s32 state;
    s32 ctx;     /* temp_17: GetDrawCtx_15de80() */
    s32 var_18;  /* the resource-ready flag of the previous frame */
    s32 done;    /* temp_16_2: LoadingScreenFrame_3435d0's result this frame */
    s32 wa, wb;  /* the flip's WaitVsyncCount_15de90(a, b) */
} rg_ls;

/* one run: until the next parking point (RG_LOOP_PARKED) or the end of the thread function (RG_LOOP_DONE) */
static int rg_LoadingScreenSteps(void *arg)
{
    s32 temp_16;
    s32 t;
    u8 *p;

    (void)arg;
    for (;;) {
        switch (rg_ls.state) {
        case LS_START:
            rg_ls.var_18 = 0;
            rg_ls.ctx = GetDrawCtx_15de80();
            rg_ls.state = LS_TOP;
            break;
        case LS_TOP:
            if (D_00482D70 == 0) {
                rg_ls.state = LS_END;
                break;
            }
            temp_16 = ((unsigned char)GetLoadingResReady_1f69c0()) & 0xFF;
            if ((temp_16 != 0) && (rg_ls.var_18 == 0)) {
                rg_ls.var_18 = temp_16 & 0xFF;
                /* PadWaitReady_1849e0(D_004B2570): rg_loop_wait_fields(1) ... */
                rg_ls.state = LS_PAD_FIRST;
                if (!rg_loop_park_field())
                    return RG_LOOP_PARKED;
                break;
            }
            rg_ls.var_18 = temp_16 & 0xFF;
            rg_ls.state = LS_DRAW;
            break;
        case LS_PAD_FIRST: /* (rg_loop_wait_fields' driver point after its wait) */
            rg_frame_point();
            rg_ls.state = LS_PAD_CHECK;
            break;
        case LS_PAD_CHECK: /* while (!(PadUpdateConnection > 0)) { rg_loop_wait_fields(1); if (pad gone) break; } */
            p = D_004B2570;
            if ((s32)!(PadUpdateConnection_184a50(p + 4, *(s32 *)(p + 0xB4), *(s32 *)(p + 0xB8),
                                                  *(s32 *)(p + 0xBC)) > 0) == 0) {
                rg_ls.state = LS_DRAW;
                break;
            }
            rg_ls.state = LS_PAD_WAITED;
            if (!rg_loop_park_field())
                return RG_LOOP_PARKED;
            break;
        case LS_PAD_WAITED:
            rg_frame_point();
            p = D_004B2570;
            rg_ls.state = ls_pad_gone(*(s32 *)(p + 0xB4)) ? LS_DRAW : LS_PAD_CHECK;
            break;
        case LS_DRAW:
            DrawListFrameBegin_1425d0(rg_ls.ctx, 1);
            rg_layout_loading_begin(); /* rg-override: loading screen */
            rg_ls.done = LoadingScreenFrame_3435d0();
            rg_layout_loading_end();
            /* GfxEndFrame_141c20(temp_17, 1) = submit, the flip's pacing wait, finish */
            rg_gfx_end_frame_submit(rg_ls.ctx, 1);
            if (rg_gfx_end_frame_pacing(rg_ls.ctx, &rg_ls.wa, &rg_ls.wb)) {
                rg_frame_frame_wait();
                rg_ls.state = LS_FLIP_WAIT;
            } else {
                rg_ls.state = LS_FINISH;
            }
            break;
        case LS_FLIP_WAIT: /* WaitVsyncCount_15de90(wa, wb) */
            rg_frame_point();
            if (D_004810C4 - rg_ls.wa >= rg_ls.wb) {
                rg_ls.state = LS_FINISH;
                break;
            }
            t = rg_loop_mask();
            D_004810C0 = 1;
            if (t != 0) {
                rg_loop_unmask();
            }
            if (!rg_loop_park_sync(D_0047DF18))
                return RG_LOOP_PARKED; /* woken: the same state checks again */
            break;
        case LS_FINISH:
            rg_gfx_end_frame_finish(rg_ls.ctx);
            rg_ls.state = rg_ls.done != 0 ? LS_END : LS_TOP;
            break;
        default: /* LS_END */
            Vif1HandlerStop_141bf0(rg_ls.ctx);
            LoadingScreenFreeImages_344690();
            D_00482D74 = 1;
            rg_ls.state = LS_START;
            return RG_LOOP_DONE;
        }
    }
}

void LoadingScreenThread_343510(void)
{
    rg_ls.state = LS_START;
    while (rg_LoadingScreenSteps(0) != RG_LOOP_DONE) {
    }
}

/* rg-override (emurt kern): the native loop runs the machine where the thread would have run */
__attribute__((constructor)) static void rg_LsStepsRegister(void)
{
    rg_loop_task_steps((void *)LoadingScreenThread_343510, "LoadingScreenThread_343510", rg_LoadingScreenSteps);
}
