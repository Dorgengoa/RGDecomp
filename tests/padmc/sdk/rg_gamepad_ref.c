/* SPDX-License-Identifier: CC0-1.0 */
/* TEST REFERENCE ONLY (tests/padmc gamepad_equiv; lane emurt dev): the game pad service as the emufinal
 * build had it (link-state machine, find / ident / apply ticks, native device timing switch), names
 * prefixed rgref_ / RGREF_.  Frozen by out/emurt/dev/gen_ref.py; never linked into a game exe. */
/* Game pad service.  See rg_gamepad.h (lane L5dev).  One record per port: the controller
 * (mode, lock, motors, the pending request), its link (searching / identifying / ready)
 * and what the game reads (`seen`: the state as of the last tick, plus a request accepted
 * since).  No protocol, no buffers: the game's pad code calls these functions directly.
 * The answers equal rg_npad.c's (the previous service, padman semantics) on every call the
 * game makes: tests/padmc gamepad_equiv. */
#include "rg_gamepad_ref.h"

#include <string.h>

enum { LK_CLOSED = 0, LK_FIND, LK_IDENT, LK_NONE, LK_READY };
enum { RQ_NONE = 0, RQ_MODE, RQ_MOTORMAP, RQ_PRESSURE };

/* what the game sees until the next tick */
typedef struct seen {
    uint8_t link;     /* RGREF_GP_NONE / SEARCH / IDENT / READY */
    uint8_t req;      /* RGREF_GP_REQ_* */
    uint8_t ident;    /* identified: kind, mode list and motors answer */
    uint8_t id;       /* controller id: 0x41 digital, 0x73 analog, 0x79 pressure (0 until identified) */
    uint8_t analog;   /* current mode: 0 digital, 1 analog */
    uint8_t open_view; /* opened, no tick yet: applying, pending, nothing to read */
    rg_pad_report in; /* the sample */
} seen;

typedef struct pad {
    int open;
    int link, count;
    int analog, pressure, locked;
    uint8_t map[6];   /* motor map (0xFF = unmapped) */
    uint8_t level[6]; /* motor levels the game set */
    int rq, rq_left, rq_a, rq_b;
    uint8_t rq_map[6];
    uint8_t req;
    uint8_t rum_small, rum_large;
    rg_pad_report last;
    seen s;
} pad;

static struct {
    rgref_gamepad_config cfg;
    pad p[RG_PAD_PORTS];
    int inited;
    int cfg_set;
    uint64_t last_tick;
    int have_tick;
    uint32_t rumble_calls;
} G;

/* host side (never game state: src/savestate/ss_map.c policy row; external so the compiler
 * keeps it one symbol) */
struct rgref_gamepad_host {
    uint64_t (*now)(void);
    rgref_gamepad_read_hook hook;
    void *hook_user;
    int native_timing; /* (L5t) native device timing: rgref_gamepad_set_native_timing */
};
struct rgref_gamepad_host rgref_gamepad_host_v;
#define g_gp_host rgref_gamepad_host_v

/* the controller's answers (DualShock 2: modes digital / analog, two motors) */
static const uint16_t k_modes[2] = {RGREF_GP_KIND_DIGITAL, RGREF_GP_KIND_ANALOG};
#define N_MODES 2
#define N_MOTORS 2

void rgref_gamepad_default_config(rgref_gamepad_config *c)
{
    memset(c, 0, sizeof *c);
    c->find_ticks = 2;
    c->ident_ticks = 2;
    c->apply_ticks = 3;
    c->default_connected[0] = 1;
}

void rgref_gamepad_reset(const rgref_gamepad_config *c)
{
    memset(&G, 0, sizeof G);
    if (c)
        G.cfg = *c;
    else
        rgref_gamepad_default_config(&G.cfg);
    if (G.cfg.find_ticks < 1)
        G.cfg.find_ticks = 1;
    if (G.cfg.ident_ticks < 1)
        G.cfg.ident_ticks = 1;
    if (G.cfg.apply_ticks < 1)
        G.cfg.apply_ticks = 1;
    rg_pad_io_reset_latched(G.cfg.default_connected);
    G.cfg_set = 1;
}

static void ensure_cfg(void)
{
    if (!G.cfg_set)
        rgref_gamepad_reset(NULL);
}

void rgref_gamepad_set_clock(uint64_t (*now)(void)) { g_gp_host.now = now; }
/* (L5t) native device timing */
void rgref_gamepad_set_native_timing(int on) { g_gp_host.native_timing = on ? 1 : 0; }
int rgref_gamepad_native_timing(void) { return g_gp_host.native_timing; }

