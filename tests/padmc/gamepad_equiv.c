/* SPDX-License-Identifier: CC0-1.0 */
/* gamepad_equiv (lane emurt dev): the game pad record (src/native/input/rg_gamepad.c, include/port/rg_pad.h)
 * gives every answer the game's pad code reads exactly as the previous service did at native device
 * timing (the emufinal rg_gamepad.c, frozen as tests/padmc/sdk/rg_gamepad_ref.c), given the same
 * input.  Random call sequences over random input (connect / disconnect, buttons, sticks, pressure),
 * fields advancing by 0..3 between calls; the reference ticks per field, the record latches once per
 * field; both see the same input source, so the per-field input samples (the run hash's pad part)
 * are compared too.  The game-side answers are computed from the record exactly as the pad overrides
 * compute them (overrides/src/main/pad: the stored state, request state, kind, counts).
 *   ctest -L padmc (padmc.gamepad_equiv), or sh tools/native/gamepad_equiv.sh [seeds]
 *   -> "gamepad_equiv: N seeds, M calls, 0 differ"
 * Not covered on purpose: closing a port (the game never closes one; the record has no close),
 * reopening a port within the field it was opened (the game opens each port once and waits two
 * fields after the open), and the reference's first-tick rule (the game's first field latch comes
 * long before PadSysInit). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rg_gamepad.h"
#include "rg_gamepad_ref.h"

static uint32_t rs = 1;
static uint32_t rnd(void)
{
    rs ^= rs << 13;
    rs ^= rs >> 17;
    rs ^= rs << 5;
    return rs;
}

/* input: a pure function of (seed, port, field), as the replay sources are */
static uint32_t in_seed;
static int conn_mode;
static uint64_t samples[2], sample_hash[2];
static int src(void *user, int port, uint64_t tick, rg_pad_report *out)
{
    int which = (int)(intptr_t)user;
    uint32_t h = in_seed ^ (uint32_t)(port * 0x9E3779B1u) ^ (uint32_t)(tick * 0x85EBCA6Bu);
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    memset(out, 0, sizeof *out);
    switch (conn_mode) {
    case 0: out->connected = port == 0; break;
    case 1: out->connected = (tick / 37 + (uint64_t)port) % 5 != 0; break;
    default: out->connected = (h & 7) != 0; break;
    }
    out->has_pressure = (h >> 3) & 1;
    out->buttons = (uint16_t)(h >> 8);
    out->lx = (uint8_t)(h >> 1);
    out->ly = (uint8_t)(h >> 5);
    out->rx = (uint8_t)(h >> 9);
    out->ry = (uint8_t)(h >> 13);
    for (int i = 0; i < RG_PAD_P_COUNT; i++)
        out->pressure[i] = (uint8_t)(h >> (i + 2));
    samples[which]++;
    sample_hash[which] = sample_hash[which] * 1099511628211ull + (uint64_t)port * 7 + tick * 131 + out->buttons;
    return 1;
}

static uint64_t now_tick;
static uint64_t clk(void) { return now_tick; }
static long calls, differ;
static uint8_t hook_frame[2][32];
static int hook_len[2], hook_n[2];
static uint32_t rumble_n[2];
static uint8_t rumble_v[2][2];
static void hook_ref(void *u, int port, int slot, const uint8_t *d, int len)
{
    (void)u; (void)slot; (void)port;
    memcpy(hook_frame[0], d, 32);
    hook_len[0] = len;
    hook_n[0]++;
}
static void hook_new(void *u, int port, int slot, const uint8_t *d, int len)
{
    (void)u; (void)slot; (void)port;
    memcpy(hook_frame[1], d, 32);
    hook_len[1] = len;
    hook_n[1]++;
}
static void rumble(void *u, int port, uint8_t small, uint8_t large)
{
    int which = (int)(intptr_t)u;
    (void)port;
    rumble_n[which]++;
    rumble_v[which][0] = small;
    rumble_v[which][1] = large;
}

static void chk(const char *what, long a, long b, int seed, long step)
{
    calls++;
    if (a != b) {
        if (differ < 20)
            printf("differ: seed %d step %ld field %llu %s: reference %ld record %ld\n", seed, step,
                   (unsigned long long)now_tick, what, a, b);
        differ++;
    }
}

