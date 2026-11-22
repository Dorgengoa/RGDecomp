/* SPDX-License-Identifier: CC0-1.0 */
/* Online Insectron 2-Player Battle: the session layer (lane insnet2 2026-11-16, replacing lane
 * insnet's lock-step session; docs/INSECTRON-VERSUS.md section 8).
 *
 * The model is an ordinary turn-based multiplayer game:
 *   - each PC runs its own battle (kind 3, the retail 2-Player Battle) with global sides: the
 *     host is Player 1 (side 0), the joiner Player 2 (side 1); only "which side is local" differs;
 *   - each player sets up their own side (5 Insectors, layout, king) from their own save at the
 *     same time; the finished team travels as raw pool records (TEAM) and is placed on the other
 *     PC without input;
 *   - the host picks the victory condition and tosses the coin for the first turn (MATCH);
 *   - on a turn, the side to move commits commands with the game's own menus; each committed
 *     command travels with the outcome rolls its game drew (CMD: hit, critical, resist /
 *     status, spread and power of area damage) and the rule state right after it; the other PC
 *     replays the command through the same primitives the game's CPU turn uses and hands those
 *     rolls to the same outcome sites instead of rolling.  Cosmetic randomness may differ;
 *   - after every command both compare the rule state (pieces, HP, statuses, cells, turn): a
 *     difference ends the match with a message (desync);
 *   - rematch only when both say Yes; a lost connection, a peer that leaves or a desync ends
 *     the match on the spot and returns to the Insectron menu.  No memory card is written.
 * The way in (host / join, loading your own data, "Start the battle?") is rg_insnet_ui.c; the
 * transport is src/net/rg_net.[ch]; the battle reaches this file through generated overrides
 * (tools/net/gen_insect_overrides.py): prologue hooks of twelve flow functions, the four outcome
 * roll sites, the Auto-Layout pick (tests), a SetState tap and the cursor's input gate. */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host.h"
#include "rg_insnet.h"
#include "rg_net.h"
#include "rg_runtime.h"

/* the battle rules both PCs must share: bump when an outcome site, a hook or the meaning of a
 * command changes (HELLO compares it; the build itself may differ between the two PCs) */
#define RG_INSNET_RULES 0x494E53320001ull   /* "INS2" v1 */

/* ------------------------------------------------------------- game symbols */
/* (prototypes as game/include/port/game_protos.h; game memory holds 4-byte pointers on every arch) */
extern uint32_t D_004810C4[];   /* the game's VBlank counter */
extern uint32_t D_0047E254[];   /* the overlay loaded: 5 = INSECT (battle), 6 = INSMENU */
extern uint32_t D_004840D8;     /* the item-def tables (InsectTeamCodeDecode_431570) */
void *GetGameData_1fede0(void);
int InsectBattleGet_31a8d0(void);
void *RecordGetPayloadIfKind1E_430b70(void *);
void *ItemDefFindInsect_40c690(int, int, int);
void Srand_1336f8(unsigned int);
int Rand_133710(void);
void UiWindowFrameLayoutMaybe_392bb0(int, void *, int, int, int);
void InsectUiWindowFillSetSizeMaybe_3938f0(void *, void *, float, float);
void *UiFindWidget_290460(void *, int);
void *UiSetTextString_28f510(int, int, int, int);
void *UiSetTextPos_28f5d0(int, int, int, int, int);
int UiSetWidgetVisible_290010(void *, int, int, int);
void *UiSetWidgetPos_290f60(int, int, int, int);
void *UiSetWidgetAlpha_2907a0(int, int, float);
void UiFadeWidgetAlpha_290690(void *, int, float, float, float);
float UiGetWidgetAlpha_290770(int, int);
void UiUpdateWidgets_2913a0(void *);
int insect_InsectMsgTextWidth_512ab0(int, int, int);
int insect_InsectBattleGetState_50d6f0(void *, int);
int insect_InsectBattleGetStep_50d6a0(void *, int);
void insect_InsectBattleSetState_50d8c0(void *, int, int, int);
void insect_InsectBattleSetStep_50d7a0(void *, int, int, int);
int insect_InsectBattleTestFlag_50da40(void *, int);
void insect_InsectBattleSetFlag_50dad0(void *, int);
void insect_InsectBattleClearFlag_50da90(void *, int);
void *insect_InsectTeamGetPiece_5138d0(void *, int);
int insect_InsectPieceSetStatus_5132d0(void *, int);
int insect_InsectPieceTestStatus_513280(void *, int);
int insect_InsectBoardFindPiece_4ee190(void *, int, void *, void *);
int insect_InsectBoardGetPiece_4ee9a0(void *, short, short);
int insect_InsectBoardMovePiece_4ed8f0(void *, int, int, int, int);
void insect_InsectBoardCalcMoveRangeAt_4ed4a0(int, short, short);
int insect_InsectBoardIsMovable_4ee930(void *, long long, long long);
void *insect_InsectCursorSetFindPage_511e60(void *, int);
void insect_InsectCursorSetPageSetCell_511c20(void *, void *, signed char, signed char);
int insect_InsectCursorSetSetSize_511bd0(void *, int, int);
int insect_InsectCursorSetPopPage_511ca0(void *);
void insect_InsectTeamMarkAllActed_513540(void *, int);
void insect_InsectTeamSlotSetName_5140f0(void *, int);
void insect_InsectTeamSlotInit_514240(void *);
void insect_InsectTeamReset_513d00(void *, float);
void insect_InsectTeamSetSide_513cf0(void *, unsigned char);
void insect_InsectTeamBuild_513920(void *, void *, int, int);
void *insect_InsectMsgGet_512b70(void *, int);
void *insect_InsectAbilityTableCollect_51cef0(void *, int, int, int, int);
int insect_InsectAbilityTableGetMatchCount_51cee0(void *);
int insect_InsectPieceIsKing_514b00(void *);
void *insect_InsectBoardCalcAttackRange_4ec720(void *, void *, void *, short, short);
void *insect_InsectBoardMarkAdjacentTargets_4ecf80(void *, void *, short, short);

static uint8_t *gp(uint32_t a) { return (uint8_t *)(uintptr_t)a; }
static uint32_t ga(const void *p) { return (uint32_t)(uintptr_t)p; }
#define O8(o, off) (*(uint8_t *)((uint8_t *)(o) + (off)))
#define OS8(o, off) (*(int8_t *)((uint8_t *)(o) + (off)))
#define O16(o, off) (*(int16_t *)((uint8_t *)(o) + (off)))
#define O32(o, off) (*(uint32_t *)((uint8_t *)(o) + (off)))

/* battle object (insect_InsectBattleGet, docs: out/insnet2/BATTLE-RESEARCH.md section 1) */
enum {
    B_UI_A = 0x878, B_UI_B = 0x87C, B_TEAM = 0x35F8, B_TEAM_STRIDE = 0x994, B_SLOT = 0x4920, B_BOARD = 0x4960,
    B_CURSOR = 0x4F90, B_CFLAGS = 0x4FBC, B_EVENTS = 0x4FC0, B_UIG = 0x5054, B_MSG = 0x506C, B_ABIL = 0x50E8,
    B_SPECIAL = 0x5B18, B_MOVING = 0x5B1C, B_ATK = 0x5B20, B_DEF = 0x5B24, B_ACT = 0x5B28, B_TGT = 0x5B2C,
    B_SCRW = 0x5DA0, B_SCRH = 0x5DA4, B_KIND = 0x5DA8, B_TURN = 0x5DD2, B_GROUNDX = 0x5EE9, B_GROUNDY = 0x5EEA,
    B_SIDE = 0x5EF1, B_RM_ANS = 0x5FC3, B_RM_PEND = 0x5FC4, B_RM_STEP = 0x5FC2, B_TSCALE = 0x5FC8,
};
/* kind-1E record ("2-Player session", RecordPayloadInitKind1E_432370) */
enum { R_BITS = 0x04, R_COUNT = 0x0D, R_POOL = 0x10, R_POOL_STRIDE = 0x258, R_REC = 0x28, R_PAD1 = 0x4C6 };

static uint8_t *team_of(uint8_t *o, int side) { return o + B_TEAM + side * B_TEAM_STRIDE; }
static uint8_t *piece_of(uint8_t *o, int side, int i) { return (uint8_t *)insect_InsectTeamGetPiece_5138d0(team_of(o, side), i); }
static int gstate(uint8_t *o, int l) { return insect_InsectBattleGetState_50d6f0(o, l); }
static int gstep(uint8_t *o, int l) { return insect_InsectBattleGetStep_50d6a0(o, l); }
static void sstate(uint8_t *o, int v, int l) { insect_InsectBattleSetState_50d8c0(o, v, l, -1); }
static void sstep(uint8_t *o, int v, int l) { insect_InsectBattleSetStep_50d7a0(o, v, l, -1); }
static int tflag(uint8_t *o, int k) { return insect_InsectBattleTestFlag_50da40(o, k) != 0; }
static void set_side_bit(uint8_t *o, int side)
{
    if (side) O8(o, B_CFLAGS) |= 1;
    else O8(o, B_CFLAGS) &= 0xFE;
}
static uint8_t *payload1e(void)
{
    uint8_t *g = (uint8_t *)GetGameData_1fede0();
    return g ? (uint8_t *)RecordGetPayloadIfKind1E_430b70(gp(O32(g, 0x24))) : NULL;
}

