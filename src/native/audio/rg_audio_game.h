/* SPDX-License-Identifier: CC0-1.0 */
/* Game-side entry points of the native audio engine (ra_game.c, docs/NATIVE-AUDIO.md
 * "Game side").  The game's overrides see the same declarations through
 * include/port/native_audio.h (plain C types only). */
#ifndef RG_NATIVE_AUDIO_GAME_H
#define RG_NATIVE_AUDIO_GAME_H

#ifdef __cplusplus
extern "C" {
#endif

#define RG_AUDIO_HLE     0
#define RG_AUDIO_NATIVE  1
#define RG_AUDIO_COMPARE 2

/* (emufinal av, R18) the engine is the only sound path: rg_audio_mode() is always
 * RG_AUDIO_NATIVE and rg_audio_hle_needed() 0; both stay for callers outside the audio
 * lane (runtime.c, SysTickThread*) until those drop them. */
int rg_audio_mode(void);
int rg_audio_hle_needed(void);
void rg_audio_game_init(void);
int rg_audio_game_cmd(int cmd, const int *args);
int rg_audio_game_bank(const void *hd, unsigned hd_size, const void *bd, unsigned bd_size);
int rg_audio_game_seq(const void *sq, unsigned size);
int rg_audio_game_pcm(int fno, const int *args);
int rg_audio_game_pcm_mix(int port, const void *block, int vol_l, int vol_r);
/* (emufinal av, R18) the mixer commands as direct calls (include/port/native_audio.h) */
int rg_audio_pcm_open(int bus, int block_bytes, int nblocks);
int rg_audio_pcm_free_blocks(int port);
void rg_audio_pcm_start(void);
void rg_audio_pcm_stop(void);
void rg_audio_pcm_shutdown(void);
void rg_audio_pcm_volume(unsigned lr);
/* the stream file a PCM port plays (presentation only: which source volume applies) */
void rg_audio_game_pcm_source(int port, const char *path);
unsigned rg_audio_game_stream_alloc(unsigned size);
void rg_audio_game_stream_free(unsigned addr);
int rg_audio_game_stream_write(unsigned addr, const void *src, int n);

/* runtime glue (ra_host.c).  (emufinal av, R18) the engine's clock is the game loop's logic
 * time (rg_loop_time_ns) in 48 kHz frames, passed as native_clock (emufinal kern p05); the two HLE
 * clock arguments are no longer used (kept so the runtime's call compiles until it drops them). */
void rg_audio_runtime_init(unsigned long long (*native_clock)(void *),
                           unsigned long long (*hle_clock)(void *),
                           unsigned long long (*hle_origin)(void *), void *user);
void rg_audio_runtime_sync(void);
/* after the runtime read n HLE frames into lr (the oracle twin's IOP HLE path): adds the
 * engine's frames (aligned to the end) */
void rg_audio_runtime_mix(short *lr, unsigned n);
/* RG_IOP=native (docs/NATIVE-IOP.md): no HLE sound renders, so the runtime reads the
 * engine's own frames (everything rendered up to the last sync, at most max).  0 unless
 * native mode and the game started its sound driver. */
unsigned rg_audio_runtime_read(short *lr, unsigned max);
/* the frames to PLAY for the n frames the last rg_audio_runtime_read returned in lr: the
 * presentation mix with the per-source volumes (lr itself when there is none).  The run
 * hash and RG_AUDIO_WAV keep using lr (docs/NATIVE-AUDIO.md "Source volumes"). */
const short *rg_audio_runtime_present(const short *lr, unsigned n);
/* audio.music_volume / effects_volume / voice_volume / movie_volume, percent */
void rg_audio_runtime_volumes(int music, int effects, int voice, int movie);
/* audio.master_volume (0..1) applied inside the presentation mix before its s16 clip; 1 = the
 * host stream gain carries it (docs/NATIVE-AUDIO.md "Master volume headroom") */
void rg_audio_runtime_headroom(float gain);
void rg_audio_runtime_shutdown(void);

#ifdef __cplusplus
}
#endif
#endif
