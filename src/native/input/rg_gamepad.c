/* SPDX-License-Identifier: CC0-1.0 */
/* Game pad.  See include/port/rg_pad.h (the record and the game's calls) and rg_gamepad.h (host
 * side).  One record per port plus the field's input sample; the field latch updates both, the
 * game's calls read the record and apply requests to it at once.  No protocol, no timing.  The
 * answers equal the previous service's (emufinal rg_gamepad.c at native device timing) on every
 * call the game makes: tests/padmc gamepad_equiv. */
#include "rg_gamepad.h"

#include <string.h>

const rg_gamepad_device rg_gamepad_ds2 = {2, {RG_GP_KIND_DIGITAL, RG_GP_KIND_ANALOG}, 2, 6};

static struct {
    rg_gamepad_config cfg;
    int cfg_set;
    int inited;                 /* rg_gamepad_init ran */
    rg_gamepad p[RG_PAD_PORTS];
    rg_pad_report in[RG_PAD_PORTS]; /* the field's sample per port */
    uint64_t last_field;
    int latched;
    uint32_t rumble_calls;
} G;

/* host side (never game state: src/savestate/ss_map.c policy row; external so the compiler
 * keeps it one symbol) */
struct rg_gamepad_host {
    rg_gamepad_read_hook hook;
    void *hook_user;
};
struct rg_gamepad_host rg_gamepad_host_v;
#define g_gp_host rg_gamepad_host_v

void rg_gamepad_default_config(rg_gamepad_config *c)
{
    memset(c, 0, sizeof *c);
    c->default_connected[0] = 1;
}

void rg_gamepad_reset(const rg_gamepad_config *c)
{
    memset(&G, 0, sizeof G);
    if (c)
        G.cfg = *c;
    else
        rg_gamepad_default_config(&G.cfg);
    rg_pad_io_reset_latched(G.cfg.default_connected);
    G.cfg_set = 1;
}

static void ensure_cfg(void)
{
    if (!G.cfg_set)
        rg_gamepad_reset(NULL);
}

void rg_gamepad_set_read_hook(rg_gamepad_read_hook fn, void *user)
{
    g_gp_host.hook = fn;
    g_gp_host.hook_user = user;
}

static rg_gamepad *port_of(int i) { return i >= 0 && i < RG_PAD_PORTS ? &G.p[i] : NULL; }
const rg_gamepad *rg_gamepad_port(int i) { return port_of(i); }

/* ---- the controller ------------------------------------------------------------ */
static void send_motors(int i, uint8_t small, uint8_t large)
{
    rg_gamepad *p = &G.p[i];
    if (p->motors[0] == small && p->motors[1] == large)
        return;
    p->motors[0] = small;
    p->motors[1] = large;
    G.rumble_calls++;
    rg_pad_io_rumble(i, small, large);
}

/* the motor output of the game's map and levels (a ready controller) */
static void drive_motors(int i)
{
    const rg_gamepad *p = &G.p[i];
    uint8_t small = 0, large = 0;
    for (int k = 0; k < 6; k++) {
        if (p->motor_map[k] == 0)
            small = p->motor_level[k] ? 1 : 0;
        else if (p->motor_map[k] == 1)
            large = p->motor_level[k];
    }
    send_motors(i, small, large);
}

static int lock_kept(const rg_gamepad *p) { return G.cfg.keep_analog_lock && p->analog_on && p->analog_locked; }

/* the controller's power-up state (open, unplug) */
static void power_up(rg_gamepad *p)
{
    if (!lock_kept(p)) {
        p->analog_on = G.cfg.start_analog ? 1 : 0;
        p->analog_locked = 0;
    }
    p->pressure_on = 0;
    memset(p->motor_map, 0xFF, sizeof p->motor_map);
    memset(p->motor_level, 0, sizeof p->motor_level);
}

void rg_gamepad_latch(uint64_t field)
{
    ensure_cfg();
    if (G.latched && field <= G.last_field)
        return;
    G.latched = 1;
    G.last_field = field;
    for (int i = 0; i < RG_PAD_PORTS; i++) {
        rg_gamepad *p = &G.p[i];
        if (!p->open)
            continue;
        rg_pad_report r;
        rg_pad_io_report(i, field, &r); /* the host input source's sample for this field */
        if (p->fresh) {
            p->fresh = 0;
            p->connected = r.connected ? 1 : 0;
        } else if (p->connected && !r.connected) {
            p->connected = 0;
            power_up(p);
            send_motors(i, 0, 0);
        } else if (!p->connected && r.connected) {
            p->connected = 1;
        }
        G.in[i] = r;
    }
}

/* ---- the game's calls ------------------------------------------------------------ */
int rg_gamepad_init(void)
{
    ensure_cfg();
    for (int i = 0; i < RG_PAD_PORTS; i++)
        G.p[i].open = 0;
    G.inited = 1;
    return 1;
}