/* ---- the game-side answers, as the pad overrides compute them from the record ---------- */
static long g_state(int port)
{
    const rg_gamepad *g = rg_gamepad_port(port);
    if (!g || !g->open)
        return 99;
    return g->fresh ? 5 : g->connected ? 6 : 0;
}
static long g_request(int port)
{
    const rg_gamepad *g = rg_gamepad_port(port);
    return g && g->open && g->fresh ? 2 : 0;
}
static long g_modes(int port) { return rg_gamepad_ready(rg_gamepad_port(port)) ? rg_gamepad_ds2.modes : 0; }
static long g_motors(int port)
{
    const rg_gamepad *g = rg_gamepad_port(port);
    return g && g->open && g->connected ? rg_gamepad_ds2.motors : 0;
}

/* the game's PadReadData fields */
static void ref_read(int port, long out[7])
{
    rgref_gamepad_input in;
    int k = rgref_gamepad_read(port, &in);
    memset(out, 0, 7 * sizeof out[0]);
    if (!k)
        return;
    out[0] = k;
    out[1] = in.buttons;
    out[2] = in.analog ? in.rx : 0x80;
    out[3] = in.analog ? in.ry : 0x80;
    out[4] = in.analog ? in.lx : 0x80;
    out[5] = in.analog ? in.ly : 0x80;
    out[6] = in.pressure_mode ? (in.pressure[0] | in.pressure[5] << 8 | (long)in.pressure[11] << 16) : 0;
}
static void new_read(int port, long out[7])
{
    rg_gamepad_input in;
    int k = rg_gamepad_read(port, &in);
    memset(out, 0, 7 * sizeof out[0]);
    if (!k)
        return;
    out[0] = k;
    out[1] = in.buttons;
    out[2] = in.analog ? in.rx : 0x80;
    out[3] = in.analog ? in.ry : 0x80;
    out[4] = in.analog ? in.lx : 0x80;
    out[5] = in.analog ? in.ly : 0x80;
    out[6] = in.pressure_mode ? (in.pressure[0] | in.pressure[5] << 8 | (long)in.pressure[11] << 16) : 0;
}

/* fields advance: the reference ticks (catching up field by field), the record latches each field */
static void advance(uint64_t n)
{
    for (uint64_t k = 0; k < n; k++) {
        now_tick++;
        rg_pad_set_input_source(src, (void *)0);
        rg_pad_set_rumble_hook(rumble, (void *)0);
        rgref_gamepad_tick(now_tick);
        rg_pad_set_input_source(src, (void *)1);
        rg_pad_set_rumble_hook(rumble, (void *)1);
        rg_gamepad_latch(now_tick);
    }
}
#define REF(x) (rg_pad_set_input_source(src, (void *)0), rg_pad_set_rumble_hook(rumble, (void *)0), (long)(x))
#define NEW(x) (rg_pad_set_input_source(src, (void *)1), rg_pad_set_rumble_hook(rumble, (void *)1), (long)(x))