void rgref_gamepad_set_read_hook(rgref_gamepad_read_hook fn, void *user)
{
    g_gp_host.hook = fn;
    g_gp_host.hook_user = user;
}

static int valid(int i) { return i >= 0 && i < RG_PAD_PORTS; }
int rgref_gamepad_is_open(int i) { return valid(i) && G.p[i].open; }

/* ---- the controller ------------------------------------------------------------ */
static void set_rumble(int i, uint8_t small, uint8_t large)
{
    pad *p = &G.p[i];
    if (p->rum_small == small && p->rum_large == large)
        return;
    p->rum_small = small;
    p->rum_large = large;
    G.rumble_calls++;
    rg_pad_io_rumble(i, small, large);
}

static void apply_rumble(int i)
{
    pad *p = &G.p[i];
    uint8_t small = 0, large = 0;
    if (p->link == LK_READY)
        for (int k = 0; k < 6; k++) {
            if (p->map[k] == 0)
                small = p->level[k] ? 1 : 0;
            else if (p->map[k] == 1)
                large = p->level[k];
        }
    set_rumble(i, small, large);
}

static int lock_kept(const pad *p) { return G.cfg.keep_analog_lock && p->analog && p->locked; }

static void power_up(pad *p)
{
    if (!lock_kept(p)) {
        p->analog = G.cfg.start_analog ? 1 : 0;
        p->locked = 0;
    }
    p->pressure = 0;
    memset(p->map, 0xFF, sizeof p->map);
    memset(p->level, 0, sizeof p->level);
}

static uint8_t ctl_id(const pad *p) { return !p->analog ? 0x41 : p->pressure ? 0x79 : 0x73; }

static void finish_request(int i)
{
    pad *p = &G.p[i];
    switch (p->rq) {
    case RQ_MODE:
        if (lock_kept(p) && !p->rq_a)
            break; /* keep_analog_lock: stays analog, locked */
        p->analog = p->rq_a ? 1 : 0;
        if (!p->analog)
            p->pressure = 0;
        if (p->rq_b == RGREF_GP_LOCK)
            p->locked = 1;
        else if (p->rq_b == RGREF_GP_UNLOCK)
            p->locked = 0;
        break;
    case RQ_MOTORMAP:
        memcpy(p->map, p->rq_map, 6);
        apply_rumble(i);
        break;
    case RQ_PRESSURE:
        p->pressure = (p->rq_a != 0) && p->analog;
        break;
    default:
        break;
    }
    p->rq = RQ_NONE;
    p->req = RGREF_GP_REQ_DONE;
}

/* what the game sees after a tick */
static void show(pad *p)
{
    seen *s = &p->s;
    memset(s, 0, sizeof *s);
    s->req = p->req;
    switch (p->link) {
    case LK_FIND: s->link = RGREF_GP_SEARCH; break;
    case LK_IDENT: s->link = RGREF_GP_IDENT; break;
    case LK_READY: s->link = RGREF_GP_READY; break;
    default: s->link = RGREF_GP_NONE; break;
    }
    if (p->link != LK_READY)
        return;
    s->ident = 1;
    s->id = ctl_id(p);
    s->analog = (uint8_t)(p->analog ? 1 : 0);
    s->in = p->last;
}

static void step(int i, uint64_t tick)
{
    pad *p = &G.p[i];
    rg_pad_report r;
    rg_pad_io_report(i, tick, &r); /* the input-action layer's sample for this tick */
    switch (p->link) {
    case LK_FIND:
        if (g_gp_host.native_timing) { /* (L5t) native device timing: identified by its first sample */
            if (r.connected) {
                p->link = LK_READY;
                p->req = RGREF_GP_REQ_DONE;
            } else {
                p->link = LK_NONE;
            }
            break;
        }
        if (--p->count <= 0) {
            if (r.connected) {
                p->link = LK_IDENT;
                p->count = G.cfg.ident_ticks;
            } else {
                p->link = LK_NONE;
            }
        }
        break;
    case LK_IDENT:
        if (!r.connected) {
            p->link = LK_NONE;
            break;
        }
        if (g_gp_host.native_timing || --p->count <= 0) { /* (L5t) native: no ident ticks */
            p->link = LK_READY;
            p->req = RGREF_GP_REQ_DONE;
        }
        break;
    case LK_NONE:
        if (r.connected && g_gp_host.native_timing) { /* (L5t) native: reconnect = ready */
            p->link = LK_READY;
            p->req = RGREF_GP_REQ_DONE;
        } else if (r.connected) {
            p->link = LK_FIND;
            p->count = G.cfg.find_ticks;
        }
        break;
    case LK_READY:
        if (!r.connected) {
            p->link = LK_NONE;
            if (p->rq) {
                p->rq = RQ_NONE;
                p->req = RGREF_GP_REQ_FAILED;
            }
            power_up(p);
            set_rumble(i, 0, 0);
            break;
        }
        if (p->rq && (g_gp_host.native_timing || --p->rq_left <= 0)) /* (L5t) native: no apply ticks */
            finish_request(i);
        break;
    default:
        break;
    }
    p->last = r;
}