int rg_gamepad_open(int i)
{
    ensure_cfg();
    rg_gamepad *p = port_of(i);
    if (!p || p->open || !G.inited)
        return 0;
    uint8_t connected = p->connected; /* what the port last reported, until the next latch */
    memset(p, 0, sizeof *p);
    p->open = 1;
    p->fresh = 1;
    p->connected = connected;
    power_up(p);
    rg_pad_report_neutral(&G.in[i]);
    return 1;
}

/* a request applies to a ready controller only */
static rg_gamepad *ready_port(int i)
{
    rg_gamepad *p = port_of(i);
    return G.inited && rg_gamepad_ready(p) ? p : NULL;
}

int rg_gamepad_request_mode(int i, int analog, int lock)
{
    ensure_cfg();
    if ((unsigned)analog > 1u)
        return 0;
    rg_gamepad *p = ready_port(i);
    if (!p)
        return 0;
    if (lock_kept(p) && !analog)
        return 1; /* keep_analog_lock: stays analog, locked */
    p->analog_on = (uint8_t)analog;
    if (!analog)
        p->pressure_on = 0;
    if (lock == RG_GP_ANALOG_LOCK)
        p->analog_locked = 1;
    else if (lock == RG_GP_ANALOG_UNLOCK)
        p->analog_locked = 0;
    return 1;
}

int rg_gamepad_request_motor_map(int i, const unsigned char *map)
{
    ensure_cfg();
    rg_gamepad *p = ready_port(i);
    if (!p)
        return 0;
    memcpy(p->motor_map, map, 6);
    drive_motors(i);
    return 1;
}

int rg_gamepad_request_pressure(int i, int on)
{
    ensure_cfg();
    rg_gamepad *p = port_of(i);
    if (!p || !p->analog_on)
        return 0;
    if (!ready_port(i))
        return 0;
    p->pressure_on = on != 0;
    return 1;
}

int rg_gamepad_set_motors(int i, const unsigned char *level)
{
    ensure_cfg();
    rg_gamepad *p = port_of(i);
    if (!rg_gamepad_ready(p))
        return 0;
    memcpy(p->motor_level, level, 6);
    drive_motors(i);
    return 1;
}

/* the 32-byte controller record the timing log stores (trace format only) */
static void trace_record(const rg_gamepad *p, const rg_pad_report *r, uint8_t d[32])
{
    memset(d, 0xFF, 32);
    if (!rg_gamepad_ready(p))
        return;
    memset(d, 0, 32);
    d[31] = 0x5A;
    d[1] = (uint8_t)(!p->analog_on ? 0x41 : p->pressure_on ? 0x79 : 0x73);
    d[2] = (uint8_t)~(r->buttons >> 8);
    d[3] = (uint8_t)~(r->buttons & 0xFF);
    if (p->analog_on) {
        d[4] = r->rx;
        d[5] = r->ry;
        d[6] = r->lx;
        d[7] = r->ly;
    }
    if (p->analog_on && p->pressure_on) {
        static const uint16_t bit[RG_PAD_P_COUNT] = {
            RG_PAD_RIGHT, RG_PAD_LEFT, RG_PAD_UP, RG_PAD_DOWN, RG_PAD_TRIANGLE, RG_PAD_CIRCLE,
            RG_PAD_CROSS, RG_PAD_SQUARE, RG_PAD_L1, RG_PAD_R1, RG_PAD_L2, RG_PAD_R2};
        for (int k = 0; k < RG_PAD_P_COUNT; k++)
            d[8 + k] = (r->buttons & bit[k]) ? (r->has_pressure ? (r->pressure[k] ? r->pressure[k] : 1) : 0xFF) : 0;
    }
}

int rg_gamepad_read(int i, rg_gamepad_input *in)
{
    ensure_cfg();
    if (in)
        memset(in, 0, sizeof *in);
    const rg_gamepad *p = port_of(i);
    if (!p || !p->open)
        return 0;
    const rg_pad_report *r = &G.in[i];
    int ok = rg_gamepad_ready(p);
    if (g_gp_host.hook) {
        uint8_t d[32];
        trace_record(p, r, d);
        g_gp_host.hook(g_gp_host.hook_user, i, 0, d, ok ? 32 : 0);
    }
    if (!ok)
        return 0;
    int kind = rg_gamepad_kind_of(p);
    if (in) {
        in->kind = kind;
        in->analog = p->analog_on;
        in->pressure_mode = p->analog_on && p->pressure_on;
        in->buttons = r->buttons;
        if (p->analog_on) {
            in->lx = r->lx;
            in->ly = r->ly;
            in->rx = r->rx;
            in->ry = r->ry;
        }
        if (in->pressure_mode) {
            uint8_t d[32];
            trace_record(p, r, d);
            memcpy(in->pressure, d + 8, RG_PAD_P_COUNT);
        }
    }
    return kind;
}

uint32_t rg_gamepad_rumble_calls(void) { return G.rumble_calls; }
