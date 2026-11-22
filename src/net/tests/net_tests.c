/* SPDX-License-Identifier: CC0-1.0 */
/* rg_net unit tests (lanes insnet, insnet2): rg-net-tests NAME; exit 0 = pass. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rg_net.h"

static int fails;
#define CHECK(c)                                                       \
    do {                                                               \
        if (!(c)) {                                                    \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
            fails++;                                                   \
        }                                                              \
    } while (0)

static int t_frames(void)
{
    char err[128];
    uint32_t cmd_min = rg_net_cmd_bytes(0), cmd_max = rg_net_cmd_bytes(RG_NET_TAPE_MAX);
    CHECK(rg_net_check_len(RG_MSG_HELLO, RG_NET_HELLO_BYTES, err, sizeof err) == 0);
    CHECK(rg_net_check_len(RG_MSG_HELLO, RG_NET_HELLO_BYTES + 1, err, sizeof err) < 0);
    CHECK(rg_net_check_len(RG_MSG_TEAM, RG_NET_TEAM_BYTES, err, sizeof err) == 0);
    CHECK(rg_net_check_len(RG_MSG_TEAM, RG_NET_TEAM_BYTES - 1, err, sizeof err) < 0);
    CHECK(rg_net_check_len(RG_MSG_MATCH, RG_NET_MATCH_BYTES, err, sizeof err) == 0);
    CHECK(rg_net_check_len(RG_MSG_MATCH, 0, err, sizeof err) < 0);
    CHECK(rg_net_check_len(RG_MSG_CMD, cmd_min, err, sizeof err) == 0);
    CHECK(rg_net_check_len(RG_MSG_CMD, cmd_max, err, sizeof err) == 0);
    CHECK(rg_net_check_len(RG_MSG_CMD, cmd_min - 1, err, sizeof err) < 0);
    CHECK(rg_net_check_len(RG_MSG_CMD, cmd_max + 1, err, sizeof err) < 0);
    CHECK(cmd_max <= RG_NET_MAX_BODY);
    CHECK(rg_net_check_len(RG_MSG_PING, 0, err, sizeof err) == 0);
    CHECK(rg_net_check_len(RG_MSG_PING, 1, err, sizeof err) < 0);
    CHECK(rg_net_check_len(0, 0, err, sizeof err) < 0);
    CHECK(rg_net_check_len(3, 0, err, sizeof err) < 0);   /* protocol 1's SAVE: retired */
    CHECK(rg_net_check_len(RG_MSG_COUNT_, 0, err, sizeof err) < 0);
    CHECK(rg_net_check_len(0xFFFF, 4, err, sizeof err) < 0);

    rg_net_hello h, g;
    uint8_t b[RG_NET_HELLO_BYTES];
    memset(&h, 0, sizeof h);
    memcpy(h.magic, "RGINSNET", 8);
    h.protocol = RG_NET_PROTOCOL;
    h.role = 1;
    h.rules = 0x0123456789ABCDEFull;
    h.data = 42;
    strcpy(h.name, "ALPHA\x01");
    rg_net_hello_pack(&h, b);
    CHECK(rg_net_hello_unpack(b, &g, err, sizeof err) == 0);
    CHECK(g.rules == h.rules && g.data == 42 && g.role == 1 && g.protocol == RG_NET_PROTOCOL);
    CHECK(!strcmp(g.name, "ALPHA?"));   /* control characters scrubbed */
    b[0] = 'X';
    CHECK(rg_net_hello_unpack(b, &g, err, sizeof err) < 0);
    rg_net_hello_pack(&h, b);
    b[12] = 7;   /* role 7 */
    CHECK(rg_net_hello_unpack(b, &g, err, sizeof err) < 0);
    return fails;
}