void rgref_gamepad_tick(uint64_t tick)
{
    ensure_cfg();
    if (!G.have_tick) {
        G.have_tick = 1;
        G.last_tick = tick;
        return;
    }
    if (tick <= G.last_tick)
        return;
    uint64_t n = tick - G.last_tick;
    uint64_t first = G.last_tick + 1;
    if (n > 600) { /* the controller has settled long before */
        first = tick - 599;
        n = 600;
    }
    for (int i = 0; i < RG_PAD_PORTS; i++) {
        pad *p = &G.p[i];
        if (!p->open)
            continue;
        for (uint64_t k = 0; k < n; k++)
            step(i, first + k);
        show(p);
    }
    G.last_tick = tick;
}

static void sync(void)
{
    if (g_gp_host.now)
        rgref_gamepad_tick(g_gp_host.now());
    else
        ensure_cfg();
}

/* ---- the game's calls ------------------------------------------------------------ */
int rgref_gamepad_init(void)
{
    sync();
    for (int i = 0; i < RG_PAD_PORTS; i++)
        G.p[i].open = 0;
    G.inited = 1;
    return 1;
}

int rgref_gamepad_shutdown(void)
{
    sync();
    if (!G.inited)
        return 0;
    for (int i = 0; i < RG_PAD_PORTS; i++) {
        if (G.p[i].open)
            set_rumble(i, 0, 0);
        G.p[i].open = 0;
        G.p[i].link = LK_CLOSED;
    }
    return 1;
}

int rgref_gamepad_open(int i)
{
    sync();
    if (!valid(i) || G.p[i].open || !G.inited)
        return 0;
    pad *p = &G.p[i];
    uint8_t ident = p->s.ident, id = p->s.id, analog = p->s.analog;
    memset(p, 0, sizeof *p);
    p->open = 1;
    p->link = LK_FIND;
    p->count = G.cfg.find_ticks;
    p->req = RGREF_GP_REQ_DONE;
    power_up(p);
    rg_pad_report_neutral(&p->last);
    /* until the first tick: applying, request pending, nothing to read; the controller
     * description keeps what the port last showed (zero for a port never opened) */
    p->s.link = RGREF_GP_APPLY;
    p->s.req = RGREF_GP_REQ_PENDING;
    p->s.ident = ident;
    p->s.id = id;
    p->s.analog = analog;
    p->s.in.connected = 0;
    p->s.open_view = 1;
    return 1;
}

int rgref_gamepad_close(int i)
{
    sync();
    if (!rgref_gamepad_is_open(i) || !G.inited)
        return 0;
    set_rumble(i, 0, 0);
    G.p[i].open = 0;
    G.p[i].link = LK_CLOSED;
    return 1;
}

int rgref_gamepad_link(int i)
{
    sync();
    if (!rgref_gamepad_is_open(i))
        return RGREF_GP_CLOSED;
    const seen *s = &G.p[i].s;
    if (s->open_view)
        return RGREF_GP_APPLY;
    if (s->link == RGREF_GP_READY && s->req == RGREF_GP_REQ_PENDING)
        return RGREF_GP_APPLY;
    return s->link;
}

int rgref_gamepad_request_state(int i)
{
    sync();
    return rgref_gamepad_is_open(i) ? G.p[i].s.req : 0;
}

/* identified and no request pending */
static const seen *described(int i)
{
    if (!rgref_gamepad_is_open(i))
        return NULL;
    const seen *s = &G.p[i].s;
    return s->ident && s->req != RGREF_GP_REQ_PENDING ? s : NULL;
}

int rgref_gamepad_kind(int i)
{
    sync();
    const seen *s = described(i);
    return s ? s->id >> 4 : 0;
}

int rgref_gamepad_kind_listed(int i)
{
    sync();
    const seen *s = described(i);
    return s ? k_modes[s->analog] : 0;
}

int rgref_gamepad_mode_count(int i)
{
    sync();
    return described(i) ? N_MODES : 0;
}

