/* SPDX-License-Identifier: CC0-1.0 */
/* Host side of the native audio engine (library rg_native_audio_host, classified HOST
 * for save states: nothing here is game state).  Environment switches, the command
 * log and the runtime glue that drains the engine each field (docs/NATIVE-AUDIO.md "Runtime").
 *
 *   RG_AUDIO_BREAK=pitch|volume|reverb   deliberately wrong engine (compare control)
 *   RG_AUDIO_CMDLOG=<path>        one line per driver command (audio_census.py dynamic)
 *
 * (emufinal av, R18, 2026-11-18) RG_AUDIO=hle|compare, RG_AUDIO_PCM / RG_AUDIO_MOVIE=hle and the
 * compare WAV are gone (no HLE sound path in the game any more); the engine's clock is the one the
 * runtime passes (emufinal kern p05: the loop's logic time, rg_loop_time_ns). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ra_internal.h"
#include "rg_audio_game.h"

static int env_is(const char *name, const char *v)
{
    const char *e = getenv(name);
    return e && !strcmp(e, v);
}

int ra_host_env_break(void)
{
    if (env_is("RG_AUDIO_BREAK", "pitch")) return 1;
    if (env_is("RG_AUDIO_BREAK", "volume")) return 2;
    if (env_is("RG_AUDIO_BREAK", "reverb")) return 3;
    return 0;
}

/* ---- command log ------------------------------------------------------------------------ */
static FILE *g_log;
static int g_log_state; /* 0 unknown, 1 on, -1 off */

void ra_host_cmdlog(uint64_t frame, char kind, int id, const int *w, int n, int result)
{
    if (g_log_state == 0) {
        const char *p = getenv("RG_AUDIO_CMDLOG");
        g_log = p && *p ? fopen(p, "w") : NULL;
        g_log_state = g_log ? 1 : -1;
        if (g_log)
            fprintf(g_log, "# rg_audio cmdlog: frame\tkind (T thread cmd, P pcm, B bank/seq load, "
                           "V sounding voice once a second)\tid\twords\tresult\n");
    }
    if (g_log_state < 0 || kind == '#')
        return;
    fprintf(g_log, "%llu\t%c\t%X", (unsigned long long)frame, kind, (unsigned)id);
    for (int i = 0; i < n; i++)
        fprintf(g_log, "\t%X", (unsigned)w[i]);
    fprintf(g_log, "\t%d\n", result);
}

int ra_host_cmdlog_on(void)
{
    if (g_log_state == 0)
        ra_host_cmdlog(0, '#', 0, NULL, 0, 0);
    return g_log_state > 0;
}

static void at_exit(void)
{
    if (g_log)
        fflush(g_log);
    if (ra_initialized() && !getenv("RG_QUIET")) {
        const ra_stats *st = ra_get_stats();
        fprintf(stderr,
                "rg_audio: %llu frames, %u key ons, %u key offs, %u steals, %u unresolved notes, "
                "%u banks (%u bytes), %u sequences, %u seq notes, %u pcm blocks (%u underruns), %u clipped\n",
                (unsigned long long)st->frames, st->key_ons, st->key_offs, st->voice_steals,
                st->no_layer, st->banks_loaded, st->bank_bytes, st->seqs_loaded, st->seq_notes, st->pcm_blocks,
                st->pcm_underruns, st->clips);
        if (g_rp.frames_on) /* the per-source volumes' second mix (ra_present.c) */
            fprintf(stderr, "rg_audio: presentation mix %llu frames (music %.2f effects %.2f voice %.2f movie %.2f)\n",
                    (unsigned long long)g_rp.frames_on, ra_present_get_gain(RA_SRC_MUSIC),
                    ra_present_get_gain(RA_SRC_EFFECTS), ra_present_get_gain(RA_SRC_VOICE),
                    ra_present_get_gain(RA_SRC_MOVIE));
        fprintf(stderr, "rg_audio: presentation clipped %llu samples\n", (unsigned long long)ra_present_clips());
    }
}

/* ---- runtime glue -------------------------------------------------------------------------- */
static int g_exit_registered;

/* the engine clock in 48 kHz frames, from the runtime: since emufinal kern's p05 the loop's logic time
 * (rg_loop_time_ns: floor(ns * 48000 / 1e9), bit-equal with the former bus cycles / 3072) */
static unsigned long long (*g_clock)(void *);
static void *g_user;

void rg_audio_runtime_init(unsigned long long (*native_clock)(void *), unsigned long long (*hle_clock)(void *),
                           unsigned long long (*hle_origin)(void *), void *user)
{
    (void)hle_clock;  /* (emufinal av) no HLE sound to align with any more */
    (void)hle_origin;
    g_clock = native_clock;
    g_user = user;
    if (!g_exit_registered) {
        atexit(at_exit);
        g_exit_registered = 1;
    }
}

/* called by rg_audio_game_init */
void ra_host_runtime_attach(void)
{
    if (!g_clock)
        return;
    ra_set_clock((uint64_t(*)(void *))g_clock, g_user);
    g_ra->frame = g_clock(g_user);
    ra_set_tick_origin(g_ra->frame);
}

void rg_audio_runtime_sync(void)
{
    if (ra_initialized())
        ra_sync();
}

/* the presentation frames of the last rg_audio_runtime_read (docs/NATIVE-AUDIO.md
 * "Source volumes"): what the host plays; the runtime hashes the model frames */
#define PRESENT_CAP 4096u
static int16_t g_present[2 * PRESENT_CAP];
static unsigned g_present_n;

unsigned rg_audio_runtime_read(short *lr, unsigned max)
{
    g_present_n = 0;
    if (!ra_initialized() || !max)
        return 0;
    if (max > PRESENT_CAP)
        max = PRESENT_CAP;
    unsigned n = ra_output_read2(lr, g_present, max);
    g_present_n = n;
    return n;
}

const short *rg_audio_runtime_present(const short *lr, unsigned n)
{
    return n && n == g_present_n ? g_present : lr;
}

void rg_audio_runtime_volumes(int music, int effects, int voice, int movie)
{
    const int pct[RA_SRC_COUNT] = {music, effects, voice, movie};
    for (int i = 0; i < RA_SRC_COUNT; i++)
        ra_present_set_gain(i, (float)(pct[i] < 0 ? 0 : pct[i] > 100 ? 100 : pct[i]) / 100.0f);
}

void rg_audio_runtime_headroom(float gain) { ra_present_set_headroom(gain); }

void rg_audio_runtime_mix(short *lr, unsigned n)
{
    if (!n || !ra_initialized())
        return;
    static int16_t buf[2 * 4096];
    uint32_t want = n > 4096 ? 4096 : n;
    uint32_t got = ra_output_read(buf, want);
    uint32_t off = n - got; /* the engine started inside this block: its frames are the last ones */
    for (uint32_t i = 0; i < got * 2; i++) {
        int32_t v = (int32_t)lr[off * 2 + i] + buf[i];
        lr[off * 2 + i] = (short)(v < -32768 ? -32768 : v > 32767 ? 32767 : v);
    }
}

void rg_audio_runtime_shutdown(void) { at_exit(); }
