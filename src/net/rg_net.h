/* SPDX-License-Identifier: CC0-1.0 */
/* rg_net: the transport of the online Insectron 2-Player Battle (lane insnet 2026-11-12,
 * docs/INSECTRON-VERSUS.md "Online 2-Player Battle").
 *
 * Two layers, all plain C, no dependency beyond the OS socket API (Winsock / BSD):
 *   sockets     rg_net_sock_*: one TCP connection, non-blocking, TCP_NODELAY
 *   messages    rg_net_msg_*: framing (8-byte header + body), every type with an exact or
 *               bounded body size; anything else is a protocol error; pure (de)serialisers
 *               of every body (unit-tested)
 * The session layer (src/game/rg_insnet.c) builds on these.  Nothing here opens a socket
 * unless asked to: no listener, no lookup, no traffic in a normal run. */
#ifndef RG_NET_H
#define RG_NET_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------ sockets */
#define RG_NET_DEFAULT_PORT 7490

typedef struct rg_net_sock rg_net_sock;

/* WSAStartup once (Windows); 0 ok */
int rg_net_sock_init(void);
/* listen on all IPv4 + IPv6 addresses of this machine (dual stack where available); NULL
 * and err filled on failure */
rg_net_sock *rg_net_sock_listen(int port, char *err, size_t cap);
/* the same on 127.0.0.1 only: for tests and same-machine sessions.  A loopback-only listener
 * does not raise the Windows Defender Firewall prompt, so test runs from new exe paths stay quiet */
rg_net_sock *rg_net_sock_listen_local(int port, char *err, size_t cap);
/* accept one connection within timeout_ms (0 = poll); returns the connection or NULL
 * (err[0] = 0 when it simply timed out) */
rg_net_sock *rg_net_sock_accept(rg_net_sock *listener, int timeout_ms, char *err, size_t cap);
/* connect to host:port (name or address) within timeout_ms */
rg_net_sock *rg_net_sock_connect(const char *host, int port, int timeout_ms, char *err, size_t cap);
/* the same without blocking: begin (NULL + err on a bad address), then poll every frame:
 * 1 connected (*out = the connection), 0 still trying, -1 failed (err).  The begin object is
 * freed by the poll that returns 1 or -1, or by rg_net_connect_cancel. */
typedef struct rg_net_connecting rg_net_connecting;
rg_net_connecting *rg_net_connect_begin(const char *host, int port, char *err, size_t cap);
int rg_net_connect_poll(rg_net_connecting *c, int timeout_ms, rg_net_sock **out, char *err, size_t cap);
void rg_net_connect_cancel(rg_net_connecting *c);
void rg_net_sock_close(rg_net_sock *s);
/* queue bytes (never blocks; the queue is flushed by rg_net_sock_pump) */
int rg_net_sock_send(rg_net_sock *s, const void *p, size_t n);
/* move bytes both ways without blocking; wait up to timeout_ms for readability when there
 * is nothing to do.  Returns 0, or -1 when the connection is gone (err filled). */
int rg_net_sock_pump(rg_net_sock *s, int timeout_ms, char *err, size_t cap);
/* received bytes not consumed yet */
const uint8_t *rg_net_sock_rx(rg_net_sock *s, size_t *n);
void rg_net_sock_consume(rg_net_sock *s, size_t n);
/* bytes still queued for sending */
size_t rg_net_sock_tx_pending(const rg_net_sock *s);
/* this machine's IPv4 addresses for the host screen ("a.b.c.d" each, at most max); count */
int rg_net_local_addresses(char out[][48], int max);
/* "host:port", "[v6]:port", "host" (default port) -> host, port; 0 ok */
int rg_net_parse_address(const char *in, char *host, size_t cap, int *port);

/* ----------------------------------------------------------------- messages */
/* Protocol 2 (lane insnet2 2026-11-16): command + outcome relay.  Each PC runs its own battle; the
 * side to move sends each committed command with the outcome rolls its game drew, and the other
 * PC replays it with those rolls.  Protocol 1 (lock-step pads in a relaunched session process) is
 * gone: a protocol-1 peer is refused at HELLO. */
#define RG_NET_PROTOCOL 2
#define RG_NET_MAX_BODY 1024u