/* ------------------------------------------------------------------ options */
static struct {
    int host_port;              /* --net-host PORT: the Online Battle row hosts at once */
    int local;                  /* --net-local or RG_NET_LOCAL=1: listen on 127.0.0.1 only */
    char join[300];             /* --net-join ADDR[:PORT]: the Online Battle row calls at once */
    char input[1024];           /* --net-input SCRIPT: the local pad from an event-anchored script */
    char log[1024];             /* --net-log FILE */
    char name[16];
    int exit_at_end;            /* --net-exit-at-end: stop the process when the session is over */
    int any;
} O;
static int g_menu_port = RG_NET_DEFAULT_PORT;   /* --net-port */

int rg_insnet_arg(const char *a, const char *v)
{
    if (!strncmp(a, "--net-", 6)) O.any = 1;
    if (!strcmp(a, "--net-local")) {
        O.local = 1;
        return 1;
    }
    if (!strcmp(a, "--net-exit-at-end")) {
        O.exit_at_end = 1;
        return 1;
    }
    if (!v) return strncmp(a, "--net-", 6) ? 0 : -1;
    if (!strcmp(a, "--net-host")) {
        O.host_port = atoi(v);
        if (O.host_port <= 0 || O.host_port > 65535) return -1;
        g_menu_port = O.host_port;
    } else if (!strcmp(a, "--net-join")) snprintf(O.join, sizeof O.join, "%s", v);
    else if (!strcmp(a, "--net-input")) snprintf(O.input, sizeof O.input, "%s", v);
    else if (!strcmp(a, "--net-log")) snprintf(O.log, sizeof O.log, "%s", v);
    else if (!strcmp(a, "--net-name")) snprintf(O.name, sizeof O.name, "%s", v);
    else if (!strcmp(a, "--net-port")) {
        g_menu_port = atoi(v);
        if (g_menu_port <= 0 || g_menu_port > 65535) return -1;
    } else
        return strncmp(a, "--net-", 6) ? 0 : -1;
    return 2;
}

int rg_insnet_menu_port(void)
{
    const char *e = getenv("RG_NET_PORT");
    if (g_menu_port == RG_NET_DEFAULT_PORT && e && atoi(e) > 0 && atoi(e) <= 65535) return atoi(e);
    return g_menu_port;
}

int rg_insnet_local(void)
{
    const char *e = getenv("RG_NET_LOCAL");
    return O.local || (e && e[0] == '1');
}

int rg_insnet_wanted(void) { return O.any; }

/* the command line's role for the Online Battle row: 0 host, 1 join, -1 ask (the stadium's dialog) */
int rg_insnet_cli_role(const char **join_addr)
{
    if (join_addr) *join_addr = O.join;
    if (O.join[0]) return 1;
    if (O.host_port) return 0;
    return -1;
}

uint64_t rg_insnet_rules_id(void) { return RG_INSNET_RULES; }

/* the game data both peers must share: the extraction's own manifest (data/MANIFEST.tsv: every file
 * of the disc with its hash, docs/EXTRACT.md), line ends normalised; 0 without one */
uint64_t rg_insnet_data_id(void)
{
    static uint64_t id;
    static int done;
    if (done) return id;
    done = 1;
    const rg_runtime_config *c = rg_runtime_get_config();
    const char *d = c && c->data_dir ? c->data_dir : getenv("RG_DATA");
    char mp[1200];
    snprintf(mp, sizeof mp, "%s/MANIFEST.tsv", d && *d ? d : "data");
    FILE *f = fopen(mp, "rb");
    if (!f) return id;
    uint64_t h = rg_net_fnv64(0, "manifest", 8);
    int ch;
    while ((ch = fgetc(f)) != EOF)
        if (ch != '\r') {
            uint8_t b = (uint8_t)ch;
            h = rg_net_fnv64(h, &b, 1);
        }
    fclose(f);
    id = h;
    return id;
}

/* ------------------------------------------------------------------ state */
#define QMAX 16
enum { RP_IDLE, RP_MOVING, RP_ACT, RP_SPLOAD, RP_ACTING };
enum { BN_OFF, BN_CENTER, BN_TOP };

static struct {
    int on;                     /* a session: connected and past the menus' "go" */
    int role;                   /* 0 host = side 0, 1 join = side 1 */
    rg_net_sock *sock;
    int ended;                  /* the session is over (reason in why) */
    int notice;                 /* the Insectron menu should say why (lost, left, desync) */
    int done;                   /* back in the Insectron menu after the session */
    char why[200];
    int in_battle;              /* the battle overlay ran since the go */
    int exit_req;               /* --net-exit-at-end: stop now */
    uint64_t ended_field;
    FILE *log;
    uint64_t last_rx_ms, last_tx_ms;
    /* this match (1-based, a rematch counts on) */
    uint32_t match;
    int setup_started;          /* the local team setup began (the side is ours) */
    int team_sent, placing, remote_placed;
    rg_net_team peer_team;      /* .match = the match it is for (0 = none) */
    int victory_sent, first_sent, first_timer, rm_sent, rm_timer;
    uint32_t victory_got, first_got, rm_got;   /* the match each decision is for (0 = none) */
    int victory_val, first_side, rm_peer;
    int abort_timer;            /* frames the "connection lost" banner stays before leaving */
    int aborting;
    /* commands: ours */
    uint32_t send_seq, recv_seq;
    int infl;                   /* a local action is between its commit and its end */
    rg_net_cmd cur;
    int8_t lastx[5], lasty[5];  /* our pieces' cells at the last command (moves ride the next one) */
    int8_t last_valid;
    int turn_marked;            /* the "myturn" event was emitted for this turn */
    /* commands: theirs */
    rg_net_cmd q[QMAX];
    int qh, qn;
    int rp;                     /* RP_* */
    rg_net_cmd rc;
    int tape_pos;
    /* banner */
    int banner;                 /* BN_* */
    char banner_text[160];
    int banner_timer;
} S;

static char g_text[200];        /* the banner's text (read by the game's text widget each frame) */

static void slog(const char *fmt, ...)
{
    char b[600];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    fprintf(stderr, "rg_insnet: %s\n", b);
    if (S.log) {
        fprintf(S.log, "%u %s\n", D_004810C4[0], b);
        fflush(S.log);
    }
}

int rg_insnet_session(void) { return S.on; }
int rg_insnet_active(void) { return S.on && !S.ended; }
const char *rg_insnet_end_reason(void) { return S.why; }

/* -------------------------------------------------- test hooks (anchored script) */
/* Events (with the game VBlank they fired at) anchor the --net-input script and the
 * $RG_INSNET_SHOTS screenshots: online, found, battle, victory, teamsel, coin, myturn, theirturn,
 * rematch, lost, menu. */
#define EV_MAX 64
static struct {
    char name[16];
    uint32_t at[EV_MAX];
    int n;
} g_ev[16];
static int g_nev;

void rg_insnet_event(const char *name)
{
    int i;
    for (i = 0; i < g_nev; i++)
        if (!strcmp(g_ev[i].name, name)) break;
    if (i == g_nev) {
        if (g_nev == 16) return;
        snprintf(g_ev[g_nev++].name, sizeof g_ev[0].name, "%s", name);
    }
    if (g_ev[i].n < EV_MAX) g_ev[i].at[g_ev[i].n++] = D_004810C4[0];
    slog("event %s #%d", name, g_ev[i].n);
}

/* the VBlank of the n-th (1-based) `name` event; 0 = not yet */
static uint32_t ev_at(const char *name, int n)
{
    for (int i = 0; i < g_nev; i++)
        if (!strcmp(g_ev[i].name, name)) return n >= 1 && n <= g_ev[i].n ? g_ev[i].at[n - 1] : 0;
    return 0;
}

typedef struct key_line {
    char ev[16];                /* "" = absolute VBlank */
    int n;
    uint32_t first, last;
    uint16_t buttons;
} key_line;
static key_line *g_keys;
static int g_nkeys;

static int btn_bit(const char *name)
{
    static const char *const names[16] = {"L2", "R2", "L1", "R1", "TRIANGLE", "CIRCLE", "CROSS", "SQUARE",
                                          "SELECT", "L3", "R3", "START", "UP", "RIGHT", "DOWN", "LEFT"};
    for (int i = 0; i < 16; i++)
        if (!strcmp(name, names[i])) return 1 << i;
    return -1;
}

/* "first last KEY[+KEY]" / "vbl KEY" lines; "@EVENT[:N]" starts a segment keyed from that event */
static int load_script(const char *path, char *err, size_t cap)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        snprintf(err, cap, "cannot read %s", path);
        return -1;
    }
    static key_line table[8192];   /* static: no heap use before rg_runtime_init */
    g_keys = table;
    char line[512], ev[16] = "";
    int ln = 0, evn = 1;
    while (fgets(line, sizeof line, f)) {
        ln++;
        char *h = strchr(line, '#');
        if (h) *h = 0;
        char *tok[4];
        int nt = 0;
        for (char *t = strtok(line, " \t\r\n"); t && nt < 4; t = strtok(NULL, " \t\r\n")) tok[nt++] = t;
        if (!nt) continue;
        if (tok[0][0] == '@') {
            char *c = strchr(tok[0], ':');
            evn = c ? atoi(c + 1) : 1;
            if (c) *c = 0;
            snprintf(ev, sizeof ev, "%s", tok[0] + 1);
            continue;
        }
        if (nt < 2 || nt > 3 || g_nkeys >= (int)(sizeof table / sizeof table[0])) {
            snprintf(err, cap, "%s:%d: want 'first last KEYS'", path, ln);
            fclose(f);
            return -1;
        }
        key_line *k = &g_keys[g_nkeys];
        snprintf(k->ev, sizeof k->ev, "%s", ev);
        k->n = evn;
        k->first = (uint32_t)strtoul(tok[0], NULL, 0);
        k->last = nt == 3 ? (uint32_t)strtoul(tok[1], NULL, 0) : k->first;
        k->buttons = 0;
        char keys[128];
        snprintf(keys, sizeof keys, "%s", tok[nt - 1]);
        for (char *t = strtok(keys, "+"); t; t = strtok(NULL, "+")) {
            int b = btn_bit(t);
            if (b < 0) {
                snprintf(err, cap, "%s:%d: unknown button %s", path, ln, t);
                fclose(f);
                return -1;
            }
            k->buttons |= (uint16_t)b;
        }
        g_nkeys++;
    }
    fclose(f);
    return 0;
}

