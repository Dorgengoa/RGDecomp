/* SPDX-License-Identifier: CC0-1.0
 * rg_runtime: platform glue (docs/RUNTIME.md).  Boots every model under the
 * host shell in a fixed order and drives the kernel's virtual clock a field
 * at a time.  See rg_runtime.h. */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>   /* NAN (the present log) */

#include "rg_runtime.h"
#include "rg_settings.h"
#include "rg_display.h"   /* display.frame_rate caps (rg_frame_cap_fps) */

#include "cdvd.h"
#include "dmac.h"
#include "gs.h"
#include "gs_sink.h"   /* (the oracle bring-up: the model's VIF1 input) */
#include "host.h"
#include "hwbus.h"
#include "iop.h"
#include "libcdvd.h"
#include "libdma.h"
#include "libsif.h"
#include "mccard.h"
#include "mc_menu.h"   /* the overlay's save manager */
#include "mcserv.h"
#include "padman.h"
#include "rg_iop.h"     /* RG_IOP=native|hle (docs/NATIVE-IOP.md) */
#include "rg_iop_fio.h"
#include "rg_gamepad.h" /* (L5dev) game pad service: the game's pad code calls it under RG_NATIVE_DEVSVC */
#include "rg_save.h"    /* (L5dev) save service: the game's card steps call it under RG_NATIVE_DEVSVC */
#if RG_NATIVE_ONLY
#include "rg_loop_host.h" /* the native game loop (docs/NATIVE-THREADS.md "The native game loop"; emurt kern) */
#else
#include "ps2k.h"
#include "rg_threads.h" /* frame driver field end (docs/NATIVE-THREADS.md) */
#endif
#include "rg_pace.h"    /* paced mode: host clock -> VBlank phases (docs/NATIVE-THREADS.md) */
#include "../../include/port/rg_loop.h" /* C2: the loop's logic time (emufinal lane kern) */
#include "rg_fs.h"
#include "rg_fs_oracle.h"
#include "fstats_sys.h" /* $RG_FIELD_STATS host samples */
/* (emurt kern) the game loop's counters: rg-game's native loop, or the oracle twin's kernel */
#if RG_NATIVE_ONLY
#define rt_kfields()      rg_loop_field_starts()
#define rt_ktime()        ((uint64_t)rg_loop_time())   /* logic time, ns */
#define rt_ktrace_hash()  rg_loop_trace_hash()
#define rt_ktrace_count() rg_loop_trace_count()
#define rt_logic_ticks()  rg_loop_logic_ticks()
#define RT_RUN_ERROR      RG_LOOP_END_ERROR
#define RT_RUN_YIELD      (-1)
/* on_vblank's body (kept as it is for the Phase B requests that edit it): the field-start constant and count */
#define PS2K_VBLANK_START 0
#define ps2k_vblank_count() rg_loop_field_starts()
static int rt_loop_field_end(void *user);
static void rt_loop_field_begin(void *user);
#else
#define rt_kfields()      ps2k_vblank_count()
#define rt_ktime()        ps2k_now()
#define rt_ktrace_hash()  ps2k_trace_hash()
#define rt_ktrace_count() ps2k_trace_count()
#define rt_logic_ticks()  rg_frame_logic_ticks()
#define RT_RUN_ERROR      PS2K_RUN_ERROR
#define RT_RUN_YIELD      PS2K_RUN_YIELD
#endif
#include "snd.h"
#include "vif.h"
#include "vu.h"
#ifdef RG_HAVE_GPU
#include "gpu.h"
#else
/* the counters $RG_AUDIO_LOG reads (all zero without the GPU renderer) */
typedef struct gpu_stats {
    uint64_t prims, batches, dst_copies, rt_writebacks, upload_bytes, download_bytes;
} gpu_stats;
#endif
#ifdef RG_HAVE_NATIVE_RENDER
#include "nr.h"   /* native renderer (docs/NATIVE-RENDER.md) */
#include "nr_interp.h"   /* interpolated presentation (docs/NATIVE-RENDER.md) */
#endif
/* interpolated presentation (the unlocked frame rate): the native-only device only */
#if defined(RG_HAVE_NATIVE_RENDER) && defined(RG_NATIVE_GS) && RG_NATIVE_GS && defined(RG_HAVE_GPU)
#define RT_IP 1
#else
#define RT_IP 0
#endif
#if RT_IP
/* zero-copy presentation with the Vulkan backend (docs/NATIVE-VULKAN.md "Presentation"): the
 * handle gpu_present_shared returns goes to rg_host_present_shared as it is */
_Static_assert(sizeof(gpu_vk_frame) == sizeof(rg_host_vk_frame) &&
                   offsetof(gpu_vk_frame, arg) == offsetof(rg_host_vk_frame, arg) &&
                   offsetof(gpu_vk_frame, release) == offsetof(rg_host_vk_frame, release) &&
                   offsetof(gpu_vk_frame, img_w) == offsetof(rg_host_vk_frame, img_w),
               "gpu_vk_frame / rg_host_vk_frame layouts");
#endif
/* The GS of this build (docs/NATIVE-RENDER.md "Checkpoint 10"): RG_NATIVE_GS (a native-only
 * rg-game with the native device) has no GS model: the native state block (nr_gs.h), the native
 * worker (nr_q.c) and the device's local memory; every other build the GS model (src/ps2/gs)
 * and its worker (gs_async.c).  gsq_* are the worker calls of either. */
#if defined(RG_NATIVE_GS) && RG_NATIVE_GS
#include "nr_gs.h"
#include "nr_display.h"   /* (emurt gsin) the display description, the device binding */
#include "port/rg_loop.h"      /* (E4) rg_loop_on_field */
typedef nr_gs rt_gs;
static void gsq_drain(void) { nr_q_drain(); }
static int gsq_on(void) { return nr_q_on(); }
static int gsq_start(void) { return nr_q_start(); }
static void gsq_stop(void) { nr_q_stop(); }
static void gsq_stats(uint64_t o[4]) { nr_q_stats(o); }
static double gsq_wait_ms(void) { return nr_q_wait_ms(); }
static uint64_t gsq_mark(void) { return nr_q_mark(); }
static void gsq_wait_mark(uint64_t m) { nr_q_wait_mark(m); }
#else
typedef gs_state rt_gs;
#define gsq_drain() gs_async_drain(R.gs)
#define gsq_on() gs_async_on(R.gs)
#define gsq_start() gs_async_start(R.gs)
#define gsq_stop() gs_async_stop(R.gs)
#define gsq_stats(o) gs_async_stats(R.gs, o)
#define gsq_wait_ms() gs_async_wait_ms(R.gs)
#define gsq_mark() gs_async_mark(R.gs)
#define gsq_wait_mark(m) gs_async_wait_mark(R.gs, m)
#endif
#ifdef RG_HAVE_NATIVE_AUDIO
#include "rg_audio_game.h"   /* native audio engine (docs/NATIVE-AUDIO.md) */
#include "rg_audio.h"        /* ra_get_stats ($RG_FIELD_STATS) */
#include "rg_icon.h"         /* window icon from data/ (docs/ICON.md) */
#include "rg_discord.h"      /* Discord Rich Presence (docs/DISCORD.md) */
/* its clocks in 48 kHz frames: the virtual clock; the HLE's render position (compare
 * mode puts each command where the HLE applied it) and the HLE's 240 Hz tick origin */
/* the loop's logic time in 48 kHz frames: floor(ns * 48000 / 1e9) (= the old bus cycles / 3072) */
static unsigned long long ra_clk_native(void *u)
{
    (void)u;
    unsigned long long ns = (unsigned long long)rg_loop_time_ns();
    return ns / 62500u * 3u + ns % 62500u * 3u / 62500u;
}
#if RG_IOP_ORACLE
static unsigned long long ra_clk_hle(void *u) { (void)u; return snd_clock_frame(); }
static unsigned long long ra_clk_hle_origin(void *u) { (void)u; snd_sync(); return snd_clock_frame() - snd_frames_rendered(); }
#else
#define ra_clk_hle NULL /* native-only: no sound HLE to align a compare run with */
#define ra_clk_hle_origin NULL
#endif
#elif !RG_IOP_ORACLE
#error "RG_NATIVE_ONLY needs the native audio engine (RG_HAVE_NATIVE_AUDIO)"
#endif

/* include/port/vu0.h: vcallms runs on this VU0 (src/ps2/vu0_micro.c).  Only the VU0 model
 * (RG_VU0_MODE=model, the oracle) has a vcallms interpreter path; local / native compute the
 * matrix as math (rgv_srt: src/native/math/mat_srt.c in rg-game, the oracle's transcription rg_vu0_srt in
 * src/sce/vu0) and never bind (docs/NATIVE-CPU.md sections 8, 9a). */
#if RG_VU0_MICRO_BIND
void rg_vu0_micro_bind(struct vu_state *vu);
#endif

#define AUDIO_CAP_FRAMES 4096u
#define DISPLAY_CAP_PX (1024u * 1024u)

static struct {
    int inited, started, finished, quit;
    int last_rc;
    rg_runtime_config cfg;
    char data_dir[512], saves_dir[512];

    rg_host *host;
    rg_pacer pacer;
    /* paced mode (docs/NATIVE-THREADS.md "Paced mode"): host clock -> VBlank phases; host
     * state only (never saved, never folded into the run hash) */
    rg_pace pace;
    uint64_t pace_gen;
    double pace_hz, gfx_hz;     /* rg_host_display_hz applied (display.frame_rate "display") */
    int pace_applied;
    FILE *pace_log;            /* $RG_PACE_LOG=path: one TSV row per host second */
    FILE *present_log;         /* $RG_PRESENT_LOG=path: one TSV row per present (tools/native/present_pacing.py) */
    uint64_t pst_anchor_ns;    /* (lane ijitt) the pacer clock the last anchor was stamped with */
    FILE *pst_phase, *pst_rt;  /* (lane ijitt) $RG_PRESENT_STATS=prefix: phase starts (game thread) / presents
                                  (present thread): tools/native/jitter_timeline.py */
    double present_log_t0;
    uint64_t pace_sec, pace_row_ticks, pace_row_presents, pace_row_logic;
    /* gameplay.battle_speed (rg_runtime_set_speed): requested / applied speed, audio stage */
    double speed_req, speed;
    int speed_stage_req, speed_stage;
    uint64_t speed_fields, speed_changes;  /* statistics: fields run sped up, changes */
    rg_input_script script;
    int have_script;

    rt_gs *gs;
    uint8_t *gs_st;            /* RG_NATIVE_GS: the device store's section at a save / load (gpu_state_save; malloc'd) */
    size_t gs_st_n;
    vu_state vu0, vu1;
    vif_state vif0, vif1;
    dmac_state *dmac;

    int obs_id, cdvd_dev_id;
    int order[RG_INIT_COUNT];
    int norder;

    rg_runtime_stats st;
    int16_t *audio;
    uint32_t *frame;
    uint32_t frame_cap;        /* pixels in frame (DISPLAY_CAP_PX x gpu scale^2) */

    /* GS renderer: NULL = the software GS rasterizes (docs/GPU.md) */
    struct gpu_renderer *gpu;
    int gpu_scale;
    int gpu_scale_forced;      /* cfg.gpu_scale or $RG_GPU_SCALE: graphics.internal_res ignored */
    /* graphics settings (docs/GPU.md "Graphics settings"), from cfg.settings */
    uint64_t gfx_gen;          /* rg_settings_generation applied */
    int gfx_applied;
#ifdef RG_HAVE_GPU
    gpu_gfx gfx;
#endif
    int frame_cap_fps;         /* display.frame_rate: presentation cap (0: none) */
    double last_present_ms;
    /* $RG_GS_DUMP_DIR + $RG_GS_DUMP_FIELDS: display / local memory dumps at
     * the end of the listed fields (docs/GPU.md "Real game validation") */
    char dump_dir[512];
    uint64_t dump_fields[64];
    int ndump;
    /* $RG_FIELD_TIMES: wall time of every field (EE + host half), TSV */
    FILE *field_times;
    double field_t0;
    double field_step_ms;      /* this field's game run (EE, VU, VIF, GS, GPU submit) */
    double field_ts0;          /* (emurt kern) when it started (rt_field_pre) */
    double field_read_ms;      /* ... the display read-back for presentation */
    double field_present_ms;   /* ... rg_host_present */
    double field_gswait0;      /* gs_async_wait_ms at the field's start */
    double field_pace_ms;      /* ... paced mode: sleeping until host time owes the phase */
    double field_sync_ms;      /* ... host_half: draining the GS worker before presenting */
    double field_pump_ms;      /* ... rg_host_pump (window events, hot-plug, overlay) */
    double field_audio_ms;     /* ... reading the audio engine and queueing it to the device */
    double field_post_ms;      /* ... host_half after the audio (display, present queueing, hashes) */
    double field_out_ms;       /* ... between the previous field's end and this field's start (the caller) */
    double field_end_ms;       /* wall_ms at the previous field's end */
    /* $RG_FIELD_STATS: per-field counter deltas (docs/PERF-3D.md "Transition stutter") */
    FILE *field_stats;
    double fstats_t0;
    uint64_t fs_presents, fs_newimg; /* presents; ... of a new image (the game drew since the last) */
    uint64_t fs_gsq_at_present;
    int no_shared;             /* zero-copy presentation unavailable (or $RG_PRESENT_COPY=1) */
    int vk_present;            /* the window's renderer runs on the Vulkan backend's device */
    /* Overlap of the main thread and the GS worker (docs/NATIVE-RENDER.md
     * "Overlap"; $RG_GS_OVERLAP=0 turns it off): a field's end does not drain
     * the worker; it waits only until the worker has finished the previous
     * field, and the frame is composed on the worker (gs_async_call) and
     * presented one field later.  Fields that read the renderer on this
     * thread (hash, dumps, shots, census, recording, copy presentation)
     * drain as before. */
    int overlap;
    uint64_t ov_mark;          /* the worker's stream position at the previous field's end */
    uint64_t ov_fields, ov_synced;
    /* $RG_PERF_CENSUS=DIR:a-b[,c-d...]: GS feature and VU microprogram
     * census per field range (docs/PERF-3D.md, tools/perf3d) */
    char census_dir[400];
    uint64_t census_r[16][2];
    int ncensus;
    uint64_t shot_field;       /* $RG_WINDOW_SHOT */
    char shot_path[512];
    /* interpolated presentation (display.interpolation, docs/NATIVE-RENDER.md "Interpolated
     * presentation"): presents made from a pass; headless measurement: $RG_INTERP_SIM=hz (a
     * simulated present clock after every field), $RG_INTERP_SIM_SNAP=1 (the same clock without
     * passes: the control), $RG_INTERP_DUMP=dir + $RG_INTERP_DUMP_FIELDS=a-b (PNG per present),
     * $RG_INTERP_CHECK=1 (an exact pass per field: is the frame self-contained) */
    uint64_t ip_presents, ip_between;
    uint64_t ov_at_phase;      /* overlapped presents made at the next phase's start */
    uint64_t ov_nowait_skips, ov_nowait_drops, ov_posted;   /* (RG_PRESENT_NOWAIT) not waited for, not queued */
    double ip_sim_hz;
    int ip_sim_snap, ip_check;
    char ip_dump[512];
    uint64_t ip_dump_a, ip_dump_b;
    uint64_t ip_sim_n, ip_sim_changed, ip_sim_passes, ip_check_same, ip_check_differ, ip_seq;
    uint64_t ip_last_hash;
    /* frame-rate gate test hooks (tools/p6/fpsgate.py, docs/TEST-FIXTURES.md "Frame-rate gate"):
     * $RG_INTERP_SIM_JITTER=seed: the headless simulated presents per field are random (0..8 at
     * random sorted times in the phase, repeats allowed) instead of a grid; $RG_PACE_JITTER=ms[:seed]
     * (windowed): a noisy host clock (each reading late by up to ms/2, kept monotonic) and random
     * host stalls (1 phase in 8 waits up to ms first).  Host state only, never in the run hash. */
    uint64_t jit_seed, jit_stalls, jit_stall_ns, jit_last;
    uint32_t pace_jit_ms;
    int ip_sim_jit;
    /* $RG_GS_REC=path + $RG_GS_REC_FIELDS=first-last: GS input recording */
    FILE *rec;
    char rec_path[512];
    uint64_t rec_first, rec_last;

    /* $RG_AUDIO_WAV: every frame handed to the host, as a 48 kHz s16 stereo WAV,
     * plus <path>.fields.tsv (field, kernel vblank, frames written so far) */
    FILE *wav, *wav_fields;
    uint64_t wav_frames;

    /* re-anchors of both pacers already passed to the host audio regulator */
    uint64_t resyncs_seen;
    /* $RG_AUDIO_LOG: one TSV row per field of host-side audio / pacing
     * measurements (docs/SOUND.md "Load-screen audio"); wall clock only,
     * nothing feeds back into the run */
    FILE *alog;
    double alog_t0, alog_present_ms;
    uint64_t alog_slept_ns;
    uint32_t alog_q0;
    rg_audio_stats alog_st;
    cdvd_io_stats alog_io;
    gpu_stats alog_gpu;

} R;

/* ---------------------------------------------------------------- hash */
static void fold(uint64_t *h, const void *p, size_t n)
{
    const uint8_t *b = (const uint8_t *)p;
    for (size_t i = 0; i < n; i++) {
        *h ^= b[i];
        *h *= 0x100000001b3ull;
    }
}
static void fold64(uint64_t v) { fold(&R.st.run_hash, &v, sizeof v); }

/* RG_HASH_LOG=path: one row per field with the run hash and its parts (pad reads, audio,
 * display folds tracked apart), the kernel trace hash and the clock: which part of a run
 * hash difference is game-visible (docs/NATIVE-RENDER.md "Run hash"). Diagnostic only. */
static FILE *g_hash_log;
static uint64_t g_hpart[3] = {0xcbf29ce484222325ull, 0xcbf29ce484222325ull, 0xcbf29ce484222325ull};
static void fold_part(int i, uint64_t *h, const void *p, size_t n)
{
    fold(h, p, n);
    if (g_hash_log)
        fold(&g_hpart[i], p, n);
}

static void say(const char *fmt, const char *a)
{
    if (!R.cfg.quiet) {
        fprintf(stderr, fmt, a);
        fflush(stderr);
    }
}

/* ---------------------------------------------------------------- icon, Discord
 * Both outside the game: no game state read or written, nothing in the run hash. */

/* The window / taskbar icon (docs/ICON.md).  An exe that carries an icon (Setup.exe's
 * player exe, `rg-icon embed`) already gave it to SDL's window class: the same pixels, so
 * nothing to do.  Else it is built from data/ (the public build carries no art).
 * $RG_ICON=0: no icon (a control). */
static void runtime_icon(void)
{
    if (!R.host || R.cfg.headless)
        return;
    const char *e = getenv("RG_ICON");
    if (e && !strcmp(e, "0"))
        return;
#ifdef _WIN32
    if (rg_icon_exe_has_icon(NULL))
        return;
#endif
    rg_icon_set s;
    char err[256];
    if (rg_icon_build(R.data_dir, RG_ICON_DEFAULT, &s, err, sizeof err)) {
        say("rg_runtime: window icon: %s\n", err);
        return;
    }
#ifdef _WIN32
    rg_icon_set_window(rg_host_native_window(R.host), &s);
#else
    rg_host_set_window_icon(R.host, s.rgba[0], s.size[0]);
#endif
    rg_icon_free(&s);
}

static int g_discord_details;
static char g_discord_chapter[72];   /* the last save's chapter title */
static char g_discord_id[32];        /* system.discord_app_id as read at start */

/* the chapter of the save the game last wrote / read (mccard's observer) */
static void discord_meta(const mc_save_meta *m, int saved, void *user)
{
    (void)saved;
    (void)user;
    if (!m->valid)
        return;
    snprintf(g_discord_chapter, sizeof g_discord_chapter, "%s", m->chapter_name);
    if (g_discord_details)
        rg_discord_set_activity(g_discord_chapter, NULL);
}

static void discord_apply(rg_settings *s)
{
    g_discord_details = rg_settings_find(s, "system.discord_details") >= 0 &&
                        rg_settings_get_bool(s, "system.discord_details");
    rg_discord_set_activity(g_discord_details ? g_discord_chapter : "", NULL);
    if (rg_settings_find(s, "system.discord") >= 0 && rg_settings_get_bool(s, "system.discord")) {
        if (rg_discord_start(g_discord_id) == 0)
            say("rg_runtime: Discord activity on (application %s)\n", g_discord_id);
    } else {
        rg_discord_stop();
    }
}

/* system.discord / system.discord_details apply at once (the menu) */
static void discord_changed(rg_settings *s, int index, void *user)
{
    (void)user;
    const char *id = rg_settings_def(s, index)->id;
    if (!strcmp(id, "system.discord") || !strcmp(id, "system.discord_details"))
        discord_apply(s);
}

/* Discord Rich Presence (docs/DISCORD.md): windowed runs with system.discord on and an
 * application ID (read once: settings.ini); $RG_DISCORD=0 turns it off for a run. */
static void runtime_discord(void)
{
    if (!R.host || R.cfg.headless || !R.cfg.settings)
        return;
    const char *e = getenv("RG_DISCORD");
    if (e && !strcmp(e, "0"))
        return;
    rg_settings *s = R.cfg.settings;
    if (rg_settings_find(s, "system.discord_app_id") < 0)
        return;
    snprintf(g_discord_id, sizeof g_discord_id, "%s", rg_settings_get_string(s, "system.discord_app_id"));
    if (!rg_discord_valid_id(g_discord_id))
        return;   /* no application: nothing at all, not even the callback */
    rg_settings_on_change(s, discord_changed, NULL);
    discord_apply(s);
}

/* ---------------------------------------------------------------- pacing
 * docs/NATIVE-THREADS.md "Paced mode".  Two cadences:
 *   retail (the Original preset; every run without a host clock: --headless, --unthrottled,
 *          tests, traces, save states): one VBlank phase per run_field, one present per
 *          phase; with throttle on, the kernel's idle jumps sleep to wall time (rg_pacer).
 *   host   (display.pacing = host, or RG_PACE=host): run_field waits until host time owes a
 *          phase (rg_pace: bounded fixed-step accumulator), the phase itself runs flat out
 *          (no idle-jump sleeps), and host_half presents only when no further phase is owed
 *          and the frame cap allows (0..k phases per present; between-phase presents are the
 *          renderer lane's interpolation, rg_pace_between: none yet).
 * The game sees neither: its state is a function of the inputs per phase. */
static uint64_t jit_rand(void)
{
    uint64_t x = R.jit_seed ? R.jit_seed : 0x9E3779B97F4A7C15ull;
    x ^= x << 13; x ^= x >> 7; x ^= x << 17;
    return R.jit_seed = x;
}
static uint64_t pace_now(void)
{
    uint64_t t = R.pacer.now_ns(R.pacer.clock_user);
    if (R.pace_jit_ms) {   /* $RG_PACE_JITTER: a late, noisy reading, never going backwards */
        t += jit_rand() % ((uint64_t)R.pace_jit_ms * 500000u + 1u);
        if (t < R.jit_last) t = R.jit_last;
        R.jit_last = t;
    }
    return t;
}
#ifdef RG_HAVE_GPU
static int ov_present_at_phase(void);
static void ov_present_pending(void);
#endif
#if RT_IP
static int ip_present(double tau);
static int ipa_on(void);
static int ipa_busy(void);
static int ipa_flush(void);
static int ipa_request(double tau, int plain);
static int ipw_is_on(void);
static void ipw_send_anchor(void);
static void ipw_off(void);
static void ipw_report(void);
#endif

#if RG_NATIVE_ONLY
/* the loop's idle jumps slept to wall time (the retail cadence, throttle on): rg_pacer's algorithm with its anchor
 * in logic-time ns (emurt kern) */
static void pace_loop_hook(int64_t from_ns, int64_t to_ns, void *user)
{
    rg_pacer *p = (rg_pacer *)user;
    if (R.pace.cfg.mode != RG_PACE_RETAIL || !p->throttle)
        return;
    uint64_t from = (uint64_t)from_ns, to = (uint64_t)to_ns;
    uint64_t now = p->now_ns(p->clock_user);
    if (!p->anchored || from < p->anchor_cycles) {
        p->anchored = 1;
        p->anchor_cycles = from; /* (logic ns here) */
        p->anchor_ns = now;
    }
    uint64_t vns = to - p->anchor_cycles;
    if (p->speed > 1.0)
        vns = (uint64_t)((double)vns / p->speed); /* gameplay.battle_speed */
    uint64_t target = p->anchor_ns + vns;
    if (now >= target) {
        if (now - target > p->max_lag_ns) { /* too far behind: drop the debt */
            p->anchor_cycles = to;
            p->anchor_ns = now;
            p->resyncs++;
        }
        return;
    }
    uint64_t d = target - now;
    p->sleeps++;
    p->slept_ns += d;
    p->sleep_ns(p->clock_user, d);
}
#else
static void pace_kernel_hook(uint64_t from, uint64_t to, void *user)
{
    if (R.pace.cfg.mode == RG_PACE_RETAIL)
        rg_pacer_hook(from, to, user);
}
#endif

/* the display's refresh rate for display.frame_rate "display" (0: unknown / headless) */
static double disp_hz_now(void) { return R.host ? rg_host_display_hz(R.host) : 0.0; }

static void pace_update(void)
{
    rg_settings *s = R.cfg.settings;
    double hz = disp_hz_now();
    if (R.pace_applied && (!s || rg_settings_generation(s) == R.pace_gen) && hz == R.pace_hz)
        return;
    int first = !R.pace_applied;
    R.pace_applied = 1;
    R.pace_gen = s ? rg_settings_generation(s) : 0;
    R.pace_hz = hz;
    rg_pace_config c;
    rg_pace_default_config(&c);
    if (s && rg_settings_find(s, "display.pacing") >= 0 && rg_settings_get_enum(s, "display.pacing") == 1)
        c.mode = RG_PACE_HOST;
    const char *e = getenv("RG_PACE");
    if (e && *e)
        c.mode = !strcmp(e, "host") ? RG_PACE_HOST : RG_PACE_RETAIL;
    if (!R.cfg.throttle || R.cfg.headless)
        c.mode = RG_PACE_RETAIL; /* no host clock: the deterministic cadence */
    if (s && rg_settings_find(s, "display.frame_rate") >= 0) {
        c.cap_fps = (uint32_t)rg_frame_cap_fps(rg_settings_get_enum(s, "display.frame_rate"), hz);
        /* gameplay.battle_speed with frame_rate original: presents stay at most 60 a second */
        c.speed_cap_fps = rg_settings_get_enum(s, "display.frame_rate") == 0 ? 60u : 0u;
    } else
        c.speed_cap_fps = 60u;
    if (s && rg_settings_find(s, "display.vsync") >= 0)
        c.vsync = rg_settings_get_bool(s, "display.vsync");
#if RT_IP
    /* display.interpolation (or $RG_INTERP): presents interpolated between game frames */
    /* (paused while a battle runs sped up: gameplay.battle_speed; the phases come faster than
     * the interpolation's host-time grid assumes) */
    nr_ip_configure(s && rg_settings_find(s, "display.interpolation") >= 0 && rg_settings_get_bool(s, "display.interpolation") &&
                    !(R.speed > 1.0));
#endif
    e = getenv("RG_PACE_MAX_TICKS");
    if (e && *e)
        c.max_ticks = (uint32_t)strtoul(e, NULL, 0);
    e = getenv("RG_PACE_CAP");
    if (e && *e)
        c.cap_fps = (uint32_t)strtoul(e, NULL, 0);
    e = getenv("RG_PACE_CATCHUP"); /* phases owed before presents are skipped (rg_pace.h) */
    if (e && *e)
        c.catchup = (uint32_t)strtoul(e, NULL, 0);
    e = getenv("RG_PACE_COST_AT_DECISION"); /* control: phase cost without the GS worker wait */
    c.cost_at_decision = e && e[0] == '1';
    /* nothing presents between phases: every phase presents (a cap >= 60 paces nothing then);
     * $RG_PACE_PHASE_RATE=0 = the cap's slots decide as before (control) */
    e = getenv("RG_PACE_PHASE_RATE");
    c.phase_rate = !(e && e[0] == '0');
#if RT_IP
    if (nr_ip_on()) c.phase_rate = 0;
#endif
    if (!first && c.mode != R.pace.cfg.mode)
        rg_pacer_reset(&R.pacer); /* re-anchor the idle-jump pacer */
    if ((first || c.mode != R.pace.cfg.mode || c.cap_fps != R.pace.cfg.cap_fps || c.vsync != R.pace.cfg.vsync) &&
        !R.cfg.quiet && R.cfg.throttle && !R.cfg.headless)
        fprintf(stderr, "rg_runtime: pacing %s (frame cap %u, vsync %s, up to %u phases per present)\n",
                c.mode == RG_PACE_HOST ? "host clock" : "retail", c.cap_fps, c.vsync ? "on" : "off",
                c.max_ticks);
    rg_pace_configure(&R.pace, &c);
}