enum {
    RG_MSG_HELLO = 1,   /* rg_net_hello */
    RG_MSG_TEAM = 2,    /* one side's team, sent when that player finished setting it up */
    RG_MSG_READY = 4,   /* the menus' "go": both answered "Start the battle?" with Yes */
    RG_MSG_CMD = 5,     /* one command of the side to move + its outcome rolls + rule state after it */
    RG_MSG_MATCH = 6,   /* small decisions: victory condition, first turn, rematch answer */
    RG_MSG_BYE = 7,
    RG_MSG_PING = 8,
    RG_MSG_COUNT_
};

/* BYE reasons */
enum {
    RG_BYE_QUIT = 1,      /* the player left (closed the game, backed out) */
    RG_BYE_DONE = 2,      /* the session ended normally (no rematch) */
    RG_BYE_DESYNC = 3,    /* the rule states differ after a command */
    RG_BYE_MISMATCH = 4,  /* protocol / rules / data do not fit */
    RG_BYE_ERROR = 5,     /* protocol error or local failure */
};

typedef struct rg_net_hello {
    char magic[8];          /* "RGINSNET" */
    uint32_t protocol;      /* RG_NET_PROTOCOL */
    uint32_t role;          /* 0 host (Player 1), 1 join (Player 2) */
    uint64_t rules;         /* battle-rules id (rg_insnet.c RG_INSNET_RULES): same rules and roll sites */
    uint64_t data;          /* game data fingerprint (the disc's data/MANIFEST.tsv) */
    char name[16];          /* player label, printable ASCII, NUL padded */
} rg_net_hello;

typedef struct rg_net_msg {
    uint16_t type;
    uint32_t len;
    const uint8_t *body;    /* points into the receive buffer: valid until consumed */
} rg_net_msg;

/* append one message (header + body) to the socket's send queue */
int rg_net_send_msg(rg_net_sock *s, uint16_t type, const void *body, uint32_t len);
/* look at the next complete message: 1 = msg filled, 0 = incomplete, -1 = protocol error
 * (unknown type, body too long or of the wrong size for its type; err filled).  The caller
 * calls rg_net_msg_done(s, &msg) when it has used the body. */
int rg_net_peek_msg(rg_net_sock *s, rg_net_msg *msg, char *err, size_t cap);
void rg_net_msg_done(rg_net_sock *s, const rg_net_msg *msg);
/* pure: validate a header + body length pair (exposed for the tests); 0 ok */
int rg_net_check_len(uint16_t type, uint32_t len, char *err, size_t cap);

#define RG_NET_HELLO_BYTES 48
void rg_net_hello_pack(const rg_net_hello *h, uint8_t out[RG_NET_HELLO_BYTES]);
int rg_net_hello_unpack(const uint8_t in[RG_NET_HELLO_BYTES], rg_net_hello *h, char *err, size_t cap);

/* MATCH: a small decision of match `match` (1-based count of matches in the session) */
enum { RG_MATCH_VICTORY = 1, RG_MATCH_FIRST = 2, RG_MATCH_REMATCH = 3 };
#define RG_NET_MATCH_BYTES 12
typedef struct rg_net_matchmsg {
    uint32_t match;
    uint32_t what;          /* RG_MATCH_*: VICTORY value 0 = defeat the king, 1 = defeat all;
                             * FIRST value = the side that moves first; REMATCH value 0 = yes, 1 = no */
    uint32_t value;
} rg_net_matchmsg;
void rg_net_match_pack(const rg_net_matchmsg *m, uint8_t out[RG_NET_MATCH_BYTES]);
int rg_net_match_unpack(const uint8_t in[RG_NET_MATCH_BYTES], rg_net_matchmsg *m, char *err, size_t cap);

/* TEAM: the members a player chose (lossless 36-byte pool records, not the password) */
#define RG_NET_INSECT_BYTES 36
#define RG_NET_TEAM_BYTES (16 + 5 * RG_NET_INSECT_BYTES)
typedef struct rg_net_team {
    uint32_t match;
    uint8_t count;          /* team slots (5) */
    uint8_t used;           /* bit i: slot i holds a member (piece i) */
    uint8_t king;           /* piece index of the king, 0xFF = none (defeat all) */
    uint8_t extra;          /* the team's +0x98C byte (InsectTeamBuild's roll) */
    uint8_t cells[5];       /* TeamSlot layout cells: column | 0x80 = back row */
    uint8_t rec[5][RG_NET_INSECT_BYTES];   /* insect records +0x00..+0x23 */
} rg_net_team;
void rg_net_team_pack(const rg_net_team *t, uint8_t out[RG_NET_TEAM_BYTES]);
int rg_net_team_unpack(const uint8_t in[RG_NET_TEAM_BYTES], rg_net_team *t, char *err, size_t cap);

