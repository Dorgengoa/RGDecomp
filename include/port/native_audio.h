/* SPDX-License-Identifier: CC0-1.0 */
/* Game-side view of the native audio engine (src/native/audio/rg_audio_game.h,
 * docs/NATIVE-AUDIO.md), for the overrides of the game's sound driver layer.  Plain C
 * types only, so it can be included next to the game's types.h. */
#ifndef RG_PORT_NATIVE_AUDIO_H
#define RG_PORT_NATIVE_AUDIO_H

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
/* (emufinal av, R18) the PCM mixer's commands as direct engine calls: what the game's pcm_mixer
 * RPC wrapper SoundRpcCall_1bc5e0 carried (function number + argument words, logged as 'P' rows) */
int rg_audio_pcm_open(int bus, int block_bytes, int nblocks);   /* 0x8000 */
int rg_audio_pcm_free_blocks(int port);                         /* 0x80A0 */
void rg_audio_pcm_start(void);                                  /* 0x8100 */
void rg_audio_pcm_stop(void);                                   /* 0x8400 */
void rg_audio_pcm_shutdown(void);                               /* 0x0010 */
void rg_audio_pcm_volume(unsigned lr);                          /* 0x0200: (L << 16) | R */
/* the stream file a PCM port plays (presentation only: which source volume applies,
 * docs/NATIVE-AUDIO.md "Source volumes") */
void rg_audio_game_pcm_source(int port, const char *path);
unsigned rg_audio_game_stream_alloc(unsigned size);
void rg_audio_game_stream_free(unsigned addr);
int rg_audio_game_stream_write(unsigned addr, const void *src, int n);


#ifdef __cplusplus
}
#endif
#endif