/* one Cross press the session makes itself (rg_insnet_press_cross): the retail "Are you ready to
 * start the battle?" after both players already said Yes to "Start the battle?" */
static uint32_t g_press_from, g_press_to;
static int g_hook_tmp;

static void script_pad(void *user, int port, uint32_t vbl, uint16_t *buttons, uint8_t sticks[4], int *connected)
{
    (void)user;
    *connected = 1;
    *buttons = 0;
    sticks[0] = sticks[1] = sticks[2] = sticks[3] = 0x80;
    if (g_hook_tmp) {
        /* no test script: the player's own pads, as without the hook */
        rg_host *h = rg_runtime_host();
        if (h) {
            rg_pad p;
            rg_host_read_pad(h, port, vbl, &p);
            *buttons = p.buttons;
            sticks[0] = p.lx;
            sticks[1] = p.ly;
            sticks[2] = p.rx;
            sticks[3] = p.ry;
        }
    }
    if (port == 0 && vbl >= g_press_from && vbl <= g_press_to) *buttons |= 0x40;   /* CROSS */
    if (port != 0 || g_hook_tmp) return;
    for (int i = 0; i < g_nkeys; i++) {
        const key_line *k = &g_keys[i];
        uint32_t base = 0;
        if (k->ev[0]) {
            base = ev_at(k->ev, k->n);
            if (!base) continue;
        }
        if (vbl >= base + k->first && vbl <= base + k->last) *buttons |= k->buttons;
    }
}

/* $RG_INSNET_FORCE "hit=99,0;resist=0;*=50": the acting PC's outcome rolls (raw values; the
 * sites take % 100 etc.) in order per site, then `*`, then the generator (tests) */
static struct {
    uint32_t v[64];
    int n, pos;
} g_force[RG_ROLL_SITES_ + 1];

static void parse_force(const char *s)
{
    static const char *const nm[RG_ROLL_SITES_] = {"", "hit", "crit", "resist", "spread", "power"};
    char b[1024];
    snprintf(b, sizeof b, "%s", s);
    for (char *part = strtok(b, ";"); part; part = strtok(NULL, ";")) {
        char *eq = strchr(part, '=');
        if (!eq) continue;
        *eq = 0;
        int site = -1;
        if (!strcmp(part, "*")) site = RG_ROLL_SITES_;
        for (int i = 1; i < RG_ROLL_SITES_; i++)
            if (!strcmp(part, nm[i])) site = i;
        if (site < 0) continue;
        for (char *v = eq + 1; *v && g_force[site].n < 64;) {
            g_force[site].v[g_force[site].n++] = (uint32_t)strtoul(v, &v, 0);
            if (*v == ',') v++;
            else break;
        }
    }
}

void rg_insnet_press_cross(uint32_t delay)
{
    g_press_from = D_004810C4[0] + delay;
    g_press_to = g_press_from + 3;
    if (!g_nkeys && !g_hook_tmp) {
        g_hook_tmp = 1;
        rg_runtime_set_pad_hook(script_pad, NULL);
    }
}

/* ------------------------------------------------------------------ start / end */
int rg_insnet_start(rg_runtime_config *cfg, struct rg_settings *settings, char *err, size_t cap)
{
    (void)cfg;
    (void)settings;
    if (!O.log[0] && getenv("RG_INSNET_LOG")) snprintf(O.log, sizeof O.log, "%s", getenv("RG_INSNET_LOG"));
    if (O.log[0] && !S.log) S.log = fopen(O.log, "w");
    if (getenv("RG_INSNET_FORCE")) parse_force(getenv("RG_INSNET_FORCE"));
    if (O.input[0]) {
        if (load_script(O.input, err, cap)) return -1;
        rg_runtime_set_pad_hook(script_pad, NULL);
    }
    return 0;
}

static void send_bye(uint32_t why)
{
    uint8_t b[4] = {(uint8_t)why, 0, 0, 0};
    if (!S.sock) return;
    rg_net_send_msg(S.sock, RG_MSG_BYE, b, 4);
    for (int i = 0; i < 25 && rg_net_sock_tx_pending(S.sock); i++)
        if (rg_net_sock_pump(S.sock, 10, NULL, 0)) break;
}

/* the session is over: why (shown in the Insectron menu when notice), BYE `bye` (0 = none) */
static void end_session(const char *why, uint32_t bye, int notice)
{
    if (S.ended) return;
    S.ended = 1;
    S.notice = notice;
    snprintf(S.why, sizeof S.why, "%s", why);
    S.ended_field = rg_runtime_get_stats()->fields;
    slog("session ended: %s", why);
    if (bye) send_bye(bye);
    rg_net_sock_close(S.sock);
    S.sock = NULL;
    if (notice) rg_insnet_event("lost");
}

/* rg_insnet_ui.c: both players said "Start the battle?" Yes; the connection is ours now */
void rg_insnet_session_begin(rg_net_sock *sock, int role)
{
    FILE *log = S.log;
    memset(&S, 0, sizeof S);
    S.log = log;
    S.on = 1;
    S.sock = sock;
    S.role = role;
    S.last_rx_ms = S.last_tx_ms = rg_net_now_ms();
    slog("session: %s, Player %d", role ? "joined" : "hosting", role + 1);
}

static int local_side(void) { return S.role; }
static int remote_side(void) { return S.role ^ 1; }

static int send_msg(uint16_t t, const void *b, uint32_t n)
{
    if (!S.sock || S.ended) return -1;
    if (rg_net_send_msg(S.sock, t, b, n)) {
        end_session("The connection to your rival was lost.", 0, 1);
        return -1;
    }
    S.last_tx_ms = rg_net_now_ms();
    char err[200];
    if (rg_net_sock_pump(S.sock, 0, err, sizeof err)) end_session("The connection to your rival was lost.", 0, 1);
    return 0;
}

/* --------------------------------------------------------------- the banner */
/* One of the battle's own message windows (the team-selection banner's: 0xC38F frame, 0xC390
 * text, 0xC391 fill), with our text: "Waiting for Player 2...", "Player 2's turn". */
static void banner(uint8_t *o, int where, const char *fmt, ...)
{
    char t[160];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(t, sizeof t, fmt, ap);
    va_end(ap);
    if (S.banner == where && !strcmp(t, S.banner_text)) return;
    int ui = (int)O32(o, B_UI_B);
    int fresh = S.banner == BN_OFF;
    S.banner = where;
    snprintf(S.banner_text, sizeof S.banner_text, "%s", t);
    snprintf(g_text, sizeof g_text, "%s", t);
    int lines = 1;
    for (const char *c = t; *c; c++) lines += *c == '\n';
    int w = 0x1B0, h = lines > 1 ? 0x40 : 0x30;
    UiWindowFrameLayoutMaybe_392bb0((int)ga(o + B_UIG), UiFindWidget_290460(gp((uint32_t)ui), 0xC390), w, h, 0);
    InsectUiWindowFillSetSizeMaybe_3938f0(o + B_UIG, UiFindWidget_290460(gp((uint32_t)ui), 0xC391), (float)(w - 4),
                                          (float)(h - 4));
    UiSetTextString_28f510(ui, 0xC390, (int)ga(g_text), 0);
    int tw = insect_InsectMsgTextWidth_512ab0((int)ga(o + B_MSG), (int)ga(g_text), 2);
    UiSetTextPos_28f5d0(ui, 0xC390, tw < w ? (w - tw) / 2 : 8, lines > 1 ? 8 : 0x0C, 0);
    UiSetWidgetVisible_290010(gp((uint32_t)ui), 0xC38F, 1, -1);
    UiSetWidgetVisible_290010(gp((uint32_t)ui), 0xC392, 0, -1);
    int x = ((int)O32(o, B_SCRW) - w) / 2;
    int y = where == BN_TOP ? 0x60 : ((int)O32(o, B_SCRH) - h) / 2;   /* (top: under the score bar) */
    UiSetWidgetPos_290f60(ui, 0xC390, x, y);
    UiSetWidgetAlpha_2907a0(ui, 0xC3A3, 0.0f);   /* no controller icon */
    if (fresh) {
        UiSetWidgetAlpha_2907a0(ui, 0xC38F, 0.0f);
        UiFadeWidgetAlpha_290690(gp((uint32_t)ui), 0xC38F, 1.0f, 0.125f, -1.0f);
    }
}

static void banner_off(uint8_t *o)
{
    if (S.banner == BN_OFF) return;
    S.banner = BN_OFF;
    S.banner_text[0] = 0;
    UiFadeWidgetAlpha_290690(gp(O32(o, B_UI_B)), 0xC38F, 0.0f, 0.125f, -1.0f);
}

