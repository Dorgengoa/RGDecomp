/* SPDX-License-Identifier: CC0-1.0 */
/* TEST REFERENCE ONLY (tests/padmc gamepad_equiv; lane emurt dev): the game pad service as the emufinal
 * build had it (link-state machine, find / ident / apply ticks, native device timing switch), names
 * prefixed rgref_ / RGREF_.  Frozen by out/emurt/dev/gen_ref.py; never linked into a game exe. */
/* Game pad service (lane L5dev, PLAN.md D9 "Pad/MC servers -> native input-action layer";
 * docs/NATIVE-IOP.md "Device services direct").  The game's own pad code (PadSysInit,
 * PadPortOpen, PadUpdateConnection, PadReadData, PadIsAnalogMode, PadUpdateVibration,
 * PadWaitReady: overrides under RG_NATIVE_DEVSVC) calls these functions by name; there is
 * no libpad, no padman protocol, no DMA buffer and no 32-byte DS2 frame on this path.
 *
 * A port holds one controller.  Its input comes from the input-action layer through the
 * shared input source (rg_pad_io.h), sampled once per logic tick by rgref_gamepad_tick (the
 * runtime's tick; every read is the latest sample).  What the game sees is the controller
 * the game was written for: digital at power-up, analog / pressure modes on request, two
 * motors.  Timing kept from the controller the run hashes were recorded on (so routes,
 * replays and save states stay identical): a controller is usable `find + ident` ticks
 * after open or reconnect, and a mode / motor-map request is pending for `apply` ticks.
 * The link codes are numbered as the game stores them (0 none, 1 searching, 2 identifying,
 * 5 applying a request, 6 ready, 99 port closed).
 *
 * Equivalence with the previous native pad service (rg_npad.c, padman semantics) on every
 * answer the game can reach: tests/padmc gamepad_equiv (random call sequences, same input). */
#ifndef RGREF_GAMEPAD_H
#define RGREF_GAMEPAD_H
#include <stdint.h>

#include "rg_pad_io.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    RGREF_GP_NONE = 0,     /* no controller */
    RGREF_GP_SEARCH = 1,   /* controller found, not yet identified */
    RGREF_GP_IDENT = 2,    /* identifying */
    RGREF_GP_APPLY = 5,    /* ready, a request is being applied */
    RGREF_GP_READY = 6,
    RGREF_GP_CLOSED = 99
};
enum { RGREF_GP_REQ_DONE = 0, RGREF_GP_REQ_FAILED = 1, RGREF_GP_REQ_PENDING = 2 };
enum { RGREF_GP_KIND_DIGITAL = 4, RGREF_GP_KIND_ANALOG = 7 };
enum { RGREF_GP_LOCK_KEEP = 0, RGREF_GP_UNLOCK = 2, RGREF_GP_LOCK = 3 };

typedef struct rgref_gamepad_config {
    int find_ticks;       /* ticks before a new controller is identified (default 2) */
    int ident_ticks;      /* ticks identifying (default 2) */
    int apply_ticks;      /* ticks a mode / motor-map request is pending (default 3) */
    int start_analog;     /* 0 (default): powers up digital */
    int keep_analog_lock; /* 1: once locked analog, stays analog across unplug / digital requests */
    int default_connected[RG_PAD_PORTS]; /* latched report before any push: {1, 0} */
} rgref_gamepad_config;

/* What a read returns (the game's pad record fields). */
typedef struct rgref_gamepad_input {
    int kind;          /* RGREF_GP_KIND_*; 0 = nothing read */
    int analog;        /* sticks valid (analog or pressure mode) */
    int pressure_mode; /* pressure[] valid */
    uint16_t buttons;  /* RG_PAD_* active-high */
    uint8_t lx, ly, rx, ry;
    uint8_t pressure[RG_PAD_P_COUNT];
} rgref_gamepad_input;

void rgref_gamepad_default_config(rgref_gamepad_config *c);
void rgref_gamepad_reset(const rgref_gamepad_config *c); /* ports closed; NULL = defaults */
/* The logic tick source (the runtime: the field counter).  Every call below first brings
 * the service up to the current tick, as the runtime's tick does. */
void rgref_gamepad_set_clock(uint64_t (*now)(void));
void rgref_gamepad_tick(uint64_t tick);
/* (L5t) native device timing (RG_NATIVE_DEVTIME, set by the runtime): no find / ident / apply ticks.  A
 * controller is identified on the first tick after open or reconnect (its first sample), a
 * mode / motor-map / pressure request is applied when it is made (request state DONE at once).
 * Host setting, not game state; off = the timing above (A/B). */
void rgref_gamepad_set_native_timing(int on);
int rgref_gamepad_native_timing(void);

int rgref_gamepad_init(void);                 /* 1 */
int rgref_gamepad_shutdown(void);             /* 1; ports closed, motors off */
int rgref_gamepad_open(int port);             /* 1 opened; 0 bad port / already open / not initialised */
int rgref_gamepad_close(int port);            /* 1; 0 not open */
int rgref_gamepad_is_open(int port);
int rgref_gamepad_link(int port);             /* RGREF_GP_* link code */
int rgref_gamepad_request_state(int port);    /* RGREF_GP_REQ_* (0 when closed) */
/* Controller description, 0 while the port is not identified or a request is pending. */
int rgref_gamepad_kind(int port);             /* RGREF_GP_KIND_* */
int rgref_gamepad_kind_listed(int port);      /* the current mode's entry in the mode list */
int rgref_gamepad_mode_count(int port);       /* 2 */
int rgref_gamepad_motor_count(int port);      /* 2 (0 while not identified) */
/* Requests: 1 accepted (pending for apply_ticks), 0 refused (not ready, or one pending). */
int rgref_gamepad_request_mode(int port, int analog, int lock);
int rgref_gamepad_request_motor_map(int port, const uint8_t map[6]);
int rgref_gamepad_request_pressure(int port, int on);
int rgref_gamepad_set_motors(int port, const uint8_t level[6]); /* 1 applied (ready only) */
/* The latest sample; returns in->kind (0: not ready, nothing read). */
int rgref_gamepad_read(int port, rgref_gamepad_input *in);

/* Trace hook (src/trace/timing.c): every read of an open port, as the 32-byte controller
 * frame the timing record has always logged (built only while a hook is set). */
typedef void (*rgref_gamepad_read_hook)(void *user, int port, int slot, const uint8_t *frame, int len);
void rgref_gamepad_set_read_hook(rgref_gamepad_read_hook fn, void *user);

/* introspection (tests, tools) */
uint32_t rgref_gamepad_rumble_calls(void);

#ifdef __cplusplus
}
#endif
#endif