int rgref_gamepad_motor_count(int i)
{
    sync();
    return rgref_gamepad_is_open(i) && G.p[i].s.ident ? N_MOTORS : 0;
}

/* a request is accepted only when ready and idle; the link then shows APPLY / PENDING for
 * apply_ticks ticks */
static int start_request(int i, int rq, int a, int b, const uint8_t *map)
{
    if (!G.inited || !valid(i))
        return 0;
    pad *p = &G.p[i];
    if (!p->open || p->link != LK_READY || p->rq)
        return 0;
    p->rq = rq;
    p->rq_left = G.cfg.apply_ticks;
    p->rq_a = a;
    p->rq_b = b;
    if (map)
        memcpy(p->rq_map, map, 6);
    p->req = RGREF_GP_REQ_PENDING;
    p->s.req = RGREF_GP_REQ_PENDING;
    if (g_gp_host.native_timing) { /* (L5t) native: applied when made; the game sees it at once */
        finish_request(i);
        show(p);
    }
    return 1;
}

int rgref_gamepad_request_mode(int i, int analog, int lock)
{
    sync();
    if ((unsigned)analog > 1u)
        return 0;
    return start_request(i, RQ_MODE, analog, lock, NULL);
}

int rgref_gamepad_request_motor_map(int i, const uint8_t map[6])
{
    sync();
    return start_request(i, RQ_MOTORMAP, 0, 0, map);
}

int rgref_gamepad_request_pressure(int i, int on)
{
    sync();
    if (!valid(i) || !G.p[i].analog)
        return 0;
    return start_request(i, RQ_PRESSURE, on, 0, NULL);
}

int rgref_gamepad_set_motors(int i, const uint8_t level[6])
{
    sync();
    if (!rgref_gamepad_is_open(i) || !G.p[i].s.ident)
        return 0;
    pad *p = &G.p[i];
    if (p->link != LK_READY)
        return 0;
    memcpy(p->level, level, 6);
    apply_rumble(i);
    return 1;
}

/* the 32-byte controller frame the timing record logs (trace only) */
static void trace_frame(const seen *s, uint8_t d[32])
{
    memset(d, 0xFF, 32);
    if (s->link != RGREF_GP_READY || s->open_view)
        return;
    const rg_pad_report *r = &s->in;
    memset(d, 0, 32);
    d[31] = 0x5A;
    d[1] = s->id;
    d[2] = (uint8_t)~(r->buttons >> 8);
    d[3] = (uint8_t)~(r->buttons & 0xFF);
    if (s->analog) {
        d[4] = r->rx;
        d[5] = r->ry;
        d[6] = r->lx;
        d[7] = r->ly;
    }
    if (s->id == 0x79) {
        static const uint16_t bit[RG_PAD_P_COUNT] = {
            RG_PAD_RIGHT, RG_PAD_LEFT, RG_PAD_UP, RG_PAD_DOWN, RG_PAD_TRIANGLE, RG_PAD_CIRCLE,
            RG_PAD_CROSS, RG_PAD_SQUARE, RG_PAD_L1, RG_PAD_R1, RG_PAD_L2, RG_PAD_R2};
        for (int k = 0; k < RG_PAD_P_COUNT; k++)
            d[8 + k] = (r->buttons & bit[k]) ? (r->has_pressure ? (r->pressure[k] ? r->pressure[k] : 1) : 0xFF) : 0;
    }
}

int rgref_gamepad_read(int i, rgref_gamepad_input *in)
{
    sync();
    if (in)
        memset(in, 0, sizeof *in);
    if (!rgref_gamepad_is_open(i))
        return 0;
    const seen *s = &G.p[i].s;
    int ok = s->link == RGREF_GP_READY && !s->open_view;
    if (g_gp_host.hook) {
        uint8_t d[32];
        trace_frame(s, d);
        g_gp_host.hook(g_gp_host.hook_user, i, 0, d, ok ? 32 : 0);
    }
    if (!ok)
        return 0;
    if (in) {
        const rg_pad_report *r = &s->in;
        in->kind = s->id >> 4;
        in->analog = s->analog;
        in->pressure_mode = s->id == 0x79;
        in->buttons = r->buttons;
        if (s->analog) {
            in->lx = r->lx;
            in->ly = r->ly;
            in->rx = r->rx;
            in->ry = r->ry;
        }
        if (in->pressure_mode) {
            uint8_t d[32];
            trace_frame(s, d);
            memcpy(in->pressure, d + 8, RG_PAD_P_COUNT);
        }
    }
    return s->id >> 4;
}

uint32_t rgref_gamepad_rumble_calls(void) { return G.rumble_calls; }