void rg_runtime_set_speed(double speed, int stage)
{
    R.speed_req = speed >= 1.0 ? speed : 1.0;
    R.speed_stage_req = stage;
}

/* gameplay.battle_speed: the speed asked for since the last field, applied at a phase boundary */
static void speed_update(void)
{
    double sp = R.speed_req >= 1.0 ? R.speed_req : 1.0;
    if (R.speed == 0.0) R.speed = 1.0;
    if (sp != R.speed) {
        int ip_change = (sp > 1.0) != (R.speed > 1.0);
        R.speed = sp;
        R.speed_changes++;
        rg_pace_set_speed(&R.pace, sp);
        rg_pacer_set_speed(&R.pacer, sp);
        if (ip_change)
            R.pace_applied = 0;   /* pace_update again: interpolation paused / resumed */
        if (getenv("RG_BSPEED_LOG"))
            fprintf(stderr, "rg_runtime: battle speed %.2f at field %llu\n", sp, (unsigned long long)R.st.fields);
    }
    if (R.speed > 1.0) R.speed_fields++;
    if (R.host && (R.speed_stage_req != R.speed_stage || R.speed_stage)) {
        R.speed_stage = R.speed_stage_req;
        rg_host_audio_set_speed(R.host, R.speed_stage ? R.speed : 0.0);
    }
}

/* host mode: wait until host time owes the next VBlank phase */
static void pace_before_field(void)
{
    speed_update();
    pace_update();
    if (R.pace_jit_ms && jit_rand() % 8u == 0) {   /* $RG_PACE_JITTER: a host stall */
        uint64_t ns = jit_rand() % ((uint64_t)R.pace_jit_ms * 1000000u + 1u);
        R.jit_stalls++;
        R.jit_stall_ns += ns;
        R.pacer.sleep_ns(R.pacer.clock_user, ns);
    }
    if (R.pace.cfg.mode == RG_PACE_HOST) {
        for (;;) {
            uint64_t now = pace_now();
            uint64_t w = rg_pace_until_tick(&R.pace, now);
            if (!w)
                break;
            /* N presents per phase: interpolated presentation shows a new image between phases
             * when rg_pace_between says its slot came, then sleeps rg_pace_sleep_ns(.., between) */
            int between = 0;
#if RT_IP
            if (ipw_is_on()) {
                /* the worker presents between phases: just wait for the phase */
            } else if (ipa_on()) {
                /* asynchronous: present a finished request, queue the next at its slot, and
                 * while one is in flight look again shortly (never wait for it) */
                uint32_t a16 = 0;
                if (ipa_flush()) { R.ip_between++; continue; }
                between = 1;
                if (!ipa_busy() && rg_pace_between(&R.pace, now, &a16)) {
                    if (ipa_request((double)R.pace.ticks + (double)a16 / 65536.0, 0)) {
                        rg_pace_presented(&R.pace, now);
                        continue;
                    }
                    between = 0;   /* nothing to interpolate yet: wait for the phase */
                }
                if (ipa_busy()) {
                    uint64_t sl = w < 500000u ? w : 500000u;
                    R.pace.waits++;
                    R.pace.slept_ns += sl;
                    R.pacer.sleep_ns(R.pacer.clock_user, sl);
                    continue;
                }
            } else if (nr_ip_on() && R.cfg.present && !R.cfg.headless) {
                uint32_t a16 = 0;
                between = 1;
                if (rg_pace_between(&R.pace, now, &a16)) {
                    if (ip_present((double)R.pace.ticks + (double)a16 / 65536.0)) {
                        R.ip_between++;
                        rg_pace_presented(&R.pace, pace_now());
                        continue;
                    }
                    between = 0;   /* nothing to interpolate yet: wait for the phase */
                }
            }
#endif
            uint64_t sl = rg_pace_sleep_ns(&R.pace, w, now, between);
            R.pace.waits++;
            R.pace.slept_ns += sl;
            R.pacer.sleep_ns(R.pacer.clock_user, sl);
        }
    }
    if (!R.pace.t0_ns)
        R.pace.t0_ns = pace_now(); /* statistics only (retail: the report's wall time) */
#ifdef RG_HAVE_GPU
    /* the frame the worker composed at the last field's end goes on screen at this phase's
     * start (the host clock's grid) instead of after this phase's EE step (whose length varies
     * from 0.2 to 13 ms in a 30 Hz scene: uneven intervals); when the worker has not finished
     * it, host_half presents it as before.  $RG_PRESENT_AT_PHASE=0: control */
    if (R.pace.cfg.mode == RG_PACE_HOST && ov_present_at_phase()) {
        ov_present_pending();
        R.ov_at_phase++;
    }
#endif
    rg_pace_take_tick(&R.pace);
#if RT_IP
    nr_ip_tick(R.pace.ticks); /* the phase clock of the frame starts (interpolation weights) */
    if (R.pace.cfg.mode == RG_PACE_HOST) ipw_send_anchor(); /* (the worker's presents: host time in phases) */
#endif
    if (R.pst_phase && R.pace.cfg.mode == RG_PACE_HOST)   /* (host time in phases at last_ns = ticks + acc; + ns from it to the anchor's send) */
        fprintf(R.pst_phase, "%llu\t%llu\t%.6f\t%llu\t%llu\t%llu\n", (unsigned long long)R.pace.last_ns, (unsigned long long)R.pace.ticks,
                (double)R.pace.acc / (double)RG_PACE_FIELD_U, (unsigned long long)rt_logic_ticks(), (unsigned long long)R.pace.resyncs,
                (unsigned long long)(R.pst_anchor_ns > R.pace.last_ns ? R.pst_anchor_ns - R.pace.last_ns : 0));
}

static void pace_log_row(int force)
{
    if (!R.pace_log || !R.pace.t0_ns)
        return;
    uint64_t sec = (pace_now() - R.pace.t0_ns) / 1000000000ull;
    if (!force && sec == R.pace_sec)
        return;
    uint64_t lt = rt_logic_ticks();
    fprintf(R.pace_log, "%llu\t%llu\t%llu\t%llu\t%llu\n", (unsigned long long)R.pace_sec,
            (unsigned long long)(R.pace.ticks - R.pace_row_ticks),
            (unsigned long long)(R.pace.presents - R.pace_row_presents), (unsigned long long)(lt - R.pace_row_logic),
            (unsigned long long)R.pace.resyncs);
    fflush(R.pace_log);
    R.pace_sec = sec;
    R.pace_row_ticks = R.pace.ticks;
    R.pace_row_presents = R.pace.presents;
    R.pace_row_logic = lt;
}

/* $RG_PACE_LOG (1 or a path): one summary line at shutdown */
static void pace_report(void)
{
    const rg_pace *p = &R.pace;
    if (!getenv("RG_PACE_LOG"))
        return;
    pace_log_row(1);
    double wall = p->t0_ns ? (double)(pace_now() - p->t0_ns) / 1e9 : 0.0;
    uint64_t lt = rt_logic_ticks();
    fprintf(stderr,
            "rg_pace: mode=%s cap=%u vsync=%d k=%u wall=%.2fs phases=%llu (%.3f/s) logic_ticks=%llu (%.3f/s) "
            "presents=%llu (%.3f/s) between=%llu waits=%llu slept=%.2fs resyncs=%llu dropped=%llu forced=%llu "
            "catchup=%u slow_presents=%llu phase_cost=%.1fms phases/present:",
            p->cfg.mode == RG_PACE_HOST ? "host" : "retail", p->cfg.cap_fps, p->cfg.vsync, p->cfg.max_ticks, wall,
            (unsigned long long)p->ticks, wall > 0 ? p->ticks / wall : 0.0, (unsigned long long)lt,
            wall > 0 ? lt / wall : 0.0, (unsigned long long)p->presents, wall > 0 ? p->presents / wall : 0.0,
            (unsigned long long)p->between_presents, (unsigned long long)p->waits, p->slept_ns / 1e9,
            (unsigned long long)p->resyncs, (unsigned long long)p->dropped_ticks, (unsigned long long)p->forced,
            p->cfg.catchup, (unsigned long long)p->skipped_slow, p->cost_ns / 1e6);
    if (R.pace_jit_ms)
        fprintf(stderr, "jitter=%ums stalls=%llu (%.2fs) ", R.pace_jit_ms, (unsigned long long)R.jit_stalls,
                R.jit_stall_ns / 1e9);
    for (int i = 0; i < RG_PACE_HIST; i++)
        if (p->hist[i])
            fprintf(stderr, " %d%s:%llu", i, i == RG_PACE_HIST - 1 ? "+" : "", (unsigned long long)p->hist[i]);
    fprintf(stderr, "\n");
}

/* ---------------------------------------------------------------- config */
void rg_runtime_default_config(rg_runtime_config *c)
{
    memset(c, 0, sizeof *c);
    c->throttle = 1;
    c->audio = 1;
    c->present = 1;
    c->scale = RG_SCALE_LINEAR;
    c->title = "Rogue Galaxy";
    c->main_priority = 1;
    c->vblank_start_line = 240;
    c->host_stack_size = 1u << 20;
    c->gpu = -1;
    c->gpu_scale = 0;
    c->cdvd_model = -1;
}

void rg_runtime_config_from_settings(rg_runtime_config *c, struct rg_settings *s)
{
    c->settings = s;
    if (!s)
        return;
    if (rg_settings_find(s, "system.throttle") >= 0)
        c->throttle = rg_settings_get_bool(s, "system.throttle");
    if (rg_settings_find(s, "audio.enabled") >= 0)
        c->audio = rg_settings_get_bool(s, "audio.enabled");
    if (rg_settings_find(s, "display.window_mode") >= 0)
        c->fullscreen = rg_settings_get_enum(s, "display.window_mode") != 0;
    if (rg_settings_find(s, "display.scale") >= 0)
        c->scale = rg_settings_get_enum(s, "display.scale");
    if (rg_settings_find(s, "saves.dir") >= 0) {
        /* saves.dir [restart]: below --saves (parsed after this) and $RG_SAVES */
        static char saves[512];
        const char *d = rg_settings_get_string(s, "saves.dir");
        const char *env = getenv("RG_SAVES");
        if (d && *d && !(env && *env)) {
            snprintf(saves, sizeof saves, "%s", d);
            c->saves_dir = saves;
        }
    }
}

static const char *k_step_names[RG_INIT_COUNT] = {
    "?", "host", "kernel", "graphics", "hwbus", "cdvd", "cards", "iop", "observers", "game-ram",
};

const char *rg_runtime_init_step_name(int step)
{
    return step > 0 && step < RG_INIT_COUNT ? k_step_names[step] : "?";
}

int rg_runtime_init_order(int *out, int cap)
{
    int n = R.norder < cap ? R.norder : cap;
    for (int i = 0; i < n; i++)
        out[i] = R.order[i];
    return R.norder;
}

static void step_done(int s)
{
    if (R.norder < RG_INIT_COUNT)
        R.order[R.norder++] = s;
}

#if RG_IOP_ORACLE /* RG_NATIVE_ONLY: no CDVD model, no IOP HLE (docs/NATIVE-ONLY.md) */
/* ---------------------------------------------------------------- CDVD glue
 * The drive keeps virtual microseconds; the kernel keeps bus cycles
 * (147.456 per us).  A due time converts UP so that the poll at that cycle
 * converts back to at least the due microsecond. */
static uint64_t us_to_cycles_ceil(uint64_t us) { return (us * 147456u + 999u) / 1000u; }
static uint64_t cycles_to_us_floor(uint64_t c) { return c * 1000u / 147456u; }

static int cdvd_dev_next(void *user, uint64_t *due)
{
    (void)user;
    uint64_t us;
    if (!cdvd_next_event(&us))
        return 0;
    *due = us_to_cycles_ceil(us);
    return 1;
}

static void cdvd_dev_poll(void *user, uint64_t now)
{
    (void)user;
    int busy = cdvd_drive_busy();
    cdvd_poll(cycles_to_us_floor(now)); /* also keeps the drive's clock at the kernel's */
    if (busy) {
        R.st.cdvd_polls++;
        if (!cdvd_drive_busy())
            R.st.cdvd_completions++;
    }
}

/* sceCdSync(0) -> cdvd_drive_wait -> here: block the EE thread on a
 * kernel-private timed wait (no sema id); the kernel's device poll at the due
 * cycle completes the command before the thread runs again.  Outside a guest
 * thread (host setup) the drive's own clock jumps, as without a kernel. */
static void cdvd_wait_hook(void *ctx, uint64_t due_us)
{
    (void)ctx;
    R.st.cdvd_waits++;
    if (ps2k_get_thread_id() > 0 && !ps2k_in_handler() &&
        ps2k_wait_until(us_to_cycles_ceil(due_us)) == 0)
        return;
    cdvd_poll(due_us);
}
#endif /* RG_IOP_ORACLE */

/* ---------------------------------------------------------------- pad glue */
static rg_runtime_pad_fn g_pad_hook;
static void *g_pad_hook_user;
void rg_runtime_set_pad_hook(rg_runtime_pad_fn fn, void *user)
{
    g_pad_hook = fn;
    g_pad_hook_user = user;
}
uint64_t rg_runtime_run_hash(void) { return R.st.run_hash; }

static int pad_source(void *user, int port, uint64_t vblank, rg_pad_report *out)
{
    (void)user;
    rg_pad p;
    uint32_t vbl = R.cfg.game_vblank ? R.cfg.game_vblank(R.cfg.game_vblank_user, vblank) : (uint32_t)vblank;
    memset(out, 0, sizeof *out);
    if (g_pad_hook) {
        /* online versus (rg_runtime_set_pad_hook): the session's lock-step stream */
        uint8_t st[4] = {0x80, 0x80, 0x80, 0x80};
        int conn = port == 0;
        rg_pad_neutral(&p);
        g_pad_hook(g_pad_hook_user, port, vbl, &p.buttons, st, &conn);
        p.lx = st[0];
        p.ly = st[1];
        p.rx = st[2];
        p.ry = st[3];
        rg_pad_fill_pressure(&p);
        out->connected = conn ? 1 : 0;
    } else {
        rg_host_read_pad(R.host, port, vbl, &p);
        if (port == 0)
            out->connected = 1;
        else
            out->connected = rg_host_port_connected(R.host, 1) ? 1 : 0; /* live 2-player only */
    }
    out->has_pressure = 1;
    out->buttons = p.buttons;
    out->lx = p.lx;
    out->ly = p.ly;
    out->rx = p.rx;
    out->ry = p.ry;
    for (int i = 0; i < RG_PAD_P_COUNT && i < RG_PRS_COUNT; i++)
        out->pressure[i] = p.pressure[i]; /* same byte order (DS2 bytes 8..19) */
    R.st.pad_reads++;
    uint32_t rec[3] = {(uint32_t)port, vbl, p.buttons};
    fold_part(0, &R.st.run_hash, rec, sizeof rec);
    return 1;
}

/* (emurt dev) the game pad's input latch, once per field start (E4 order 20): one sample per field,
 * keyed by the loop's field number (the input source's key, as the run hash records it) */
static void pad_field_latch(void *user)
{
    (void)user;
    rg_gamepad_latch((uint64_t)(uint32_t)rg_loop_field());
}

static void pad_rumble(void *user, int port, uint8_t small, uint8_t large)
{
    (void)user;
    R.st.rumble_changes++;
    rg_host_rumble(R.host, port, small, large);
}

/* ---------------------------------------------------------------- IOP glue */
#if RG_IOP_ORACLE
/* iop_hle_install's post-install: the real pad, card and sound servers replace
 * the placeholders at boot (and after every rg_sif_boot), not at first Init. */
static void iop_post_install(void *user)
{
    (void)user;
    padman_install();
    mcserv_install();
    snd_config sc;
    snd_default_config(&sc);
    sc.quiet = R.cfg.quiet;
    snd_install(&sc);
}
#endif

/* ---------------------------------------------------------------- observers */
/* Model-side work at the exact virtual time of the VBlank edge (it may run on
 * a guest fiber: no kernel calls).  The host half (events, audio push,
 * present) runs after the field in rg_runtime_run_field. */
/* (emurt gsin) the display description's 16 words a presentation snapshot copies: natively nr_display.c's description,
 * else the GS model's privileged words */
#if defined(RG_NATIVE_GS) && RG_NATIVE_GS
#define RT_DISP_WORDS() nr_display_block()
#else
#define RT_DISP_WORDS() ((const uint64_t *)R.gs->preg)
#endif
static void on_vblank(int which, uint64_t field, void *user)
{
    (void)user;
    (void)field;
    if (which == PS2K_VBLANK_START) {
        R.st.vblank_start++;
#if !(defined(RG_NATIVE_GS) && RG_NATIVE_GS)
        gs_vsync(R.gs);                   /* CSR.FIELD toggle + VSINT */
#endif   /* (natively: the field parity is nr_display_field_tick, an E4 field callback) */
        if (!rg_iop_native()) { /* (emurt dev) the native game pad latches at field start (E4) */
#if RG_IOP_ORACLE
            padman_update(ps2k_vblank_count()); /* padman's per-frame DMA buffer write */
            snd_sync();                       /* render audio up to this VBlank */
#endif
        }
#ifdef RG_HAVE_NATIVE_AUDIO
        rg_audio_runtime_sync();          /* the native engine, to the same frame */
#endif
    } else {
        R.st.vblank_end++;
    }
}
#if RG_NATIVE_ONLY
/* (emurt kern, E4) rg-game: the field-start work above, as a field callback of the loop (order 30) */
static void on_field_start(void *user) { on_vblank(PS2K_VBLANK_START, (uint64_t)(uint32_t)rg_loop_field() - 1u, user); }
#endif

/* ---------------------------------------------------------------- init */
static const char *pick(const char *v, const char *env, const char *def, char *buf, size_t cap)
{
    const char *s = v ? v : getenv(env);
    if (!s || !*s)
        s = def;
    snprintf(buf, cap, "%s", s);
    return buf;
}

#if RG_IOP_ORACLE /* (only the CDVD mount uses it) */
static int file_exists(const char *dir, const char *name)
{
    char p[600];
    snprintf(p, sizeof p, "%s/%s", dir, name);
    FILE *f = fopen(p, "rb");
    if (!f)
        return 0;
    fclose(f);
    return 1;
}
#endif

static void run_service_hooks(void);
static void gpu_choose(void);
static void gpu_start(void);
static void gfx_update(void);
#ifdef RG_HAVE_NATIVE_RENDER
#if RG_NATIVE_ONLY
/* the GS model's SIGNAL / FINISH events (what dmac_attach_gs wired in the oracle): a direct completion
 * (C2); rg-game registers no GS handler, so no game function is attached (emufinal kern r3) */
static void gs_irq_kernel(void *user, uint32_t ev)
{
    (void)user; (void)ev;
    rg_loop_complete(RG_COMPLETE_GS, 0, 0);
}
#endif
void nr_fl_set_consumer(int on);   /* (emurt scene) nr_fx.h: a renderer consumes the frame list */
#endif
#if defined(RG_HAVE_NATIVE_RENDER) && !RG_NATIVE_ONLY
/* (fixer r1) the oracle twin: the frame list's channel-1 send (libdma.c rg_fl_send -> sceDmaSend) runs the typed list
 * (nr_fx.c nr_fl_send) instead of walking game memory (no list words are written there any more); the DMAC model then
 * finishes the transfer as for any walked chain (its completion and interrupt line), as emufinal's adapter did */
int nr_fl_send(unsigned int list);
int nr_fl_begun(void);
int nr_cl_on(void);   /* (lane orc) nr_cmd.h */
static int fl_chain(uint32_t tadr, int tte, rg_vif1_chain_res *r)
{
    (void)tte;
    if (!nr_fl_begun()) return 1;   /* (fixer r2) not a frame list (runtime demo, gpu_smoke): the DMAC walks it */
    memset(r, 0, sizeof *r);
    r->irq = nr_fl_send(tadr);
    r->tadr = tadr;
    return 0;
}
#endif

static void gpu_stop(void);
static void dump_field(void);
static void rec_field_start(void);
static void rec_field_end(void);
static double wall_ms(void);
static int read_display(uint32_t *w, uint32_t *h);
/* $RG_PRESENT_LOG: the wall time a present returned, its kind (0 read-back copy, 1 zero-copy,
 * 2 zero-copy composed on the worker (overlap), 3 interpolated), the field and the ms the present
 * took on this thread (from present_start: pass + compose + the window's present) and of it the
 * window's present (interpolated presents: rg_host_present_shared; the rest is the GS worker
 * running the pass behind whatever it had queued, and the compose) */
static double g_present_t0, g_present_tw;   /* (tw: the window's present began) */
static void present_start(void) { if (R.present_log) { g_present_t0 = wall_ms(); g_present_tw = 0.0; } }
static void present_mark(int kind)
{
    if (!R.present_log) return;
    double t = wall_ms();
    fprintf(R.present_log, "%.3f\t%d\t%llu\t%.3f\t%.3f\n", t - R.present_log_t0, kind, (unsigned long long)R.st.fields,
            g_present_t0 > 0.0 ? t - g_present_t0 : 0.0, g_present_tw > 0.0 ? t - g_present_tw : 0.0);
    g_present_t0 = 0.0;
}
static void wav_open(void);
static void wav_close(void);