/* the bodies: TEAM, MATCH, CMD (with its tape and rule state) round trips; bad values refused */
static int t_messages(void)
{
    char err[160];
    rg_net_matchmsg m = {3, RG_MATCH_REMATCH, 1}, m2;
    uint8_t mb[RG_NET_MATCH_BYTES];
    rg_net_match_pack(&m, mb);
    CHECK(rg_net_match_unpack(mb, &m2, err, sizeof err) == 0 && m2.match == 3 && m2.what == RG_MATCH_REMATCH && m2.value == 1);
    m.what = 9;
    rg_net_match_pack(&m, mb);
    CHECK(rg_net_match_unpack(mb, &m2, err, sizeof err) < 0);
    m.what = RG_MATCH_FIRST;
    m.value = 2;
    rg_net_match_pack(&m, mb);
    CHECK(rg_net_match_unpack(mb, &m2, err, sizeof err) < 0);

    static rg_net_team t, t2;
    static uint8_t tb[RG_NET_TEAM_BYTES];
    memset(&t, 0, sizeof t);
    t.match = 1;
    t.count = 5;
    t.used = 0x1F;
    t.king = 2;
    t.extra = 3;
    for (int i = 0; i < 5; i++) {
        t.cells[i] = (uint8_t)(i | (i & 1 ? 0x80 : 0));
        memcpy(t.rec[i], "MANTIS", 6);
        t.rec[i][0x18] = (uint8_t)(1 + i);
        t.rec[i][0x1A] = (uint8_t)(200 + i);
    }
    rg_net_team_pack(&t, tb);
    CHECK(rg_net_team_unpack(tb, &t2, err, sizeof err) == 0);
    CHECK(!memcmp(&t, &t2, sizeof t));
    tb[4] = 6;   /* six members */
    CHECK(rg_net_team_unpack(tb, &t2, err, sizeof err) < 0);
    rg_net_team_pack(&t, tb);
    tb[5] = 5;   /* king out of range */
    CHECK(rg_net_team_unpack(tb, &t2, err, sizeof err) < 0);
    rg_net_team_pack(&t, tb);
    tb[8] = 7;   /* column 7 */
    CHECK(rg_net_team_unpack(tb, &t2, err, sizeof err) < 0);
    rg_net_team_pack(&t, tb);
    tb[16 + 0x18] = 0;   /* level 0 */
    CHECK(rg_net_team_unpack(tb, &t2, err, sizeof err) < 0);

    static rg_net_cmd c, c2;
    static uint8_t cb[RG_NET_MAX_BODY];
    memset(&c, 0, sizeof c);
    c.match = 2;
    c.seq = 7;
    c.turn = 4;
    c.kind = RG_CMD_SPECIAL;
    c.side = 1;
    c.piece = 3;
    c.mx = 2;
    c.my = 5;
    c.target_side = 0;
    c.target = 1;
    c.cx = 2;
    c.cy = 3;
    c.gx = c.gy = -1;
    c.special = 1;
    c.ntape = 3;
    c.tape_site[0] = RG_ROLL_RESIST;
    c.tape[0] = 0x7FFFFFFF;
    c.tape_site[1] = RG_ROLL_SPREAD;
    c.tape[1] = 12;
    c.tape_site[2] = RG_ROLL_POWER;
    c.tape[2] = 99;
    c.after.turn = 4;
    c.after.side = 1;
    for (int i = 0; i < 10; i++) {
        c.after.p[i].hp = (int16_t)(100 - i);
        c.after.p[i].maxhp = 120;
        c.after.p[i].x = (int8_t)(i % 5);
        c.after.p[i].y = (int8_t)(i / 5 * 5);
        c.after.p[i].status[i % 8] = 0x10;
        c.after.p[i].charges = 3;
    }
    uint32_t n = rg_net_cmd_pack(&c, cb, sizeof cb);
    CHECK(n == rg_net_cmd_bytes(3));
    CHECK(rg_net_cmd_unpack(cb, n, &c2, err, sizeof err) == 0);
    CHECK(c2.kind == RG_CMD_SPECIAL && c2.piece == 3 && c2.mx == 2 && c2.my == 5 && c2.target == 1 && c2.special == 1);
    CHECK(c2.ntape == 3 && c2.tape[0] == 0x7FFFFFFF && c2.tape_site[2] == RG_ROLL_POWER && c2.tape[2] == 99);
    char d[160];
    CHECK(rg_net_state_diff(&c.after, &c2.after, d, sizeof d) == 0);
    c2.after.p[8].hp = 1;
    CHECK(rg_net_state_diff(&c.after, &c2.after, d, sizeof d) == 1 && strstr(d, "Player 2 piece 3 hp"));
    CHECK(rg_net_cmd_unpack(cb, n - 1, &c2, err, sizeof err) < 0);   /* length != tape */
    cb[22] = RG_NET_TAPE_MAX + 1;
    CHECK(rg_net_cmd_unpack(cb, n, &c2, err, sizeof err) < 0);
    rg_net_cmd_pack(&c, cb, sizeof cb);
    cb[RG_NET_CMD_HEAD] = 0;   /* roll site 0 */
    CHECK(rg_net_cmd_unpack(cb, n, &c2, err, sizeof err) < 0);
    rg_net_cmd_pack(&c, cb, sizeof cb);
    cb[13] = 9;   /* move to column 9 */
    CHECK(rg_net_cmd_unpack(cb, n, &c2, err, sizeof err) < 0);
    rg_net_cmd_pack(&c, cb, sizeof cb);
    cb[10] = 1;   /* kind 1 (none) */
    CHECK(rg_net_cmd_unpack(cb, n, &c2, err, sizeof err) < 0);
    rg_net_cmd_pack(&c, cb, sizeof cb);
    cb[12] = 0xFF;   /* an attack without a piece */
    cb[10] = RG_CMD_ATTACK;
    CHECK(rg_net_cmd_unpack(cb, n, &c2, err, sizeof err) < 0);
    CHECK(rg_net_cmd_pack(&c, cb, 10) == 0);   /* too small a buffer */
    return fails;
}