static void run(int seed)
{
    rs = (uint32_t)seed * 2654435761u + 1;
    in_seed = rnd();
    conn_mode = seed % 3;
    rgref_gamepad_config rc;
    rgref_gamepad_default_config(&rc);
    rg_gamepad_config gc;
    rg_gamepad_default_config(&gc);
    rc.keep_analog_lock = gc.keep_analog_lock = (seed >> 2) & 1;
    rc.start_analog = gc.start_analog = (seed % 7) == 3;
    rgref_gamepad_reset(&rc);
    rg_gamepad_reset(&gc);
    rgref_gamepad_set_clock(clk);
    rgref_gamepad_set_native_timing(1);
    rgref_gamepad_set_read_hook(hook_ref, NULL);
    rg_gamepad_set_read_hook(hook_new, NULL);
    memset(rumble_n, 0, sizeof rumble_n);
    now_tick = 100 + (uint64_t)(seed % 50);
    /* boot: the first field (the reference's first tick only starts its count) */
    rgref_gamepad_tick(now_tick);
    rg_gamepad_latch(now_tick);
    int opened[2] = {0, 0};
    long st = 0;
    for (int step = 0; step < 4000; step++, st++) {
        if (rnd() % 3 == 0)
            advance(rnd() % 4);
        int port = (rnd() % 8) == 0 ? 1 : 0;
        int op = (int)(rnd() % 12);
        long a = 0, b = 0;
        switch (op) {
        case 0:
            if (step == 0 || rnd() % 50 == 0) {
                a = REF(rgref_gamepad_init());
                b = NEW(rg_gamepad_init());
                chk("init", a, b, seed, st);
                opened[0] = opened[1] = 0;
            }
            break;
        case 1:
            if (!opened[port] || rnd() % 40 == 0) {
                a = REF(rgref_gamepad_open(port));
                b = NEW(rg_gamepad_open(port));
                chk("open", a, b, seed, st);
                if (a)
                    opened[port] = 1;
                advance(2); /* the game waits two fields after an open */
            }
            break;
        case 2: chk("state", REF(rgref_gamepad_link(port)), g_state(port), seed, st); break;
        case 3: chk("reqstate", REF(rgref_gamepad_request_state(port)), g_request(port), seed, st); break;
        case 4: chk("kind", REF(rgref_gamepad_kind(port)), rg_gamepad_kind_of(rg_gamepad_port(port)), seed, st); break;
        case 5: chk("kindlisted", REF(rgref_gamepad_kind_listed(port)), rg_gamepad_kind_of(rg_gamepad_port(port)), seed, st); break;
        case 6: chk("modecount", REF(rgref_gamepad_mode_count(port)), g_modes(port), seed, st); break;
        case 7: chk("motorcount", REF(rgref_gamepad_motor_count(port)), g_motors(port), seed, st); break;
        case 8: {
            int an = (int)(rnd() % 3), lk = (int)(rnd() % 4);
            chk("mainmode", REF(rgref_gamepad_request_mode(port, an, lk)), NEW(rg_gamepad_request_mode(port, an, lk)), seed, st);
            break;
        }
        case 9: {
            uint8_t m[6];
            for (int k = 0; k < 6; k++)
                m[k] = (uint8_t)(rnd() % 3 == 0 ? 0xFF : rnd() % 2);
            chk("actalign", REF(rgref_gamepad_request_motor_map(port, m)), NEW(rg_gamepad_request_motor_map(port, m)), seed, st);
            break;
        }
        case 10: {
            uint8_t m[6];
            for (int k = 0; k < 6; k++)
                m[k] = (uint8_t)rnd();
            chk("actdirect", REF(rgref_gamepad_set_motors(port, m)), NEW(rg_gamepad_set_motors(port, m)), seed, st);
            break;
        }
        case 11: {
            long x[7], y[7];
            hook_n[0] = hook_n[1] = 0;
            REF(0);
            ref_read(port, x);
            NEW(0);
            new_read(port, y);
            for (int k = 0; k < 7; k++)
                chk("read", x[k], y[k], seed, st);
            chk("hookn", hook_n[0], hook_n[1], seed, st);
            if (hook_n[0] && hook_n[1]) {
                chk("hooklen", hook_len[0], hook_len[1], seed, st);
                chk("hookframe", memcmp(hook_frame[0], hook_frame[1], 32), 0, seed, st);
            }
            break;
        }
        }
        if (rnd() % 97 == 0 && opened[port]) {
            int on = (int)(rnd() % 2);
            chk("pressmode", REF(rgref_gamepad_request_pressure(port, on)), NEW(rg_gamepad_request_pressure(port, on)), seed, st);
        }
        chk("rumbles", (long)rgref_gamepad_rumble_calls(), (long)rg_gamepad_rumble_calls(), seed, st);
        chk("rumblehost", (long)rumble_n[0], (long)rumble_n[1], seed, st);
        chk("rumblev", rumble_v[0][0] << 8 | rumble_v[0][1], rumble_v[1][0] << 8 | rumble_v[1][1], seed, st);
    }
    chk("samples", (long)samples[0], (long)samples[1], seed, -1);
    chk("samplehash", (long)(sample_hash[0] != sample_hash[1]), 0, seed, -1);
}

int main(int argc, char **argv)
{
    int n = argc > 1 ? atoi(argv[1]) : 300;
    for (int s = 1; s <= n; s++)
        run(s);
    printf("gamepad_equiv: %d seeds, %ld calls, %ld differ\n", n, calls, differ);
    return differ != 0;
}