int rg_runtime_init(const rg_runtime_config *cfg)
{
    if (R.inited)
        return -1;
    memset(&R, 0, sizeof R);
    if (cfg)
        R.cfg = *cfg;
    else
        rg_runtime_default_config(&R.cfg);
    if (R.cfg.headless)
        R.cfg.throttle = 0;
    pick(R.cfg.data_dir, "RG_DATA", "data", R.data_dir, sizeof R.data_dir);
    pick(R.cfg.saves_dir, "RG_SAVES", "saves", R.saves_dir, sizeof R.saves_dir);
    gpu_choose();
    R.audio = (int16_t *)malloc(AUDIO_CAP_FRAMES * 2 * sizeof(int16_t));
    R.frame_cap = DISPLAY_CAP_PX * (uint32_t)(R.cfg.gpu ? R.gpu_scale * R.gpu_scale : 1);
    R.frame = (uint32_t *)malloc((size_t)R.frame_cap * sizeof(uint32_t));
    if (!R.audio || !R.frame)
        goto fail;
    R.st.run_hash = 0xcbf29ce484222325ull;
    {
        const char *hl = getenv("RG_HASH_LOG");
        if (hl && *hl && (g_hash_log = fopen(hl, "w")) != NULL)
            fputs("field\trun_hash\tpad\taudio\tdisplay\tktrace\tktrace_n\tnow\n", g_hash_log);
    }
    wav_open();

    /* The game RAM block first (step 9 only binds it): it must end below
     * 0x10000000 (below), and a windowed host creates the SDL window and its
     * D3D11 renderer, whose display-driver DLLs and heaps fragment the low
     * address space: with the block allocated at step 9 a windowed GPU run
     * got 0x1CFCB000 and faulted on the first 28-bit masked address. */
    if (rg_crt0_init() != 0)
        goto fail;

    /* 1. host shell */
    {
        rg_host_config hc;
        rg_host_config_default(&hc);
        if (R.cfg.settings)
            rg_host_config_from_settings(&hc, R.cfg.settings); /* window size, vsync, ... */
        hc.title = R.cfg.title;
        hc.headless = R.cfg.headless;
        hc.audio = R.cfg.audio;
        hc.fullscreen = R.cfg.fullscreen;
        hc.scale = (rg_scale_mode)R.cfg.scale;
        R.host = rg_host_create(&hc);
        if (!R.host) {
            fprintf(stderr, "rg_runtime: host: %s\n", rg_host_last_error());
            goto fail;
        }
        if (R.cfg.input_script) {
            char err[256];
            if (rg_input_script_load(&R.script, R.cfg.input_script, err, sizeof err) != 0) {
                fprintf(stderr, "rg_runtime: input script: %s\n", err);
                goto fail;
            }
            R.have_script = 1;
            rg_host_set_input_script(R.host, &R.script);
        }
        if (R.cfg.settings) {
            /* cfg fields set after rg_runtime_config_from_settings win */
            rg_host_settings_from_config(R.cfg.settings, &hc);
            rg_host_attach_settings(R.host, R.cfg.settings, R.cfg.settings_path);
            /* the Saves page's save manager: names, PCSX2 import (docs/SAVES.md 4c) */
            rg_menu_set_saves(rg_host_settings_menu(R.host), mc_menu_ops());
        }
        runtime_icon();
        runtime_discord();
        rg_pacer_init(&R.pacer, R.cfg.throttle);
        rg_pace_init(&R.pace, NULL);
        {
            const char *pl = getenv("RG_PACE_LOG");
            if (pl && *pl && strcmp(pl, "1")) {
                R.pace_log = fopen(pl, "w");
                if (R.pace_log)
                    fprintf(R.pace_log, "#sec\tphases\tpresents\tlogic_ticks\tresyncs\n");
            }
            const char *pr = getenv("RG_PRESENT_LOG");
            if (pr && *pr) {
                R.present_log = rg_host_log_fopen(pr);   /* (lane rsoak: never blocks on the disk) */
                if (R.present_log) {
                    R.present_log_t0 = wall_ms();
                    fprintf(R.present_log, "#ms\tkind\tfield\tpresent_ms\twindow_ms\n");
                }
            }
            /* (lane ijitt, measurement) $RG_PRESENT_STATS=prefix: prefix.host.tsv (rg_host_present_stats:
             * window present / GPU finish / frame statistics / vblanks), prefix.phase.tsv (each phase
             * start: pacer clock, ticks, owed phases, logic ticks), prefix.rt.tsv (each presented frame:
             * its tag = the time it was made for, what it shows) */
            const char *ps = getenv("RG_PRESENT_STATS");
            if (ps && *ps && R.host) {
                char pth[1024];
                snprintf(pth, sizeof pth, "%s.host.tsv", ps);
                if (rg_host_present_stats(R.host, pth) != 0 && !R.cfg.quiet)
                    fprintf(stderr, "rg_runtime: RG_PRESENT_STATS: no window statistics (not Direct3D 11?)\n");
                snprintf(pth, sizeof pth, "%s.phase.tsv", ps);
                R.pst_phase = rg_host_log_fopen(pth);   /* (lane rsoak) */
                snprintf(pth, sizeof pth, "%s.rt.tsv", ps);
                R.pst_rt = rg_host_log_fopen(pth);   /* (lane rsoak) */
                if (R.pst_phase) fprintf(R.pst_phase, "#ns\tticks\tacc_phases\tlogic\tresyncs\n");
                if (R.pst_rt) fprintf(R.pst_rt, "#K\ttag_ns\tret_ns\tkind\ttau\tS\talpha\tcode\tframe\tbacklog | O: cf_ticks cf_logic\n");
            }
        }
        step_done(RG_INIT_HOST);
    }

    /* 2. the game loop (rg-game: the native loop; the oracle twin: the EE kernel) */
#if RG_NATIVE_ONLY
    {
        rg_loop_config lc;
        rg_loop_default_config(&lc);
        lc.vblank_start_line = R.cfg.vblank_start_line ? R.cfg.vblank_start_line : 240;
        lc.main_priority = R.cfg.main_priority;
        if (R.cfg.host_stack_size > lc.stack_bytes)
            lc.stack_bytes = R.cfg.host_stack_size;
        if (rg_loop_init(&lc) != 0) {
            fprintf(stderr, "rg_runtime: rg_loop_init failed (a run is active)\n");
            goto fail;
        }
        step_done(RG_INIT_KERNEL);
    }
#else
    {
        ps2k_config kc;
        ps2k_default_config(&kc);
        kc.vblank_start_line = R.cfg.vblank_start_line ? R.cfg.vblank_start_line : 240;
        kc.stop_at_cycles = R.cfg.stop_at_cycles;
        kc.stall_cycles = R.cfg.stall_cycles;
        kc.kcall_cycles = R.cfg.kcall_cycles;
        /* RG_THREADS=native (docs/NATIVE-THREADS.md "Slice 5"): the frame-driven kernel; it
         * needs the native sound path (its threads are driven steps there) */
#ifdef RG_HAVE_NATIVE_AUDIO
#else
        if (rg_threads_mode() == RG_THREADS_NATIVE)
            rg_threads_force_mode(RG_THREADS_FRAME, "the frame-driven kernel needs the native audio build");
#endif
        kc.native = rg_threads_mode() == RG_THREADS_NATIVE;
        if (R.cfg.host_stack_size)
            kc.host_stack_size = R.cfg.host_stack_size;
        if (ps2k_init(&kc) != 0) {
            fprintf(stderr, "rg_runtime: ps2k_init failed (kernel still running?)\n");
            goto fail;
        }
        step_done(RG_INIT_KERNEL);
    }
#endif

    /* 3. graphics: GS, VU0/VU1, VIF0/VIF1, DMAC and their sinks (DMAC.md "Wiring") */
#if RG_NATIVE_ONLY
    /* native-only: no DMAC model (docs/NATIVE-RENDER.md "DMA without the DMAC"): libdma
     * moves the game's sends itself (libdma_native.c) and the frame chain goes through the
     * walker.  VU1 / VIF1 stay as the executor of the VU1 programs that are not native yet
     * (the main route has none; the INSECT overlay's do), fed by the walker's forward sink.
     * No VIF0 / VU0 model (VU0 is plain C).  The GS raises SIGNAL / FINISH on the kernel. */
    {
#if defined(RG_NATIVE_GS) && RG_NATIVE_GS
        /* no GS model (docs/NATIVE-RENDER.md "Checkpoint 10"): the native state block (saved in
         * the runtime's blob), the privileged registers on it (nr_hw.c), the
         * GIF input and the worker natively; local memory is the device's */
        R.gs = (rt_gs *)calloc(1, sizeof *R.gs);
        if (!R.gs)
            goto fail;
        nr_display_power_on(R.gs);   /* (emurt gsin) the device state block, draw state, display description */
        /* (host memory: the runtime's save-state blob carries the state block and the device
         * store's section, rg_runtime_ss_pre_save / _save / _load / _post_load; gsm stage C) */
#else
        R.gs = gs_create();
        if (!R.gs)
            goto fail;
        R.gs->irq = gs_irq_kernel;
        R.gs->irq_user = NULL;
        /* no VIF1 / VU1 either (docs/NATIVE-RENDER.md "VU1 programs at the walker"): the walker
         * feeds the GS directly and hands VU work to nr_vux.c */
#endif
        step_done(RG_INIT_GRAPHICS);
    }
#else
    {
        R.gs = gs_create();
        R.dmac = dmac_create();
        if (!R.gs || !R.dmac)
            goto fail;
        vu_init(&R.vu1, 1);
        vu_init(&R.vu0, 0);
        R.vu0.vu1 = &R.vu1;
#if RG_VU0_MICRO_BIND
        rg_vu0_micro_bind(&R.vu0);       /* vcallms: VU0 micro mode on the rg_vu0 registers */
#endif
        vif_init(&R.vif0, 0, &R.vu0);
        vif_init(&R.vif1, 1, &R.vu1);
        R.vu1.gif_sink = gs_vu1_gif_sink;   /* PATH1: XGKICK */
        R.vu1.gif_user = R.gs;
        R.vif1.gif_sink = gs_vif1_gif_sink; /* PATH2: DIRECT/DIRECTHL */
        R.vif1.gif_user = R.gs;
        dmac_attach_vif(R.dmac, 0, &R.vif0);
        dmac_attach_vif(R.dmac, 1, &R.vif1);
        dmac_attach_gs(R.dmac, R.gs);       /* PATH3 + VIF1 readback; GS irq -> INTC GS */
        /* SIF0/1/2: the SIF HLE moves data itself (sceSifSetDma, SIF0 events),
         * so the DMAC SIF channels stay unbound.
         * TODO(movie): the movie service binds fromIPU/toIPU here with
         * dmac_set_in/dmac_set_out (via rg_runtime_set_service_hook). */
        sce_graphics_bind(R.dmac, R.gs);
#ifdef RG_HAVE_NATIVE_RENDER
        { void nr_orc_bind(void *gs, void *vif1); nr_orc_bind(R.gs, &R.vif1); }   /* (lane orc) the frame-list adapter's models */
#endif
        step_done(RG_INIT_GRAPHICS);
    }
#endif

    /* 4. HW_* register bus over every model (DMAC asked before the kernel for D_STAT) */
    {
#if !RG_NATIVE_ONLY
        /* native-only: no bus; the game's remaining register sites (T0, GS privileged,
         * VIF1_FBRST) are routed by port/hwaccess.h (docs/NATIVE-RENDER.md "Hardware
         * register sites") */
        hwbus_init();
        hwbus_bind(R.dmac, R.gs);
#endif
        /* frame-driven kernel: a flow's own work costs no logic time (nominal profile):
         * no modelled DMA / register-read costs (docs/NATIVE-THREADS.md "Slice 5") */
#if !RG_NATIVE_ONLY
        if (ps2k_native()) {
            R.dmac->cycles_per_qword = 0;
            hwbus_set_read_cycles(0);
        }
#endif
        /* TODO(movie): hwbus_set_ipu(&ipu_hooks) once src/movie provides the IPU service.
         * TODO(overlay): the overlay manager installs hwbus_set_ovl_resolver. */
        step_done(RG_INIT_HWBUS);
    }

    /* 5. files: the native file service over data/ (docs/NATIVE-FS.md); the CDVD
     *    sector model only for libcdvd callers (cfg.cdvd_model) */
    {
        int nf = rg_fs_mount(R.data_dir);
        const char *ev;
        if (nf < 0)
            say("rg_runtime: no files in %s (run rg-extract)\n", R.data_dir);
        else if (!R.cfg.quiet)
            fprintf(stderr, "rg_fs: mounted %s: %d files\n", R.data_dir, nf);
        ev = getenv("RG_FS_ORACLE");
#if RG_IOP_ORACLE
        if (ev && *ev && *ev != '0')
            rg_fs_oracle_start(R.data_dir);
        if (R.cfg.cdvd_model < 0) {
            ev = getenv("RG_CDVD_MODEL");
            R.cfg.cdvd_model = (ev && *ev) ? (*ev != '0') : 1;
        }
#else
        /* native-only build: no sector model to compare with or mount */
        if (ev && *ev && *ev != '0')
            say("rg_runtime: %s\n", "RG_FS_ORACLE ignored: native-only build (no CDVD model)");
        ev = getenv("RG_CDVD_MODEL");
        if (R.cfg.cdvd_model > 0 || (R.cfg.cdvd_model < 0 && ev && *ev && *ev != '0'))
            say("rg_runtime: %s\n", "CDVD model requested but not built (native-only build)");
        R.cfg.cdvd_model = 0;
#endif
    }
#if RG_IOP_ORACLE
    if (R.cfg.cdvd_model) {
        if (file_exists(R.data_dir, "MANIFEST.tsv")) {
            if (!sceCdHleMount(R.data_dir))
                say("rg_runtime: cannot mount %s (tray empty)\n", R.data_dir);
        } else {
            say("rg_runtime: no MANIFEST.tsv in %s: tray empty (run rg-extract)\n", R.data_dir);
        }
        cdvd_drive_set_clock(0); /* the kernel clock restarts at 0 */
        cdvd_drive_set_wait_hook(cdvd_wait_hook, NULL);
        ps2k_device dev = {"cdvd", cdvd_dev_next, cdvd_dev_poll, NULL};
        R.cdvd_dev_id = ps2k_add_device(&dev);
    }
#endif
    step_done(RG_INIT_CDVD);

    /* 6. memory cards, pad model, host input/rumble.  RG_IOP=native (default,
     *    docs/NATIVE-IOP.md): the native pad and save services, no IOP/SIF at all;
     *    hle (the oracle, or forced while a sound path still needs the IOP HLE). */
    {
        int want = rg_iop_requested_mode();
#ifdef RG_HAVE_NATIVE_AUDIO
#else
        want = RG_IOP_MODE_HLE;
#endif
        rg_iop_set_mode(want);
        if (!R.cfg.quiet)
            fprintf(stderr, "rg_runtime: IOP %s\n", want == RG_IOP_MODE_NATIVE ? "native (no SIF/IOP)" : "hle");
    }
    {
        mccard_config mc;
        mccard_default_config(&mc);
        mc.root = R.saves_dir;
        rg_save_set_time_source(rg_loop_time_ns); /* (emurt dev) card timestamps: 2006-01-31 12:00 + logic time */
        mc.clock = (mc_clock_fn)rg_save_datetime;
        if (R.cfg.settings && rg_settings_find(R.cfg.settings, "saves.backup_keep") >= 0)
            mc.backup_keep = rg_settings_get_int(R.cfg.settings, "saves.backup_keep");   /* (0 = none) */
        if (mccard_init(&mc) != 0)
            say("rg_runtime: memory cards under %s unavailable\n", R.saves_dir);
        mccard_set_meta_hook(discord_meta, NULL);   /* Discord activity text (read-only) */
        if (rg_iop_native()) {
            rg_gamepad_config gc;   /* (L5dev) the same controller for the game pad service */
            rg_gamepad_default_config(&gc);
            gc.start_analog = R.cfg.start_analog;
            gc.keep_analog_lock = !R.cfg.pad_power_cycle;
            rg_gamepad_reset(&gc);
            rg_loop_on_field(pad_field_latch, NULL, 20); /* (emurt dev) E4: the pad latch after display (10), before audio (30) */
        } else {
#if RG_IOP_ORACLE
            padman_config pc;
            padman_default_config(&pc);
            pc.start_analog = R.cfg.start_analog;
            pc.keep_analog_lock = !R.cfg.pad_power_cycle;
            padman_reset(&pc);
#endif
        }
        rg_pad_set_input_source(pad_source, NULL);
        rg_pad_set_rumble_hook(pad_rumble, NULL);
        step_done(RG_INIT_CARDS);
    }

    /* 7. IOP: SIF + IOP RAM + HLE servers (post-install: padman, mcserv, sound).
     *    Native: none of it; fileio's host roots for the native sceOpen. */
    if (rg_iop_native()) {
#ifdef RG_HAVE_NATIVE_AUDIO
        rg_audio_runtime_init(ra_clk_native, NULL, NULL, NULL);
#endif
        rg_fio_set_roots(R.data_dir, NULL);
        step_done(RG_INIT_IOP);
    } else {
#if RG_IOP_ORACLE
        iop_hle_set_post_install(iop_post_install, NULL);
#ifdef RG_HAVE_NATIVE_AUDIO
        rg_audio_runtime_init(ra_clk_native, NULL, NULL, NULL);
#endif
        rg_sif_boot_config sb;
        rg_sif_default_boot_config(&sb);
        sb.cdrom_root = R.data_dir;
        sb.host_root = NULL;
        sb.rpc_latency = R.cfg.rpc_latency;
        sb.dma_setup = R.cfg.sif_dma_setup;
        sb.dma_cycles_per_qword = R.cfg.sif_dma_cycles_per_qword;
        sb.boot_latency = R.cfg.iop_boot_latency;
        sb.use_kernel = 1;
        if (rg_sif_boot(&sb) != 0)
            say("rg_runtime: %s\n", "rg_sif_boot reported a server registration failure");
        step_done(RG_INIT_IOP);
#endif
    }

    /* 8. VBlank observers and real-time pacing */
    {
#if RG_NATIVE_ONLY
        rg_loop_on_field(on_field_start, NULL, 30);
        {
            rg_loop_host_ops ops;
            memset(&ops, 0, sizeof ops);
            ops.field_end = rt_loop_field_end;
            ops.field_begin = rt_loop_field_begin;
            if (R.cfg.throttle) /* the retail cadence only (paced mode sleeps between phases) */
                ops.pacing = pace_loop_hook;
            ops.user = &R.pacer;
            rg_loop_set_host(&ops);
        }
#else
        R.obs_id = ps2k_add_vblank_observer(on_vblank, NULL);
        if (R.cfg.throttle) /* the retail cadence only (paced mode sleeps between phases) */
            ps2k_set_pacing_hook(pace_kernel_hook, &R.pacer);
#endif
        step_done(RG_INIT_OBSERVERS);
    }

    /* 9. crt0: the game heap (one host allocation, docs/NATIVE-CPU.md section 8) */
    {
        if (rg_crt0_init() != 0)
            goto fail;
        step_done(RG_INIT_GAME_RAM);
    }

    /* Game pointers are host addresses (i686).  The still-emulated DMA path
     * (renderer lane) keeps 28 bits of DMA addresses in three render overrides, so
     * with RG_HEAP_DMA_PLACEMENT the heap must end below 0x10000000 (docs/GPU.md
     * "Real game validation": with the GPU renderer created first, the D3D11
     * runtime and the display driver pushed it to 0x143A2000 and the first
     * VIF1 chain read a masked address). */
#if RG_HEAP_DMA_PLACEMENT
    {
        const rg_ps2_ram *ram = rg_crt0_ram();
        if (ram && (uintptr_t)ram->heap_end > RG_HEAP_DMA_HI)
            fprintf(stderr, "rg_runtime: warning: game heap at %p ends above 0x10000000; "
                            "28-bit address masks will fault\n", (void *)ram->heap_start);
    }
#endif

    R.inited = 1;
    /* TODO(overlay): call the overlay manager's install (hwbus resolver,
     * MAIN -> 0x4E9E80 call table) from the service hook. */
    run_service_hooks();
    /* The GPU renderer starts last for the same reason: after every
     * allocation the game addresses (RAM block, service buffers). */
    gpu_start();
    /* GS worker thread (docs/PERF-3D.md): GIF input executes beside the EE
     * and VU1; the GS's observable state is unchanged.  $RG_GS_ASYNC=0: off */
    {
        const char *ga = getenv("RG_GS_ASYNC");
        if (!(ga && ga[0] == '0') && gsq_start() == 0 && !R.cfg.quiet)
            fprintf(stderr, "rg_runtime: GS input on a worker thread\n");
    }
    return 0;

fail:
    R.inited = 1; /* let shutdown free what was built */
    rg_runtime_shutdown();
    return -1;
}

int rg_runtime_inited(void) { return R.inited; }

/* Several services (overlay manager, movie service, ...) each register one
 * hook; all run in registration order after init. Registering the same
 * (fn, user) pair twice is a no-op. */
#define RG_MAX_SERVICE_HOOKS 8
static struct { rg_runtime_service_fn fn; void *user; } g_svc[RG_MAX_SERVICE_HOOKS];
static int g_nsvc;

static void run_service_hooks(void)
{
    for (int i = 0; i < g_nsvc; i++)
        g_svc[i].fn(g_svc[i].user);
}

void rg_runtime_set_service_hook(rg_runtime_service_fn after_init, void *user)
{
    if (!after_init)
        return;
    for (int i = 0; i < g_nsvc; i++)
        if (g_svc[i].fn == after_init && g_svc[i].user == user)
            return;
    if (g_nsvc == RG_MAX_SERVICE_HOOKS) {
        say("rg_runtime: %s\n", "too many service hooks (max 8)");
        abort();
    }
    g_svc[g_nsvc].fn = after_init;
    g_svc[g_nsvc].user = user;
    g_nsvc++;
    if (R.inited)
        after_init(user);
}

/* ---------------------------------------------------------------- audio dump */
static void wav_le32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

/* Writes the 44-byte canonical PCM header for `frames` stereo s16 frames at
 * 48 kHz at the start of f, then returns to the end. */
static void wav_header(FILE *f, uint64_t frames)
{
    uint64_t bytes64 = frames * 4u;
    uint32_t bytes = bytes64 > 0xFFFFFFD3u ? 0xFFFFFFD3u : (uint32_t)bytes64;
    uint8_t h[44];
    memcpy(h, "RIFF", 4); wav_le32(h + 4, 36u + bytes);
    memcpy(h + 8, "WAVEfmt ", 8); wav_le32(h + 16, 16);
    h[20] = 1; h[21] = 0; h[22] = 2; h[23] = 0;         /* PCM, 2 channels (L, R) */
    wav_le32(h + 24, 48000); wav_le32(h + 28, 48000u * 4u);
    h[32] = 4; h[33] = 0; h[34] = 16; h[35] = 0;         /* block align 4, 16 bits */
    memcpy(h + 36, "data", 4); wav_le32(h + 40, bytes);
    fseek(f, 0, SEEK_SET);
    fwrite(h, 1, sizeof h, f);
    fseek(f, 0, SEEK_END);
}

static void wav_open(void)
{
    const char *path = getenv("RG_AUDIO_WAV");
    if (!path || !*path)
        return;
    R.wav = fopen(path, "wb");
    if (!R.wav) {
        fprintf(stderr, "rg_runtime: RG_AUDIO_WAV: cannot create %s\n", path);
        return;
    }
    wav_header(R.wav, 0);
    char p2[600];
    snprintf(p2, sizeof p2, "%s.fields.tsv", path);
    R.wav_fields = fopen(p2, "w");
    if (R.wav_fields)
        fprintf(R.wav_fields, "# field\tkernel_vblank\tgame_vblank\tframes_end\tcycle\n");
}

static void wav_close(void)
{
    if (R.wav) {
        wav_header(R.wav, R.wav_frames);
        fclose(R.wav);
    }
    if (R.wav_fields)
        fclose(R.wav_fields);
    R.wav = R.wav_fields = NULL;
}

/* ---------------------------------------------------------------- GS renderer
 * cfg.gpu / $RG_GPU picks what draws the GS model's primitives: the software
 * rasterizer (src/ps2/gs, the reference) or the Direct3D 11 GPU renderer
 * (src/gpu, hardware or WARP).  The GS model itself (GIF, registers,
 * transfers, CLUT, local memory) is the same either way; only drawing and the
 * PCRTC read-out move to the GPU.  docs/GPU.md "Real game validation". */
/* host wall clock: C11 timespec_get on Windows; POSIX clock_gettime elsewhere (the Linux
 * target builds with -std=gnu99, where glibc hides timespec_get / TIME_UTC: docs/LINUX.md) */
static void rt_wall_ts(struct timespec *ts)
{
#ifdef _WIN32
    timespec_get(ts, TIME_UTC);
#else
    clock_gettime(CLOCK_REALTIME, ts);
#endif
}

static double wall_ms(void)
{
    struct timespec ts;
    rt_wall_ts(&ts);
    return (double)ts.tv_sec * 1e3 + (double)ts.tv_nsec / 1e6;
}

#if RG_IOP_ORACLE /* (the CDVD model's I/O clock) */
static uint64_t alog_now_ns(void)
{
    struct timespec ts;
    rt_wall_ts(&ts);
    return (uint64_t)ts.tv_sec * 1000000000u + (uint64_t)ts.tv_nsec;
}
#endif


/* $RG_AUDIO_LOG row for the field just finished */
static void alog_field(uint32_t frames)
{
    double now = wall_ms();
    rg_audio_stats st;
    cdvd_io_stats io;
    rg_host_audio_stats(R.host, &st);
#if RG_IOP_ORACLE
    cdvd_get_io_stats(&io);
#else
    memset(&io, 0, sizeof io); /* native-only: no CDVD model (cd_* columns 0) */
#endif
    double slept = (double)(R.pacer.slept_ns - R.alog_slept_ns) / 1e6;
    double wall = now - R.alog_t0;
    fprintf(R.alog, "%llu\t%llu\t%.3f\t%.3f\t%.3f\t%.3f\t%llu\t%llu\t%.3f\t%u\t%u\t%u\t%llu\t%llu\t%llu\t%llu\t%.5f\t%llu",
            (unsigned long long)R.st.fields, (unsigned long long)rt_kfields(), wall, wall - slept,
            slept, R.alog_present_ms, (unsigned long long)(io.reads - R.alog_io.reads),
            (unsigned long long)(io.sectors - R.alog_io.sectors), (double)(io.wall_ns - R.alog_io.wall_ns) / 1e6,
            frames, R.alog_q0, st.queued, (unsigned long long)(st.starves - R.alog_st.starves),
            (unsigned long long)(st.starve_frames - R.alog_st.starve_frames),
            (unsigned long long)(st.pad_frames - R.alog_st.pad_frames),
            (unsigned long long)(st.drop_frames - R.alog_st.drop_frames), st.ratio,
            (unsigned long long)(R.pacer.resyncs + R.pace.resyncs)); /* both pacers' re-anchors */
    gpu_stats g;
    memset(&g, 0, sizeof g);
#ifdef RG_HAVE_GPU
    if (R.gpu)
        g = *gpu_get_stats(R.gpu);
#endif
    fprintf(R.alog, "\t%llu\t%llu\t%llu\t%llu\t%llu\t%llu\t%u\n", (unsigned long long)(g.prims - R.alog_gpu.prims),
            (unsigned long long)(g.batches - R.alog_gpu.batches),
            (unsigned long long)(g.dst_copies - R.alog_gpu.dst_copies),
            (unsigned long long)(g.rt_writebacks - R.alog_gpu.rt_writebacks),
            (unsigned long long)((g.upload_bytes - R.alog_gpu.upload_bytes) >> 10),
            (unsigned long long)((g.download_bytes - R.alog_gpu.download_bytes) >> 10), st.target);
    R.alog_gpu = g;
    if (R.st.fields % 60 == 0)
        fflush(R.alog);
    R.alog_st = st;
    R.alog_io = io;
    R.alog_slept_ns = R.pacer.slept_ns;
    R.alog_t0 = now;
}

static void gpu_choose(void)
{
    if (R.cfg.gpu < 0) {
        const char *e = getenv("RG_GPU");
        R.cfg.gpu = 0;
        if (e && *e && strcmp(e, "0") && strcmp(e, "sw") && strcmp(e, "off"))
            R.cfg.gpu = !strcmp(e, "warp") ? 2 : 1;
#if RG_NATIVE_ONLY && defined(RG_HAVE_GPU) && defined(RG_HAVE_NATIVE_RENDER)
        /* a native-only exe has no DMAC / VIF1 / VU1 models: the frame chain only runs
         * through the native walker, which gpu_start installs with the GPU renderer.
         * Without it every VIF1 send is dropped, the end-of-frame VIF1 interrupt never
         * comes and the game logic stalls on the title (docs/BRINGUP.md 2026-10-22).
         * So the default is the hardware GPU; RG_GPU=0/sw/off still forces software. */
        if (!(e && *e))
            R.cfg.gpu = 1;
        else if (!R.cfg.gpu)
            fprintf(stderr, "rg_runtime: RG_GPU=%s: software GS in a native-only exe; "
                            "the frame chain needs the GPU renderer (game will stall)\n", e);
#endif
    }
    R.gpu_scale = R.cfg.gpu_scale;
    R.gpu_scale_forced = R.gpu_scale > 0;
    if (R.gpu_scale <= 0) {
        const char *e = getenv("RG_GPU_SCALE");
        R.gpu_scale_forced = e && *e;
        R.gpu_scale = e && *e ? atoi(e) : 1;
    }
    if (R.gpu_scale < 1)
        R.gpu_scale = 1;
    if (R.gpu_scale > 8)
        R.gpu_scale = 8;
#ifndef RG_HAVE_GPU
    if (R.cfg.gpu) {
        fprintf(stderr, "rg_runtime: built without the GPU renderer (src/gpu); software GS\n");
        R.cfg.gpu = 0;
    }
#endif
    /* validation: dumps at chosen fields, per-field wall time */
    const char *dd = getenv("RG_GS_DUMP_DIR"), *df = getenv("RG_GS_DUMP_FIELDS");
    if (dd && *dd && df && *df) {
        snprintf(R.dump_dir, sizeof R.dump_dir, "%s", dd);
        char spec[1024];
        snprintf(spec, sizeof spec, "%s", df);
        for (char *t = strtok(spec, ", "); t && R.ndump < 64; t = strtok(NULL, ", "))
            R.dump_fields[R.ndump++] = strtoull(t, NULL, 0);
    }
    const char *rp = getenv("RG_GS_REC"), *rfl = getenv("RG_GS_REC_FIELDS");
    if (rp && *rp && rfl && *rfl) {
        snprintf(R.rec_path, sizeof R.rec_path, "%s", rp);
        char *e = NULL;
        R.rec_first = strtoull(rfl, &e, 0);
        R.rec_last = (e && *e == '-') ? strtoull(e + 1, NULL, 0) : R.rec_first;
        if (R.rec_first < 1)
            R.rec_first = 1;
    }
    /* RG_WINDOW_SHOT=field:path: a PNG of the window (scaled, as presented)
     * at the end of that field (windowed runs only) */
    {   /* $RG_PACE_JITTER=ms[:seed]: the frame-rate gate's host clock jitter (R.pace_jit_ms) */
        const char *pj = getenv("RG_PACE_JITTER");
        if (pj && *pj) {
            const char *c = strchr(pj, ':');
            R.pace_jit_ms = (uint32_t)strtoul(pj, NULL, 0);
            if (!R.jit_seed || c) R.jit_seed = (c ? strtoull(c + 1, NULL, 0) : 1u) * 0x9E3779B97F4A7C15ull + 7u;
        }
    }
    const char *ws = getenv("RG_WINDOW_SHOT");
    if (ws && *ws && strchr(ws, ':')) {
        R.shot_field = strtoull(ws, NULL, 0);
        snprintf(R.shot_path, sizeof R.shot_path, "%s", strchr(ws, ':') + 1);
    }
#if RT_IP
    {
        const char *e = getenv("RG_INTERP_SIM");
        if (e && *e) R.ip_sim_hz = atof(e);
        e = getenv("RG_INTERP_SIM_SNAP");
        R.ip_sim_snap = e && e[0] == '1';
        e = getenv("RG_INTERP_SIM_JITTER");
        if (e && *e) { R.ip_sim_jit = 1; R.jit_seed = strtoull(e, NULL, 0) * 0x9E3779B97F4A7C15ull + 1u; }
        e = getenv("RG_INTERP_CHECK");
        R.ip_check = e && e[0] == '1';
        e = getenv("RG_INTERP_DUMP");
        if (e && *e) {
            const char *f = getenv("RG_INTERP_DUMP_FIELDS");
            char *x = NULL;
            snprintf(R.ip_dump, sizeof R.ip_dump, "%s", e);
            R.ip_dump_a = 0;
            R.ip_dump_b = ~0ull;
            if (f && *f) {
                R.ip_dump_a = strtoull(f, &x, 0);
                R.ip_dump_b = (x && *x == '-') ? strtoull(x + 1, NULL, 0) : R.ip_dump_a;
            }
        }
    }
#endif
    const char *al = getenv("RG_AUDIO_LOG");
    if (al && *al) {
        R.alog = fopen(al, "w");
        if (R.alog) {
            fprintf(R.alog, "field\tvbl\twall_ms\twork_ms\tslept_ms\tpresent_ms\tcd_reads\tcd_sectors\tcd_ms"
                            "\tframes\tq_before\tq_after\tstarves\tstarve_frames\tpad\tdrop\tratio\tresyncs"
                            "\tgpu_prims\tgpu_batches\tgpu_dst_copies\tgpu_writebacks\tgpu_up_kb\tgpu_down_kb\ttarget\n");
#if RG_IOP_ORACLE
            cdvd_set_io_clock(alog_now_ns);
#endif
            R.alog_t0 = wall_ms();
        }
    }
    {
        const char *pce = getenv("RG_PERF_CENSUS");
        const char *colon = pce ? strrchr(pce, ':') : NULL;
        if (colon && colon - pce < (int)sizeof R.census_dir) {
            memcpy(R.census_dir, pce, (size_t)(colon - pce));
            R.census_dir[colon - pce] = 0;
            const char *q = colon + 1;
            while (*q && R.ncensus < 16) {
                char *e = NULL;
                unsigned long long a = strtoull(q, &e, 10), b = a;
                if (e && *e == '-') b = strtoull(e + 1, &e, 10);
                R.census_r[R.ncensus][0] = a;
                R.census_r[R.ncensus][1] = b;
                R.ncensus++;
                if (!e || *e != ',') break;
                q = e + 1;
            }
        }
    }
    const char *fsx = getenv("RG_FIELD_STATS");
    if (fsx && *fsx) {
        R.field_stats = fopen(fsx, "w");
        /* big buffer, rare flushes: a write that blocks on a busy disk (seen: 1-25 s on the
         * shared PC) must not land in the fields being measured */
        if (R.field_stats)
            setvbuf(R.field_stats, NULL, _IOFBF, 1 << 22);
    }
    const char *pc = getenv("RG_PRESENT_COPY");   /* 1: read frames back to present (docs/PERF-3D.md) */
    R.no_shared = pc && pc[0] == '1';
    const char *ov = getenv("RG_GS_OVERLAP");
    R.overlap = !(ov && ov[0] == '0');
    const char *ft = getenv("RG_FIELD_TIMES");
    if (ft && *ft) {
        R.field_times = fopen(ft, "w");
        if (R.field_times)
            fprintf(R.field_times, "# field\twall_ms\tstep_ms\tread_ms\tpresent_ms\tgs_wait_ms\tpace_ms\tsync_ms\tpump_ms\taudio_ms\tpost_ms\tout_ms\n");
    }
}