/* --------------------------------------------------------------- rule state */
static void piece_cell(uint8_t *o, uint8_t *p, int *x, int *y)
{
    *x = *y = -1;
    if (p) insect_InsectBoardFindPiece_4ee190(o + B_BOARD, (int)ga(p), x, y);
}

static void snapshot(uint8_t *o, rg_net_state *s)
{
    memset(s, 0, sizeof *s);
    s->turn = O16(o, B_TURN);
    s->side = O8(o, B_SIDE);
    for (int side = 0; side < 2; side++)
        for (int i = 0; i < 5; i++) {
            uint8_t *p = piece_of(o, side, i);
            rg_net_piece_state *q = &s->p[side * 5 + i];
            q->x = q->y = -1;
            if (!p) continue;
            memcpy(q->status, p, 8);
            q->hp = O16(p, 0x1C);   /* (+0x1A is the HP bar, animating toward it) */
            q->maxhp = O16(p, 0x1E);
            q->str = O16(p, 0x26);
            q->def = O16(p, 0x28);
            q->charges = OS8(p, 0x4F);
            int x, y;
            piece_cell(o, p, &x, &y);
            q->x = (int8_t)x;
            q->y = (int8_t)y;
        }
}

static void remember_cells(uint8_t *o)
{
    for (int i = 0; i < 5; i++) {
        int x, y;
        piece_cell(o, piece_of(o, local_side(), i), &x, &y);
        S.lastx[i] = (int8_t)x;
        S.lasty[i] = (int8_t)y;
    }
    S.last_valid = 1;
}

static void log_state(const char *who, const rg_net_state *st)
{
    char b[600];
    int n = snprintf(b, sizeof b, "%s: turn %d side %d", who, st->turn, st->side);
    for (int i = 0; i < 10 && n < (int)sizeof b - 40; i++)
        n += snprintf(b + n, sizeof b - n, " | %d:%d hp %d/%d at %d,%d st %02X%02X%02X%02X%02X", i / 5 + 1, i % 5, st->p[i].hp,
                      st->p[i].maxhp, st->p[i].x, st->p[i].y, st->p[i].status[0], st->p[i].status[1], st->p[i].status[2],
                      st->p[i].status[3], st->p[i].status[4]);
    slog("%s", b);
}

static void desync(uint8_t *o, const char *what)
{
    char b[200];
    slog("DESYNC: %s", what);
    if (o && S.rc.match) {
        rg_net_state mine;
        snapshot(o, &mine);
        log_state("theirs", &S.rc.after);
        log_state("mine", &mine);
    }
    snprintf(b, sizeof b, "The two games disagree (%s).", what);
    end_session(b, RG_BYE_DESYNC, 1);
}

/* ------------------------------------------------------------- our commands */
static int piece_index(uint8_t *o, uint32_t p, int *side)
{
    for (int s = 0; s < 2; s++)
        for (int i = 0; i < 5; i++)
            if (p && ga(piece_of(o, s, i)) == p) {
                if (side) *side = s;
                return i;
            }
    return -1;
}

/* a new command of ours: kind, the acting piece (a move it made this turn rides along) */
static void cmd_begin(uint8_t *o, int kind, uint32_t actor)
{
    rg_net_cmd *c = &S.cur;
    memset(c, 0, sizeof *c);
    c->match = S.match;
    c->turn = O16(o, B_TURN);
    c->kind = (uint8_t)kind;
    c->side = (uint8_t)local_side();
    c->piece = -1;
    c->mx = c->my = c->cx = c->cy = c->gx = c->gy = -1;
    c->target_side = c->target = c->special = -1;
    int side = -1, idx = actor ? piece_index(o, actor, &side) : -1;
    if (idx >= 0 && side == local_side()) c->piece = (int8_t)idx;
    if (!S.last_valid) remember_cells(o);
    /* a piece of ours on another cell than at the last command moved this turn (its move was
     * committed by this command); at most one can, the one acting or ending the turn after it */
    for (int i = 0; i < 5; i++) {
        int x, y;
        piece_cell(o, piece_of(o, local_side(), i), &x, &y);
        if (x != S.lastx[i] || y != S.lasty[i]) {
            if (c->piece < 0) c->piece = (int8_t)i;
            if (c->piece == i && x >= 0) {
                c->mx = (int8_t)x;
                c->my = (int8_t)y;
            }
        }
    }
}

static void cmd_send(uint8_t *o)
{
    static uint8_t b[RG_NET_MAX_BODY];
    rg_net_cmd *c = &S.cur;
    c->seq = ++S.send_seq;
    snapshot(o, &c->after);
    uint32_t n = rg_net_cmd_pack(c, b, sizeof b);
    if (getenv("RG_INSNET_TRACE")) log_state("sent", &c->after);
    slog("send cmd %u kind %d piece %d move %d,%d target %d:%d special %d rolls %d", c->seq, c->kind, c->piece, c->mx,
         c->my, c->target_side, c->target, c->special, c->ntape);
    for (int i = 0; i < c->ntape; i++) slog("  roll %d: site %d value %u", i, c->tape_site[i], c->tape[i]);
    if (n) send_msg(RG_MSG_CMD, b, n);
    remember_cells(o);
}

/* the SetState tap (insect_InsectBattleSetState_50d8c0's override, before the change) */
void rg_insnet_setstate(void *ov, int v, int level)
{
    uint8_t *o = (uint8_t *)ov;
    if (!S.on || S.ended || O32(o, B_KIND) != 3) return;
    int side = O8(o, B_SIDE);
    if (level == 3 && (v == 2 || v == 3) && side == local_side() && !S.infl && S.rp == RP_IDLE) {
        /* an attack (MenuAttackConfirm 0x4B) or a special move (FlowSpecialConfirm 7) starts */
        cmd_begin(o, v == 2 ? RG_CMD_ATTACK : RG_CMD_SPECIAL, v == 2 ? O32(o, B_ATK) : O32(o, B_ACT));
        rg_net_cmd *c = &S.cur;
        int ts = -1, ti = piece_index(o, O32(o, B_DEF), &ts);
        c->target_side = (int8_t)(ti >= 0 ? ts : -1);
        c->target = (int8_t)ti;
        if (v == 3) {
            uint8_t *u = gp(O32(o, B_ACT));
            uint8_t *page = (uint8_t *)insect_InsectCursorSetFindPage_511e60(o + B_CURSOR, 0xD);
            if (page) {
                c->cx = (int8_t)(OS8(page, 8) + OS8(page, 0xA));
                c->cy = (int8_t)(OS8(page, 9) + OS8(page, 0xB));
                if (c->cx < 0 || c->cx > 4 || c->cy < 0 || c->cy > 6) c->cx = c->cy = -1;
            }
            c->gx = OS8(o, B_GROUNDX);
            c->gy = OS8(o, B_GROUNDY);
            if (c->gx < 0 || c->gx > 4 || c->gy < 0 || c->gy > 6) c->gx = c->gy = -1;
            uint32_t rec = O32(o, B_SPECIAL);
            if (u) {
                uint32_t *list = (uint32_t *)insect_InsectAbilityTableCollect_51cef0(o + B_ABIL, OS8(u, 0x38), OS8(u, 0x39), OS8(u, 0x18), 1);
                int n = insect_InsectAbilityTableGetMatchCount_51cee0(o + B_ABIL);
                for (int i = 0; list && i < n && i < 32; i++)
                    if (list[i] == rec) c->special = (int8_t)i;
            }
            if (c->special < 0) slog("warning: the special move is not in its user's list");
            if (getenv("RG_INSNET_TRACE") && u) slog("trace user %d/%d/%d", OS8(u, 0x38), OS8(u, 0x39), OS8(u, 0x18));
            if (getenv("RG_INSNET_TRACE")) slog("trace special rec %08X f50 %08X f62 %d row %d", rec, rec ? O32(gp(rec), 0x50) : 0,
                                                 rec ? OS8(gp(rec), 0x62) : -1, c->special);
        }
        S.infl = v;
        slog("commit %s", v == 2 ? "attack" : "special");
        return;
    }
    if (level == 5 && v == 1 && S.infl && gstate(o, 3) == S.infl && gstep(o, 3) == 0xB) {
        /* the action's sequence ended (AttackSeqStep / SpecialSeqStep step 0x1D -> 0xB, then the
         * KO check): send it with its rolls and the rule state as it stands now */
        cmd_send(o);
        S.infl = 0;
        return;
    }
    if (level == 5 && v == 1 && S.rp == RP_ACTING && gstate(o, 3) == S.rc.kind && gstep(o, 3) == 0xB) {
        /* their action replayed to the same point: compare */
        rg_net_state mine;
        char d[160];
        snapshot(o, &mine);
        S.rp = RP_IDLE;
        if (S.tape_pos != S.rc.ntape) {
            char b[120];
            snprintf(b, sizeof b, "rolls used %d of %d", S.tape_pos, S.rc.ntape);
            desync(o, b);
        } else if (rg_net_state_diff(&S.rc.after, &mine, d, sizeof d))
            desync(o, d);
        else
            slog("replayed cmd %u: state equal", S.rc.seq);
        return;
    }
    if (level == 0 && v == 0x15 && side == local_side() && gstate(o, 0) == 0x14 && S.rp == RP_IDLE && !S.infl) {
        /* Wait after a move (FlowActionCmd case 4: status 0x1C already set) */
        cmd_begin(o, RG_CMD_WAIT, O32(o, B_MOVING));
        slog("commit wait");
        cmd_send(o);
    }
}