static int t_address(void)
{
    char h[64];
    int p;
    CHECK(rg_net_parse_address("203.0.113.5:7491", h, sizeof h, &p) == 0 && !strcmp(h, "203.0.113.5") && p == 7491);
    CHECK(rg_net_parse_address(" 198.51.100.2 ", h, sizeof h, &p) == 0 && !strcmp(h, "198.51.100.2") && p == RG_NET_DEFAULT_PORT);
    CHECK(rg_net_parse_address("[::1]:80", h, sizeof h, &p) == 0 && !strcmp(h, "::1") && p == 80);
    CHECK(rg_net_parse_address("fe80::1", h, sizeof h, &p) == 0 && !strcmp(h, "fe80::1"));
    CHECK(rg_net_parse_address("my-pc.lan:7490", h, sizeof h, &p) == 0 && !strcmp(h, "my-pc.lan"));
    CHECK(rg_net_parse_address("host:0", h, sizeof h, &p) < 0);
    CHECK(rg_net_parse_address("host:70000", h, sizeof h, &p) < 0);
    CHECK(rg_net_parse_address("host:12x", h, sizeof h, &p) < 0);
    CHECK(rg_net_parse_address("", h, sizeof h, &p) < 0);
    CHECK(rg_net_parse_address("bad host", h, sizeof h, &p) < 0);
    CHECK(rg_net_parse_address("a;rm", h, sizeof h, &p) < 0);
    return fails;
}