#if !defined(RG_HAVE_GPU) && RG_NATIVE_ONLY && defined(RG_HAVE_NATIVE_RENDER) && !(defined(RG_NATIVE_GS) && RG_NATIVE_GS)
/* The renderless build's local->host reads (libgraph rg_gs_store_hook; the lens flare's 8x8 Z
 * probe, GfxEndFrame_141c20, and the menus' screen captures): served by the software GS model
 * as the FIFO path would (docs/NATIVE-RENDER.md "Renderless builds and the depth probe").  Without
 * it the probe read nothing (zeros) and the kernel lost the read's two channel-1 completions, so
 * the run hash left the rendered builds' at the first lens flare (boot_insectron field 11,341). */
#include "nr_draw.h"
#include "nr_texstore.h"   /* nr_readback (gsm stage C: the read's typed request) */
static int sw_store(const nr_readback *q, void *dst)
{
    static uint8_t *buf;
    static int cap;
    const int bytes = q->bytes, fifo_bytes = q->fifo_bytes;
    /* (the software GS model's FIFO read, by its registers: this build HAS the GS model) */
    const uint64_t bitblt = (uint64_t)(q->src.base & 0x3FFFu) | ((uint64_t)(((uint32_t)q->src.stride >> 6) & 0x3Fu) << 16) |
                            ((uint64_t)(nr_tf_to_game(q->src.fmt) & 0x3Fu) << 24);
    const uint64_t trxpos = (uint64_t)((uint32_t)q->x & 0x7FFu) | ((uint64_t)((uint32_t)q->y & 0x7FFu) << 16);
    const uint64_t trxreg = (uint64_t)((uint32_t)q->w & 0xFFFu) | ((uint64_t)((uint32_t)q->h & 0xFFFu) << 32);
    if (!R.gs || bytes <= 0 || fifo_bytes < bytes) return -1;
    if (fifo_bytes > cap) {
        free(buf);
        buf = (uint8_t *)malloc((size_t)fifo_bytes);
        cap = buf ? fifo_bytes : 0;
        if (!buf) return -1;
    }
    gs_async_drain(R.gs);   /* (the frame the probe reads) */
    gs_write_reg(R.gs, GS_BITBLTBUF, bitblt);
    gs_write_reg(R.gs, GS_TRXPOS, trxpos);
    gs_write_reg(R.gs, GS_TRXREG, trxreg);
    gs_write_reg(R.gs, GS_TRXDIR, 1);
    if ((int)gs_read_fifo(R.gs, buf, (uint32_t)fifo_bytes) < fifo_bytes) return -1;
    memcpy(dst, buf, (size_t)bytes);
    return 0;
}
#endif

static void gpu_start(void)
{
#if defined(RG_HAVE_NATIVE_RENDER) && !RG_NATIVE_ONLY
    rg_vif1_chain_hook = nr_cl_on() == 1 ? fl_chain : NULL;   /* (lane orc) also without the GPU renderer (software GS) */
#endif
#if !(defined(RG_NATIVE_GS) && RG_NATIVE_GS)   /* (no GS model natively: nothing to leave unrasterized) */
    if (!R.cfg.gpu && getenv("RG_GS_NULL")) {
        /* RG_GS_NULL=1 (measurement only): nothing rasterizes; the GS model
         * still parses, transfers and loads CLUTs.  The wall time per field
         * is then the game and the models without drawing. */
        R.gs->sw_raster = 0;
        fprintf(stderr, "rg_runtime: RG_GS_NULL: no rasterizer (measurement only)\n");
    }
#endif
#if !defined(RG_HAVE_GPU) && RG_NATIVE_ONLY && defined(RG_HAVE_NATIVE_RENDER)
    /* The headless renderer: a build with no GPU backend (Linux today, src/gpu is D3D11 only;
     * docs/LINUX.md "Headless renderer").  A native-only exe has no DMAC / VIF1 / VU1 models,
     * so the frame chain still has to be walked natively or every VIF1 send is dropped and the
     * game stalls on the title (docs/BRINGUP.md 2026-10-22).  Here the walker feeds the
     * software GS model itself, VU1 programs run in nr_vux.c; nr_scene draws nothing (no
     * device, so the game keeps its original MSCAL + CALL); RG_GS_NULL=1 skips rasterizing. */
    nr_fl_set_consumer(nr_fx_on());
#if !(defined(RG_NATIVE_GS) && RG_NATIVE_GS)
    {
        extern int (*nr_readback_hook)(const nr_readback *, void *);
        nr_readback_hook = sw_store;   /* local->host reads from the software GS (above) */
    }
#endif
    if (!R.cfg.quiet)
        fprintf(stderr, "rg_runtime: no GPU backend in this build: headless renderer (frame chain "
                        "walker -> software GS%s)\n", R.gs && !R.gs->sw_raster ? ", not rasterized" : "");   /* (no device) */
#endif
#ifdef RG_HAVE_GPU
    if (!R.cfg.gpu)
        return;
    gpu_config gc;
    char err[256];
    gpu_config_default(&gc);
    gc.warp = R.cfg.gpu == 2;
    gc.scale = R.gpu_scale;
    if (R.cfg.settings && rg_settings_find(R.cfg.settings, "display.backend") >= 0)
        gc.api = rg_settings_get_enum(R.cfg.settings, "display.backend");   /* docs/NATIVE-VULKAN.md */
    if (R.cfg.settings && rg_settings_find(R.cfg.settings, "graphics.raytracing") >= 0)
        gc.raytracing = rg_settings_get_enum(R.cfg.settings, "graphics.raytracing");   /* docs/RAYTRACING.md */
    if (gc.raytracing >= 2) gc.raytracing++;   /* (menu "shadows + AO" = 3, "+ reflections" = 4 (rt5); 2 is the debug colours, $RG_RT=2 only) */
    if (R.cfg.settings && rg_settings_find(R.cfg.settings, "graphics.rt_emissive") >= 0)
        gc.rt_emissive = rg_settings_get_enum(R.cfg.settings, "graphics.rt_emissive");   /* (rt8) docs/RAYTRACING.md "RT8" */
    if (R.cfg.settings && rg_settings_find(R.cfg.settings, "graphics.rt_gi") >= 0)
        gc.rt_gi = rg_settings_get_enum(R.cfg.settings, "graphics.rt_gi");   /* (rtgi) docs/RAYTRACING.md "RT10" */
    /* real-time play only: the lens flare's depth probes are served a frame late instead of
     * waiting on the game thread for the GPU (docs/NATIVE-THREADS.md "3h"); every headless /
     * unthrottled / display-hashed run (tests, traces, save states) reads exactly */
    gc.probe_lag = R.cfg.throttle && !R.cfg.headless && R.cfg.present && !R.cfg.display_hash_every;
#ifdef RG_HAVE_NATIVE_RENDER
    nr_runtime_gpu_config(&gc);
#endif
    R.gpu = gpu_create(&gc, err, sizeof err);
#if RG_NATIVE_ONLY && defined(RG_HAVE_NATIVE_RENDER)
    if (!R.gpu && !gc.warp) {
        /* no hardware adapter: WARP still runs the frame chain (software GS cannot) */
        fprintf(stderr, "rg_runtime: GPU renderer unavailable (%s); trying WARP\n", err);
        gc.warp = 1;
        R.cfg.gpu = 2;
        R.gpu = gpu_create(&gc, err, sizeof err);
    }
#endif
    if (!R.gpu) {
        fprintf(stderr, "rg_runtime: GPU renderer unavailable (%s); software GS\n", err);
        R.cfg.gpu = 0;
        return;
    }
    gpu_attach(R.gpu, R.gs);
    {
        /* (rt4) a backend fallback the player asked around (Vulkan / ray tracing in an exe
         * without the Vulkan backend): the settings overlay's status line says it */
        const char *nt = gpu_nr_backend_notice();
        struct rg_menu *m = nt && nt[0] && R.host ? rg_host_settings_menu(R.host) : NULL;
        if (m) snprintf(m->status, sizeof m->status, "%s", nt);
    }
#if defined(RG_NATIVE_GS) && RG_NATIVE_GS
    nr_display_bind(R.gs, R.gpu);   /* (emurt gsin) the device and its state block */
    {
        static int field_cb;   /* the field parity at each field start (E4, order 10: display work) */
        if (!field_cb) { rg_loop_on_field(nr_display_field_tick, NULL, 10); field_cb = 1; }
    }
#endif
#ifdef RG_HAVE_NATIVE_RENDER
    nr_runtime_attach_gpu(R.gpu);
    {
        /* local->host reads (the lens-flare depth probe) natively (nr_texstore_read's typed request) */
        extern int (*nr_readback_hook)(const struct nr_readback *, void *);
        nr_readback_hook = nr_native_readback_fn();
#if !RG_NATIVE_ONLY
        {
            extern int (*rg_gs_store_hook)(uint64_t, uint64_t, uint64_t, void *, int, int);
            rg_gs_store_hook = nr_native_store_fn();   /* (the oracle twin's libgraph: its words onto the same read) */
        }
#endif
        /* the frame chain walked natively, no DMAC / VIF1 (docs/NATIVE-RENDER.md "Frame chain walker") */
        nr_fl_set_consumer(nr_fx_on());
#if !RG_NATIVE_ONLY
        rg_vif1_chain_hook = nr_cl_on() == 1 ? fl_chain : NULL;   /* (fixer r1; lane orc: both modes) the oracle twin's send */
#endif
    }
#endif
#if RT_IP
    {
        /* Vulkan backend: the window's renderer moves onto the backend's device, so frames are
         * presented without a read-back (docs/NATIVE-VULKAN.md "Presentation") */
        gpu_vk_device vd;
        int vk_dev = gpu_vk_present_device(R.gpu, &vd) == 0;
        if (!vk_dev && !strncmp(gpu_device_name(R.gpu), "Vulkan", 6))
            R.no_shared = 1;   /* Vulkan without a presenter queue ($RG_VK_PRESENT=0, one queue): read back */
        if (R.host && !R.cfg.headless && R.cfg.present && vk_dev) {
            rg_host_vk_device hd;
            memset(&hd, 0, sizeof hd);
            hd.instance = vd.instance;
            hd.physical_device = vd.physical_device;
            hd.device = vd.device;
            hd.queue_family = vd.queue_family;
            if (rg_host_use_vulkan(R.host, &hd) == 0) {
                R.vk_present = 1;
                if (!R.cfg.quiet) fprintf(stderr, "rg_runtime: window presents from the Vulkan device (zero-copy)\n");
            } else {
                R.no_shared = 1;
                if (!R.cfg.quiet)
                    fprintf(stderr, "rg_runtime: Vulkan presentation unavailable (%s), reading frames back\n", rg_host_last_error());
            }
        }
    }
#endif
    R.gfx_applied = 0;
    gfx_update(); /* graphics.* (enhancements now; the scale per field) */
    if (!R.cfg.quiet)
        fprintf(stderr, "rg_runtime: GS drawn by the GPU renderer: %s, scale %d (game heap at %p)\n",
                gpu_device_name(R.gpu), gpu_get_scale(R.gpu),
                rg_crt0_ram() ? (void *)rg_crt0_ram()->heap_start : NULL);
#endif
}

static void gpu_stop(void)
{
#ifdef RG_HAVE_GPU
    if (!R.gpu)
        return;
    const gpu_stats *g = gpu_get_stats(R.gpu);
    if (!R.cfg.quiet)
        fprintf(stderr,
                "rg_runtime: gpu prims=%llu batches=%llu passes=%llu dst_copies=%llu rt "
                "creates=%llu loads=%llu writebacks=%llu drops=%llu up=%llu down=%llu "
                "feedback_splits=%llu direct=%llu wb_avoided=%llu tex_copies=%llu cpu_prims=%llu clut_gpu=%llu "
                "clut_resolves=%llu rt_pool_hits=%llu clut_check_bad=%llu\n",
                (unsigned long long)g->prims, (unsigned long long)g->batches,
                (unsigned long long)g->passes, (unsigned long long)g->dst_copies,
                (unsigned long long)g->rt_creates, (unsigned long long)g->rt_loads,
                (unsigned long long)g->rt_writebacks, (unsigned long long)g->rt_drops,
                (unsigned long long)g->upload_bytes, (unsigned long long)g->download_bytes,
                (unsigned long long)g->feedback_splits, (unsigned long long)g->direct_samples,
                (unsigned long long)g->writebacks_avoided, (unsigned long long)g->tex_copies,
                (unsigned long long)g->cpu_prims, (unsigned long long)g->clut_gpu, (unsigned long long)g->clut_resolves, (unsigned long long)g->rt_pool_hits, (unsigned long long)g->clut_check_bad);
    if (getenv("RG_NR_FXCENSUS") && R.gs) {
        /* the emulated residue census (docs/NATIVE-RENDER.md "Census of the emulated residue") */
#if defined(RG_NATIVE_GS) && RG_NATIVE_GS
        nr_display_stats(stderr);   /* (no GS model left to count) */
#else
        gs_fx_census_dump(stderr);
#endif
#if RG_NATIVE_ONLY
#else
        for (int vi = 0; vi < 2; vi++) {
            const vif_state *vv = vi ? &R.vif1 : &R.vif0;
            fprintf(stderr, "fxcensus VIF%d commands:", vi);
            for (int c = 0; c < 128; c++)
                if (vv->stats.cmds[c]) fprintf(stderr, " %02X:%llu", c, (unsigned long long)vv->stats.cmds[c]);
            fprintf(stderr, " | unpack qw %llu mscal %llu mpg bytes %llu direct bytes %llu\n",
                    (unsigned long long)vv->stats.unpack_qwords, (unsigned long long)vv->stats.mscal,
                    (unsigned long long)vv->stats.mpg_bytes, (unsigned long long)vv->stats.direct_bytes);
        }
        if (R.dmac) {
            fprintf(stderr, "fxcensus DMAC kicks / qwords by channel:");
            for (int c = 0; c < DMAC_NCH; c++)
                if (R.dmac->stats[c].kicks)
                    fprintf(stderr, " %d:%llu/%llu", c, (unsigned long long)R.dmac->stats[c].kicks,
                            (unsigned long long)R.dmac->stats[c].qwords);
            fputc('\n', stderr);
        }
#endif
    }
#ifdef RG_HAVE_NATIVE_RENDER
    if (!R.cfg.quiet) {
        const gpu_nr_stats *ns = gpu_nr_get_stats(R.gpu);
        nr_runtime_stats(stderr);
#if !RG_NATIVE_ONLY
        { void nr_orc_stats(FILE *f); nr_orc_stats(stderr); }   /* (lane orc) */
#endif
#if defined(RG_NATIVE_GS) && RG_NATIVE_GS
        nr_display_stats(stderr);
#endif
#if RT_IP
        if (nr_ip_on() || R.ip_presents)
            fprintf(stderr, "rg_runtime: interpolated presents %llu (between phases %llu); sim %llu presents at %.2f Hz "
                            "(%llu from a pass), %llu changed from the previous; exact check %llu same, %llu differ\n",
                    (unsigned long long)R.ip_presents, (unsigned long long)R.ip_between, (unsigned long long)R.ip_sim_n,
                    R.ip_sim_hz, (unsigned long long)R.ip_sim_passes, (unsigned long long)R.ip_sim_changed,
                    (unsigned long long)R.ip_check_same, (unsigned long long)R.ip_check_differ);
        ipw_report();
#endif
        if (ns->draws || ns->skipped)
            fprintf(stderr, "rg_runtime: native draws %llu tris %llu skipped %llu tex decodes %llu mesh uploads %llu "
                            "blend approx %llu unsupported state %llu\n",
                    (unsigned long long)ns->draws, (unsigned long long)ns->tris, (unsigned long long)ns->skipped,
                    (unsigned long long)ns->tex_decodes, (unsigned long long)ns->mesh_uploads,
                    (unsigned long long)ns->blend_approx, (unsigned long long)ns->unsupported_state);
            if (ns->lazy_tex || ns->im_draws)
                fprintf(stderr, "rg_runtime: native immediate draws %llu (%llu primitives), textures from pending transfers %llu (%llu CPU decodes)\n",
                        (unsigned long long)ns->im_draws, (unsigned long long)ns->im_prims, (unsigned long long)ns->lazy_tex,
                        (unsigned long long)ns->lazy_decodes);
    }
#endif
    if (R.vk_present) {
        /* the window's renderer lives on the device the backend is about to destroy */
        rg_host_drop_vulkan(R.host);
        R.vk_present = 0;
    }
    gpu_destroy(R.gpu); /* syncs gs->vram and detaches first */
    R.gpu = NULL;
#endif
}

/* $RG_GS_REC / $RG_GS_REC_FIELDS=first-last: every GS input of fields
 * first..last (gs.h "input recorder") after a snapshot of the model taken
 * at the start of field `first`; replay with `rg-gpu-tests replay FILE`
 * (tests/gpu, docs/GPU.md "Real game validation").  Recordings hold game
 * data: keep them under out/. */
#if defined(RG_NATIVE_GS) && RG_NATIVE_GS
/* (no GS model: no GS input recording) */
static void rec_field_start(void) {}
static void rec_field_end(void) {}
#else
static void rec_cb(void *user, int kind, uint32_t a, uint64_t v, const void *data, uint32_t bytes)
{
    (void)user;
    if (R.rec)
        gs_rec_event(R.rec, kind, a, v, data, bytes);
}

static void rec_field_start(void)
{
    if (!R.rec_path[0] || R.rec || R.st.fields + 1 != R.rec_first)
        return;
    gsq_drain();
#ifdef RG_HAVE_GPU
    if (R.gpu)
        gpu_sync(R.gpu);
#endif
    R.rec = fopen(R.rec_path, "wb");
    if (!R.rec || gs_rec_snapshot(R.rec, R.gs) != 0) {
        fprintf(stderr, "rg_runtime: RG_GS_REC: cannot write %s\n", R.rec_path);
        if (R.rec)
            fclose(R.rec);
        R.rec = NULL;
        R.rec_path[0] = 0;
        return;
    }
    R.gs->rec = rec_cb;
    R.gs->rec_user = NULL;
}

static void rec_field_end(void)
{
    if (!R.rec || R.st.fields < R.rec_last)
        return;
    R.gs->rec = NULL;
    fclose(R.rec);
    R.rec = NULL;
    if (!R.cfg.quiet)
        fprintf(stderr, "GSREC fields %llu-%llu %s\n", (unsigned long long)R.rec_first,
                (unsigned long long)R.rec_last, R.rec_path);
    R.rec_path[0] = 0;
}
#endif

/* R.frame holds at least px pixels (grows only). */
static int frame_reserve(uint64_t px)
{
    if (px <= R.frame_cap)
        return 0;
    if (px > (64ull << 20))
        return -1;
    uint32_t *n = (uint32_t *)realloc(R.frame, (size_t)px * sizeof(uint32_t));
    if (!n)
        return -1;
    R.frame = n;
    R.frame_cap = (uint32_t)px;
    return 0;
}

/* What the PCRTC shows now: the GPU's display (native size x scale) or the
 * software read-out of local memory. */
static int read_display(uint32_t *w, uint32_t *h)
{
#ifdef RG_HAVE_GPU
    if (R.gpu) {
        int rc = gpu_read_display(R.gpu, GS_READ_FRAME, R.frame, R.frame_cap, w, h);
        if (rc != 0 && *w && *h && frame_reserve((uint64_t)*w * *h) == 0)
            rc = gpu_read_display(R.gpu, GS_READ_FRAME, R.frame, R.frame_cap, w, h);
        return rc;
    }
#endif
#if defined(RG_NATIVE_GS) && RG_NATIVE_GS
    (void)w; (void)h;
    return -1;   /* (no GS model to read local memory on the CPU: the device composes the display) */
#else
    return gs_read_display(R.gs, GS_READ_FRAME, R.frame, R.frame_cap, w, h);
#endif
}

/* ---------------------------------------------------------------- graphics
 * The renderer-side graphics settings (graphics.*, display.frame_rate;
 * docs/GPU.md "Graphics settings", PLAN.md P6).  Presentation only: the GS
 * model, the game and the virtual clock never see them.  Without a
 * registry (cfg.settings NULL) or at the Original preset nothing changes. */

/* audio.music_volume / effects_volume / voice_volume / movie_volume (PLAN.md P6, docs/
 * NATIVE-AUDIO.md "Source volumes"): gains of the engine's presentation mix, which only the
 * device hears; the run hash and RG_AUDIO_WAV fold the model mix.  Live. */
static uint64_t g_amix_gen;
static int g_amix_applied;
static void audio_mix_update(void)
{
#ifdef RG_HAVE_NATIVE_AUDIO
    rg_settings *s = R.cfg.settings;
    if (!s || (g_amix_applied && rg_settings_generation(s) == g_amix_gen))
        return;
    g_amix_applied = 1;
    g_amix_gen = rg_settings_generation(s);
    static const char *const ids[4] = {"audio.music_volume", "audio.effects_volume", "audio.voice_volume",
                                       "audio.movie_volume"};
    int v[4];
    for (int i = 0; i < 4; i++)
        v[i] = rg_settings_find(s, ids[i]) >= 0 ? rg_settings_get_int(s, ids[i]) : 100;
    rg_audio_runtime_volumes(v[0], v[1], v[2], v[3]);
#endif
}

/* $RG_AUDIO_HEADROOM (docs/NATIVE-AUDIO.md "Master volume headroom"; presentation only): 1 = the
 * master volume (audio.master_volume) scales the presentation mix BEFORE its one s16 clip and the
 * host stream gain leaves it out; 0 = the older path (the clip first, the master volume after it in
 * the SDL stream gain).  Below the clip both give the same level (+-0.5 LSB rounding); a burst that
 * clipped at full scale keeps its peaks.  Neither the model mix (run hash, RG_AUDIO_WAV) nor the
 * audio command log sees it.  $RG_AUDIO_PRESENT_WAV=path: float WAV of what the device gets after
 * the master volume (either path; the focus mute left out), for A/B. */
#define RG_AUDIO_HEADROOM_DEFAULT 1   /* explaud 2026-11-11: on (with RG_AUDIO_LEVEL the bursts that
                                         clipped stay below the old clipped level; 0 = ptbugs4's default) */
/* $RG_AUDIO_LEVEL (docs/NATIVE-AUDIO.md "Output level vs PCSX2", explaud 2026-11-11; presentation
 * only): the output level of the presentation mix, applied before its one s16 clip.  The engine
 * mixes at the register formula's level (core 1 MVOL 0x3FFF x2 = unity: a movie plays at 0.992 of
 * its PCM); PCSX2 2.6.3 plays everything (movie, SE voices, BGM) at 0.62 of that, a flat -4.1 dB,
 * so the default is 0.625.  RG_AUDIO_LEVEL=1 = the older level (louder, clips first).  Neither
 * the model mix (run hash, RG_AUDIO_WAV) nor the audio command log sees it. */
#define RG_AUDIO_LEVEL_DEFAULT 0.625f
static float g_alevel = -1.0f;
static int g_ahead = -1;
static FILE *g_pwav;
static uint64_t g_pwav_frames;
static void pwav_header(void)
{
    uint32_t data = (uint32_t)(g_pwav_frames * 8), hdr[11] = {0x46464952u, data + 36, 0x45564157u, 0x20746d66u,
        16, 3u | (2u << 16), 48000, 48000 * 8, 8u | (32u << 16), 0x61746164u, data};
    long at = ftell(g_pwav);
    fseek(g_pwav, 0, SEEK_SET);
    fwrite(hdr, 4, 11, g_pwav);
    fseek(g_pwav, at, SEEK_SET);
}
static void audio_headroom_update(void)
{
#ifdef RG_HAVE_NATIVE_AUDIO
    if (g_ahead < 0) {
        const char *e = getenv("RG_AUDIO_HEADROOM");
        g_ahead = e && *e ? atoi(e) != 0 : RG_AUDIO_HEADROOM_DEFAULT;
        const char *l = getenv("RG_AUDIO_LEVEL");
        g_alevel = l && *l ? (float)atof(l) : RG_AUDIO_LEVEL_DEFAULT;
        if (!(g_alevel > 0.0f) || g_alevel > 1.0f)
            g_alevel = g_alevel > 1.0f ? 1.0f : RG_AUDIO_LEVEL_DEFAULT;
        const char *w = getenv("RG_AUDIO_PRESENT_WAV");
        if (w && *w && (g_pwav = fopen(w, "wb")) != NULL)
            pwav_header();
    }
    if (!R.host) {
        rg_audio_runtime_headroom(g_alevel);
        return;
    }
    rg_host_set_volume_in_mix(R.host, g_ahead);
    rg_audio_runtime_headroom((g_ahead ? rg_host_volume(R.host) : 1.0f) * g_alevel);
#endif
}
static void audio_pwav(const int16_t *play, uint32_t n)
{
    if (!g_pwav)
        return;
    float g = g_ahead || !R.host ? 1.0f : rg_host_volume(R.host), f[2 * 512];
    for (uint32_t k = 0; k < n; k += 512) {
        uint32_t m = n - k < 512 ? n - k : 512;
        for (uint32_t i = 0; i < m * 2; i++)
            f[i] = (float)play[2 * k + i] / 32768.0f * g;
        g_pwav_frames += fwrite(f, 8, m, g_pwav);
    }
    if (R.st.fields % 60 == 0) {
        pwav_header();
        fflush(g_pwav);
    }
}

static void field_note(void);   /* (below: one GS-stream tick per field) */

/* lane trainstn (test only): $RG_TEST_SET = "FIELD:id=value[;FIELD:id=value..]" changes a
 * setting at that field as the settings menu would (a live change in a scripted run). */