/* FlowLayout's Auto-Layout pick (a local choice: its result travels in TEAM).  $RG_INSNET_SEED
 * (tests) makes it repeatable: seed + side; else the game's generator */
int rg_insnet_setup_roll(void)
{
    const char *seed = getenv("RG_INSNET_SEED");
    if (S.on && seed) return (int)strtoul(seed, NULL, 0) + local_side();
    return Rand_133710();
}

/* the outcome roll sites (overrides of RollHit, CalcBaseDamage, RollVsResist, SeqExecAroundDmg) */
int rg_insnet_roll(int site)
{
    if (!S.on || S.ended) return Rand_133710();
    if (S.rp == RP_ACTING) {
        rg_net_cmd *c = &S.rc;
        if (S.tape_pos >= c->ntape || c->tape_site[S.tape_pos] != site) {
            char b[120];
            snprintf(b, sizeof b, "roll %d at site %d, theirs %d", S.tape_pos, site,
                     S.tape_pos < c->ntape ? c->tape_site[S.tape_pos] : 0);
            uint8_t *o = gp((uint32_t)InsectBattleGet_31a8d0());
            desync(o, b);
            return Rand_133710();
        }
        return (int)c->tape[S.tape_pos++];
    }
    if (S.infl) {
        uint32_t v;
        if (g_force[site].pos < g_force[site].n) v = g_force[site].v[g_force[site].pos++];
        else if (g_force[RG_ROLL_SITES_].pos < g_force[RG_ROLL_SITES_].n)
            v = g_force[RG_ROLL_SITES_].v[g_force[RG_ROLL_SITES_].pos++];
        else
            v = (uint32_t)Rand_133710();
        rg_net_cmd *c = &S.cur;
        if (c->ntape < RG_NET_TAPE_MAX) {
            c->tape_site[c->ntape] = (uint8_t)site;
            c->tape[c->ntape++] = v;
        }
        return (int)v;
    }
    return Rand_133710();
}

/* the discarded first draw of CalcBaseDamage: the acting PC draws (its stream as retail), the
 * replaying PC does not need it */
void rg_insnet_roll_discard(void)
{
    if (S.on && !S.ended && S.rp == RP_ACTING) return;
    (void)Rand_133710();
}

/* ------------------------------------------------------------- their commands */
static void replay_start(uint8_t *o)
{
    rg_net_cmd *c = &S.rc;
    uint8_t *p = c->piece >= 0 ? piece_of(o, c->side, c->piece) : NULL;
    if (c->mx >= 0 && p) {
        int fx, fy;
        piece_cell(o, p, &fx, &fy);
        if (fx != c->mx || fy != c->my) {
            /* the move first, as the game's own (FlowMoveSelect / FlowCpuTurn step 0x32) */
            insect_InsectBoardCalcMoveRangeAt_4ed4a0((int)ga(o + B_BOARD), (short)fx, (short)fy);
            if (fx < 0 || !insect_InsectBoardIsMovable_4ee930(o + B_BOARD, c->mx, c->my)) {
                char b[100];
                snprintf(b, sizeof b, "move of piece %d to %d,%d not possible here", c->piece, c->mx, c->my);
                desync(o, b);
                return;
            }
            O32(o, B_MOVING) = (uint32_t)insect_InsectBoardMovePiece_4ed8f0(o + B_BOARD, fx, fy, c->mx, c->my);
            insect_InsectCursorSetPageSetCell_511c20(o + B_CURSOR, insect_InsectCursorSetFindPage_511e60(o + B_CURSOR, 3),
                                                     (signed char)c->mx, (signed char)c->my);
            insect_InsectCursorSetPageSetCell_511c20(o + B_CURSOR, insect_InsectCursorSetFindPage_511e60(o + B_CURSOR, 2),
                                                     (signed char)c->mx, (signed char)c->my);
            sstate(o, 1, 3);
            insect_InsectPieceSetStatus_5132d0(p, 0x26);
            S.rp = RP_MOVING;
            slog("replay cmd %u: move piece %d to %d,%d", c->seq, c->piece, c->mx, c->my);
            return;
        }
    }
    S.rp = RP_ACT;
}

static void replay_act(uint8_t *o)
{
    rg_net_cmd *c = &S.rc;
    uint8_t *p = c->piece >= 0 ? piece_of(o, c->side, c->piece) : NULL;
    uint8_t *t = c->target >= 0 && c->target_side >= 0 ? piece_of(o, c->target_side, c->target) : NULL;
    rg_net_state mine;
    char d[160];
    S.tape_pos = 0;
    switch (c->kind) {
    case RG_CMD_ATTACK:
        /* FlowCpuTurn step 0x34; the target marks as FlowAttackTargetSelect leaves them */
        insect_InsectBoardMarkAdjacentTargets_4ecf80(o + B_BOARD, p, -1, -1);
        O32(o, B_ATK) = O32(o, B_ACT) = ga(p);
        O32(o, B_DEF) = O32(o, B_TGT) = ga(t);
        insect_InsectBattleSetFlag_50dad0(o, 0x32);
        insect_InsectBattleSetFlag_50dad0(o, 0x33);
        S.rp = RP_ACTING;
        sstate(o, 2, 3);
        slog("replay cmd %u: attack %d -> %d:%d", c->seq, c->piece, c->target_side, c->target);
        return;
    case RG_CMD_SPECIAL: {
        /* FlowCpuTurn step 0x36 / 8, with the cursor cell and ground cell the human path leaves */
        uint32_t rec = 0;
        if (p && c->special >= 0) {
            uint32_t *list = (uint32_t *)insect_InsectAbilityTableCollect_51cef0(o + B_ABIL, OS8(p, 0x38), OS8(p, 0x39), OS8(p, 0x18), 1);
            int n = insect_InsectAbilityTableGetMatchCount_51cee0(o + B_ABIL);
            if (list && c->special < n) rec = list[c->special];
        }
        if (!rec) {
            desync(o, "special move not in the user's list here");
            return;
        }
        if (getenv("RG_INSNET_TRACE")) slog("trace user %d/%d/%d", OS8(p, 0x38), OS8(p, 0x39), OS8(p, 0x18));
        if (getenv("RG_INSNET_TRACE")) slog("trace special rec %08X f50 %08X f62 %d row %d", rec, O32(gp(rec), 0x50),
                                             OS8(gp(rec), 0x62), c->special);
        O32(o, B_SPECIAL) = rec;
        /* the special's range marks, as FlowSpecialSelect leaves them: its sequence hits what they mark.
         * (AbilityTableCollect mode 1 filters the list for this piece; mode 0 returns the last list) */
        insect_InsectBoardCalcAttackRange_4ec720(o + B_BOARD, gp(rec), p, -1, -1);
        O32(o, B_ATK) = O32(o, B_ACT) = ga(p);
        O32(o, B_DEF) = O32(o, B_TGT) = ga(t);
        if (c->cx >= 0)
            insect_InsectCursorSetPageSetCell_511c20(o + B_CURSOR, insect_InsectCursorSetFindPage_511e60(o + B_CURSOR, 0xD),
                                                     (signed char)c->cx, (signed char)c->cy);
        if (c->gx >= 0) {
            OS8(o, B_GROUNDX) = c->gx;
            OS8(o, B_GROUNDY) = c->gy;
        }
        insect_InsectBattleSetFlag_50dad0(o, 0x32);
        insect_InsectBattleSetFlag_50dad0(o, 0x33);
        sstate(o, 9, 1);
        S.rp = RP_SPLOAD;
        slog("replay cmd %u: special %d of piece %d -> %d:%d", c->seq, c->special, c->piece, c->target_side, c->target);
        return;
    }
    case RG_CMD_WAIT:
        insect_InsectPieceSetStatus_5132d0(p, 0x1C);
        S.rp = RP_IDLE;
        snapshot(o, &mine);
        if (rg_net_state_diff(&c->after, &mine, d, sizeof d)) {
            desync(o, d);
            return;
        }
        slog("replayed cmd %u (wait): state equal", c->seq);
        sstate(o, 0x15, 0);   /* as FlowActionCmd case 4: TurnResume */
        return;
    case RG_CMD_END:
        S.rp = RP_IDLE;
        snapshot(o, &mine);
        if (rg_net_state_diff(&c->after, &mine, d, sizeof d)) {
            desync(o, d);
            return;
        }
        slog("replayed cmd %u (end turn): state equal", c->seq);
        /* MenuEndTurn 0x4B: all of the side acted; the dispatcher's tail ends the turn */
        insect_InsectTeamMarkAllActed_513540(team_of(o, 0), c->side);
        insect_InsectTeamMarkAllActed_513540(team_of(o, 1), c->side);
        sstep(o, 0x1C, 0);
        return;
    case RG_CMD_GIVEUP:
        S.rp = RP_IDLE;
        slog("replay cmd %u: Player %d gives up", c->seq, c->side + 1);
        insect_InsectBattleSetFlag_50dad0(o, 0x40);
        sstep(o, 0x1C, 0);
        return;
    }
}

