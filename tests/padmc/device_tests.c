/* SPDX-License-Identifier: CC0-1.0 */
/* device_tests (lane emurt dev): the game pad record and the save calls, without any device timing.
 *   pad_record    a port opened is "not reported yet" (the game's state 5, request 2) until the
 *                 next field latch, then ready (6, kind 4); a mode request applies inside the call
 *                 (kind 7 at once); a motor map drives the motors at once; an unplug at a latch
 *                 powers the controller down (motors off, digital after the replug)
 *   save_now      every save call's result is there when the call returns (DONE on the first
 *                 collect, BUSY until collected); the card file holds the written bytes; card
 *                 timestamps are 2006-01-31 12:00:00 + the logic time
 *   *_control     the same checks expecting the opposite at one point: must fail (armed)
 * Card directory: $RG_PADMC_TMP/device (default ./device). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mccard.h"
#include "rg_gamepad.h"
#include "rg_save.h"

static int fails, ctl;
#define CHECK(c) do { if (!(c)) { printf("  FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

/* ---- pad ------------------------------------------------------------------------------ */
static uint64_t field;
static int plugged = 1;
static int rumbles;
static uint8_t last_small, last_large;
static int src(void *user, int port, uint64_t f, rg_pad_report *out)
{
    (void)user;
    rg_pad_report_neutral(out);
    out->connected = port == 0 && plugged;
    out->buttons = (uint16_t)(f & 0xFFFF);
    return 1;
}
static void on_rumble(void *user, int port, uint8_t small, uint8_t large)
{
    (void)user;
    (void)port;
    rumbles++;
    last_small = small;
    last_large = large;
}
static void latch(void) { rg_gamepad_latch(++field); }
/* the game's stored state (PadUpdateConnection_184a50 pad_state) */
static int game_state(int port)
{
    const rg_gamepad *g = rg_gamepad_port(port);
    if (!g || !g->open)
        return 99;
    return g->fresh ? 5 : g->connected ? 6 : 0;
}

static void pad_record(void)
{
    rg_gamepad_reset(NULL);
    rg_pad_set_input_source(src, NULL);
    rg_pad_set_rumble_hook(on_rumble, NULL);
    field = 10;
    latch();
    CHECK(rg_gamepad_init() == 1);
    CHECK(rg_gamepad_open(0) == 1);
    CHECK(rg_gamepad_open(0) == 0); /* already open */
    CHECK(game_state(0) == (ctl ? 6 : 5)); /* opened, not reported yet */
    CHECK(rg_gamepad_read(0, NULL) == 0);
    latch();
    CHECK(game_state(0) == 6);
    CHECK(rg_gamepad_kind_of(rg_gamepad_port(0)) == RG_GP_KIND_DIGITAL);
    CHECK(rg_gamepad_request_mode(0, 1, RG_GP_ANALOG_LOCK) == 1);
    CHECK(rg_gamepad_kind_of(rg_gamepad_port(0)) == RG_GP_KIND_ANALOG); /* applied in the call */
    CHECK(rg_gamepad_port(0)->analog_locked == 1);
    static const uint8_t map[6] = {0, 1, 0xFF, 0xFF, 0xFF, 0xFF};
    CHECK(rg_gamepad_request_motor_map(0, map) == 1);
    static const uint8_t lv[6] = {1, 200, 0, 0, 0, 0};
    CHECK(rg_gamepad_set_motors(0, lv) == 1);
    CHECK(rumbles == 1 && last_small == 1 && last_large == 200);
    CHECK(rg_gamepad_port(0)->motors[0] == 1 && rg_gamepad_port(0)->motors[1] == 200);
    rg_gamepad_input in;
    CHECK(rg_gamepad_read(0, &in) == RG_GP_KIND_ANALOG && in.analog == 1 && in.buttons == (uint16_t)field);
    CHECK(game_state(1) == 99);
    plugged = 0;
    latch();
    CHECK(game_state(0) == 0);
    CHECK(rumbles == 2 && last_small == 0 && last_large == 0); /* motors off at the unplug */
    CHECK(rg_gamepad_request_mode(0, 1, RG_GP_ANALOG_LOCK) == 0);  /* not ready: refused */
    plugged = 1;
    latch();
    CHECK(game_state(0) == 6);
    CHECK(rg_gamepad_kind_of(rg_gamepad_port(0)) == RG_GP_KIND_DIGITAL); /* keep_analog_lock off: powers up digital */
    rg_pad_set_input_source(NULL, NULL);
    rg_pad_set_rumble_hook(NULL, NULL);
}

/* ---- save ----------------------------------------------------------------------------- */
static char root[512];
static const char *DIRN = "/BASLUS-00000DEVICE";
static int64_t logic_ns;
static int64_t now_ns(void) { return logic_ns; }