static void test_set_tick(void)
{
    static const char *spec;
    static int init;
    static unsigned done;   /* bit k: item k applied (once, at the first field >= FIELD) */
    if (!init) { init = 1; spec = getenv("RG_TEST_SET"); }
    if (!spec || !R.cfg.settings)
        return;
    int k = -1;
    for (const char *p = spec; p && *p; ) {
        k++;
        const char *e = strchr(p, ';');
        size_t n = e ? (size_t)(e - p) : strlen(p);
        char buf[256];
        if (n < sizeof buf) {
            memcpy(buf, p, n); buf[n] = 0;
            char *c = strchr(buf, ':'), *q = c ? strchr(c, '=') : NULL;
            if (c && q && k < 32 && !(done >> k & 1u) && strtoul(buf, NULL, 10) <= (unsigned long)R.st.fields) {
                done |= 1u << k;
                *c = 0; *q = 0;
                int r = rg_settings_set_string(R.cfg.settings, c + 1, q + 1, RG_SRC_MENU);
                fprintf(stderr, "rg_runtime: RG_TEST_SET field %s: %s=%s (rc %d)\n", buf, c + 1, q + 1, r);
            }
        }
        p = e ? e + 1 : NULL;
    }
}

static void gfx_update(void)
{
    rg_settings *s = R.cfg.settings;
    double hz = disp_hz_now();
    if (!s || (R.gfx_applied && rg_settings_generation(s) == R.gfx_gen && hz == R.gfx_hz))
        return;
    R.gfx_applied = 1;
    R.gfx_gen = rg_settings_generation(s);
    R.gfx_hz = hz;
    R.frame_cap_fps = 0;
    if (rg_settings_find(s, "display.frame_rate") >= 0)
        R.frame_cap_fps = rg_frame_cap_fps(rg_settings_get_enum(s, "display.frame_rate"), hz);
#ifdef RG_HAVE_GPU
    gpu_gfx_from_settings(&R.gfx, s);
    if (R.gpu) {
        gsq_drain();   /* the worker draws with the renderer's settings */
        gpu_set_enhance(R.gpu, &R.gfx.enh);
    }
#endif
}

#ifdef RG_HAVE_GPU
/* Per field: the window rectangle the frame fills, the render scale that
 * follows from graphics.internal_res / antialiasing (applied live, also
 * headless: "match window" is then native), and the post chain for it.
 * Returns 1 when the post chain is not the identity. */
static int gfx_frame(gpu_post *post)
{
    gpu_post_default(post);
    if (!R.gpu || !R.cfg.settings)
        return 0;
    uint32_t nw = 0, nh = 0;
    if (gpu_display_size(R.gpu, &nw, &nh) != 0 || !nw || !nh)
        return 0;
    int ww = 0, wh = 0;
    rg_scale_mode mode = rg_host_scale(R.host);
    if (R.cfg.present && !R.cfg.headless)
        rg_host_window_size(R.host, &ww, &wh);
    rg_rect dst = { 0, 0, 0, 0 };
    int factor = 0, need_h = 0;
    if (ww > 0 && wh > 0) {
        /* the host's rectangle (4:3, or graphics.aspect's canvas with the
         * frame pillarboxed in it: docs/WIDESCREEN.md) */
        dst = rg_host_fit(R.host, ww, wh, (int)nw, (int)nh, &factor);
        need_h = dst.h;
        int an = 4, ad = 3;
        rg_host_get_aspect(R.host, &an, &ad, NULL, NULL);
        if ((int64_t)an * 3 != (int64_t)ad * 4) {
            /* a wide canvas stretches the 512 columns more than the 448
             * rows: "match window" reaches its width too.  From the canvas,
             * not the (pillarboxed) frame, so movies keep the scale. */
            rg_rect cv = rg_fit_rect(ww, wh, (int)nw, (int)nh, an, ad, mode, NULL);
            int hw = (int)(((int64_t)cv.w * nh + nw - 1) / nw);
            need_h = cv.h > hw ? cv.h : hw;
        }
    }
    int ssaa = 1;
    if (!R.gpu_scale_forced) {
        int sc = gpu_gfx_scale(&R.gfx, need_h, (int)nh, &ssaa);
        if (sc != gpu_get_scale(R.gpu)) {
            gsq_drain();   /* the worker owns the renderer (overlap) */
            gpu_set_scale(R.gpu, sc);
            if (!R.cfg.quiet)
                fprintf(stderr, "rg_runtime: internal resolution %dx (ssaa %d)\n", sc, ssaa);
        }
    }
    *post = R.gfx.post;
    post->ssaa = ssaa;
    if (gpu_post_identity(post))
        return 0;   /* nothing to do on the GPU: the presenter scales as before */
    post->out_w = dst.w;
    post->out_h = dst.h;
    post->upscale = mode == RG_SCALE_NEAREST ? GPU_RS_NEAREST
                  : (mode == RG_SCALE_INTEGER ? GPU_RS_SHARP : GPU_RS_BILINEAR);
    return 1;
}
static gpu_post g_post;   /* this field's chain (gfx_frame) */
static int g_post_on;
#endif

/* The frame to present: the display through the post chain (GPU), or the
 * display itself. */
static int read_present(uint32_t *w, uint32_t *h, int *same_as_display)
{
    *same_as_display = 1;
#ifdef RG_HAVE_GPU
    if (R.gpu && g_post_on) {
        *same_as_display = 0;
        int rc = gpu_read_output(R.gpu, GS_READ_FRAME, &g_post, R.frame, R.frame_cap, w, h);
        if (rc != 0 && *w && *h && frame_reserve((uint64_t)*w * *h) == 0)
            rc = gpu_read_output(R.gpu, GS_READ_FRAME, &g_post, R.frame, R.frame_cap, w, h);
        return rc;
    }
#endif
    return read_display(w, h);
}

/* $RG_GS_DUMP_DIR + $RG_GS_DUMP_FIELDS (comma list): at the end of each listed
 * field write
 *   fNNNNN_display.png  what is presented (GPU: its display, native x scale)
 *   fNNNNN_local.png    gs_read_display of local memory (GPU: after gpu_sync,
 *                       the native write-back the CPU sees)
 *   fNNNNN.vram         the 4 MB of local memory (the GS model's builds only)
 *   fNNNNN.regs         preg[32], reg[128] (u64 LE), clut[512] (u16 LE)
 * The same run on the software GS writes the reference set (runs are
 * deterministic: tools/gpu_validate.py compares the two directories). */
static void dump_field(void)
{
    int hit = 0;
    for (int i = 0; i < R.ndump; i++)
        if (R.dump_fields[i] == R.st.fields)
            hit = 1;
    if (!hit)
        return;
    char p[700];
    unsigned long long fld = (unsigned long long)R.st.fields;
    uint32_t w = 0, h = 0;
    if (read_display(&w, &h) == 0) {
        snprintf(p, sizeof p, "%s/f%05llu_display.png", R.dump_dir, fld);
        rg_png_write(p, R.frame, w, h);
    }
#if defined(RG_NATIVE_GS) && RG_NATIVE_GS
    /* (emurt tex) the native device's local-memory image is not dumped (its readers are retired; runs compare displays) */
    snprintf(p, sizeof p, "%s/f%05llu.regs", R.dump_dir, fld);
    FILE *rf = fopen(p, "wb");
    if (rf) {
        {   /* (emurt gsin) the display description's 16 words, then zeros where the register file was (same layout) */
            uint64_t z[16 + 128];
            memset(z, 0, sizeof z);
            fwrite(nr_display_block(), 8, 16, rf);
            fwrite(z, 8, 16 + 128, rf);
        }
        fwrite(R.gs->clut, 2, 512, rf);
        fclose(rf);
    }
    if (!R.cfg.quiet)
        fprintf(stderr, "GSDUMP field=%llu dir=%s\n", fld, R.dump_dir);
#else
#ifdef RG_HAVE_GPU
    if (R.gpu && gpu_get_scale(R.gpu) > 1) {
        /* fNNNNN_target.png: the displayed buffer as the GPU holds it, at the
         * internal resolution and before the PCRTC merge (sub-pixel detail
         * check of tools/gpu_validate.py) */
        uint64_t pm = R.gs->preg[0];
        uint64_t fb = R.gs->preg[(pm & 2) ? 9 : 7];
        uint32_t nw = 0, nh = 0;
        if (gs_read_display(R.gs, GS_READ_FRAME, NULL, 0, &nw, &nh) != 0 && nw && nh &&
            frame_reserve((uint64_t)nw * nh * (uint64_t)gpu_get_scale(R.gpu) * (uint64_t)gpu_get_scale(R.gpu)) == 0 &&
            gpu_read_target(R.gpu, (uint32_t)(fb & 0x1FF) * 32u, (uint32_t)((fb >> 9) & 0x3F),
                            (int)((fb >> 15) & 0x1F), (int)((fb >> 32) & 0x7FF),
                            (int)((fb >> 43) & 0x7FF), (int)nw, (int)nh, R.frame) == 0) {
            uint32_t s = (uint32_t)gpu_get_scale(R.gpu);
            for (uint32_t i = 0; i < nw * s * nh * s; i++)
                R.frame[i] |= 0xFF000000u;
            snprintf(p, sizeof p, "%s/f%05llu_target.png", R.dump_dir, fld);
            rg_png_write(p, R.frame, nw * s, nh * s);
        }
    }
    if (R.gpu)
        gpu_sync(R.gpu);
#endif
    if (gs_read_display(R.gs, GS_READ_FRAME, R.frame, R.frame_cap, &w, &h) == 0) {
        snprintf(p, sizeof p, "%s/f%05llu_local.png", R.dump_dir, fld);
        rg_png_write(p, R.frame, w, h);
    }
    snprintf(p, sizeof p, "%s/f%05llu.vram", R.dump_dir, fld);
    FILE *f = fopen(p, "wb");
    if (f) {
        fwrite(R.gs->vram, 1, GS_VRAM_BYTES, f);
        fclose(f);
    }
    snprintf(p, sizeof p, "%s/f%05llu.regs", R.dump_dir, fld);
    f = fopen(p, "wb");
    if (f) {
        fwrite(R.gs->preg, 8, 32, f);
        fwrite(R.gs->reg, 8, 128, f);
        fwrite(R.gs->clut, 2, 512, f);
        fclose(f);
    }
    if (!R.cfg.quiet)
        fprintf(stderr, "GSDUMP field=%llu dir=%s\n", fld, R.dump_dir);
#endif
}

/* ---------------------------------------------------------------- per field */
#ifdef RG_HAVE_GPU
/* Pipelined presentation (R.overlap): the frame of field N is composed on the
 * GS worker after field N's packets (gs_async_call) into a shared texture,
 * from a snapshot of the PCRTC registers, and presented by host_half of field
 * N + 1 (one field of latency, like RG_GPU_READBACK_LAG). */
