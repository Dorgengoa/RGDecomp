/* SPDX-License-Identifier: CC0-1.0
 * Free camera (photo mode): docs/INPUT.md "Free camera", out/freecam/PLAN.md.
 *
 * The game pauses (its own pause path, made stricter), the view is detached at draw time and
 * the game's camera object is never written, so leaving the free camera continues the game
 * exactly where it stopped.  Pieces:
 *
 *   overrides/src/main/sys/GameModeDispatch_27c670.c   rg_freecam_frame_begin / _end / _hide_hud:
 *       a free-camera frame skips the game-mode update and runs the task table with every load
 *       and step task off (+ "Event Obj Lock", as the pause), the HUD tasks off, the pause step
 *       forced to 2 for the frame
 *   overrides/src/main/sys/MainLoop_1c2c10.c           rg_freecam_after_frame: after such a frame
 *       the sound sequencer, the look latch and both PadUpdate calls are skipped
 *   overrides/src/main/gfx/TaskUpdateDrawInfo_2f6ff0.cpp rg_freecam_draw_copy / rg_freecam_fov:
 *       the draw-only camera copy gets the free camera's eye / look-at and field of view
 *
 * Host side (controls, mouse capture, mute, the corner line): src/host/host_sdl.c
 * rg_host_freecam_*.  rg-game: rg_freecam_arg (--freecam), rg_freecam_before_field.
 * Nothing here runs or changes anything until a free camera is requested: off = the
 * generated code paths (golden run hash unchanged).
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host.h"
#include "rg_runtime.h"
#include "rg_settings.h"

#if defined(_M_IX86) || defined(__i386__)
#if defined(_MSC_VER) || defined(_WIN32)
#define FC_CC __cdecl
#else
#define FC_CC __attribute__((cdecl))
#endif
#else
#define FC_CC
#endif

extern uint32_t D_004810C4[];   /* game VBlank counter */
extern uint32_t D_004B51A0[];   /* game mode */
extern int32_t D_0048276C;      /* pause step (GetPauseStep_2f6660) */
extern int rg_crt_rand_private; /* src/crt/crt_libc.c: the draw-path private random stream */
extern unsigned char SaveIsBusy_376b00(void);
extern void SoundStreamSlotThreadPauseThunk_1bd670(void);
extern void SoundStreamSlotThreadResumeThunk_1bd660(void);

/* ---- state ---- */
static int g_want;             /* requested (host toggle or --freecam) */
static int g_active;           /* engaged (between frames) */
static int g_frame;            /* the frame being dispatched / just dispatched is a free-camera frame */
static int g_paused_stream;    /* we paused the stream slot thread */
static int g_movie;            /* a movie plays this field (rg_freecam_before_field) */
static uint64_t g_field;       /* the field being run */
static uint64_t g_cam_field;   /* last field TaskUpdateDrawInfo drew with a live camera */
static uint64_t g_last_fc;     /* field of the previous free-camera frame */
static int g_pose_ok;
static float g_pos[3], g_yaw, g_pitch, g_dist, g_fov = 1.0f;
static int g_hud;              /* input.free_camera_hud */
static float g_speed = 1.0f;   /* input.free_camera_speed */
static int g_log = -1;

/* --freecam FIRST-LAST[:MX:MY:MZ:YAW:PITCH] (tests, shots): engaged over fields FIRST..LAST,
 * the motion (move -1..1 right / up / forward, turn radians per field) applied every field */
#define FC_MAX_SCRIPT 8
static struct { uint64_t first, last; float mx, my, mz, yaw, pitch; } g_scr[FC_MAX_SCRIPT];
static int g_nscr;
static int g_scr_cur = -1;
static int g_scr_refused = -1;    /* the --freecam window a refusal ended (not asked again) */
static uint64_t g_dispatch_field; /* last field the main-game frame (GameModeDispatch) ran */