/* one call, collected once: DONE */
static int once(int rq, int *res)
{
    int op = 0, r = 0;
    if (rq != 0)
        return -1000 + rq;
    int st = rg_save_result(0, &op, &r);
    *res = r;
    return st == RG_SAVE_DONE;
}

static void save_now(void)
{
    snprintf(root, sizeof root, "%s/device/s%d", getenv("RG_PADMC_TMP") ? getenv("RG_PADMC_TMP") : ".", ctl);
    mccard_config mc;
    mccard_default_config(&mc);
    mc.root = root;
    mc.backup_keep = -1;
    mc.clock = rg_save_datetime;
    mccard_init(&mc);
    { /* a card left by an earlier run: start from an empty slot */
        char dp[96];
        snprintf(dp, sizeof dp, "%s/DATA", DIRN);
        mccard_delete(0, dp);
        mccard_delete(0, DIRN);
    }
    rg_save_reset();
    rg_save_set_time_source(now_ns);
    logic_ns = 90061LL * 1000000000LL + 999999999LL; /* 1 d 1 h 1 min 1.999999999 s */
    mc_datetime dt;
    rg_save_datetime(NULL, &dt);
    CHECK(dt.year == 2006 && dt.month == 2 && dt.day == 1 && dt.hour == 13 && dt.min == 1 && dt.sec == 1);
    CHECK(rg_save_card_info(0, NULL, NULL, NULL) == RG_SAVE_ERR_NOT_STARTED);
    CHECK(rg_save_start() == 0);
    int type = 0, freec = 0, fmt = 0, res = 0, fd;
    CHECK(once(rg_save_card_info(0, &type, &freec, &fmt), &res) == 1);
    CHECK(type == 2 && fmt == 1 && freec > 0);
    char path[96], buf[256], back[256];
    CHECK(rg_save_mkdir(0, DIRN) == 0);
    CHECK(rg_save_mkdir(0, DIRN) == (ctl ? 0 : RG_SAVE_ERR_BUSY)); /* the result is held until collected */
    CHECK(rg_save_result(0, NULL, &res) == RG_SAVE_DONE && res == 0);
    CHECK(rg_save_result(0, NULL, NULL) == RG_SAVE_IDLE);
    snprintf(path, sizeof path, "%s/DATA", DIRN);
    CHECK(once(rg_save_open(0, path, MC_O_CREAT | MC_O_WRONLY), &res) == 1);
    fd = res;
    CHECK(fd >= 0);
    for (int i = 0; i < (int)sizeof buf; i++)
        buf[i] = (char)(i * 7 + 3);
    CHECK(once(rg_save_write(fd, buf, sizeof buf), &res) == 1 && res == (int)sizeof buf);
    CHECK(once(rg_save_close(fd), &res) == 1 && res == 0);
    CHECK(once(rg_save_open(0, path, MC_O_RDONLY), &res) == 1);
    fd = res;
    memset(back, 0, sizeof back);
    CHECK(once(rg_save_read(fd, back, sizeof back), &res) == 1 && res == (int)sizeof back);
    CHECK(memcmp(buf, back, sizeof buf) == 0);
    CHECK(once(rg_save_close(fd), &res) == 1);
    mc_dirent ent[4];
    memset(ent, 0, sizeof ent);
    CHECK(once(rg_save_list(0, path, 0, 4, ent), &res) == 1 && res == 1);
    CHECK(ent[0].size == sizeof buf && ent[0].modified.day == 1 && ent[0].modified.month == 2);
    CHECK(rg_save_stop() == 1);
    CHECK(rg_save_card_info(0, NULL, NULL, NULL) == RG_SAVE_ERR_BUSY); /* no session */
    mccard_shutdown();
    /* the host file holds the bytes */
    char hp[700];
    snprintf(hp, sizeof hp, "%s/card1/BASLUS-00000DEVICE/DATA", root);
    FILE *f = fopen(hp, "rb");
    CHECK(f != NULL);
    if (f) {
        char h[300];
        size_t n = fread(h, 1, sizeof h, f);
        fclose(f);
        CHECK(n == sizeof buf && memcmp(h, buf, sizeof buf) == 0);
    }
    rg_save_set_time_source(NULL);
}

int main(int argc, char **argv)
{
    const char *t = argc > 1 ? argv[1] : "";
    ctl = strstr(t, "_control") != NULL;
    if (!strncmp(t, "pad_record", 10)) {
        pad_record();
    } else if (!strncmp(t, "save_now", 8)) {
        save_now();
    } else {
        printf("usage: rg-device-tests pad_record|save_now[_control]\n");
        return 2;
    }
    printf("%s: %s\n", t, fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