typedef struct ov_present_req {
    uint64_t preg[16];
    gpu_post post;
    int post_on;
    uint32_t seq;
} ov_present_req;
static struct {
    volatile uint32_t seq;     /* last request composed (worker writes) */
    int rc;
    void *handle;
    uint32_t w, h;
    uint32_t queued, presented;   /* main thread */
    int ip;                       /* the queued request is an interpolated pass (async, kind 3) */
    double tq;                    /* (present log) wall ms the request was queued */
    uint64_t cf_ticks, cf_logic;  /* (lane ijitt) the queued field compose: phase ticks, logic ticks */
    struct { uint64_t tag, ticks, logic; } pst[8];   /* (lane ijitt) posted frames by tag */
    unsigned npst;
    uint64_t tq_ns;               /* pace clock the request was queued (latency estimate) */
} g_ovp;
#if defined(RG_NATIVE_GS) && RG_NATIVE_GS
static void ov_present_worker(void *user, const void *data)
{
    const ov_present_req *q = (const ov_present_req *)data;
    void *hd = NULL;
    uint32_t w = 0, h = 0;
    (void)user;
#else
static void ov_present_worker(void *user, gs_state *gs, const void *data)
{
    const ov_present_req *q = (const ov_present_req *)data;
    void *hd = NULL;
    uint32_t w = 0, h = 0;
    (void)user; (void)gs;
#endif
    gpu_set_display_regs(R.gpu, q->preg);
    rg_host_wd_site(1, "ov present_shared");   /* (lane rsoak, $RG_STALL_WD) */
    int rc = gpu_present_shared(R.gpu, GS_READ_FRAME, q->post_on ? &q->post : NULL, &hd, &w, &h);
    rg_host_wd_site(1, NULL);
    rg_host_wd_beat(1);
    gpu_set_display_regs(R.gpu, NULL);
    g_ovp.rc = rc;
    g_ovp.handle = hd;
    g_ovp.w = w;
    g_ovp.h = h;
    __atomic_store_n(&g_ovp.seq, q->seq, __ATOMIC_RELEASE);
}
/* present the frame the worker composed for the previous field (the worker
 * has run up to it: host_half waited for its mark) */
static int ov_nowait(void);
static void ov_presented_cb(void *arg, uint64_t tag, int rc)
{
    (void)arg;
    if (rc != 0) return;
    if (R.pst_rt) {
        uint64_t ct = 0, cl = 0;
        for (unsigned i = 0; i < 8; i++)
            if (g_ovp.pst[i].tag == tag) { ct = g_ovp.pst[i].ticks; cl = g_ovp.pst[i].logic; }
        fprintf(R.pst_rt, "O\t%llu\t%llu\t%llu\t%llu\n", (unsigned long long)(tag >> 1), (unsigned long long)pace_now(),
                (unsigned long long)ct, (unsigned long long)cl);
    }
    if (R.present_log) {
        double t = wall_ms();
        fprintf(R.present_log, "%.3f\t%d\t%llu\t%.3f\t%.3f\n", t - R.present_log_t0, 2, (unsigned long long)R.st.fields, 0.0, 0.0);
    }
}
static void ov_present_pending(void)
{
    if (g_ovp.presented == g_ovp.queued) return;
    if (ov_nowait() && rg_host_present_thread_on(R.host) && !g_ovp.ip) {
        /* the present thread presents it (the game thread never waits for the window's present):
         * only a finished compose, and only when the thread has taken the one before */
        if (__atomic_load_n(&g_ovp.seq, __ATOMIC_ACQUIRE) != g_ovp.queued) return;
        if (g_ovp.rc != 0 || !g_ovp.handle || !g_ovp.w || !g_ovp.h) { g_ovp.presented = g_ovp.queued; return; }
        uint64_t tg = R.pst_rt ? pace_now() << 1 : 0;   /* (lane ijitt: the tag = when it was posted) */
        if (R.pst_rt) {
            unsigned k = g_ovp.npst & 7u;
            g_ovp.pst[k].tag = tg; g_ovp.pst[k].ticks = g_ovp.cf_ticks; g_ovp.pst[k].logic = g_ovp.cf_logic;
            __atomic_store_n(&g_ovp.npst, g_ovp.npst + 1u, __ATOMIC_RELEASE);
        }
        if (rg_host_present_post(R.host, g_ovp.handle, g_ovp.w, g_ovp.h, tg) != 0) return;   /* (busy: later) */
        g_ovp.presented = g_ovp.queued;
        R.st.presents++;
        R.last_present_ms = wall_ms();
        R.ov_posted++;
        return;
    }
    if (__atomic_load_n(&g_ovp.seq, __ATOMIC_ACQUIRE) != g_ovp.queued) gsq_drain();
    g_ovp.presented = g_ovp.queued;
    if (g_ovp.rc != 0 || !g_ovp.handle) {
        /* the display is off (no size: nothing to show, e.g. the first fields after power-on):
         * not a reason to give up zero-copy for the rest of the run */
        if (g_ovp.rc != 0 && (!g_ovp.w || !g_ovp.h)) return;
        if (!R.no_shared && !R.cfg.quiet) fprintf(stderr, "rg_runtime: zero-copy presentation failed, reading frames back\n");
        R.no_shared = 1;   /* the next fields present through the copy path */
        return;
    }
    double t0 = R.field_times ? wall_ms() : 0.0;
    present_start();
    if (g_ovp.ip && R.present_log) { g_present_t0 = g_ovp.tq; g_present_tw = t0 > 0.0 ? t0 : wall_ms(); }
    if (rg_host_present_shared(R.host, g_ovp.handle, g_ovp.w, g_ovp.h) == 0) {
        R.st.presents++;
        R.last_present_ms = wall_ms();
#if RT_IP
        if (g_ovp.ip) R.ip_presents++;
#endif
        present_mark(g_ovp.ip ? 3 : 2);
        if (R.field_times) R.field_present_ms = wall_ms() - t0;
    } else {
        R.no_shared = 1;
        if (!R.cfg.quiet)
            fprintf(stderr, "rg_runtime: zero-copy presentation unavailable, reading frames back\n");
    }
}
#endif

#ifdef RG_HAVE_GPU
/* host pacing: the field present never waits for the worker's compose (default; $RG_PRESENT_NOWAIT=0 = off;
 * docs/NATIVE-RENDER.md "Interpolation throughput (2026-10-30)", round 3) */
static int ov_nowait(void)
{
    static int v = -1;
    if (v < 0) {
        const char *e = getenv("RG_PRESENT_NOWAIT");
        v = !(e && e[0] == '0');   /* (gfxquick) default on; RG_PRESENT_NOWAIT=0 = the game thread presents */
    }
    return v && R.pace.cfg.mode == RG_PACE_HOST && R.overlap && !R.no_shared && !R.cfg.headless;   /* (headless: no present thread) */
}
/* the composed frame can go on screen at the phase start (finished, interpolation off) */
static int ov_present_at_phase(void)
{
    static int v = -1;
    if (v < 0) {
        const char *e = getenv("RG_PRESENT_AT_PHASE");
        v = !(e && e[0] == '0');
    }
    if (!v || !R.overlap || g_ovp.presented == g_ovp.queued || R.no_shared) return 0;
#if RT_IP
    if (nr_ip_on()) return 0;   /* (interpolation schedules its own presents) */
#endif
    return __atomic_load_n(&g_ovp.seq, __ATOMIC_ACQUIRE) == g_ovp.queued;
}
#endif

/* this field must drain the worker: something reads the renderer or the GS
 * on this thread at its end */
static int host_needs_sync(int want_hash, int want_present)
{
    if (!R.overlap || !R.gs || !gsq_on() || R.finished || R.quit) return 1;
    if (want_hash) return 1;
    if (want_present && (R.no_shared || !R.gpu)) return 1;
    if (R.shot_field && (R.st.fields == R.shot_field || R.st.fields + 1 == R.shot_field)) return 1;
    for (int i = 0; i < R.ndump; i++)
        if (R.dump_fields[i] == R.st.fields) return 1;
    if (R.rec || R.ncensus) return 1;
    return 0;
}

#if RT_IP
/* ---------------------------------------------------------------- interpolated presentation
 * docs/NATIVE-RENDER.md "Interpolated presentation": a pass of the retained frame at host time
 * tau (VBlank phases) on the worker, then the display composed and presented as usual
 * (zero-copy path only).  0: nothing to interpolate (present as usual). */
static double ip_tau(void)
{
    double t = (double)R.pace.ticks;
    if (R.pace.cfg.mode == RG_PACE_HOST) t += (double)R.pace.acc / (double)RG_PACE_FIELD_U;
    return t;
}
static int ip_present(double tau)
{
    void *hd = NULL;
    uint32_t w = 0, h = 0;
    if (!R.gpu || R.no_shared || !R.host) return 0;
    present_start();
    if (!nr_ip_queue_present(tau, nr_display_block())) return 0;
    gsq_drain();
    if (gpu_present_shared(R.gpu, GS_READ_FRAME, g_post_on ? &g_post : NULL, &hd, &w, &h) != 0) return 0;
    if (R.shot_field && R.st.fields == R.shot_field)
        rg_host_request_window_shot(R.host, R.shot_path);
    if (R.present_log) g_present_tw = wall_ms();
    if (rg_host_present_shared(R.host, hd, w, h) != 0) return 0;
    R.st.presents++;
    R.ip_presents++;
    R.last_present_ms = wall_ms();
    present_mark(3);
    return 1;
}
/* Asynchronous interpolated presentation (default; $RG_INTERP_ASYNC=0 = the synchronous ip_present
 * above, control).  docs/NATIVE-RENDER.md "Interpolation throughput (2026-10-30)".  The game thread
 * never waits for an in-between image: a request (the pass for host time tau + the compose into the
 * shared texture, both on the GS worker behind whatever it has queued) is presented by the first
 * present opportunity after the worker finished it (ipa_flush, a non-blocking check); at most one
 * request is in flight, a slot that comes while one is in flight is dropped.  The pass is made for
 * the time the image is expected on screen: tau + the measured request -> present latency. */
static double g_ipa_lat;     /* phases, moving average */
static int ipa_on(void)
{
    static int v = -1;
    if (v < 0) {
        const char *e = getenv("RG_INTERP_ASYNC");
        v = !(e && e[0] == '0');
    }
    return v && nr_ip_on() && R.overlap && R.gpu && R.host && !R.no_shared && gsq_on() && !R.cfg.headless &&
           R.cfg.present;
}
static int ipa_busy(void) { return g_ovp.presented != g_ovp.queued; }
static int ipa_done(void) { return __atomic_load_n(&g_ovp.seq, __ATOMIC_ACQUIRE) == g_ovp.queued; }
/* present the finished request (no wait); 1 when one was presented */
static int ipa_flush(void)
{
    if (!ipa_busy() || !ipa_done()) return 0;
    uint64_t n = R.st.presents;
    int ip = g_ovp.ip;
    uint64_t tq = g_ovp.tq_ns;
    ov_present_pending();
    if (ip && R.st.presents != n && R.pace.cfg.mode == RG_PACE_HOST) {
        double l = (double)(pace_now() - tq) * 2304.0 / (double)RG_PACE_FIELD_U;   /* ns -> phases */
        if (l > 1.0) l = 1.0;
        g_ipa_lat = g_ipa_lat > 0.0 ? g_ipa_lat * 0.9 + l * 0.1 : l;
    }
    return R.st.presents != n;
}
/* queue a request for host time tau (phases): an interpolated pass when there is a frame pair,
 * else (plain = 1) the latest frame as it is; 0 nothing queued */
static int ipa_request(double tau, int plain)
{
    if (ipa_busy()) return 0;
    int ip = nr_ip_queue_present(tau + g_ipa_lat, nr_display_block());
    if (!ip && !plain) return 0;
    if (!ip) nr_ip_settle();
    ov_present_req q;
    memset(&q, 0, sizeof q);
    memcpy(q.preg, RT_DISP_WORDS(), sizeof q.preg);
    q.post = g_post;
    q.post_on = g_post_on;
    q.seq = ++g_ovp.queued;
    g_ovp.ip = ip;
    g_ovp.tq = R.present_log ? wall_ms() : 0.0;
    g_ovp.tq_ns = pace_now();
    nr_q_call(ov_present_worker, NULL, &q, sizeof q);
    return 1;
}

/* Worker-driven interpolated presentation (default when the present thread starts;
 * $RG_INTERP_THREAD=0: the game-thread requests above).  docs/NATIVE-RENDER.md "Interpolation
 * throughput (2026-10-30)".  The game thread presents nothing: it hands the worker the phase clock
 * (ipw_anchor, at each phase start) and the display state (ipw_disp, at each field's end) in its GS
 * stream.  The worker's tick (nr_q_set_tick) runs at the frame cap's slots between GS calls or while
 * idle: the pass for the host time the image will be on screen, the compose into the shared texture,
 * the restore, and hands the frame to the host's present thread (rg_host_present_post), which
 * waits for the display.  A slot that comes while the present thread still has the previous frame
 * is dropped; the game never waits for an in-between image, and its state cannot see one. */
typedef struct ipw_anchor { uint64_t ticks, acc, ns; } ipw_anchor;
typedef struct ipw_disp { uint64_t preg[16]; gpu_post post; int post_on; } ipw_disp;
static struct {
    int on;                       /* (game thread) installed */
    /* worker */
    ipw_anchor a;
    ipw_disp d;
    int have_a, have_d;
    uint64_t next_ns;             /* the next slot (pace clock) */
    uint64_t ticks, passes, posted, busy, fails, notready, nr_a, nr_d;
    double late_ms;
    double tick_ms;
    /* present thread */
    double lat;                   /* phases from the pass to the present's return (moving average) */
    uint64_t presents, pfails;
    double last_ms;
    /* (present log only) what each posted frame shows, by tag: tools/native/interp_sync.py */
    struct { uint64_t tag; double tau, S, alpha, age; int code; uint32_t frame; } shown[8];
    unsigned nshown;
    /* pass budget ($RG_INTERP_BUDGET, default on): present every k-th slot of the cap */
    int k;
    double bl;                    /* the worker's GS backlog (phases), moving average */
    uint64_t k_ns;                /* when k last changed */
    uint64_t kmax_seen, k_up, k_down;
    /* overloaded at the lowest interpolated rate: newest-frame presents, one per field, for a
     * back-off time, then interpolation again */
    int snap;
    uint64_t sn_last, sn_ns;      /* newest-frame mode: the grid time last presented; last anchor time */
    double sn_peak;               /* the worker's lateness at phase starts (peak, decaying) */
    uint64_t snap_until, snap_exit, backoff, snaps, snap_presents;
    /* rate floor ($RG_INTERP_FLOOR, default on; 2026-10-31 pt1031b): interpolated presents are
     * kept only while they come faster than the plain path's one per phase and without
     * stalls, measured over 1 s windows of posted frames */
    uint64_t fw_t0, fw_ticks0, fw_nr0, fw_last;
    unsigned fw_n, fw_long, fw_bad;
    double fw_prev;               /* the previous window's rate / plain rate (0: none) */
    double fw_gprev;              /* (rt4) the previous window's game speed (phases advanced / real-time phases) */
    uint64_t floor_snaps, backoff_max;
    uint64_t fw_windows, rt_kups, rt_snaps;   /* (rt4) floor windows measured; slower rate / newest-frame mode for the game's speed */
    /* (lane ijitt) refresh-locked presents ($RG_INTERP_REFRESH): the display target of the next slot,
     * the tick -> GPU-finish latency (moving average, decaying peak), counters */
    uint64_t rf_D, rf_tag;
    double rf_lat, rf_hi;
    uint64_t rf_ticks, rf_miss, rf_nolock;
    uint64_t rt_kept; int rt_given_up;   /* (lane ijitt, $RG_INTERP_RETRIES) fallbacks forgiven (a retry kept 60 s); retries stopped */
    /* (lane ipass, $RG_INTERP_STEADY) steady rate: wait before a faster rate is tried, the last faster try, counters */
    uint64_t kd_wait, kd_t, kd_tries, kd_backs, kd_refused, st_kups, bl_t;
    int st_init;
} W;
static void ipw_w_anchor(void *user, const void *data)
{
    (void)user;
    memcpy(&W.a, data, sizeof W.a);
    W.have_a = 1;
    {
        /* how late the worker gets to a phase start (phases): newest-frame mode presents each
         * field's image at the phase start + this peak (+ a margin), so they come evenly */
        uint64_t now = pace_now();
        double la = ((double)W.a.acc + (double)(now - W.a.ns) * 2304.0) / (double)RG_PACE_FIELD_U;
        double dt = W.sn_ns ? (double)(now - W.sn_ns) * 2304.0 / (double)RG_PACE_FIELD_U : 0.0;
        W.sn_ns = now;
        W.sn_peak -= dt * 0.02;
        if (la > W.sn_peak) W.sn_peak = la;
    }
}
static void ipw_w_disp(void *user, const void *data)
{
    (void)user;
    memcpy(&W.d, data, sizeof W.d);
    W.have_d = 1;
}
static void ipw_presented(void *arg, uint64_t tag, int rc)
{
    (void)arg;
    if (rc != 0) { W.pfails++; nr_q_tick_kick(); return; }
    uint64_t now = pace_now();
    double l = (double)(now - (tag >> 1)) * 2304.0 / (double)RG_PACE_FIELD_U;
    if (l > 1.0) l = 1.0;
    if (l < 0.0) l = 0.0;
    W.lat = W.lat > 0.0 ? W.lat * 0.9 + l * 0.1 : l;
    W.presents++;
    if (R.pst_rt) {
        double tau = NAN, S = NAN, al = NAN, age = NAN;
        int code = -1;
        uint32_t fr = 0;
        for (unsigned i = 0; i < 8; i++)
            if (W.shown[i].tag == tag) {
                tau = W.shown[i].tau; S = W.shown[i].S; al = W.shown[i].alpha; code = W.shown[i].code; fr = W.shown[i].frame; age = W.shown[i].age;
                break;
            }
        fprintf(R.pst_rt, "W\t%llu\t%llu\t%d\t%.5f\t%.5f\t%.5f\t%d\t%u\t%.4f\n", (unsigned long long)(tag >> 1), (unsigned long long)now,
                (tag & 1) ? 4 : 5, tau, S, al, code, fr, age);
    }
    if (R.present_log) {
        /* + what the frame shows (column 5: phases since the newest phase start the worker had
         * seen = its GS backlog; the tick's tau, tau at this present, content time S, alpha,
         * outcome, shown frame): host time in phases at the present against the content */
        double t = wall_ms(), tau = NAN, S = NAN, al = NAN, age = NAN;
        int code = -1;
        uint32_t fr = 0;
        for (unsigned i = 0; i < 8; i++)
            if (W.shown[i].tag == tag) {
                tau = W.shown[i].tau; S = W.shown[i].S; al = W.shown[i].alpha; code = W.shown[i].code; fr = W.shown[i].frame; age = W.shown[i].age;
                break;
            }
        fprintf(R.present_log, "%.3f\t%d\t%llu\t%.3f\t%.3f\t%.4f\t%.4f\t%.4f\t%.4f\t%d\t%u\n", t - R.present_log_t0, (tag & 1) ? 4 : 5,
                (unsigned long long)R.st.fields, (double)(now - (tag >> 1)) / 1e6, age,
                tau, tau + (double)(now - (tag >> 1)) * 2304.0 / (double)RG_PACE_FIELD_U, S, al, code, fr);
    }
    nr_q_tick_kick();   /* (a slot skipped while this frame was presented may go now) */
}
static double ipw_tick(void *user)
{
    (void)user;
    double t0 = wall_ms();
    uint64_t now = pace_now();
    if (!W.have_a || !W.have_d || !nr_ip_w_ready() || !R.gpu || !R.host) {
        W.notready++;
        if (!W.have_a) W.nr_a++;
        else if (!W.have_d) W.nr_d++;
        return 1.0;
    }
    if (rg_host_present_pending(R.host)) { W.busy++; return 0.5; }   /* (not taken yet: soon) */
    /* $RG_INTERP_INFLIGHT (default 1, 2026-10-31 "Present sync"): frames in flight on the present
     * thread.  1: the next frame is made only once the previous one is on screen (its present,
     * GPU wait included, has returned), so the time it is made for is the time it shows up
     * (+ its own pass); 2: as before, one frame made while the previous is presented (it then
     * waits a variable time behind it: tick -> present 9.6 ms mean, p95 35 ms at 2560x1440) */
    {
        static int infl = -1;
        if (infl < 0) { const char *e = getenv("RG_INTERP_INFLIGHT"); infl = e && *e ? atoi(e) : 1; }
        if (infl <= 1 && rg_host_present_busy(R.host)) { W.busy++; return 0.25; }
    }
    uint64_t per = R.pace.cfg.cap_fps ? 1000000000ull / R.pace.cfg.cap_fps : 0;
    /* Pass budget (docs/NATIVE-RENDER.md "Present sync (2026-10-31)"; $RG_INTERP_BUDGET=0: off).
     * A pass costs the GS worker (and its GPU queue) far more at a high internal resolution
     * (window = 5x at 2560x1440: ~25 passes/s already left the worker 2 phases behind the game,
     * the game thread waiting 12 ms a field for it); the worker then gets each frame late, the
     * time runs past it and most presents hold the newest frame (alpha 1) between irregular
     * interpolated ones.  The backlog (phases since the newest phase start the worker has
     * seen: ~0.65 when it keeps up) steers k: presents on every k-th slot of the cap, evenly
     * spaced (144 / k Hz), each one interpolated. */
    {
        static int budget = -1;
        if (budget < 0) { const char *e = getenv("RG_INTERP_BUDGET"); budget = !(e && e[0] == '0'); }
        if (W.k < 1) W.k = 1;
        /* (rt4: uncapped too -- k stays 1 there, an overload goes straight to newest-frame
         * presents; before, an uncapped cap skipped the budget and the floor entirely, so RT +
         * interpolation at 4x starved the game to ~85 ms a field; $RG_INTERP_RTFLOOR=0 = before) */
        static int rtfl = -1;
        if (rtfl < 0) { const char *e = getenv("RG_INTERP_RTFLOOR"); rtfl = !(e && e[0] == '0'); }
        if (budget && (per || rtfl) && W.have_a) {
            /* the lowest interpolated rate worth having: above the 59.94 Hz of newest-frame
             * presents (144 -> every 2nd slot, 120 -> every slot) */
            int kint = per ? (int)(R.pace.cfg.cap_fps / 66u) : 1;
            double b = ((double)W.a.acc + (double)(now - W.a.ns) * 2304.0) / (double)RG_PACE_FIELD_U;
            /* (lane ipass 2026-11-26, $RG_INTERP_STEADY=1, default 0; docs/NATIVE-RENDER.md "Interpolated passes at 5x
             * (ipass)") a steady interpolated rate instead of falling back and retrying: the slowest rate goes down to
             * cap / 40 Hz (144 -> every 3rd slot, 48 Hz: still above a 30 Hz game's own frame rate; $RG_INTERP_KMAX=n
             * sets the slowest k); the rate floor judges the slots met at the current rate (cap / k), not the plain
             * path's 59.94/s, and a miss goes to the next slower rate before newest-frame presents; a faster rate is
             * tried only when the measured pass -> present time fits it (0.7 of its slot) and the rate has held for
             * a while (10 s, doubled each time a faster try falls back within 10 s, up to 160 s). */
            static int steady = -1, kmax_env = 0;
            if (steady < 0) {
                const char *e = getenv("RG_INTERP_STEADY"), *km = getenv("RG_INTERP_KMAX");
                steady = e && e[0] == '1';
                kmax_env = km && *km ? atoi(km) : 0;
            }
            const int stdy = steady && per;
            if (stdy) kint = kmax_env > 0 ? kmax_env : (int)(R.pace.cfg.cap_fps / 40u);
            if (stdy && !W.kd_wait) W.kd_wait = 10000000000ull;
            if (kint < 1) kint = 1;
            if (kint > 6) kint = 6;
            if (stdy && !W.st_init) { W.st_init = 1; W.k = kint; W.k_ns = now; }   /* (steady: start at the slowest rate, go faster when it fits) */
            /* (lane ipass, measurement) $RG_INTERP_KFIX=k: every k-th slot, always (no rate change, no newest-frame
             * fallback): the GPU / game cost of a fixed interpolated rate (tools/native/ipass_prof.py jit, gpu_ms) */
            static int kfix = -1;
            if (kfix < 0) { const char *e = getenv("RG_INTERP_KFIX"); kfix = e && *e ? atoi(e) : 0; }
            /* back-off (pt1031b): 10 s, doubled when the overload comes back within 10 s of a
             * retry, up to 160 s; back to 10 s after 60 s of kept interpolation */
            static int fl = -1;
            static uint64_t bo0 = 0;
            if (fl < 0) {
                const char *e = getenv("RG_INTERP_FLOOR");
                const char *bo = getenv("RG_INTERP_BACKOFF_MS");
                fl = !(e && e[0] == '0');
                bo0 = bo && *bo ? (uint64_t)atoi(bo) * 1000000ull : 10000000000ull;
                if (bo0 < 1000000000ull) bo0 = 1000000000ull;
            }
            if (!W.backoff) W.backoff = bo0;
            W.bl = W.bl * 0.9 + b * 0.1;
            if (W.bl <= 1.4) W.bl_t = 0;
            int over = 0;   /* 1: backlog at the lowest rate, 2: below the rate floor */
            if (W.snap) {
                /* (lane ijitt, $RG_INTERP_RETRIES=n, default -1 = always): each retry that fails shows ~0.4-1.4 s
                 * of uneven in-between images (a hold of 20-50 ms going in, a 40-100 ms jump coming out:
                 * the USER's "back and forth" at internal resolution 5x); after n failed retries in a row
                 * (a retry kept less than 60 s) the newest-frame presents stay (as the 60 fps cap) until the
                 * settings change (ipw_off resets) */
                static int retries = -2;
                if (retries == -2) { const char *e = getenv("RG_INTERP_RETRIES"); retries = e && *e ? atoi(e) : -1; }
                if (now >= W.snap_until && retries >= 0 && W.snaps > (uint64_t)retries + W.rt_kept) {
                    W.snap_until = now + W.backoff;   /* (given up: no more retries) */
                    W.rt_given_up = 1;
                } else if (now >= W.snap_until) {   /* try interpolation again */
                    W.snap = 0;
                    W.snap_exit = now;
                    W.k = kint;
                    W.k_ns = now;
                    W.bl = 0.0;
                    W.fw_t0 = 0;
                    nr_ip_w_nopass(0);
                }
            } else if (W.bl > 1.4 && now - W.k_ns > 300000000ull) {
                if (W.k < kint) {
                    if (stdy && W.kd_t && now - W.kd_t < 10000000000ull) { W.kd_wait *= 2; if (W.kd_wait > 160000000000ull) W.kd_wait = 160000000000ull; W.kd_backs++; }
                    W.k++; W.k_ns = now; W.k_up++; W.fw_t0 = 0;
                }
                else if (!stdy) over = 1;
                else if (!W.bl_t) W.bl_t = now;   /* (steady: at the slowest rate only a backlog that lasts 1 s) */
                else if (now - W.bl_t > 1000000000ull) over = 1;
            } else if (W.bl < 0.8 && W.k > 1 && now - W.k_ns > (stdy ? W.kd_wait : 2000000000ull)) {
                /* (steady) the measured pass -> present time (phases) must fit 0.7 of the faster rate's slot */
                const double slot_ph = (double)per * (double)(W.k - 1) * 2304.0 / (double)RG_PACE_FIELD_U;
                if (!stdy || W.lat < 0.7 * slot_ph) {
                    W.k--; W.k_ns = now; W.k_down++; W.fw_t0 = 0;
                    if (stdy) { W.kd_t = now; W.kd_tries++; }
                } else { W.k_ns = now; W.kd_refused++; }
            }
            /* Rate floor (pt1031b; $RG_INTERP_FLOOR=0 off).  The backlog alone kept interpolation
             * on at 5x after the target-rows change while each pass + present took ~17 ms: 54-56
             * presents/s with uneven steps, worse than the plain path's even one per phase.  Over
             * 1 s windows of posted frames (from 0.5 s after interpolation starts or k changes):
             * a window below 0.92 x the plain rate (the phases the game advanced in it), two in a
             * row below 1.02 x (not faster than the plain path), or 2+ intervals over 2 phases (stalls) -> newest-frame presents */
            /* Real-time reference (rt4, $RG_INTERP_RTFLOOR=0 = pt1031b's): the plain rate is the
             * real-time phase rate (59.94/s), not the phases the game advanced -- a game starved
             * by expensive passes advanced few phases, so pt1031b's "plain rate" collapsed with it
             * and the floor never tripped (RT + interpolation in a window at 4x: ~12 phases/s).
             * And the game's own speed (phases advanced / phases expected in real time) must
             * stay at real time: a window below 0.90, or two in a row below 0.97 -> a cheaper
             * rate (k + 1) while there is one, else newest-frame presents.  Uncapped too. */
            if (fl && !W.snap && !over && (R.pace.cfg.cap_fps >= 70u || (rtfl && !per))) {
                uint64_t win = 1000000000ull;
                if (!W.fw_t0 || (W.notready != W.fw_nr0 && !rtfl)) {   /* (re)start: settle first (rt4: a "not ready" tick voids only the rate rule of its window) */
                    W.fw_t0 = now + 500000000ull; W.fw_ticks0 = 0; W.fw_nr0 = W.notready;
                    W.fw_n = W.fw_long = W.fw_bad = 0; W.fw_prev = 0.0; W.fw_last = 0; W.fw_gprev = 0.0;
                } else if (now >= W.fw_t0) {
                    if (!W.fw_ticks0) { W.fw_ticks0 = W.a.ticks + 1; W.fw_n = W.fw_long = 0; W.fw_last = 0; }
                    else if (now - W.fw_t0 >= win) {
                        double sec = (double)(now - W.fw_t0) / 1e9;
                        double ph = (double)(W.a.ticks + 1 - W.fw_ticks0);
                        double rt = 60000.0 / 1001.0, g = ph / (sec * rt);
                        double plain = rtfl ? rt : ph / sec, rate = (double)W.fw_n / sec, rel = plain > 1.0 ? rate / plain : 2.0;
                        int bad = rel < 0.92 || W.fw_long >= 2 || (rel < 1.02 && W.fw_prev > 0.0 && W.fw_prev < 1.02);
                        if (stdy) {   /* (lane ipass) the slots met at this rate; no "faster than one per phase" rule */
                            const double want = (double)R.pace.cfg.cap_fps / (double)W.k;
                            bad = rate < 0.92 * want || W.fw_long >= 2;
                        }
                        int slow = rtfl && (g < 0.90 || (g < 0.97 && W.fw_gprev > 0.0 && W.fw_gprev < 0.97));
                        if (!per || W.notready != W.fw_nr0) bad = 0;   /* (uncapped: every tick posts; only the game's speed) */
                        W.fw_windows++;
                        if (slow && W.k < kint) { W.k++; W.k_ns = now; W.k_up++; W.fw_t0 = 0; W.rt_kups++; }
                        else if (slow) { over = 2; W.rt_snaps++; }
                        else if (bad && stdy && W.k < kint) {   /* (lane ipass) the next slower rate first */
                            if (W.kd_t && now - W.kd_t < 10000000000ull) { W.kd_wait *= 2; if (W.kd_wait > 160000000000ull) W.kd_wait = 160000000000ull; W.kd_backs++; }
                            W.k++; W.k_ns = now; W.k_up++; W.fw_t0 = 0; W.st_kups++;
                        }
                        else if (bad && (rtfl || plain > 30.0)) over = 2;
                        W.fw_prev = (rtfl || plain > 30.0) ? rel : 0.0;
                        W.fw_gprev = g;
                        if (W.fw_t0) { W.fw_t0 = now; W.fw_ticks0 = W.a.ticks + 1; W.fw_n = W.fw_long = 0; W.fw_nr0 = W.notready; }
                    }
                }
            }
            if (kfix > 0) { W.k = kfix; over = 0; }
            if (over) {
                /* overloaded at the lowest rate / too slow for interpolation to pay: newest-frame
                 * presents for a while (longer each time it comes back soon after a retry) */
                if (W.snaps && now - W.snap_exit < 10000000000ull) { W.backoff *= 2; if (W.backoff > 16 * bo0) W.backoff = 16 * bo0; }
                else if (W.snaps && now - W.snap_exit > 60000000000ull) { W.backoff = bo0; W.rt_kept = W.snaps; }
                W.snap = 1;
                W.snaps++;
                if (over == 2) W.floor_snaps++;
                if (W.backoff > W.backoff_max) W.backoff_max = W.backoff;
                if (W.snaps == 1 && !R.cfg.quiet)
                    fprintf(stderr, "rg_runtime: interpolated presents %s: newest-frame presents "
                                    "for now (a lower graphics.internal_res keeps interpolation; docs/NATIVE-RENDER.md \"Present sync\")" "\n",
                            over == 2 ? "too slow to beat one per phase" : "overload the GS worker");
                W.snap_until = now + W.backoff;
                W.sn_last = now;
                W.fw_t0 = 0;
                nr_ip_w_nopass(1);
            }
            if ((uint64_t)W.k > W.kmax_seen) W.kmax_seen = (uint64_t)W.k;
            per *= (uint64_t)W.k;
        }
        if (W.snap) {
            /* one present per phase, on the phase grid shifted by the worker's peak lateness
             * at phase starts (+ a margin): each shows the newest field image the worker has,
             * evenly spaced even when the worker's progress is not */
            double D = W.sn_peak + 0.15, ph = (double)RG_PACE_FIELD_U / 2304.0, x;
            double g;
            if (D < 0.2) D = 0.2;
            if (D > 2.0) D = 2.0;
            x = ((double)now - (double)W.a.ns) / ph - D;
            g = (double)W.a.ns + (floor(x) + D) * ph;   /* the newest grid time <= now */
            if (g <= (double)W.sn_last + 0.5 * ph) {
                double w = ((double)W.sn_last + ph - (double)now) / 1e6;
                return w > 0.25 ? w : 0.25;
            }
            W.sn_last = (uint64_t)g;
            W.snap_presents++;
            W.next_ns = 0;
            per = 0;
        }
    }
    /* Refresh-locked presents (lane ijitt 2026-11-26, docs/NATIVE-RENDER.md "Interpolation timing on the
     * real display"; $RG_INTERP_REFRESH, default 0 = off).  The cap's free-running slot grid (144 Hz
     * against a 143.86 Hz panel) and the time each frame is made for (the tick's own time) leave the
     * displayed content time a variable distance from the time the image is really seen.  Here the
     * slots are the display's vblanks (rg_host_refresh_clock; every k-th with the pass budget): a slot
     * is made a measured latency (tick -> GPU finish of the window's frame, decaying peak + 1 ms)
     * before its vblank, for the time its image is scanned out (that vblank + half a refresh).
     * 1: presented with sync interval 1 (shown exactly at that vblank, no tearing);
     * 2: immediate (vsync off, tearing), made for the predicted GPU finish instead;
     * 3: the cap's grid as before, made for the tick time + the measured latency (no lock). */
    static int rfm = -1;
    double dshift = 0.0;   /* ns from now to the time this frame will be seen */
    if (rfm < 0) {
        const char *e = getenv("RG_INTERP_REFRESH");
        rfm = e && *e ? atoi(e) : 0;
        /* (lane iint 2026-11-26, $RG_INTERP_REFRESH_NOVS=1, default 0) no lock with display.vsync on: vsync on + the
         * lock measured worse than either alone (lane rsoak: 1x step sd 0.83 vs 0.37, repeats 28 vs 7 %) */
        if (rfm > 0 && R.pace.cfg.vsync) {
            const char *nv = getenv("RG_INTERP_REFRESH_NOVS");
            if (nv && nv[0] == '1') {
                rfm = 0;
                if (!R.cfg.quiet) fprintf(stderr, "rg_runtime: display.vsync on: interpolated presents not locked to the refresh ($RG_INTERP_REFRESH_NOVS)\n");
            }
        }
        if (rfm > 0) {
            rg_host_present_stats(R.host, NULL);   /* (the clocks; a $RG_PRESENT_STATS log may be running already) */
            rg_host_present_set_sync(R.host, rfm == 1 ? 1 : 0);
            if (!R.cfg.quiet) fprintf(stderr, "rg_runtime: interpolated presents locked to the display refresh (mode %d)\n", rfm);
        }
    }
    if (rfm > 0) {
        uint64_t lt, lg, lr;
        if (rg_host_present_last(R.host, &lt, &lg, &lr) == 0 && lt && lt != W.rf_tag && lg > (lt >> 1)) {
            /* a new present finished: its tick -> GPU finish latency */
            double l = (double)(lg - (lt >> 1));
            if (l > 100e6) l = 100e6;
            W.rf_tag = lt;
            W.rf_lat = W.rf_lat > 0.0 ? W.rf_lat * 0.9 + l * 0.1 : l;
            W.rf_hi = W.rf_hi * 0.98;
            if (l > W.rf_hi) W.rf_hi = l;
        }
    }
    if ((rfm == 1 || rfm == 2) && !W.snap) {
        uint64_t vb;
        double tp;
        if (rg_host_refresh_clock(R.host, &vb, &tp) == 0) {
            int kk = per && R.pace.cfg.cap_fps ? (int)((double)per * (double)R.pace.cfg.cap_fps / 1e9 + 0.5) : 1;   /* (budget k) */
            /* L: the tick -> GPU finish latency (moving average); the frame is aimed to finish half a
             * refresh before its vblank (the display's composition picks the newest finished frame at
             * each vblank), so a tick up to half a refresh late (the worker in a GS call) still makes it */
            double L = W.rf_lat > 0.0 ? W.rf_lat : 4e6;
            if (L > 3.0 * tp) L = 3.0 * tp;
            if (kk < 1) kk = 1;
            /* the next display target: the slot after the last one, else the first vblank this tick can still make */
            double cand = W.rf_D ? (double)W.rf_D + kk * tp : (double)vb + tp;
            double first = (double)now + L + 300000.0;
            if (cand < first) {
                double n = ceil((first - (double)vb) / tp);
                double c2 = (double)vb + n * tp;
                if (W.rf_D) W.rf_miss++;
                cand = c2;
            }
            double due = cand - 0.5 * tp - L;
            if ((double)now + 250000.0 < due) return (due - (double)now) / 1e6;
            W.rf_D = (uint64_t)cand;
            W.rf_ticks++;
            dshift = cand + 0.5 * tp - (double)now;   /* (the time its vblank's scan reaches the middle of the screen) */
            per = 0;
            W.next_ns = 0;
        } else
            W.rf_nolock++;
    } else if (rfm == 3)
        dshift = W.rf_lat > 0.0 ? W.rf_lat : 0.0;
    if (per && W.next_ns && now + 250000u < W.next_ns) return (double)(W.next_ns - now) / 1e6;
    if (W.next_ns && now > W.next_ns) W.late_ms += (double)(now - W.next_ns) / 1e6;
    /* host time in phases now (the pacer's ticks + owed time), and where the image will be on screen */
    double tau = (double)W.a.ticks + ((double)W.a.acc + (double)(now - W.a.ns) * 2304.0) / (double)RG_PACE_FIELD_U;
    if (tau > (double)W.a.ticks + 4.0) tau = (double)W.a.ticks + 4.0;
    tau += dshift * 2304.0 / (double)RG_PACE_FIELD_U;
    /* $RG_INTERP_LATCOMP=k: the pass is made for tau + k x the measured pass -> present latency;
     * default 0: with 1 the time runs past the newest frame (alpha 1 holds: the smoothness check
     * failed, 14 % repeats), and a constant delay does not change the evenness */
    static double latk = -1.0;
    if (latk < 0.0) { const char *e = getenv("RG_INTERP_LATCOMP"); latk = e && *e ? atof(e) : 0.0; }
    rg_host_wd_site(1, "ip pass");   /* (lane rsoak, $RG_STALL_WD) */
    int passed = nr_ip_w_present(tau + latk * W.lat);
    void *hd = NULL;
    uint32_t w = 0, h = 0;
    gpu_set_display_regs(R.gpu, W.d.preg);
    rg_host_wd_site(1, "ip present_shared");
    int rc = gpu_present_shared(R.gpu, GS_READ_FRAME, W.d.post_on ? &W.d.post : NULL, &hd, &w, &h);
    rg_host_wd_site(1, NULL);
    rg_host_wd_beat(1);
    gpu_set_display_regs(R.gpu, NULL);
    nr_ip_w_settle();
    W.ticks++;
    W.passes += passed ? 1 : 0;
    if (R.present_log || R.pst_rt) {
        nr_ip_wlast wl;
        unsigned k = W.nshown++ & 7u;
        nr_ip_w_last(&wl);
        W.shown[k].tag = (now << 1) | (passed ? 1u : 0u);
        W.shown[k].tau = tau + latk * W.lat;
        W.shown[k].S = wl.S;
        W.shown[k].alpha = wl.alpha;
        W.shown[k].code = wl.code;
        W.shown[k].frame = wl.frame;
        W.shown[k].age = ((double)W.a.acc + (double)(now - W.a.ns) * 2304.0) / (double)RG_PACE_FIELD_U;   /* phases since the newest phase start the worker has seen (its GS backlog) */
    }
    if (rc == 0 && hd && w && h && rg_host_present_post(R.host, hd, w, h, (now << 1) | (passed ? 1u : 0u)) == 0)
    {
        W.posted++;
        if (!W.snap && W.fw_ticks0) {   /* (rate floor window) */
            uint64_t tp = pace_now();
            W.fw_n++;
            if (W.fw_last && (double)(tp - W.fw_last) * 2304.0 > 2.0 * (double)RG_PACE_FIELD_U) W.fw_long++;
            W.fw_last = tp;
        }
    } else
        W.fails++;
    W.tick_ms += wall_ms() - t0;
    if (W.snap) {   /* (the next grid time) */
        double w = ((double)W.sn_last + (double)RG_PACE_FIELD_U / 2304.0 - (double)pace_now()) / 1e6;
        return w > 0.25 ? w : 0.25;
    }
    if ((rfm == 1 || rfm == 2) && W.rf_D) return 0.5;   /* (refresh-locked: the next slot is computed at the next tick) */
    if (!per) { W.next_ns = 0; return -1.0; }   /* uncapped: the next as soon as this one is presented */
    if (!W.next_ns || now >= W.next_ns + per) W.next_ns = now + per;
    else W.next_ns += per;
    now = pace_now();
    return W.next_ns > now ? (double)(W.next_ns - now) / 1e6 : 0.0;
}
static int ipw_is_on(void) { return W.on; }
static int ipw_want(void)
{
    static int v = -1;
    if (v < 0) {
        const char *e = getenv("RG_INTERP_THREAD");
        v = !(e && e[0] == '0');
    }
    return v && ipa_on() && R.pace.cfg.mode == RG_PACE_HOST;
}
/* (game thread, every field) install / remove with the setting */
static void ipw_update(void)
{
    int want = ipw_want();
    if (want == W.on) return;
    if (want) {
        if (ipa_busy()) return;   /* (an async request in flight: next field) */
        if (rg_host_present_thread(R.host, 1) != 0) return;
        rg_host_present_callback(R.host, ipw_presented, NULL);
        nr_q_drain();
        W.have_a = W.have_d = 0;
        W.next_ns = 0;
        W.rt_kept = W.snaps;   /* (lane ijitt: a new start of interpolation may retry again) */
        W.rt_given_up = 0;
        W.on = 1;
        nr_q_set_tick(ipw_tick, NULL);
        if (!R.cfg.quiet) fprintf(stderr, "rg_runtime: interpolated presents made by the GS worker, presented on a thread\n");
    } else
        ipw_off();
}
static void ipw_off(void)
{
    if (!W.on) return;
    nr_q_set_tick(NULL, NULL);
    rg_host_present_wait(R.host);
    rg_host_present_thread(R.host, 0);
    W.on = 0;
}
static void ipw_report(void)
{
    uint64_t hs[5] = { 0 };
    if (!W.ticks && !W.presents) return;
    if (R.host) rg_host_present_thread_stats(R.host, hs);
    fprintf(stderr, "rg_runtime: worker presents: ticks %llu (%.2f ms each, %.2f ms late; %llu with a pass), posted %llu, present "
                    "thread busy %llu, not ready %llu (anchor %llu, display %llu), failed %llu; presented %llu (failed %llu), latency %.2f phases; "
                    "pumps skipped %llu, unlocked %llu; pass budget: every %d. slot at exit (most %llu, up %llu, down %llu), newest-frame mode %llu times (%llu presents; %llu by the rate floor, back-off up to %.0f s); real time: %llu windows, %llu slower rates, %llu newest-frame for the game's speed\n",
            (unsigned long long)W.ticks, W.ticks ? W.tick_ms / (double)W.ticks : 0.0,
            W.ticks ? W.late_ms / (double)W.ticks : 0.0, (unsigned long long)W.passes,
            (unsigned long long)W.posted, (unsigned long long)W.busy, (unsigned long long)W.notready,
            (unsigned long long)W.nr_a, (unsigned long long)W.nr_d, (unsigned long long)W.fails, (unsigned long long)W.presents, (unsigned long long)W.pfails, W.lat,
            (unsigned long long)hs[3], (unsigned long long)hs[4], W.k, (unsigned long long)W.kmax_seen,
            (unsigned long long)W.k_up, (unsigned long long)W.k_down, (unsigned long long)W.snaps, (unsigned long long)W.snap_presents,
            (unsigned long long)W.floor_snaps, (double)W.backoff_max / 1e9,
            (unsigned long long)W.fw_windows, (unsigned long long)W.rt_kups, (unsigned long long)W.rt_snaps);
    if (W.rt_given_up) fprintf(stderr, "rg_runtime: interpolation retries stopped after %llu fallbacks ($RG_INTERP_RETRIES)\n", (unsigned long long)W.snaps);
    if (W.kd_wait)   /* (lane ipass, $RG_INTERP_STEADY) */
        fprintf(stderr, "rg_runtime: steady interpolated rate: slower for missed slots %llu, faster tries %llu (fell back %llu, refused by the pass time %llu), wait %.0f s\n",
                (unsigned long long)W.st_kups, (unsigned long long)W.kd_tries, (unsigned long long)W.kd_backs,
                (unsigned long long)W.kd_refused, (double)W.kd_wait / 1e9);
    if (W.rf_ticks || W.rf_lat > 0.0)
        fprintf(stderr, "rg_runtime: refresh-locked presents: %llu slots, %llu missed, %llu without a clock; tick -> GPU finish %.2f ms (peak %.2f)\n",
                (unsigned long long)W.rf_ticks, (unsigned long long)W.rf_miss, (unsigned long long)W.rf_nolock, W.rf_lat / 1e6, W.rf_hi / 1e6);
}
static void ipw_send_anchor(void)
{
    if (!W.on) return;
    ipw_anchor a;
    a.ticks = R.pace.ticks;
    a.acc = R.pace.acc;
    a.ns = pace_now();
    /* (lane ijitt, $RG_INTERP_ANCHOR=1): acc is the owed time at the pacer's last accumulate (last_ns), not
     * at this send: stamping the send time puts tau behind by the gap (nr_ip_tick / a full queue in between)
     * -- the worker's clock then steps back at each anchor.  1: stamp last_ns (exact) */
    {
        static int ex = -1;
        if (ex < 0) { const char *e = getenv("RG_INTERP_ANCHOR"); ex = e && e[0] == '1'; }
        if (ex && R.pace.last_ns) a.ns = R.pace.last_ns;
    }
    if (R.pst_phase) R.pst_anchor_ns = pace_now();   /* (the send time: the gap the exact stamp removes) */
    nr_q_call(ipw_w_anchor, NULL, &a, sizeof a);
}
static void ipw_send_disp(void)
{
    if (!W.on) return;
    ipw_disp d;
    memset(&d, 0, sizeof d);
    memcpy(d.preg, RT_DISP_WORDS(), sizeof d.preg);
    d.post = g_post;
    d.post_on = g_post_on;
    nr_q_call(ipw_w_disp, NULL, &d, sizeof d);
}
/* headless measurement ($RG_INTERP_SIM=hz): after the field, the presents a host at hz would
 * make before the next phase (tau in [ticks, ticks + 1)), each a pass + the display read out
 * (hashed; PNG in $RG_INTERP_DUMP for the fields in $RG_INTERP_DUMP_FIELDS), then the restore */
static void ip_hash_frame(uint32_t w, uint32_t h, uint64_t *out)
{
    uint64_t x = 1469598103934665603ull;
    for (size_t i = 0; i < (size_t)w * h; i++) x = (x ^ R.frame[i]) * 1099511628211ull;
    *out = x;
}
static void ip_sim_field(void)
{
    uint32_t w = 0, h = 0;
    uint64_t hh;
    if (R.ip_check && nr_ip_on()) {
        /* exact pass of the newest frame: does re-executing it reproduce it? */
        uint64_t h0 = 0;
        gsq_drain();
        if (read_display(&w, &h) == 0) {
            static uint32_t *before;
            static size_t bcap;
            ip_hash_frame(w, h, &h0);
            if ((size_t)w * h > bcap) {
                free(before);
                bcap = (size_t)w * h;
                before = (uint32_t *)malloc(bcap * 4);
                if (!before) bcap = 0;
            }
            if (before) memcpy(before, R.frame, (size_t)w * h * 4);
            if (nr_ip_queue_exact()) {
                gsq_drain();
                if (read_display(&w, &h) == 0) {
                    ip_hash_frame(w, h, &hh);
                    if (hh == h0) R.ip_check_same++;
                    else {
                        R.ip_check_differ++;
                        if (before && R.ip_dump[0] && R.ip_check_differ <= 8) {
                            /* the first differing frames: before / after and the pixel count */
                            char p[700];
                            size_t nd = 0;
                            for (size_t i = 0; i < (size_t)w * h; i++) nd += before[i] != R.frame[i];
                            fprintf(stderr, "interp check: field %llu differs in %zu pixels\n", (unsigned long long)R.st.fields, nd);
                            snprintf(p, sizeof p, "%s/check_f%05llu_after.png", R.ip_dump, (unsigned long long)R.st.fields);
                            rg_png_write(p, R.frame, w, h);
                            snprintf(p, sizeof p, "%s/check_f%05llu_before.png", R.ip_dump, (unsigned long long)R.st.fields);
                            rg_png_write(p, before, w, h);
                        }
                    }
                }
            }
        }
    }
    if (R.ip_sim_hz <= 0.0 && !R.ip_sim_jit) return;
    double taus[64], t0 = (double)R.pace.ticks;
    int nt = 0;
    if (R.ip_sim_jit) {
        /* random presents: none (the next present shows several phases), one, or a burst; random
         * sorted times in the phase, a time repeated now and then (the same snapshot again) */
        static const uint8_t cnt[16] = {0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 3, 4, 5, 6, 8};
        nt = cnt[jit_rand() % 16u];
        for (int i = 0; i < nt; i++)
            taus[i] = (i && jit_rand() % 6u == 0) ? taus[i - 1] : t0 + (double)(jit_rand() % 65536u) / 65536.0;
        for (int i = 1; i < nt; i++)   /* insertion sort: presents go forward in time */
            for (int j = i; j > 0 && taus[j] < taus[j - 1]; j--) { double x = taus[j]; taus[j] = taus[j - 1]; taus[j - 1] = x; }
    } else {
        double step = (60000.0 / 1001.0) / R.ip_sim_hz;
        uint64_t k0 = (uint64_t)(t0 / step);
        while ((double)k0 * step < t0 - 1e-9) k0++;
        for (uint64_t k = k0; (double)k * step < t0 + 1.0 - 1e-9 && nt < 64; k++) taus[nt++] = (double)k * step;
    }
    for (int ti = 0; ti < nt; ti++) {
        double tau = taus[ti];
        int passed = !R.ip_sim_snap && nr_ip_queue_present(tau, nr_display_block());
        gsq_drain();
        if (read_display(&w, &h) != 0) continue;
        ip_hash_frame(w, h, &hh);
        R.ip_sim_n++;
        R.ip_sim_passes += passed ? 1 : 0;
        if (R.ip_sim_n > 1 && hh != R.ip_last_hash) R.ip_sim_changed++;
        R.ip_last_hash = hh;
        if (R.ip_dump[0] && R.st.fields >= R.ip_dump_a && R.st.fields <= R.ip_dump_b) {
            char p[700];
            snprintf(p, sizeof p, "%s/s%06llu_f%05llu.png", R.ip_dump, (unsigned long long)R.ip_seq,
                     (unsigned long long)R.st.fields);
            rg_png_write(p, R.frame, w, h);
        }
        R.ip_seq++;
    }
    nr_ip_settle();
    gsq_drain();
}
#endif

static void host_half(void)
{
    int want_hash = R.cfg.display_hash_every && R.st.fields % R.cfg.display_hash_every == 0;
    int want_present = R.cfg.present && !R.cfg.headless;
    int shot_now = R.shot_field && R.st.fields == R.shot_field;
    if (want_present && R.pace.cfg.mode == RG_PACE_HOST) {
        /* paced: present when no further phase is owed now and the frame cap's slot came */
        if (!shot_now && !rg_pace_present_now(&R.pace, pace_now()))
            want_present = 0;
    } else if (want_present && R.frame_cap_fps > 0 && !shot_now) {
        /* display.frame_rate: present at most this often (wall clock); the
         * fields themselves keep running on the virtual clock */
        double now = wall_ms();
        if (R.last_present_ms > 0.0 && now - R.last_present_ms < 1000.0 / R.frame_cap_fps - 0.5)
            want_present = 0;
    }
#if RT_IP
    ipw_update();   /* (display.interpolation / the frame cap may have changed) */
#endif
#ifdef RG_HAVE_GPU
    if (ov_nowait() && R.host && !rg_host_present_thread_on(R.host) && rg_host_present_thread(R.host, 1) == 0)
        rg_host_present_callback(R.host, ov_presented_cb, NULL);   /* (interpolation off: the field presents) */
#endif
#if RT_IP
    if (W.on && !shot_now && !host_needs_sync(want_hash, 0))
        want_present = 0;   /* the worker presents (ipw_tick) */
#endif
    int presenting = want_present;
#if RT_IP
    uint64_t ipa_mark = 0;
    int ipa_marked = 0;
#endif
    int sync = host_needs_sync(want_hash, want_present);
    double th0 = R.field_times ? wall_ms() : 0.0;
    if (sync) {
        /* the presentation below reads the renderer and the GS: everything the
         * field queued must have run (docs/PERF-3D.md "GS worker thread") */
        gsq_drain();
        if (R.overlap) R.ov_synced++;
        if (R.host && rg_host_present_thread_on(R.host)) rg_host_present_wait(R.host);   /* (the shared textures stay in order) */
    } else {
        /* overlap: the worker may still draw this field while the next one
         * runs; it must have finished the previous one (bounded lag: the
         * native renderer's record ring, presentation latency) */
        gsq_wait_mark(R.ov_mark);
        R.ov_fields++;
    }
#ifdef RG_HAVE_GPU
#if RT_IP
    if (ipa_on() && !sync)
        ipa_flush();   /* (async interpolated presentation: an unfinished request is not waited for) */
    else
#endif
    if (ov_nowait() && !sync) {
        /* the frame the worker composed is presented once it is finished; the game thread does
         * not wait for an unfinished one (it goes on screen at the next phase start or field) */
        if (g_ovp.presented != g_ovp.queued && __atomic_load_n(&g_ovp.seq, __ATOMIC_ACQUIRE) == g_ovp.queued)
            ov_present_pending();
        else if (g_ovp.presented != g_ovp.queued)
            R.ov_nowait_skips++;
    } else
        ov_present_pending();
#endif
    /* the phase's cost for the catch-up decision includes the GS worker wait above */
    if (R.pace.cfg.mode == RG_PACE_HOST) rg_pace_phase_done(&R.pace, pace_now());
    double th1 = R.field_times ? wall_ms() : 0.0;
    if (R.field_times) R.field_sync_ms = th1 - th0;
    /* events: quit, hotkeys, gamepad hot-plug */
    if (!rg_host_pump(R.host))
        R.quit = 1;
    rg_host_fps_logic(R.host, rt_logic_ticks()); /* display.fps_counter's logic rate */
    double th2 = R.field_times ? wall_ms() : 0.0;
    if (R.field_times) R.field_pump_ms = th2 - th1;

    /* audio: everything snd_sync rendered up to the VBlank.  A pacer
     * re-anchor dropped wall time the device queue had been covering: let
     * the host rebuild its cushion (presentation only). */
    if (R.pacer.resyncs + R.pace.resyncs != R.resyncs_seen) {
        R.resyncs_seen = R.pacer.resyncs + R.pace.resyncs;
        rg_host_audio_resync(R.host);
    }
    if (R.alog)
        R.alog_q0 = rg_host_audio_queued(R.host);
    if (R.pace.cfg.mode == RG_PACE_HOST) /* phases owed now = audio a catch-up pushes at once */
        rg_host_audio_owed(R.host, (uint32_t)((double)(R.pace.acc / RG_PACE_FIELD_U) * 800.0 / (R.speed > 1.0 ? R.speed : 1.0)));
    uint32_t got = 0;
    audio_mix_update(); /* audio.*_volume -> the engine's presentation mix */
    audio_headroom_update(); /* audio.master_volume: before or after the clip */
    for (;;) {
        uint32_t n;
        const int16_t *play = R.audio; /* what the device gets: the presentation mix */
#ifdef RG_HAVE_NATIVE_AUDIO
        if (rg_iop_native()) {
            /* no HLE sound: the native engine's own frames (docs/NATIVE-IOP.md) */
            n = rg_audio_runtime_read(R.audio, AUDIO_CAP_FRAMES);
            if (!n)
                break;
            play = rg_audio_runtime_present(R.audio, n); /* per-source volumes (after the hash point) */
        } else {
#if RG_IOP_ORACLE
            n = snd_output_read(R.audio, AUDIO_CAP_FRAMES);
            if (!n)
                break;
            rg_audio_runtime_mix(R.audio, n); /* native: + the engine; compare: engine -> its WAV */
#else
            break;
#endif
        }
#else
        n = snd_output_read(R.audio, AUDIO_CAP_FRAMES);
        if (!n)
            break;
#endif
        for (uint32_t i = 0; i < n * 2; i++) {
            int32_t v = R.audio[i] < 0 ? -(int32_t)R.audio[i] : R.audio[i];
            if (v > R.st.audio_peak)
                R.st.audio_peak = v;
        }
        fold_part(1, &R.st.run_hash, R.audio, (size_t)n * 4);
        rg_host_audio_push(R.host, play, n);
        audio_pwav(play, n);
        if (R.wav)
            R.wav_frames += fwrite(R.audio, 4, n, R.wav);
        got += n;
    }
    R.st.audio_frames += got;
    double th3 = R.field_times ? wall_ms() : 0.0;
    if (R.field_times) R.field_audio_ms = th3 - th2;
    if (R.wav_fields) {
        uint64_t kv = rt_kfields();
        uint32_t gv = R.cfg.game_vblank ? R.cfg.game_vblank(R.cfg.game_vblank_user, kv) : (uint32_t)kv;
        fprintf(R.wav_fields, "%llu\t%llu\t%u\t%llu\t%llu\n", (unsigned long long)R.st.fields,
                (unsigned long long)kv, gv, (unsigned long long)R.wav_frames,
                (unsigned long long)rt_ktime());
    }
    if (R.wav && R.st.fields % 60 == 0) {
        wav_header(R.wav, R.wav_frames); /* keep the file valid if the process dies */
        fflush(R.wav);
        if (R.wav_fields)
            fflush(R.wav_fields);
    }
    R.st.audio_frames_last = got;
    R.st.audio_dropped = RG_IOP_PICK(0, snd_output_dropped());

    /* display: the PCRTC read-out of what the GS shows now.  The hash
     * always folds the display itself; the presented frame may have gone
     * through the graphics settings' post chain (presentation only). */
    test_set_tick();
    gfx_update();
    field_note();
#ifdef RG_HAVE_GPU
    g_post_on = gfx_frame(&g_post);
#if RT_IP
    /* interpolated presentation: this present from a pass (when there is a frame pair) */
    if (W.on) {
        ipw_send_disp();   /* (what the worker's next presents compose with) */
        /* a field that presents itself (a shot): as before, synchronously */
        if (want_present && ip_present(ip_tau())) want_present = 0;
    } else if (want_present && !sync && ipa_on()) {
        /* asynchronous: queued (pass + compose), presented when finished; a slot that comes
         * while the previous request is in flight is dropped */
        ipa_mark = gsq_mark();   /* (the next field waits for this field's input, not the pass) */
        ipa_marked = 1;
        if (!ipa_request(ip_tau(), 1)) presenting = 0;
        want_present = 0;
    } else if (want_present && nr_ip_on() && ip_present(ip_tau()))
        want_present = 0;
    if (nr_ip_on() && (want_present || want_hash || R.ndump || R.shot_field || R.rec)) {
        nr_ip_settle(); /* the exact frame again before this thread reads the device */
        if (sync) gsq_drain();
    }
#endif
    if (want_present && !sync && ov_nowait() &&
        (g_ovp.presented != g_ovp.queued || (rg_host_present_thread_on(R.host) && rg_host_present_pending(R.host)))) {
        /* (the previous frame is not on screen yet: no second one behind it -- the shared
         * textures' keyed mutex would make the worker wait for it; this phase's image is dropped) */
        want_present = 0;
        presenting = 0;
        R.ov_nowait_drops++;
    }
    if (want_present && !sync) {
        /* composed on the worker after this field's packets, presented by
         * the next field's host_half */
        ov_present_req q;
        memset(&q, 0, sizeof q);
        memcpy(q.preg, RT_DISP_WORDS(), sizeof q.preg);
        q.post = g_post;
        q.post_on = g_post_on;
        q.seq = ++g_ovp.queued;
        g_ovp.cf_ticks = R.pace.ticks;
        g_ovp.cf_logic = rt_logic_ticks();
#if defined(RG_NATIVE_GS) && RG_NATIVE_GS
        nr_q_call(ov_present_worker, NULL, &q, sizeof q);
#else
        gs_async_call(R.gs, ov_present_worker, NULL, &q, sizeof q);
#endif
        want_present = 0;
    }
#endif
    if (want_present) {
        uint32_t w = 0, h = 0;
        int same = 1;
        double tp = R.alog || R.field_times ? wall_ms() : 0.0;
        int rp = -1;
        present_start();
#ifdef RG_HAVE_GPU
        if (R.gpu && !R.no_shared) {
            /* zero-copy (docs/PERF-3D.md): the frame stays on the GPU in a
             * texture the window's renderer draws; no read-back, no wait */
            void *hd = NULL;
            if (gpu_present_shared(R.gpu, GS_READ_FRAME, g_post_on ? &g_post : NULL, &hd, &w, &h) == 0) {
                double tr0 = R.field_times ? wall_ms() : 0.0;
                if (R.field_times) R.field_read_ms = tr0 - tp;
                if (R.shot_field && R.st.fields == R.shot_field)
                    rg_host_request_window_shot(R.host, R.shot_path);
                if (rg_host_present_shared(R.host, hd, w, h) == 0) {
                    R.st.presents++;
                    R.last_present_ms = wall_ms();
                    present_mark(1);
                    if (R.field_times) R.field_present_ms = wall_ms() - tr0;
                    rp = 1;   /* presented */
                } else {
                    R.no_shared = 1;
                    if (!R.cfg.quiet)
                        fprintf(stderr, "rg_runtime: zero-copy presentation unavailable, reading frames back\n");
                }
            } else if (w && h) {   /* (no size: the display is off, see ov_present_pending) */
                R.no_shared = 1;
                if (!R.cfg.quiet) fprintf(stderr, "rg_runtime: zero-copy presentation failed, reading frames back\n");
            }
        }
#endif
        if (rp != 1) rp = read_present(&w, &h, &same);
        double tr = R.field_times ? wall_ms() : 0.0;
        if (R.field_times && rp != 1) R.field_read_ms = tr - tp;
        if (rp == 0) {
            if (R.shot_field && R.st.fields == R.shot_field)
                rg_host_request_window_shot(R.host, R.shot_path); /* the window as shown */
            if (rg_host_present(R.host, R.frame, w, h) == 0) {
                R.st.presents++;
                R.last_present_ms = wall_ms();
                present_mark(0);
            }
            if (R.field_times) R.field_present_ms = wall_ms() - tr;
            if (R.alog)
                R.alog_present_ms = wall_ms() - tp;
            if (want_hash && same) {
                uint32_t dim[2] = {w, h};
                fold_part(2, &R.st.run_hash, dim, sizeof dim);
                fold_part(2, &R.st.run_hash, R.frame, (size_t)w * h * 4);
                want_hash = 0;
            }
        }
    }
    if (want_hash) {
        uint32_t w = 0, h = 0;
        if (read_display(&w, &h) == 0) {
            uint32_t dim[2] = {w, h};
            fold_part(2, &R.st.run_hash, dim, sizeof dim);
            fold_part(2, &R.st.run_hash, R.frame, (size_t)w * h * 4);
        }
    }
    fold64(rt_ktrace_hash()); /* (emurt kern) rg-game: the loop's event record and logic time in ns */
    fold64(rt_ktime());
    if (g_hash_log)
        fprintf(g_hash_log, "%llu\t%016llx\t%016llx\t%016llx\t%016llx\t%016llx\t%llu\t%llu\n",
                (unsigned long long)R.st.fields, (unsigned long long)R.st.run_hash,
                (unsigned long long)g_hpart[0], (unsigned long long)g_hpart[1],
                (unsigned long long)g_hpart[2], (unsigned long long)rt_ktrace_hash(),
                (unsigned long long)rt_ktrace_count(), (unsigned long long)rt_ktime());
    if (presenting)
        rg_pace_presented(&R.pace, pace_now()); /* presented now or queued for the worker */
    if (presenting && R.field_stats && R.gs) {
        /* $RG_FIELD_STATS: does this present show a new game image or the previous one again?
         * The game hands the GS a frame (its DMA chain: GS worker payload) only in the fields
         * it draws; DISPFB stays put on this route, so payload since the last present it is */
        uint64_t aq[4] = {0};
        gsq_stats(aq);
        R.fs_presents++;
        if (aq[1] - R.fs_gsq_at_present > 16384) /* (a present's own compose call is ~1 KB) */
            R.fs_newimg++;
        R.fs_gsq_at_present = aq[1];
    }
    pace_log_row(0);
#if RT_IP
    if (!sync && ipa_marked) R.ov_mark = ipa_mark;
    else
#endif
    if (!sync) R.ov_mark = gsq_mark();
    if (R.field_times) R.field_post_ms = wall_ms() - th3;
    if (R.alog) {
        alog_field(got);
        R.alog_present_ms = 0.0;
    }
}

/* $RG_FIELD_STATS=file: one TSV row per field of counter deltas, to attribute a slow field
 * (a scene / battle transition) to the work done in it: host CPU (process, this thread, every
 * thread by start address), page faults and private bytes, file reads, sound banks, GS
 * worker traffic, GPU target / upload / read-back / flush work and native-renderer first-use
 * work.  Counters written on the GS worker are read racily (diagnostics only; nothing here
 * feeds back into the run).  tools/perf3d/stutter.py joins it with $RG_FIELD_TIMES. */
#define FST_N 32
static void fstats_field(void)
{
    static double prev[FST_N];
    static double thr_prev[RG_FSTATS_MAX_THREADS];
    static uint32_t thr_tid[RG_FSTATS_MAX_THREADS];
    static int have;
    double v[FST_N];
    memset(v, 0, sizeof v);
    double now = wall_ms();
    rg_fstats_sys sys;
    if (R.st.fields % 300 == 1)
        rg_fstats_sys_refresh(); /* threads started since (a system-wide snapshot: ms) */
    rg_fstats_sys_sample(&sys);
    double self_ms = wall_ms() - now; /* this sampling's own cost (in the field's wall) */
    v[0] = sys.proc_cpu_ms;
    v[1] = sys.main_cpu_ms;
    v[2] = (double)sys.page_faults;
    v[3] = (double)sys.private_kb;
    rg_fs_stats fs;
    rg_fs_get_stats(&fs);
    v[4] = (double)fs.reads;
    v[5] = (double)fs.bytes / 1024.0;
    v[6] = (double)fs.read_ns / 1e6;
#ifdef RG_HAVE_NATIVE_AUDIO
    {
        const ra_stats *ra = ra_get_stats();
        if (ra) {
            v[7] = ra->banks_loaded;
            v[8] = (double)ra->bank_bytes / 1024.0;
            v[9] = ra->seqs_loaded;
        }
    }
#endif
    if (R.gs) {
        uint64_t aq[4] = {0}, lz[8] = {0};
        gsq_stats(aq);
#if defined(RG_NATIVE_GS) && RG_NATIVE_GS
        (void)lz;
        v[10] = (double)aq[1] / 1024.0;
        v[11] = (double)R.gs->stats.xfer_bytes / 4000.0;   /* (transfer bytes / 4: pixels at 32 bits) */
        v[12] = 0.0;
        v[13] = (double)R.gs->stats.clut_loads;
#else
        gs_mem_lazy_stats(R.gs, lz);
        v[10] = (double)aq[1] / 1024.0;
        v[11] = (double)R.gs->stats.xfer_h2l_px / 1000.0;
        v[12] = (double)lz[4] / 1024.0;
        v[13] = (double)R.gs->stats.clut_loads;
#endif
    }
#ifdef RG_HAVE_GPU
    if (R.gpu) {
        const gpu_stats *g = gpu_get_stats(R.gpu);
        v[14] = (double)g->batches;
        v[15] = (double)g->rt_creates;
        v[16] = (double)g->rt_loads;
        v[17] = (double)g->rt_writebacks;
        v[18] = (double)g->upload_bytes / 1024.0;
        v[19] = (double)g->download_bytes / 1024.0;
        v[20] = (double)g->downloads;
        v[21] = (double)g->download_us / 1000.0;
        v[22] = (double)g->kick_us / 1000.0;
        v[23] = (double)g->tex_decodes;
        const gpu_nr_stats *n = gpu_nr_get_stats(R.gpu);
        if (n) {
            v[24] = (double)(n->draws + n->im_draws);
            v[25] = (double)n->tex_decodes;
            v[26] = (double)n->mesh_uploads;
            v[27] = (double)n->lazy_decodes;
        }
    }
#endif
    v[28] = (double)R.fs_presents;
    v[29] = (double)R.fs_newimg;
    v[30] = sys.gpu_ms;       /* (lane ftime) GPU engine running time of this process */
    v[31] = sys.gpu_all_ms;
    if (!have) {
        fprintf(R.field_stats, "# image_base=0x%08x\n", sys.image_base);
        fprintf(R.field_stats, "# field\twall_ms\tfstats_ms\tproc_cpu_ms\tmain_cpu_ms\tpage_faults\tprivate_kb\t"
                               "fs_reads\tfs_kb\tfs_ms\tsnd_banks\tsnd_kb\tsnd_seqs\t"
                               "gsq_kb\th2l_kpx\tlazy_mat_kb\tclut_loads\t"
                               "gpu_batches\trt_creates\trt_loads\trt_writebacks\tup_kb\tdown_kb\tdownloads\t"
                               "download_ms\tkick_ms\ttex_decodes\t"
                               "nr_draws\tnr_tex_decodes\tnr_mesh_uploads\tnr_lazy_decodes\tpresents\tnew_images\tgpu_ms\tgpu_all_ms\tthreads\n");
        have = 1;
        memcpy(prev, v, sizeof v);
        R.fstats_t0 = now;
    }
    fprintf(R.field_stats, "%llu\t%.3f\t%.3f", (unsigned long long)R.st.fields, now - R.fstats_t0, self_ms);
    for (int i = 0; i < FST_N; i++) {
        double d = v[i] - prev[i]; /* every column is a delta (private_kb included) */
        if (i <= 1 || i == 6 || i == 21 || i == 22 || i >= 30)
            fprintf(R.field_stats, "\t%.3f", d);
        else
            fprintf(R.field_stats, "\t%.0f", d);
    }
    /* threads: start address : tid : CPU ms this field (>= 0.5 ms; "m" = this thread) */
    fputc('\t', R.field_stats);
    int any = 0;
    for (int i = 0; i < sys.nthr; i++) {
        double d = thr_tid[i] == sys.tid[i] ? sys.thr_cpu_ms[i] - thr_prev[i] : 0.0;
        thr_tid[i] = sys.tid[i];
        thr_prev[i] = sys.thr_cpu_ms[i];
        if (d >= 0.5) {
            fprintf(R.field_stats, "%s%08x:%u:%.1f%s", any ? "," : "", sys.start[i], sys.tid[i], d,
                    sys.tid[i] == sys.main_tid ? "m" : "");
            any = 1;
        }
    }
    if (!any)
        fputc('-', R.field_stats);
    fputc('\n', R.field_stats);
    memcpy(prev, v, sizeof v);
    R.fstats_t0 = now;
    if (R.st.fields % 4096 == 0)
        fflush(R.field_stats);
}

/* before a field runs (the host thread, or the loop's field boundary in rg-game) */
static void rt_field_pre(void)
{
    if (R.field_times && R.field_t0 == 0.0)
        R.field_t0 = R.field_end_ms = wall_ms();
    if (R.field_times) R.field_out_ms = wall_ms() - R.field_end_ms;
    rec_field_start();
    for (int ci = 0; ci < R.ncensus; ci++)
        if (R.st.fields + 1 == R.census_r[ci][0]) {
            gsq_drain();
#if defined(RG_NATIVE_GS) && RG_NATIVE_GS
            /* (no GS model: no feature census) */
#else
            gs_features_begin();
#endif
#if !RG_NATIVE_ONLY
            vif_census_begin();
#endif
        }
    double tpace = R.field_times ? wall_ms() : 0.0;
    pace_before_field(); /* paced mode: until host time owes this phase */
    double ts0 = R.field_times ? wall_ms() : 0.0;
    if (R.field_times) R.field_pace_ms = ts0 - tpace;
    R.field_ts0 = ts0;
}

/* after it: rc = RT_RUN_YIELD (the field ended) or the game loop's end reason */
static int rt_field_post(int rc)
{
    if (R.field_times) R.field_step_ms = wall_ms() - R.field_ts0;
    if (rc != RT_RUN_YIELD) {
#if !RG_NATIVE_ONLY
        ps2k_finish(rc);
#endif
        R.finished = 1;
        R.last_rc = rc + 1;
        host_half();
        return R.last_rc;
    }
    R.st.fields++;
    {   /* $RG_PRESENT_DUMP=dir and $RG_PRESENT_DUMP_FIELDS=a-b: every present (not every field) of
         * fields a..b as raw RGBA (rg_host_present_dump; flicker that lives between game ticks) */
        static int pd_init;
        static char pd_dir[512];
        static uint64_t pd_a, pd_b;
        if (!pd_init) {
            const char *d = getenv("RG_PRESENT_DUMP"), *f = getenv("RG_PRESENT_DUMP_FIELDS");
            pd_init = 1;
            if (d && *d && f && *f) {
                char *x = NULL;
                snprintf(pd_dir, sizeof pd_dir, "%s", d);
                pd_a = strtoull(f, &x, 0);
                pd_b = (x && *x == '-') ? strtoull(x + 1, NULL, 0) : pd_a;
            }
        }
        if (pd_dir[0] && R.host)
            rg_host_present_dump(R.host, (R.st.fields >= pd_a && R.st.fields <= pd_b) ? pd_dir : "", R.st.fields);
    }
    host_half();
    if (R.ndump)
        dump_field();
#if RT_IP
    if ((R.ip_sim_hz > 0.0 || R.ip_sim_jit || R.ip_check) && nr_ip_on())
        ip_sim_field();
#endif
    for (int ci = 0; ci < R.ncensus; ci++)
        if (R.st.fields == R.census_r[ci][1]) {
            char cp[600];
            gsq_drain();
            snprintf(cp, sizeof cp, "%s/f%llu-%llu_gs.tsv", R.census_dir, (unsigned long long)R.census_r[ci][0],
                     (unsigned long long)R.census_r[ci][1]);
#if defined(RG_NATIVE_GS) && RG_NATIVE_GS
            (void)cp;
#else
            gs_features_dump(cp);
#endif
            snprintf(cp, sizeof cp, "%s/f%llu-%llu_vu.tsv", R.census_dir, (unsigned long long)R.census_r[ci][0],
                     (unsigned long long)R.census_r[ci][1]);
#if !RG_NATIVE_ONLY
            vif_census_dump(cp);
#endif
        }
    rec_field_end();
    if (R.field_stats)
        fstats_field();
    if (R.field_times) {
        double now = wall_ms();
        double gw = gsq_wait_ms();
        fprintf(R.field_times, "%llu\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\n",
                (unsigned long long)R.st.fields, now - R.field_t0, R.field_step_ms, R.field_read_ms,
                R.field_present_ms, gw - R.field_gswait0, R.field_pace_ms, R.field_sync_ms, R.field_pump_ms,
                R.field_audio_ms, R.field_post_ms, R.field_out_ms);
        R.field_gswait0 = gw;
        R.field_read_ms = R.field_present_ms = 0.0;
        R.field_t0 = R.field_end_ms = now;
        if (R.st.fields % 100 == 0)
            fflush(R.field_times);
    }
    return R.quit ? RG_RUN_QUIT : 0;
}

#if RG_NATIVE_ONLY
/* (emurt kern) rg-game: the loop runs the host's field work inline at each field boundary (rg_loop_host.h).  The
 * game stack is left to have the host save a state (the app's `between`), when the host stops the run, and when
 * it ends; a later rg_runtime_drive resumes it. */
static struct {
    const rg_runtime_app *app;
    uint64_t k, n;
    int rc;
    int between;   /* the app's between() is due on the host stack */
} D;

static int rt_loop_field_end(void *user)
{
    (void)user;
    R.st.vblank_end = rg_loop_field_ends();
    int rc = rt_field_post(RT_RUN_YIELD);
    if (rc) {
        D.rc = rc;
        return RG_LOOP_HOST_STOP;
    }
    D.k++;
    if (D.app && D.app->after && D.app->after(D.app->user, D.k))
        return RG_LOOP_HOST_STOP;
    int f = 0;
    if (D.app && D.app->between && (!D.app->between_due || D.app->between_due(D.app->user, D.k))) {
        D.between = 1;
        f |= RG_LOOP_HOST_SAVE;
    }
    if (D.n && D.k >= D.n)
        f |= RG_LOOP_HOST_STOP;
    return f;
}

static void rt_loop_field_begin(void *user)
{
    (void)user;
    if (D.app && D.app->before)
        D.app->before(D.app->user, D.k);
    rt_field_pre();
}

int rg_runtime_drive(const rg_runtime_app *app, uint64_t first, uint64_t fields)
{
    if (!R.inited)
        return RT_RUN_ERROR + 1;
    if (R.finished)
        return R.last_rc;
    if (fields && first >= fields)
        return 0;
    D.app = app;
    D.k = first;
    D.n = fields;
    D.rc = 0;
    D.between = 0;
    int left;
    if (rg_loop_running()) {
        left = rg_loop_continue();        /* a later call, or a state written back: the loop goes on */
    } else {
        if (app && app->before)
            app->before(app->user, first);
        rt_field_pre();
        R.started = 1;
        left = rg_loop_run(rg_ps2_main, NULL);
    }
    for (;;) {
        if (D.between) {
            D.between = 0;
            if (D.app && D.app->between)
                D.app->between(D.app->user, D.k);   /* on the host thread's own stack (save states) */
        }
        if (left != RG_LOOP_LEFT_SAVE)
            break;
        left = rg_loop_continue();
    }
    if (left >= RG_LOOP_LEFT_END)
        return rt_field_post(left - RG_LOOP_LEFT_END);
    return D.rc;
}

/* one field per call: each call resumes the game stack where the previous one left it */
int rg_runtime_run_field(void)
{
    if (!R.inited)
        return RT_RUN_ERROR + 1;
    if (R.finished)
        return R.last_rc;
    return rg_runtime_drive(NULL, R.st.fields, R.st.fields + 1);
}
#else
int rg_runtime_run_field(void)
{
    if (!R.inited)
        return PS2K_RUN_ERROR + 1;
    if (R.finished)
        return R.last_rc;
    if (!R.started) {
        int prio = R.cfg.main_priority;
        if (prio < 0 || prio > PS2K_PRIO_MAX)
            prio = 1;
        if (ps2k_start(rg_ps2_main, NULL, prio) != 0) {
            R.finished = 1;
            R.last_rc = PS2K_RUN_ERROR + 1;
            return R.last_rc;
        }
        R.started = 1;
    }
    rt_field_pre();
    int rc = ps2k_step(ps2k_vblank_count() + 1);
    rg_threads_field_end(); /* native threads: no host job in flight at a field boundary */
    return rt_field_post(rc);
}

/* the oracle twin: the app's loop around run_field */
int rg_runtime_drive(const rg_runtime_app *app, uint64_t first, uint64_t fields)
{
    int rc = 0;
    for (uint64_t k = first; !fields || k < fields; k++) {
        if (app && app->before)
            app->before(app->user, k);
        rc = rg_runtime_run_field();
        if (rc)
            break;
        if (app && app->after && app->after(app->user, k + 1))
            break;
        if (app && app->between && (!app->between_due || app->between_due(app->user, k + 1)))
            app->between(app->user, k + 1);
    }
    return rc;
}
#endif

int rg_runtime_run(uint64_t max_fields)
{
    int rc = 0;
    for (uint64_t k = 0; !max_fields || k < max_fields; k++) {
        rc = rg_runtime_run_field();
        if (rc)
            break;
    }
    return rc;
}

void rg_runtime_request_quit(void) { R.quit = 1; }

#if defined(RG_NATIVE_GS) && RG_NATIVE_GS
static void field_q(void *user, const void *data)
{
    (void)user;
    (void)data;
    nr_gs_fields++;
}
#endif
/* one tick per field into the GS stream (the native device's per-field texture-upload budget,
 * docs/TEXTURES.md) */
static void field_note(void)
{
#if defined(RG_NATIVE_GS) && RG_NATIVE_GS
    nr_q_call(field_q, NULL, NULL, 0);
#endif
}
#if defined(RG_NATIVE_GS) && RG_NATIVE_GS
static void movie_q(void *user, const void *data)
{
    (void)user;
    memcpy(&nr_gs_movie, data, sizeof nr_gs_movie);
}
#endif
void rg_runtime_movie_playing(int on)
{
#if defined(RG_NATIVE_GS) && RG_NATIVE_GS
    static int last;
    on = on != 0;
    if (on == last)
        return;
    last = on;
    nr_q_call(movie_q, NULL, &on, sizeof on);   /* (in GS-stream order; at once without the worker) */
#else
    (void)on;
#endif
}

/* ---------------------------------------------------------------- shutdown */
void rg_runtime_shutdown(void)
{
    if (!R.inited)
        return;
#if !RG_NATIVE_ONLY
    if (R.started && !R.finished && ps2k_running())
        ps2k_finish(PS2K_RUN_STOPPED);
#endif
#if RT_IP
    ipw_off();   /* (no worker present or present thread past this point) */
#endif
    pace_report();
    if (R.pace_log) {
        fclose(R.pace_log);
        R.pace_log = NULL;
    }
    if (R.present_log) {
        fclose(R.present_log);
        R.present_log = NULL;
    }
    if (R.pst_phase || R.pst_rt) {
        rg_host_present_stats_close();
        if (R.pst_phase) fclose(R.pst_phase);
        if (R.pst_rt) fclose(R.pst_rt);
        R.pst_phase = R.pst_rt = NULL;
    }
    rg_host_log_wait_all();   /* (lane rsoak: the measurement logs on disk) */
    /* IOP side: flush the cards, eject the disc, drop the hooks into us */
#if RG_IOP_ORACLE
    if (rg_iop_hle())
        iop_hle_set_post_install(NULL, NULL);
#endif
    rg_iop_report(R.cfg.quiet);
    mccard_set_meta_hook(NULL, NULL);
    rg_discord_stop();   /* closes the pipe: Discord clears the activity */
    if (mccard_inited())
        mccard_shutdown();
    rg_pad_set_input_source(NULL, NULL);
    rg_pad_set_rumble_hook(NULL, NULL);
#if RG_IOP_ORACLE
    cdvd_drive_set_wait_hook(NULL, NULL);
    sceCdHleUnmount();
    rg_fs_oracle_stop();
#endif
    if (rg_fs_mounted() && !R.cfg.quiet) {
        rg_fs_stats fs;
        rg_fs_get_stats(&fs);
        fprintf(stderr, "rg_fs: %llu reads (%llu async), %.1f MB, %.1f ms host I/O, %llu opens, "
            "%llu misses, %llu errors\n",
            (unsigned long long)fs.reads, (unsigned long long)fs.async_reads, fs.bytes / 1e6,
            fs.read_ns / 1e6, (unsigned long long)fs.opens, (unsigned long long)fs.open_misses,
            (unsigned long long)fs.errors);
    }
    rg_fs_unmount();
#if RG_NATIVE_ONLY
    rg_loop_shutdown();
#else
    ps2k_shutdown();
#endif
#if !RG_NATIVE_ONLY
    hwbus_init();
#endif
#if defined(RG_HAVE_NATIVE_RENDER) && defined(RG_NATIVE_GS) && RG_NATIVE_GS
    nr_display_bind(NULL, NULL);
#endif
#if !RG_NATIVE_ONLY
    sce_graphics_bind(NULL, NULL);
#endif
#if !RG_NATIVE_ONLY
    if (R.dmac)
        dmac_destroy(R.dmac);
#if RG_VU0_MICRO_BIND
    rg_vu0_micro_bind(NULL);
#endif
    vif_free(&R.vif0);
    vif_free(&R.vif1);
#endif
    if (R.rec) {
#if !(defined(RG_NATIVE_GS) && RG_NATIVE_GS)
        R.gs->rec = NULL;
#endif
        fclose(R.rec);
        R.rec = NULL;
    }
    if (R.gs && gsq_on()) {
        uint64_t as[4];
        gsq_stats(as);
        if (!R.cfg.quiet)
            fprintf(stderr, "rg_runtime: GS worker: %llu entries, %llu MB, %llu drains, %llu packets run synchronously\n",
                    (unsigned long long)as[0], (unsigned long long)(as[1] >> 20), (unsigned long long)as[2],
                    (unsigned long long)as[3]);
#if !(defined(RG_NATIVE_GS) && RG_NATIVE_GS)   /* (the GS model's upload counters) */
        uint64_t el[4];
        gs_xfer_elide_stats(R.gs, el);
        if (!R.cfg.quiet && el[0])
            fprintf(stderr, "rg_runtime: GS uploads: %llu host->local transfers, %llu hashed, %llu elided (%.1f MB, already in local memory)\n",
                    (unsigned long long)el[0], (unsigned long long)el[3], (unsigned long long)el[1], (double)el[2] / 1e6);
        if (!R.cfg.quiet) {
            uint64_t lz[8];
            gs_mem_lazy_stats(R.gs, lz);
            if (lz[0])
                fprintf(stderr, "rg_runtime: GS lazy transfers: %llu pending (%.1f MB), %llu written later (%.1f MB; %llu by the renderer "
                                "without hooks), %llu replaced unread, %llu refused by the renderer, %llu textures served to native draws\n",
                        (unsigned long long)lz[0], (double)lz[3] / 1e6, (unsigned long long)lz[1], (double)lz[4] / 1e6,
                        (unsigned long long)lz[7], (unsigned long long)lz[2], (unsigned long long)lz[5], (unsigned long long)lz[6]);
        }
#endif
        if (!R.cfg.quiet && R.overlap)
            fprintf(stderr, "rg_runtime: GS overlap: %llu fields overlapped, %llu drained at the field end, %.0f ms waited for the worker; "
                            "%llu presents at the phase start; not waited for %llu, dropped behind an unfinished one %llu\n",
                    (unsigned long long)R.ov_fields, (unsigned long long)R.ov_synced, gsq_wait_ms(),
                    (unsigned long long)R.ov_at_phase, (unsigned long long)R.ov_nowait_skips,
                    (unsigned long long)R.ov_nowait_drops);
        gsq_stop();
    }
    gpu_stop();
    if (R.field_times)
        fclose(R.field_times);
    if (R.field_stats)
        fclose(R.field_stats);
    if (g_hash_log) { fclose(g_hash_log); g_hash_log = NULL; }
    if (R.alog) {
        fclose(R.alog);
#if RG_IOP_ORACLE
        cdvd_set_io_clock(NULL);
#endif
    }

    if (R.gs)
#if defined(RG_NATIVE_GS) && RG_NATIVE_GS
        free(R.gs);
#else
        gs_destroy(R.gs);
#endif
    rg_crt0_shutdown();
    if (R.host)
        rg_host_destroy(R.host);
    rg_icon_window_release();
    if (R.have_script)
        rg_input_script_free(&R.script);
    wav_close();
    free(R.audio);
    free(R.frame);
    rg_runtime_stats st = R.st;
    memset(&R, 0, sizeof R); /* service hooks live outside R and survive */
    R.st = st; /* stats stay readable after shutdown */
}

int rg_runtime_screenshot(const char *path, uint64_t *hash, uint32_t *w, uint32_t *h)
{
    uint32_t ww = 0, hh = 0;
    if (R.gs)
        gsq_drain();
    if (!R.gs || !R.frame || read_display(&ww, &hh) != 0)
        return -1;
    if (hash) {
        *hash = 0xcbf29ce484222325ull;
        fold(hash, R.frame, (size_t)ww * hh * 4);
    }
    if (w) *w = ww;
    if (h) *h = hh;
    return path ? rg_png_write(path, R.frame, ww, hh) : 0;
}

const uint32_t *rg_runtime_read_display(uint32_t *w, uint32_t *h)
{
    uint32_t ww = 0, hh = 0;
    if (R.gs)
        gsq_drain();
    if (!R.gs || !R.frame || read_display(&ww, &hh) != 0)
        return NULL;
    if (w) *w = ww;
    if (h) *h = hh;
    return R.frame;
}

/* ---------------------------------------------------------------- access */
const rg_runtime_stats *rg_runtime_get_stats(void) { return &R.st; }
rg_host *rg_runtime_host(void) { return R.host; }
#if defined(RG_NATIVE_GS) && RG_NATIVE_GS
gs_state *rg_runtime_gs(void) { return NULL; }   /* (no GS model: nr_gs_state() is the state block) */
#else
gs_state *rg_runtime_gs(void) { return R.gs; }
#endif
dmac_state *rg_runtime_dmac(void) { return R.dmac; }
vu_state *rg_runtime_vu1(void) { return &R.vu1; }
struct gpu_renderer *rg_runtime_gpu(void) { return R.gpu; }
const rg_runtime_config *rg_runtime_get_config(void) { return &R.cfg; }

/* ---------------------------------------------------------------- save states
 * The runtime's part of a port save state (docs/TEST-FIXTURES.md; src/savestate
 * registers these as the "runtime" hook).  R itself is never written back raw:
 * most of it is this process's host side (host shell, renderer, files, input
 * script, config).  The blob holds the guest-visible part: the run's progress
 * and statistics (run_hash continues), VU0/VU1 and VIF0/VIF1 (inline in R).
 * The GS model lives in the state heap and comes back raw; its host side (the
 * worker thread, the renderer hooks, the recorder) is rebuilt here. */
#define RSS_MAGIC 0x34535352u /* "RSS4" (gsm stage C: the device store's writers instead of RSS3's 4 MB local-memory image;
                                * RSS3 and older states are refused) */