/* CMD: one command.  Pieces are (side, slot 0..4); cells are board cells (x 0..4, y 0..6), -1 = none.
 * The tape is the raw generator values the actor's outcome sites drew, in call order. */
enum {
    RG_CMD_ATTACK = 2,
    RG_CMD_SPECIAL = 3,
    RG_CMD_WAIT = 4,        /* (only after a move) */
    RG_CMD_END = 5,         /* End Turn with pieces left */
    RG_CMD_GIVEUP = 6,
};
enum { RG_ROLL_HIT = 1, RG_ROLL_CRIT = 2, RG_ROLL_RESIST = 3, RG_ROLL_SPREAD = 4, RG_ROLL_POWER = 5, RG_ROLL_SITES_ };
#define RG_NET_TAPE_MAX 64
#define RG_NET_PIECE_BYTES 20
#define RG_NET_STATE_BYTES (4 + 10 * RG_NET_PIECE_BYTES)
#define RG_NET_CMD_HEAD 28
typedef struct rg_net_piece_state {
    uint8_t status[8];      /* the piece's status bit array */
    int16_t hp, maxhp, str, def;
    int8_t x, y;            /* board cell, -1 = off the board */
    int8_t charges;         /* special charges */
    uint8_t pad;
} rg_net_piece_state;
typedef struct rg_net_state {
    int16_t turn;           /* turn counter */
    uint8_t side;           /* side to move */
    uint8_t pad;
    rg_net_piece_state p[10];   /* side 0 pieces 0..4, then side 1 pieces 0..4 */
} rg_net_state;
typedef struct rg_net_cmd {
    uint32_t match, seq;    /* seq: 1-based per match and sender */
    int16_t turn;
    uint8_t kind;           /* RG_CMD_* */
    uint8_t side;           /* the acting side */
    int8_t piece;           /* acting piece slot, -1 = none (END / GIVEUP) */
    int8_t mx, my;          /* the piece moved to this cell first (a committed move), -1 = no move */
    int8_t target_side, target;   /* target piece, -1 = none */
    int8_t cx, cy;          /* the action's target cell (special: cursor page 0xD), -1 = none */
    int8_t gx, gy;          /* a special's ground cell (battle +0x5EE9 / +0x5EEA) */
    int8_t special;         /* row in the user's special-move list, -1 = none */
    uint8_t ntape;
    uint8_t tape_site[RG_NET_TAPE_MAX];
    uint32_t tape[RG_NET_TAPE_MAX];
    rg_net_state after;     /* the rule state right after the command */
} rg_net_cmd;
/* bytes of a packed CMD (exact, by its tape length) */
uint32_t rg_net_cmd_bytes(unsigned ntape);
uint32_t rg_net_cmd_pack(const rg_net_cmd *c, uint8_t *out, size_t cap);   /* bytes written, 0 = too small */
int rg_net_cmd_unpack(const uint8_t *in, uint32_t len, rg_net_cmd *c, char *err, size_t cap);
void rg_net_state_pack(const rg_net_state *s, uint8_t out[RG_NET_STATE_BYTES]);
void rg_net_state_unpack(const uint8_t in[RG_NET_STATE_BYTES], rg_net_state *s);
/* the first difference between two states as text ("Player 2 piece 3 hp 40 / 35"); 0 = equal */
int rg_net_state_diff(const rg_net_state *a, const rg_net_state *b, char *out, size_t cap);

/* ------------------------------------------------------------ small helpers */
uint64_t rg_net_fnv64(uint64_t h, const void *p, size_t n);   /* FNV-1a; h = 0 starts */
void rg_net_sleep_ms(int ms);
uint64_t rg_net_now_ms(void);

#ifdef __cplusplus
}
#endif
#endif