/* two sockets on 127.0.0.1 in one process: a message each way, then a malformed frame */
static int t_loopback(void)
{
    char err[160];
    int base = 47000 + (int)(rg_net_now_ms() % 1000), port = 0;
    rg_net_sock *l = NULL;
    for (int k = 0; k < 20 && !l; k++) {
        port = base + k * 7;
        l = rg_net_sock_listen_local(port, err, sizeof err);
    }
    if (!l) {
        fprintf(stderr, "listen: %s\n", err);
        return 1;
    }
    rg_net_sock *c = rg_net_sock_connect("127.0.0.1", port, 3000, err, sizeof err);
    CHECK(c != NULL);
    if (!c) return fails;
    rg_net_sock *a = rg_net_sock_accept(l, 3000, err, sizeof err);
    CHECK(a != NULL);
    if (!a) return fails;
    rg_net_matchmsg mm = {1, RG_MATCH_FIRST, 1};
    uint8_t ib[RG_NET_MATCH_BYTES];
    rg_net_match_pack(&mm, ib);
    CHECK(rg_net_send_msg(c, RG_MSG_MATCH, ib, sizeof ib) == 0);
    CHECK(rg_net_send_msg(c, RG_MSG_PING, NULL, 0) == 0);
    rg_net_msg m;
    int got = 0;
    for (int k = 0; k < 200 && got < 2; k++) {
        CHECK(rg_net_sock_pump(c, 0, err, sizeof err) == 0);
        CHECK(rg_net_sock_pump(a, 10, err, sizeof err) == 0);
        while (rg_net_peek_msg(a, &m, err, sizeof err) == 1) {
            if (got == 0) {
                rg_net_matchmsg o;
                CHECK(m.type == RG_MSG_MATCH && rg_net_match_unpack(m.body, &o, err, sizeof err) == 0 && o.value == 1);
            } else
                CHECK(m.type == RG_MSG_PING);
            rg_net_msg_done(a, &m);
            got++;
        }
    }
    CHECK(got == 2);
    /* malformed: unknown type 0x7777 with a huge length -> protocol error, never a read */
    uint8_t bad[8] = {0x77, 0x77, 0, 0, 0xFF, 0xFF, 0xFF, 0x7F};
    CHECK(rg_net_sock_send(a, bad, 8) == 0);
    int perr = 0;
    for (int k = 0; k < 200 && !perr; k++) {
        rg_net_sock_pump(a, 0, err, sizeof err);
        rg_net_sock_pump(c, 10, err, sizeof err);
        perr = rg_net_peek_msg(c, &m, err, sizeof err) < 0;
    }
    CHECK(perr);
    /* a known type with the wrong length is refused too */
    rg_net_sock_close(c);
    c = rg_net_sock_connect("127.0.0.1", port, 3000, err, sizeof err);
    rg_net_sock *a2 = rg_net_sock_accept(l, 3000, err, sizeof err);
    CHECK(c && a2);
    if (c && a2) {
        uint8_t bad2[12] = {RG_MSG_MATCH, 0, 0, 0, 4, 0, 0, 0, 1, 2, 3, 4};
        rg_net_sock_send(a2, bad2, sizeof bad2);
        perr = 0;
        for (int k = 0; k < 200 && !perr; k++) {
            rg_net_sock_pump(a2, 0, err, sizeof err);
            rg_net_sock_pump(c, 10, err, sizeof err);
            perr = rg_net_peek_msg(c, &m, err, sizeof err) < 0;
        }
        CHECK(perr);
        /* the peer closing is reported as a lost connection */
        rg_net_sock_close(a2);
        a2 = NULL;
        int lost = 0;
        for (int k = 0; k < 200 && !lost; k++) lost = rg_net_sock_pump(c, 10, err, sizeof err) < 0;
        CHECK(lost);
    }
    rg_net_sock_close(a2);
    rg_net_sock_close(c);
    rg_net_sock_close(a);
    /* the non-blocking connect of the menus: begin, poll until connected */
    {
        rg_net_connecting *cc = rg_net_connect_begin("127.0.0.1", port, err, sizeof err);
        CHECK(cc != NULL);
        rg_net_sock *got = NULL, *acc = NULL;
        int r = 0;
        for (int k = 0; k < 300 && r == 0; k++) {
            if (!acc) acc = rg_net_sock_accept(l, 0, err, sizeof err);
            r = rg_net_connect_poll(cc, 0, &got, err, sizeof err);
            if (r == 0) rg_net_sleep_ms(10);
        }
        if (r != 1) fprintf(stderr, "connect_poll: %d %s\n", r, err);
        CHECK(r == 1 && got != NULL);
        rg_net_sock_close(got);
        rg_net_sock_close(acc);
        /* nobody listening: the poll fails (refused) within a few seconds */
        rg_net_sock_close(l);
        l = NULL;
        cc = rg_net_connect_begin("127.0.0.1", port, err, sizeof err);
        r = 0;
        for (int k = 0; k < 800 && r == 0 && cc; k++) {
            r = rg_net_connect_poll(cc, 0, &got, err, sizeof err);
            if (r == 0) rg_net_sleep_ms(10);
        }
        CHECK(!cc || r == -1);
    }
    rg_net_sock_close(l);
    return fails;
}

int main(int argc, char **argv)
{
    if (argc < 2) return 2;
    int r = -1;
    if (!strcmp(argv[1], "frames")) r = t_frames();
    else if (!strcmp(argv[1], "messages")) r = t_messages();
    else if (!strcmp(argv[1], "address")) r = t_address();
    else if (!strcmp(argv[1], "loopback")) r = t_loopback();
    if (r < 0) {
        fprintf(stderr, "unknown test %s\n", argv[1]);
        return 2;
    }
    printf("%s: %s\n", argv[1], r ? "FAIL" : "PASS");
    return r ? 1 : 0;
}