/* state 16 for the remote side: take their next command */
static int remote_turn(uint8_t *o)
{
    int step = gstep(o, 0);
    if (step == 1) {
        if (!S.ended && S.banner != BN_TOP) {
            banner(o, BN_TOP, "Player %d's turn", remote_side() + 1);
            rg_insnet_event("theirturn");
        }
        return 0;   /* retail: cursor page, flags; then step 0x1C */
    }
    if (step != 0x1C && step != 0xA) return 0;
    if (S.ended) return 1;
    switch (S.rp) {
    case RP_IDLE:
        if (!S.qn) {
            if (step == 0xA) sstep(o, 0x1C, 0);
            return 1;   /* waiting for their next command (the cursor is theirs: no input here) */
        }
        S.rc = S.q[S.qh];
        S.qh = (S.qh + 1) % QMAX;
        S.qn--;
        if (S.rc.match != S.match || S.rc.side != remote_side() || S.rc.turn != O16(o, B_TURN) ||
            S.rc.seq != S.recv_seq + 1) {
            char b[160];
            snprintf(b, sizeof b, "command %u for match %u turn %d side %d, here match %u turn %d", S.rc.seq, S.rc.match,
                     S.rc.turn, S.rc.side, S.match, O16(o, B_TURN));
            desync(o, b);
            return 1;
        }
        S.recv_seq = S.rc.seq;
        sstep(o, 0xA, 0);   /* PlayerTurn idles while the command plays */
        replay_start(o);
        if (S.rp == RP_ACT) replay_act(o);
        return 1;
    case RP_SPLOAD:
        if (gstep(o, 1) == 0xB) {
            /* the special's files are in (FlowCpuTurn step 8): its sequence */
            S.rp = RP_ACTING;
            sstate(o, 3, 3);
        }
        return 1;
    case RP_MOVING:
        if (gstep(o, 3) == 0xB) {
            sstate(o, 0, 3);   /* as FlowMoveSelect step 0x2B */
            S.rp = RP_ACT;
            replay_act(o);
        }
        return 1;
    default:
        return 1;
    }
}

/* ---------------------------------------------------------------- the team */
static void send_team(uint8_t *o)
{
    rg_net_team t;
    uint8_t b[RG_NET_TEAM_BYTES];
    uint8_t *pl = payload1e();
    int side = local_side();
    uint8_t *u = o + B_SLOT + side * 0x20, *tm = team_of(o, side);
    memset(&t, 0, sizeof t);
    t.match = S.match;
    t.count = 5;
    t.king = 0xFF;
    t.extra = O8(tm, 0x98C) <= 4 ? O8(tm, 0x98C) : 0;
    for (int i = 0; i < 5; i++) {
        int8_t mem = (int8_t)u[i], used = (int8_t)u[5 + i];
        t.cells[i] = u[0xA + i] == 0xFF ? 0 : u[0xA + i];
        if (used == -1 || mem < 0 || mem >= 15 || !pl) continue;
        t.used |= (uint8_t)(1 << i);
        memcpy(t.rec[i], pl + R_POOL + side * R_POOL_STRIDE + mem * R_REC, RG_NET_INSECT_BYTES);
        uint8_t *p = piece_of(o, side, i);
        if (p && insect_InsectPieceIsKing_514b00(p)) t.king = (uint8_t)i;
    }
    rg_net_team_pack(&t, b);
    send_msg(RG_MSG_TEAM, b, sizeof b);
    S.team_sent = 1;
    slog("sent my team (members %02X, king %d)", t.used, t.king == 0xFF ? -1 : t.king);
}

/* their team into their side: pool records 0..4, TeamSlot, TeamBuild (as FlowTeamConfirm 0x1E) */
static void build_remote_team(uint8_t *o)
{
    rg_net_team *t = &S.peer_team;
    int side = remote_side();
    uint8_t *pl = payload1e(), *u = o + B_SLOT + side * 0x20, *tm = team_of(o, side);
    uint32_t tables = D_004840D8 ? O32(gp(O32(gp(O32(gp(D_004840D8), 8)), 0x40)), 8) : 0;
    if (pl) {
        uint8_t *pool = pl + R_POOL + side * R_POOL_STRIDE;
        for (int i = 0; i < 5; i++) {
            uint8_t *r = pool + i * R_REC;
            memset(r, 0, R_REC);
            memcpy(r, t->rec[i], RG_NET_INSECT_BYTES);
            O32(r, 0x24) = tables ? ga(ItemDefFindInsect_40c690((int)tables, r[0xD], r[0xE])) : 0;
        }
        pl[R_COUNT + side] = 5;
    }
    insect_InsectTeamSlotInit_514240(u);
    for (int i = 0; i < 5; i++) {
        int used = (t->used >> i) & 1;
        u[i] = (uint8_t)(used ? i : -1);
        u[5 + i] = (uint8_t)(used ? 1 : -1);
        u[0xA + i] = used ? t->cells[i] : 0xFF;
    }
    insect_InsectTeamSlotSetName_5140f0(u, (int)ga(insect_InsectMsgGet_512b70(o + B_MSG, side ? 0xD : 0xC)));
    float ts;
    memcpy(&ts, o + B_TSCALE, 4);
    insect_InsectTeamReset_513d00(tm, ts);
    insect_InsectTeamSetSide_513cf0(tm, (unsigned char)side);
    insect_InsectTeamBuild_513920(tm, u, side, (int)O32(o, B_KIND));
    O8(tm, 0x98C) = t->extra;
    insect_InsectBattleSetFlag_50dad0(o, 9);
    insect_InsectBattleSetFlag_50dad0(o, 0xA);
}

/* our side is set up (MatchStart step 1 / KingPromptMaybe in "defeat all"): send it, wait for
 * theirs, place it (FlowPlaceTeam with the side set to theirs; LayoutConfirm comes back to us) */
static int team_done(uint8_t *o)
{
    if (S.ended) return 1;
    if (!S.team_sent) send_team(o);
    if (S.peer_team.match != S.match) {
        banner(o, BN_CENTER, "Waiting for Player %d to finish\nselecting their Insectors...", remote_side() + 1);
        return 1;
    }
    banner_off(o);
    slog("their team arrives (members %02X, king %d)", S.peer_team.used, S.peer_team.king == 0xFF ? -1 : S.peer_team.king);
    build_remote_team(o);
    S.placing = 1;
    O8(o, B_SIDE) = (uint8_t)remote_side();
    set_side_bit(o, remote_side());
    O8(o, B_CFLAGS) |= 2;
    sstate(o, 12, 0);   /* FlowPlaceTeam: their pieces walk in, no input */
    return 1;
}

/* ------------------------------------------------------------------ messages */
static void process(void)
{
    char err[200] = "";
    if (!S.sock || S.ended) return;
    if (rg_net_sock_pump(S.sock, 0, err, sizeof err)) {
        end_session("The connection to your rival was lost.", 0, 1);
        return;
    }
    rg_net_msg m;
    int r;
    while (S.sock && (r = rg_net_peek_msg(S.sock, &m, err, sizeof err)) == 1) {
        S.last_rx_ms = rg_net_now_ms();
        int bad = 0;
        switch (m.type) {
        case RG_MSG_TEAM: {
            rg_net_team t;
            if (rg_net_team_unpack(m.body, &t, err, sizeof err) || (t.match != S.match && t.match != S.match + 1) ||
                S.peer_team.match == t.match)
                bad = 1;
            else
                S.peer_team = t;
            break;
        }
        case RG_MSG_MATCH: {
            rg_net_matchmsg mm;
            if (rg_net_match_unpack(m.body, &mm, err, sizeof err) || (mm.match != S.match && mm.match != S.match + 1)) {
                bad = 1;
                break;
            }
            if (mm.what == RG_MATCH_VICTORY && S.role == 1) {
                S.victory_got = mm.match;
                S.victory_val = (int)mm.value;
            } else if (mm.what == RG_MATCH_FIRST && S.role == 1) {
                S.first_got = mm.match;
                S.first_side = (int)mm.value;
            } else if (mm.what == RG_MATCH_REMATCH) {
                S.rm_got = mm.match;
                S.rm_peer = (int)mm.value;
            } else
                bad = 1;
            break;
        }
        case RG_MSG_CMD: {
            rg_net_cmd c;
            if (rg_net_cmd_unpack(m.body, m.len, &c, err, sizeof err) || S.qn >= QMAX) bad = 1;
            else {
                S.q[(S.qh + S.qn) % QMAX] = c;
                S.qn++;
                slog("recv cmd %u kind %d piece %d", c.seq, c.kind, c.piece);
            }
            break;
        }
        case RG_MSG_BYE: {
            uint32_t why = m.body[0];
            rg_net_msg_done(S.sock, &m);
            end_session(why == RG_BYE_DESYNC ? "The two games disagree: the match was stopped."
                        : why == RG_BYE_DONE ? "Your rival ended the session."
                                             : "Your rival left the match.",
                        0, why != RG_BYE_DONE || !S.in_battle);
            return;
        }
        case RG_MSG_PING:
            break;
        default:
            bad = 1;
            if (!err[0]) snprintf(err, sizeof err, "unexpected message %u", m.type);
        }
        if (!S.sock) return;
        rg_net_msg_done(S.sock, &m);
        if (bad) {
            slog("protocol error: %s", err[0] ? err : "out of order");
            end_session("Something went wrong with the connection.", RG_BYE_ERROR, 1);
            return;
        }
    }
    if (r < 0) {
        slog("protocol error: %s", err);
        end_session("Something went wrong with the connection.", RG_BYE_ERROR, 1);
        return;
    }
    /* keep-alive: a PING every 2 s; nothing for 120 s = gone.  A stall of our own (a long first load
     * or shader build blocks the loop: no PINGs either way) restarts the count */
    uint64_t now = rg_net_now_ms();
    static uint64_t last_call;
    if (last_call && now - last_call > 5000) S.last_rx_ms = now;
    last_call = now;
    if (now - S.last_tx_ms > 2000) send_msg(RG_MSG_PING, NULL, 0);
    if (now - S.last_rx_ms > 120000) end_session("Your rival stopped answering.", RG_BYE_ERROR, 1);
}

