/* SPDX-License-Identifier: CC0-1.0 */
/* Online Insectron 2-Player Battle (docs/INSECTRON-VERSUS.md section 8): the session layer
 * (rg_insnet.c: command + outcome relay in the battle) and the way in (rg_insnet_ui.c). */
#ifndef RG_INSNET_H
#define RG_INSNET_H

#include <stddef.h>
#include <stdint.h>

#include "rg_runtime.h"

struct rg_settings;
struct rg_net_sock;

/* command line: 0 = not ours, 1 = flag used (no value), 2 = flag + value used, -1 = bad */
int rg_insnet_arg(const char *a, const char *v);
/* a --net-* option was given */
int rg_insnet_wanted(void);
/* 1 when hosting must stay on 127.0.0.1 (--net-local or RG_NET_LOCAL=1) */
int rg_insnet_local(void);
/* before rg_runtime_init: the log, the test script (--net-input), forced rolls; 0 ok */
int rg_insnet_start(rg_runtime_config *cfg, struct rg_settings *settings, char *err, size_t cap);
/* after each field: the session's end, test screenshots; 1 = stop (--net-exit-at-end) */
int rg_insnet_after_field(uint64_t k);
/* at exit: BYE to a rival still there; returns 6 after a desync, else 0 */
int rg_insnet_finish(void);
int rg_insnet_active(void);
int rg_insnet_session(void);
const char *rg_insnet_end_reason(void);
/* the battle-rules id both peers must share (HELLO); the game data fingerprint */
uint64_t rg_insnet_rules_id(void);
uint64_t rg_insnet_data_id(void);
/* the port the menus host on and call by default (--net-port N, $RG_NET_PORT, else 7490) */
int rg_insnet_menu_port(void);
/* --net-host / --net-join: 0 host, 1 join (*join_addr), -1 ask */
int rg_insnet_cli_role(const char **join_addr);
/* the menus' "go": the battle session takes the connection */
void rg_insnet_session_begin(struct rg_net_sock *sock, int role);
/* the Insectron menu's line after a session that ended badly (once); NULL = none */
const char *rg_insnet_end_notice(void);
int rg_insnet_notice_pending(void);
/* test-script anchors (online, found, battle, victory, teamsel, myturn, rematch, lost, menu) */
void rg_insnet_event(const char *name);
/* one Cross on the local pad `delay` VBlanks from now (the retail "Are you ready?" Yes) */
void rg_insnet_press_cross(uint32_t delay);

/* the battle's hooks (generated overrides, tools/net/gen_insect_overrides.py) */
int rg_insnet_hook(void *battle, int id);
void rg_insnet_setstate(void *battle, int v, int level);
int rg_insnet_roll(int site);
void rg_insnet_roll_discard(void);
int rg_insnet_cursor_gate(void *cursor_set);
int rg_insnet_setup_roll(void);

/* rg_insnet_ui.c: the way in through the game's menus (overrides call these) */
const char *rg_insnet_ui_text(int id);
int rg_insnet_ui_ctx(void);
void rg_insnet_ui_cancel(void);
void rg_insnet_ui_top_layout(void *widgets);
int rg_insnet_ui_begin(void);
int rg_insnet_ui_active(void);
int rg_insnet_ui_tick(void);
void rg_insnet_ui_answer(int id, int yes);
int rg_insnet_ui_want(void);
/* the joiner's address: the pad (rg_textentry.c) asks for the text to start with (the last
 * address, "" the first time), checks with entry_check on Confirm (0 = good, norm = "host:port"
 * with the menus' port when none was typed; -1 with *why, a line for the pad's title) and hands
 * the result to entry_done (ok = confirmed: the call starts; 0 = backed out) */
const char *rg_insnet_ui_entry_initial(void);
int rg_insnet_ui_entry_check(const char *text, char *norm, size_t cap, const char **why);
void rg_insnet_ui_entry_done(const char *text, int ok);
int rg_insnet_ui_entry_pending(void);

/* rg_textentry.c: the address pad (the game's text entry with an address palette; called by the
 * INSMENU overrides and the text entry's TextEntryCommit / TogglePage / SetPageTexts and
 * TaskDrawMessage overrides) */
void rg_addrpad_open(void *entry);       /* rg_insnet_ui_want() == -1 */
int rg_addrpad_frame(void *entry);       /* per INSMENU frame while pending; 1 = closed */
int rg_addrpad_active(void);
void rg_addrpad_commit(void *entry);
void rg_addrpad_toggle(void *entry);
/* both said "Start the battle?" Yes: hand the connection to the session, start the battle */
void rg_insnet_ui_go(void);

#endif