typedef struct rss_blob {
    uint32_t magic, bytes, vu_bytes, vif_bytes;
    int started, finished, last_rc, pad;
    rg_runtime_stats st;
    vu_state vu0, vu1;
    vif_state vif0, vif1;
} rss_blob;

static int rss_async_was_on;

int rg_runtime_ss_can_save(char *why, size_t cap)
{
    if (!R.inited || !R.gs) {
        snprintf(why, cap, "the runtime is not initialised");
        return -1;
    }
    if (!R.started || R.finished) {
        snprintf(why, cap, "%s", !R.started ? "no field has run yet" : "the game has stopped");
        return -1;
    }
    if (R.rec || R.ncensus) {
        snprintf(why, cap, "a GS recording / census is active");
        return -1;
    }
    return 0;
}

#if defined(RG_NATIVE_GS) && RG_NATIVE_GS
/* no GS model: the native state block and the device store's section (gpu_state_save: its writers, a u32 byte count
 * first) travel in the runtime's blob (runtime.c's allocations are host memory, not part of the state heap's raw
 * sections) */
#define RSS_GS_BYTES (sizeof(nr_gs) + 4u + R.gs_st_n)
#else
#define RSS_GS_BYTES 0
#endif
size_t rg_runtime_ss_size(void) { return sizeof(rss_blob) + RSS_GS_BYTES; }
static void rss_store_free(void)
{
#if defined(RG_NATIVE_GS) && RG_NATIVE_GS
    free(R.gs_st);
    R.gs_st = NULL;
    R.gs_st_n = 0;
#endif
}