static void send_match(int what, int value)
{
    rg_net_matchmsg mm = {S.match, (uint32_t)what, (uint32_t)value};
    uint8_t b[RG_NET_MATCH_BYTES];
    rg_net_match_pack(&mm, b);
    send_msg(RG_MSG_MATCH, b, sizeof b);
}

/* ------------------------------------------------------------------ the hooks */
enum {
    H_DISPATCH = 1,     /* insect_InsectBattleFlowDispatch_50b8d0: once per frame */
    H_BEGIN = 2,        /* FlowBattleBegin_5088c0 */
    H_VICTORY = 3,      /* FlowSelectVictoryCond_502a30 */
    H_BANNER = 4,       /* FlowTeamSelBanner_5028f0 */
    H_KINGPROMPT = 5,   /* FlowKingPromptMaybe_506480 */
    H_MATCHSTART = 6,   /* FlowMatchStart_505530 */
    H_FIRSTTURN = 7,    /* FlowSelectFirstTurn_501ff0 */
    H_LAYOUTOK = 8,     /* FlowLayoutConfirm_506660 */
    H_PLAYERTURN = 9,   /* FlowPlayerTurn_509c60 */
    H_REMATCH = 10,     /* RematchPromptStep_4f0f60 */
    H_ENDTURN = 11,     /* MenuEndTurn_4fda60 */
    H_GIVEUP = 12,      /* MenuGiveUpConfirm_4fcbf0 */
};

static void leave_battle(uint8_t *o)
{
    /* back to the Insectron menu the way a declined rematch leaves: the battle is over (state
     * 0x28, InsectBattleIsFinished) with "no rematch" (InsectBattleMatchUpdateMaybe_319800) */
    banner_off(o);
    OS8(o, B_RM_ANS) = 1;
    OS8(o, B_RM_PEND) = 1;
    S.aborting = 2;
    sstate(o, 0x28, 0);
    slog("leaving the battle");
}

static void frame(uint8_t *o)
{
    process();
    S.in_battle = 1;
    if (S.first_timer > 0 && --S.first_timer == 0) banner_off(o);
    if (S.ended) {
        if (!S.notice || S.aborting == 2) return;   /* a normal end: the battle leaves by itself */
        if (!S.aborting) {
            S.aborting = 1;
            S.abort_timer = 180;
            const char *t = S.why[0] ? S.why : "The match was stopped.";
            if (strstr(t, "lost") || strstr(t, "stopped answering"))
                banner(o, BN_CENTER, "The connection to Player %d was lost.\nThe match is over.", remote_side() + 1);
            else if (strstr(t, "disagree"))
                banner(o, BN_CENTER, "The two games disagree (desync).\nThe match was stopped.");
            else
                banner(o, BN_CENTER, "Player %d left the match.\nThe match is over.", remote_side() + 1);
        }
        if (--S.abort_timer <= 0) leave_battle(o);
        return;
    }
    /* the remote side's turn: its banner; ours: an event for the test scripts */
    int st = gstate(o, 0), side = O8(o, B_SIDE);
    if (getenv("RG_INSNET_TRACE") && (S.rp != RP_IDLE || S.infl)) {
        uint8_t *k = piece_of(o, 1, 0);
        slog("trace act L1 %d/%d L3 %d/%d king hp %d bar %d", gstate(o, 1), gstep(o, 1), gstate(o, 3), gstep(o, 3),
             k ? O16(k, 0x1C) : -1, k ? O16(k, 0x1A) : -1);
    }
    static unsigned trace_n;
    if (getenv("RG_INSNET_TRACE") && trace_n++ % 30 == 0)
        slog("trace state %d/%d L2 %d/%d L3 %d/%d side %d turn %d rp %d infl %d", st, gstep(o, 0), gstate(o, 2), gstep(o, 2),
             gstate(o, 3), gstep(o, 3), side, O16(o, B_TURN), S.rp, S.infl);
    if (st == 0x10 && side == local_side() && gstep(o, 0) == 0x1C && !S.turn_marked) {
        S.turn_marked = 1;
        remember_cells(o);   /* a move this turn shows as a cell change against these */
        rg_insnet_event("myturn");
    }
    if (st == 0x1D) S.turn_marked = 0;   /* TurnStart */
    if (S.banner == BN_TOP && (side == local_side() || st == 0x1F || st == 0x1E || st >= 0x28)) banner_off(o);
}

static int in_gated_state(int st)
{
    switch (st) {
    case 6: case 7: case 8: case 9: case 11: case 13: case 14: case 16: case 19: case 20: case 21: case 22:
    case 23: case 24: case 25: case 26: case 27: case 28: case 33: case 34: case 37: case 38: case 39:
        return 1;
    }
    return 0;
}

int rg_insnet_hook(void *ov, int id)
{
    uint8_t *o = (uint8_t *)ov;
    if (!S.on || !o || O32(o, B_KIND) != 3) return 0;
    switch (id) {
    case H_DISPATCH:
        frame(o);
        return 0;
    case H_BEGIN:
        if (gstep(o, 0) == 1) {
            /* a match begins (the first, or a rematch) */
            S.match++;
            S.setup_started = S.team_sent = S.placing = S.remote_placed = 0;
            S.victory_sent = S.first_sent = S.first_timer = 0;
            S.rm_sent = S.rm_timer = 0;
            S.send_seq = S.recv_seq = 0;
            S.infl = 0;
            S.rp = RP_IDLE;
            S.qn = S.qh = 0;
            S.last_valid = 0;
            S.turn_marked = 0;
            S.banner = BN_OFF;
            /* both players use their own first controller (the session reads the local pad only) */
            O8(o, B_CFLAGS) &= (uint8_t) ~0x0C;
            slog("match %u begins", S.match);
            rg_insnet_event("battle");
        }
        return 0;
    case H_VICTORY: {
        int step = gstep(o, 0);
        if (S.ended) return step >= 2;
        if (S.role == 0) {
            if (step == 5 && !S.victory_sent) {
                static uint32_t ev_match;
                if (ev_match != S.match) {
                    ev_match = S.match;
                    rg_insnet_event("victory");
                }
            }
            if (step == 6 && !S.victory_sent) {
                S.victory_sent = 1;
                send_match(RG_MATCH_VICTORY, tflag(o, 0x39) ? 1 : 0);
                slog("victory condition: %s", tflag(o, 0x39) ? "defeat all" : "defeat the king");
            }
            return 0;
        }
        /* joiner: no menu; the host's choice when it arrives */
        if (step < 2) return 0;
        if (step == 2 || step == 3 || step == 4 || step == 5) {
            if (S.victory_got != S.match) {
                banner(o, BN_CENTER, "Player 1 is choosing\nthe victory condition...");
                return 1;
            }
            banner_off(o);
            insect_InsectBattleSetFlag_50dad0(o, 0x38 + S.victory_val);
            slog("victory condition: %s", S.victory_val ? "defeat all" : "defeat the king");
            sstep(o, 6, 0);
            return 1;
        }
        return 0;
    }
    case H_BANNER:
        if (gstep(o, 0) == 1 && !S.setup_started) {
            /* each player sets up their own side first, at the same time */
            S.setup_started = 1;
            O8(o, B_SIDE) = (uint8_t)local_side();
            set_side_bit(o, local_side());
        }
        if (gstep(o, 0) == 4) {
            static uint32_t ev_match;
            if (ev_match != S.match) {
                ev_match = S.match;
                rg_insnet_event("teamsel");
            }
        }
        return 0;
    case H_KINGPROMPT:
        if (!tflag(o, 0x38) && !S.remote_placed) return team_done(o);
        return 0;
    case H_MATCHSTART:
        if (gstep(o, 0) == 1 && !tflag(o, 0x46) && tflag(o, 0x38) && !tflag(o, 3) && !S.remote_placed)
            return team_done(o);
        return 0;
    case H_LAYOUTOK:
        if (S.placing) {
            /* their pieces stand: their king, then on as after the second side of a retail setup */
            S.placing = 0;
            S.remote_placed = 1;
            insect_InsectCursorSetPopPage_511ca0(o + B_CURSOR);
            if (S.peer_team.king != 0xFF) {
                uint8_t *k = piece_of(o, remote_side(), S.peer_team.king);
                if (k) insect_InsectPieceSetStatus_5132d0(k, 0x1A);
            }
            /* MatchStart step 1 flips side 1 -> 0 and goes to the first turn (king mode); in
             * "defeat all" it goes straight there with the side as KingPromptMaybe leaves it (0) */
            O8(o, B_SIDE) = tflag(o, 0x38) ? 1 : 0;
            set_side_bit(o, O8(o, B_SIDE));
            sstate(o, 0xF, 0);
            return 1;
        }
        return 0;
    case H_FIRSTTURN: {
        int step = gstep(o, 0);
        if (S.ended) return 1;
        if (S.role == 0 && !S.first_sent) {
            const char *f = getenv("RG_INSNET_FIRST");
            S.first_side = f ? (atoi(f) & 1) : (int)((rg_net_now_ms() ^ (uint64_t)(uintptr_t)&step ^ D_004810C4[0] * 2654435761u) >> 7) & 1;
            S.first_sent = 1;
            S.first_got = S.match;
            send_match(RG_MATCH_FIRST, S.first_side);
        }
        if (S.first_got != S.match) {
            banner(o, BN_CENTER, "Player 1 is tossing a coin\nfor the first turn...");
            return 1;
        }
        if (step == 1) {
            banner(o, BN_CENTER, "Coin toss: Player %d goes first!", S.first_side + 1);
            rg_insnet_event("coin");
            S.first_timer = 150;
            slog("coin toss: Player %d first", S.first_side + 1);
            sstep(o, 2, 0);
            return 1;
        }
        if (S.first_timer > 1) return 1;
        /* as step 5 after "Select who will go first": Player 2 = flag 0x47 */
        if (S.first_side == 1) insect_InsectBattleSetFlag_50dad0(o, 0x47);
        O8(o, B_CFLAGS) &= (uint8_t) ~0x10;
        insect_InsectBattleSetFlag_50dad0(o, 0x46);
        insect_InsectCursorSetSetSize_511bd0(o + B_CURSOR, 2, 1);
        O8(o, B_CFLAGS) |= 2;
        sstate(o, 0xF, 0);
        return 1;
    }
    case H_PLAYERTURN:
        if (O8(o, B_SIDE) == remote_side()) return remote_turn(o);
        if (S.ended) return gstep(o, 0) == 0x1C;
        return 0;
    case H_ENDTURN:
        if (gstep(o, 2) == 0x4B && O8(o, B_SIDE) == local_side() && !S.ended && S.rp == RP_IDLE) {
            cmd_begin(o, RG_CMD_END, 0);
            slog("commit end turn");
            cmd_send(o);
        }
        return 0;
    case H_GIVEUP:
        if (gstep(o, 2) == 0x4B && O8(o, B_SIDE) == local_side() && !S.ended) {
            cmd_begin(o, RG_CMD_GIVEUP, 0);
            slog("commit give up");
            cmd_send(o);
        }
        return 0;
    case H_REMATCH:
        if (!tflag(o, 0x18)) return 0;
        if (OS8(o, B_RM_STEP) == 3) {
            static uint32_t ev_match;
            if (ev_match != S.match) {
                ev_match = S.match;
                rg_insnet_event("rematch");
            }
        }
        if (OS8(o, B_RM_STEP) != 4) return 0;
        if (S.ended && S.rm_got != S.match) {
            OS8(o, B_RM_PEND) = 1;   /* no rematch without the rival */
            return 0;
        }
        if (!S.rm_sent && !S.ended) {
            S.rm_sent = 1;
            send_match(RG_MATCH_REMATCH, OS8(o, B_RM_PEND) == 0 ? 0 : 1);
            slog("my rematch answer: %s", OS8(o, B_RM_PEND) == 0 ? "yes" : "no");
        }
        /* (the battle's dispatcher is not running here: this step keeps its own window updated) */
        if (S.rm_got != S.match) {
            banner(o, BN_CENTER, "Waiting for Player %d's answer...", remote_side() + 1);
            UiUpdateWidgets_2913a0(gp(O32(o, B_UI_B)));
            return 1;
        }
        if (S.rm_peer && OS8(o, B_RM_PEND) == 0) {
            /* we said yes, they said no */
            if (!S.rm_timer) {
                S.rm_timer = 150;
                banner(o, BN_CENTER, "Player %d does not want a rematch.", remote_side() + 1);
            }
            UiUpdateWidgets_2913a0(gp(O32(o, B_UI_B)));
            if (--S.rm_timer > 1) return 1;
        }
        banner_off(o);
        OS8(o, B_RM_PEND) = (int8_t)(OS8(o, B_RM_PEND) == 0 && S.rm_peer == 0 ? 0 : 1);
        if (S.rm_sent != 2) {
            S.rm_sent = 2;   /* (step 4 runs until its fade ends: once) */
            slog("rematch: %s", OS8(o, B_RM_PEND) == 0 ? "yes (both)" : "no");
        }
        if (OS8(o, B_RM_PEND) != 0 && !S.ended) {
            /* the session ends with this match: the battle leaves for the Insectron menu */
            send_bye(RG_BYE_DONE);
            S.ended = 1;
            snprintf(S.why, sizeof S.why, "%s", "no rematch");
            rg_net_sock_close(S.sock);
            S.sock = NULL;
        }
        return 0;
    }
    return 0;
}

