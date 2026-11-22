/* SPDX-License-Identifier: CC0-1.0 */
/* The game pad record (lane emurt dev; PLAN.md D9; docs/PADMC.md "Game pad"): what the game's own
 * pad code (overrides/src/main/pad: PadSysInit, PadPortOpen, PadUpdateConnection, PadReadData,
 * PadIsAnalogMode, PadUpdateVibration, PadWaitReady) reads and changes.  One typed record per
 * port; requests complete inside the call; the input is latched once per field by the game
 * loop (src/native/input/rg_gamepad.h rg_gamepad_latch).  Plain C types only, so it can be
 * included next to the game's types.h.  Implementation: src/native/input/rg_gamepad.c. */
#ifndef RG_PORT_RG_PAD_H
#define RG_PORT_RG_PAD_H

#ifdef __cplusplus
extern "C" {
#endif

#define RG_GAMEPAD_PORTS 2

/* The controller the game was written for (DualShock 2), as device data. */
typedef struct rg_gamepad_device {
    unsigned char modes;        /* 2: digital, analog */
    unsigned char mode_kind[2]; /* the controller kind the game reads in each mode: 4 digital, 7 analog */
    unsigned char motors;       /* 2: motor 0 small (on / off), motor 1 large (0..255) */
    unsigned char motor_slots;  /* 6: the game's motor-map / level slots */
} rg_gamepad_device;
extern const rg_gamepad_device rg_gamepad_ds2;
enum { RG_GP_KIND_DIGITAL = 4, RG_GP_KIND_ANALOG = 7 };
/* rg_gamepad_request_mode lock argument (the game's values) */
enum { RG_GP_ANALOG_KEEP = 0, RG_GP_ANALOG_UNLOCK = 2, RG_GP_ANALOG_LOCK = 3 };

/* One port. */
typedef struct rg_gamepad {
    unsigned char open;           /* the game opened the port */
    unsigned char fresh;          /* opened since the last field latch: nothing reported yet */
    unsigned char connected;      /* a controller answered at the port's last latch (kept while the
                                   * port is closed and through a re-open until the next latch) */
    unsigned char analog_on;      /* analog mode: sticks reported */
    unsigned char analog_locked;  /* the analog button is locked by the game */
    unsigned char pressure_on;    /* pressure-sensitive buttons reported */
    unsigned char motor_map[6];   /* slot -> motor (0 small, 1 large, 0xFF none) */
    unsigned char motor_level[6]; /* the level the game set per slot */
    unsigned char motors[2];      /* the motor output last sent to the host: small 0 / 1, large 0..255 */
} rg_gamepad;

/* The record of `port`; NULL for a port the game does not have (e.g. -1).  Read-only. */
const rg_gamepad *rg_gamepad_port(int port);
/* open, reported and connected: the controller can be read and given requests */
static inline int rg_gamepad_ready(const rg_gamepad *p) { return p && p->open && !p->fresh && p->connected; }
/* the controller kind the game reads (RG_GP_KIND_*), 0 while not ready */
static inline int rg_gamepad_kind_of(const rg_gamepad *p)
{
    return rg_gamepad_ready(p) ? rg_gamepad_ds2.mode_kind[p->analog_on ? 1 : 0] : 0;
}

/* The game's calls; each completes inside the call. */
int rg_gamepad_init(void);     /* 1; every port closed */
int rg_gamepad_open(int port); /* 1 opened (fresh until the next latch); 0 bad port / already open / not initialised */
/* 1 applied, 0 refused (port not ready, bad argument) */
int rg_gamepad_request_mode(int port, int analog, int lock);
int rg_gamepad_request_motor_map(int port, const unsigned char *map6);
int rg_gamepad_request_pressure(int port, int on);
int rg_gamepad_set_motors(int port, const unsigned char *level6);

/* What a read returns (the game's pad record fields). */
typedef struct rg_gamepad_input {
    int kind;                /* RG_GP_KIND_*; 0 = nothing read */
    int analog;              /* sticks valid (analog or pressure mode) */
    int pressure_mode;       /* pressure[] valid */
    unsigned short buttons;  /* active-high, the game's button bit layout */
    unsigned char lx, ly, rx, ry;
    unsigned char pressure[12];
} rg_gamepad_input;
/* The field's latched sample; returns in->kind (0: not ready, nothing read). */
int rg_gamepad_read(int port, rg_gamepad_input *in);

#ifdef __cplusplus
}
#endif
#endif