int rg_freecam_arg(const char *a, const char *v)
{
    if (strcmp(a, "--freecam") != 0)
        return 0;
    unsigned long long f0, f1;
    float m[5] = {0, 0, 0, 0, 0};
    if (!v || g_nscr == FC_MAX_SCRIPT || sscanf(v, "%llu-%llu", &f0, &f1) != 2 || f1 < f0)
        return -1;
    const char *c = strchr(v, ':');
    if (c && sscanf(c + 1, "%f:%f:%f:%f:%f", &m[0], &m[1], &m[2], &m[3], &m[4]) != 5)
        return -1;
    g_scr[g_nscr].first = f0;
    g_scr[g_nscr].last = f1;
    g_scr[g_nscr].mx = m[0];
    g_scr[g_nscr].my = m[1];
    g_scr[g_nscr].mz = m[2];
    g_scr[g_nscr].yaw = m[3];
    g_scr[g_nscr].pitch = m[4];
    g_nscr++;
    return 1;
}

int rg_freecam_active(void) { return g_active; }

static int logon(void)
{
    if (g_log < 0) {
        const char *e = getenv("RG_FREECAM_LOG");
        g_log = e && *e && *e != '0' ? atoi(e) : 0;
    }
    return g_log;
}

static void refuse(const char *why)
{
    rg_host *h = rg_runtime_host();
    g_want = 0;
    g_scr_refused = g_scr_cur;
    fprintf(stderr, "FREECAM refused field=%llu vbl=%u mode=%u: %s\n", (unsigned long long)g_field, D_004810C4[0],
            D_004B51A0[0], why);
    if (h) {
        char t[96];
        snprintf(t, sizeof t, "Free camera: not here (%s)", why);
        rg_host_freecam_notice(h, t);
    }
}

/* Before every field (rg-game's loop, host context): the requests. */
void rg_freecam_before_field(uint64_t k, const rg_settings *s, int movie)
{
    rg_host *h = rg_runtime_host();
    g_field = k + 1;
    g_movie = movie;
    if (s && rg_settings_find(s, "input.free_camera_hud") >= 0) {
        g_hud = rg_settings_get_bool(s, "input.free_camera_hud");
        g_speed = (float)rg_settings_get_float(s, "input.free_camera_speed");
    }
    if (g_nscr) {
        g_scr_cur = -1;
        for (int i = 0; i < g_nscr; i++)
            if (g_field >= g_scr[i].first && g_field <= g_scr[i].last)
                g_scr_cur = i;
        g_want = g_scr_cur >= 0 && g_scr_cur != g_scr_refused;
        if (g_scr_cur < 0)
            g_scr_refused = -1;
    }
    if (h) {
        int r = rg_host_freecam_take(h);
        if (r == 1)
            g_want = !(g_want || g_active);
        else if (r == 2)
            g_want = 0;
    }
    /* outside the main game (title, its menus, movies, other overlays) GameModeDispatch never
     * runs to take the request: refuse it here, so it cannot engage later by surprise */
    if (g_want && !g_active && (!g_dispatch_field || g_field - g_dispatch_field > 8))
        refuse("not in the game");
}

static const char *refusal(void)
{
    uint32_t mode = D_004B51A0[0];
    if (g_movie)
        return "a movie is playing";
    /* field 6, battle 7, attack chain 9, ability 10, transporter warp 11, talk 12, treasure 13 */
    if (!(mode == 6 || mode == 7 || (mode >= 9 && mode <= 13)))
        return "not in the field, a town, a ship or a battle";
    if (!g_cam_field || g_field - g_cam_field > 4)
        return "no 3D camera";
    if (SaveIsBusy_376b00())
        return "saving";
    return NULL;
}

static void set_host(int on)
{
    rg_host *h = rg_runtime_host();
    if (h)
        rg_host_freecam_set_active(h, on != 0);
}

/* GameModeDispatch_27c670 (guest, at the start of a main-game frame): 1 = run this frame as a
 * free-camera frame. */