/* the cursor's input (insect_InsectCursorSetInput_511090's override): 1 = no input this call.
 * The local pad drives the local side only; the second, "either pad" read is never made. */
int rg_insnet_cursor_gate(void *csv)
{
    uint8_t *cs = (uint8_t *)csv;
    if (!S.on) return 0;
    uint8_t fl = cs[0x2C];
    if (fl & 0x20) return 1;   /* the second pad of the "either pad" screens */
    uint8_t *o = cs - B_CURSOR;
    if (O32(o, B_KIND) != 3) return 0;
    int st = gstate(o, 0);
    int blocked = S.rp != RP_IDLE || S.placing || S.ended ||
                  (in_gated_state(st) && O8(o, B_SIDE) != local_side());
    if (st == 0x21) blocked = S.role != 0;     /* the victory condition: the host's */
    if (st == 0x27) blocked = 1;               /* the first turn: the coin */
    if (!blocked) return 0;
    *(uint64_t *)(cs + 0x30) = 0;
    return 1;
}

/* ------------------------------------------------------------ the main loop */
static struct {
    char ev[16];
    int n;
    uint32_t off;
    char path[400];
    int done;
} g_shot[24];
static int g_nshot = -1;

static void shots(void)
{
    if (g_nshot < 0) {
        /* $RG_INSNET_SHOTS "event[:n]+offset=path;..." (tests: screenshots of the waiting screens) */
        g_nshot = 0;
        const char *e = getenv("RG_INSNET_SHOTS");
        char b[4096];
        snprintf(b, sizeof b, "%s", e ? e : "");
        for (char *p = strtok(b, ";"); p && g_nshot < 24; p = strtok(NULL, ";")) {
            char *eq = strchr(p, '='), *plus = strchr(p, '+');
            if (!eq || !plus || plus > eq) continue;
            *eq = *plus = 0;
            char *c = strchr(p, ':');
            g_shot[g_nshot].n = c ? atoi(c + 1) : 1;
            if (c) *c = 0;
            snprintf(g_shot[g_nshot].ev, sizeof g_shot[0].ev, "%s", p);
            g_shot[g_nshot].off = (uint32_t)strtoul(plus + 1, NULL, 0);
            snprintf(g_shot[g_nshot].path, sizeof g_shot[0].path, "%s", eq + 1);
            g_nshot++;
        }
    }
    for (int i = 0; i < g_nshot; i++) {
        if (g_shot[i].done) continue;
        uint32_t at = ev_at(g_shot[i].ev, g_shot[i].n);
        if (!at || D_004810C4[0] < at + g_shot[i].off) continue;
        g_shot[i].done = 1;
        uint64_t h;
        uint32_t w, hh;
        if (rg_runtime_screenshot(g_shot[i].path, &h, &w, &hh) == 0) slog("shot %s", g_shot[i].path);
    }
}

/* after each field: the session's end in the Insectron menu, test screenshots / exit */
int rg_insnet_after_field(uint64_t k)
{
    shots();
    if (g_hook_tmp && D_004810C4[0] > g_press_to + 30) {
        g_hook_tmp = 0;
        rg_runtime_set_pad_hook(NULL, NULL);
    }
    if (!S.on) return 0;
    int ovl = (int)D_0047E254[0];
    if (S.in_battle && ovl == 6 && !S.done) {
        /* back in the Insectron menu: the session is over */
        S.done = 1;
        if (!S.ended) {
            send_bye(RG_BYE_DONE);
            end_session("the session is over", 0, 0);
        }
        rg_net_sock_close(S.sock);
        S.sock = NULL;
        slog("back in the Insectron menu (field %llu)", (unsigned long long)k);
        rg_insnet_event("menu");
    }
    if (S.sock && !S.ended) process();   /* (also while the battle loads: PINGs, the rival's early messages) */
    if (O.exit_at_end && S.done && ev_at("menu", 1) && D_004810C4[0] > ev_at("menu", 1) + 1500) return 1;
    return 0;
}

int rg_insnet_notice_pending(void) { return S.on && S.done && S.notice; }

/* the Insectron menu: a line for why the session ended (lost, left, desync); NULL = none (once) */
const char *rg_insnet_end_notice(void)
{
    if (!S.on || !S.done || !S.notice) return NULL;
    S.notice = 0;
    if (strstr(S.why, "disagree")) return "The two games disagreed: the match was stopped.";
    if (strstr(S.why, "left")) return "Your rival left the match.";
    if (strstr(S.why, "wrong")) return "Something went wrong with the connection.";
    return "The connection to your rival was lost.";
}

int rg_insnet_finish(void)
{
    int desync = strstr(S.why, "disagree") != NULL;
    if (S.on && !S.ended) {
        slog("the game is closing: leaving the session");
        send_bye(RG_BYE_QUIT);
        rg_net_sock_close(S.sock);
        S.sock = NULL;
        snprintf(S.why, sizeof S.why, "%s", "left (the game closed)");
    }
    if (S.log) {
        fprintf(S.log, "end %s\n", S.why[0] ? S.why : "-");
        fclose(S.log);
        S.log = NULL;
    }
    return desync ? 6 : 0;
}