/* before any section is written: everything queued has run, and the GS
 * model's local memory holds what the renderer drew */
void rg_runtime_ss_pre_save(void)
{
    if (R.gs)
        gsq_drain();
#if defined(RG_NATIVE_GS) && RG_NATIVE_GS
    rss_store_free();
    if (R.gpu && gpu_state_save(R.gpu, &R.gs_st, &R.gs_st_n) != 0) {   /* the device store's writers */
        fprintf(stderr, "savestate: the device store could not be read back: the state has an empty store\n");
        rss_store_free();
    }
#elif defined(RG_HAVE_GPU)
    if (R.gpu)
        gpu_sync(R.gpu);
#endif
}

int rg_runtime_ss_save(void *buf, size_t cap)
{
    if (cap < sizeof(rss_blob) + RSS_GS_BYTES)
        return -1;
    rss_blob *b = (rss_blob *)buf;
    memset(b, 0, sizeof *b);
    b->magic = RSS_MAGIC;
    b->bytes = (uint32_t)sizeof *b;
    b->vu_bytes = (uint32_t)sizeof(vu_state);
    b->vif_bytes = (uint32_t)sizeof(vif_state);
    b->started = R.started;
    b->finished = R.finished;
    b->last_rc = R.last_rc;
    b->st = R.st;
    b->vu0 = R.vu0;
    b->vu1 = R.vu1;
    b->vif0 = R.vif0;
    b->vif1 = R.vif1;
    b->vu0.blk = b->vu1.blk = NULL; /* host translation caches: not state */
#if defined(RG_NATIVE_GS) && RG_NATIVE_GS
    if (!R.gs)
        return -1;
    {
        uint8_t *o = (uint8_t *)buf + sizeof *b;
        const uint32_t sn = (uint32_t)R.gs_st_n;
        const int bytes = (int)(sizeof *b + RSS_GS_BYTES);
        memcpy(o, R.gs, sizeof(nr_gs));
        memcpy(o + sizeof(nr_gs), &sn, 4);
        if (sn)
            memcpy(o + sizeof(nr_gs) + 4, R.gs_st, sn);
        rss_store_free();
        return bytes;
    }
#else
    return (int)sizeof *b;
#endif
}

/* before the raw sections overwrite the GS model: stop this process's GS
 * worker and take the renderer off it */
void rg_runtime_ss_pre_load(void)
{
    rss_async_was_on = R.gs && gsq_on();
    if (rss_async_was_on)
        gsq_stop();
#if defined(RG_HAVE_GPU) && !(defined(RG_NATIVE_GS) && RG_NATIVE_GS)
    if (R.gpu)
        gpu_detach(R.gpu);
#endif
}

int rg_runtime_ss_load(const void *buf, size_t n)
{
    const rss_blob *b = (const rss_blob *)buf;
    size_t want = sizeof(rss_blob);
#if defined(RG_NATIVE_GS) && RG_NATIVE_GS
    uint32_t sn = 0;
    if (n >= sizeof(rss_blob) + sizeof(nr_gs) + 4u)
        memcpy(&sn, (const uint8_t *)buf + sizeof(rss_blob) + sizeof(nr_gs), 4);
    want += sizeof(nr_gs) + 4u + sn;
#endif
    if (n < 4 || b->magic != RSS_MAGIC || n != want || b->bytes != sizeof(rss_blob) ||
        b->vu_bytes != sizeof(vu_state) || b->vif_bytes != sizeof(vif_state)) {
        const uint32_t mg = n >= 4 ? b->magic : 0;
        fprintf(stderr, "savestate: the runtime section is from another build (%s; this build writes RSS4): refused\n",
                mg == 0x31535352u   ? "RSS1, before the GS state block lost its register file"
                : mg == 0x32535352u ? "RSS2, before the GS state block lost its display words"
                : mg == 0x33535352u ? "RSS3, with the 4 MB local-memory image the device store replaced (gsm stage C)"
                                    : "unknown layout");
        return -1;
    }
#if defined(RG_NATIVE_GS) && RG_NATIVE_GS
    if (R.gs) {
        memcpy(R.gs, (const uint8_t *)buf + sizeof *b, sizeof(nr_gs));
        rss_store_free();
        if (sn) {
            R.gs_st = (uint8_t *)malloc(sn);
            if (!R.gs_st) {
                fprintf(stderr, "savestate: no memory for the device store's section (%u bytes): refused\n", (unsigned)sn);
                return -1;
            }
            memcpy(R.gs_st, (const uint8_t *)buf + sizeof *b + sizeof(nr_gs) + 4, sn);
            R.gs_st_n = sn;
        }
    }
#endif
    /* this process's configuration of the VUs and VIFs stays */
    vu_state cfg0 = R.vu0, cfg1 = R.vu1;
    vif_state vcfg0 = R.vif0, vcfg1 = R.vif1;
    R.started = b->started;
    R.finished = b->finished;
    R.last_rc = b->last_rc;
    R.st = b->st;
    R.vu0 = b->vu0;
    R.vu1 = b->vu1;
    R.vif0 = b->vif0;
    R.vif1 = b->vif1;
    vu_state *v[2] = {&R.vu0, &R.vu1}, *c[2] = {&cfg0, &cfg1};
    for (int i = 0; i < 2; i++) {
        v[i]->int_branch_quirk = c[i]->int_branch_quirk;
        v[i]->break_on_dt = c[i]->break_on_dt;
        v[i]->blocks = c[i]->blocks;
        v[i]->blocks_check = c[i]->blocks_check;
        v[i]->stats_print = c[i]->stats_print;
        v[i]->blk = NULL;   /* a fresh translation cache (the old one was the saver's) */
        v[i]->vu1 = c[i]->vu1;
        v[i]->gif_sink = c[i]->gif_sink;
        v[i]->gif_user = c[i]->gif_user;
    }
    vif_state *w[2] = {&R.vif0, &R.vif1}, *d[2] = {&vcfg0, &vcfg1};
    for (int i = 0; i < 2; i++) {
        w[i]->vu = d[i]->vu;
        w[i]->vu_cycle_budget = d[i]->vu_cycle_budget;
        w[i]->stall_on_irq = d[i]->stall_on_irq;
        w[i]->gif_sink = d[i]->gif_sink;
        w[i]->gif_user = d[i]->gif_user;
        w[i]->mpg_hook = d[i]->mpg_hook;
        w[i]->mpg_user = d[i]->mpg_user;
        w[i]->irq_fn = d[i]->irq_fn;
        w[i]->irq_user = d[i]->irq_user;
        w[i]->ahead = NULL;
        w[i]->ahead_n = 0;
    }
    return 0;
}

/* after every hook's load: the GS model's host side for this process */
void rg_runtime_ss_post_load(void)
{
    if (!R.gs)
        return;
#if defined(RG_NATIVE_GS) && RG_NATIVE_GS
    if (R.gpu) {
        gpu_attach(R.gpu, R.gs);        /* the restored state block */
        if (gpu_state_load(R.gpu, R.gs_st, R.gs_st_n) != 0)   /* the saved store back on the GPU */
            fprintf(stderr, "savestate: the device store's section was refused: the store starts empty\n");
        rss_store_free();
    }
#else
    R.gs->async = NULL;                 /* the saver's worker (host heap) */
    memset(&R.gs->hooks, 0, sizeof R.gs->hooks);
    R.gs->sw_raster = 1;
    R.gs->rec = R.rec ? rec_cb : NULL;
    R.gs->rec_user = NULL;
#ifdef RG_HAVE_GPU
    if (R.gpu)
        gpu_attach(R.gpu, R.gs);        /* local memory is authoritative again */
#endif
#endif
    if (rss_async_was_on)
        gsq_start();
}