int rg_freecam_frame_begin(void)
{
    g_frame = 0;
    g_dispatch_field = g_field;
    if (g_want && !g_active) {
        const char *why = refusal();
        if (why) {
            refuse(why);
        } else {
            g_active = 1;
            g_pose_ok = 0;
            g_fov = 1.0f;
            g_last_fc = 0;
            rg_crt_rand_private++;   /* draws during the free camera never move the game's generator */
            g_paused_stream = D_0048276C == 0;   /* the game's own pause paused it already */
            if (g_paused_stream)
                SoundStreamSlotThreadPauseThunk_1bd670();
            set_host(1);
            fprintf(stderr, "FREECAM on field=%llu vbl=%u mode=%u pause=%d\n", (unsigned long long)g_field,
                    D_004810C4[0], D_004B51A0[0], (int)D_0048276C);
        }
    } else if (!g_want && g_active) {
        g_active = 0;
        rg_crt_rand_private--;
        if (g_paused_stream)
            SoundStreamSlotThreadResumeThunk_1bd660();
        g_paused_stream = 0;
        set_host(0);
        fprintf(stderr, "FREECAM off field=%llu vbl=%u mode=%u\n", (unsigned long long)g_field, D_004810C4[0],
                D_004B51A0[0]);
    }
    g_frame = g_active;
    return g_frame;
}

int rg_freecam_hide_hud(void) { return !g_hud; }

/* MainLoop_1c2c10, after the frame: 1 = it was a free-camera frame (skip the sound sequencer,
 * the look latch and PadUpdate).  Clears the mark. */
int rg_freecam_after_frame(void)
{
    int f = g_frame;
    g_frame = 0;
    return f;
}

/* ---- the pose ----
 * World y is up (CameraDebugFreeUpdate_305c60 puts the look-at 25 units above the leader).
 * Forward = (sin yaw cos pitch, sin pitch, cos yaw cos pitch). */
/* measured (out/freecam/t2: +pitch looked down, the pose orbited a point): the draw copy's
 * camera position is +0x60 and its look-at +0x50 */
#define FC_EYE 0x60
#define FC_TGT 0x50
static void fwd(float *f)
{
    f[0] = sinf(g_yaw) * cosf(g_pitch);
    f[1] = sinf(g_pitch);
    f[2] = cosf(g_yaw) * cosf(g_pitch);
}

static void pose_from(const float *e, const float *t)
{
    float d[3] = {t[0] - e[0], t[1] - e[1], t[2] - e[2]};
    float hz = sqrtf(d[0] * d[0] + d[2] * d[2]);
    g_dist = sqrtf(hz * hz + d[1] * d[1]);
    if (!(g_dist > 1.0f))
        g_dist = 100.0f;
    g_yaw = atan2f(d[0], d[2]);
    g_pitch = atan2f(d[1], hz);
    memcpy(g_pos, e, sizeof g_pos);
    g_pose_ok = 1;
}

/* the screen-right direction for a yaw (sign measured: docs/INPUT.md "Free camera") */
#ifndef FC_RIGHT_SIGN
#define FC_RIGHT_SIGN 1.0f
#endif

static void step(float dt)
{
    rg_freecam_in in;
    memset(&in, 0, sizeof in);
    rg_host *h = rg_runtime_host();
    if (h)
        rg_host_freecam_read(h, &in);
    if (g_scr_cur >= 0) {
        in.move_x += g_scr[g_scr_cur].mx;
        in.move_y += g_scr[g_scr_cur].my;
        in.move_z += g_scr[g_scr_cur].mz;
        in.mouse_yaw += g_scr[g_scr_cur].yaw * dt;
        in.mouse_pitch += g_scr[g_scr_cur].pitch * dt;
    }
    if (in.reset) {
        g_pose_ok = 0;
        g_fov = 1.0f;
        return;
    }
    const float turn = 0.035f;   /* stick: radians per field at full tilt (2.1 rad/s) */
    g_yaw += (in.mouse_yaw + in.look_x * turn * dt) * -FC_RIGHT_SIGN;
    g_pitch += in.mouse_pitch + in.look_y * turn * dt;
    if (g_pitch > 1.53f)
        g_pitch = 1.53f;
    if (g_pitch < -1.53f)
        g_pitch = -1.53f;
    g_yaw = fmodf(g_yaw, 6.2831853f);
    float sp = 3.0f * g_speed * dt * (in.fast ? 4.0f : 1.0f) * (in.slow ? 0.25f : 1.0f);
    float f[3], r[3];
    fwd(f);
    r[0] = FC_RIGHT_SIGN * -cosf(g_yaw);
    r[1] = 0;
    r[2] = FC_RIGHT_SIGN * sinf(g_yaw);
    for (int i = 0; i < 3; i++)
        g_pos[i] += sp * (f[i] * in.move_z + r[i] * in.move_x);
    g_pos[1] += sp * in.move_y;
    if (in.zoom != 0) {
        g_fov *= expf(-0.03f * in.zoom * (dt > 0 ? dt : 1.0f));   /* held: ~3.5 %/field; a wheel step ~6 % */
        if (g_fov < 0.15f)
            g_fov = 0.15f;
        if (g_fov > 2.0f)
            g_fov = 2.0f;
    }
}

/* TaskUpdateDrawInfo_2f6ff0 (guest, every frame with a live camera, after the shake step):
 * on a free-camera frame the draw-only copy cam gets the free pose; 1 = done (the caller skips
 * the shake).  The live camera object is never touched. */
int rg_freecam_draw_copy(void *cam)
{
    float *e = (float *)((unsigned char *)cam + FC_EYE), *t = (float *)((unsigned char *)cam + FC_TGT);
    g_cam_field = g_field ? g_field : 1;
    if (!g_frame)
        return 0;
    if (!g_pose_ok)
        pose_from(e, t);   /* starts at the game camera (and R / North comes back here) */
    if (logon() && g_last_fc == 0)
        fprintf(stderr, "FREECAM game camera eye=%.1f,%.1f,%.1f at=%.1f,%.1f,%.1f\n", e[0], e[1], e[2], t[0], t[1], t[2]);
    {   /* RG_FREECAM_LOOK="ex,ey,ez,tx,ty,tz" (tests, lane dorginsect): a fixed world pose to start from */
        static int done;
        float le[3], lt[3];
        const char *lk = getenv("RG_FREECAM_LOOK");
        if (!done && lk && sscanf(lk, "%f,%f,%f,%f,%f,%f", &le[0], &le[1], &le[2], &lt[0], &lt[1], &lt[2]) == 6)
            pose_from(le, lt);
        done = 1;
    }
    float dt = g_last_fc ? (float)(g_field - g_last_fc) : 0.0f;
    if (dt > 4)
        dt = 4;
    g_last_fc = g_field;
    step(dt);
    if (!g_pose_ok)
        pose_from(e, t);
    float f[3];
    fwd(f);
    for (int i = 0; i < 3; i++) {
        e[i] = g_pos[i];
        t[i] = g_pos[i] + f[i] * g_dist;
    }
    /* recompute the camera's derived rows from eye / look-at: slot 0x40 through the vptr at
     * +0xC0 (as rg_event_shake_unscale_draw_copy, src/settings/rg_aspect.c) */
    uint32_t vt = *(const uint32_t *)((const unsigned char *)cam + 0xC0);
    uint32_t slot = *(const uint32_t *)(uintptr_t)(vt + 0x40u);
    ((void(FC_CC *)(void *))(uintptr_t)slot)(cam);
    if (logon())
        fprintf(stderr, "FREECAM pose field=%llu eye=%.1f,%.1f,%.1f yaw=%.3f pitch=%.3f fov=%.2f\n",
                (unsigned long long)g_field, g_pos[0], g_pos[1], g_pos[2], g_yaw, g_pitch, g_fov);
    return 1;
}

/* the projection's view angle (radians): scaled on a free-camera frame */
float rg_freecam_fov(float a)
{
    if (!g_frame || g_fov == 1.0f)
        return a;
    float r = a * g_fov;
    return r > 2.6f ? 2.6f : r;
}
