/* SPDX-License-Identifier: CC0-1.0 */
/* Cheats (lane cheats 2026-11-23, docs/SETTINGS.md "Cheats"): the cheats.* settings and their
 * effective values for the game-side hooks (src/game/rg_cheats_game.c, the overrides that call
 * rg_cheat()).  Everything is off by default and in the Original preset; with cheats.enabled off
 * every rg_cheat() is 0, so every hook takes the game's own path. */
#ifndef RG_CHEATS_H
#define RG_CHEATS_H

#ifdef __cplusplus
extern "C" {
#endif

struct rg_settings;

/* the toggles / values (cheats.<name>); the order is the in-game list's order */
enum rg_cheat_id {
    RG_CHEAT_INVINCIBLE,      /* bool: party members take no HP damage, HP kept full */
    RG_CHEAT_INF_AP,          /* bool: AP kept full */
    RG_CHEAT_INF_GAUGE,       /* bool: the action gauge never drains */
    RG_CHEAT_SPECIAL,         /* bool: special weapons stay charged */
    RG_CHEAT_DAMAGE,          /* enum: damage dealt x1 / x2 / x5 / x10 / one hit */
    RG_CHEAT_ENCOUNTERS,      /* enum: original / none / half / double / x4 */
    RG_CHEAT_INSTANT_WIN,     /* bool: random battles are won at once */
    RG_CHEAT_ESCAPE,          /* bool: random battles can always be left (escape area) */
    RG_CHEAT_EXP,             /* enum: battle experience x1 / x2 / x5 / x10 */
    RG_CHEAT_MONEY,           /* enum: battle money x1 / x2 / x5 / x10 */
    RG_CHEAT_DROPS,           /* bool: every item drop roll succeeds */
    RG_CHEAT_REV_FREE,        /* bool: Revelation Flow placement does not use up the item */
    RG_CHEAT_FIELD_SPEED,     /* enum: game speed in the field x1 / x1.5 / x2 / x3 */
    RG_CHEAT_COUNT
};

/* registers cheats.enabled + one setting per rg_cheat_id (category "cheats") */
int rg_cheats_register(struct rg_settings *s);
/* the registry the game-side code reads / writes, and the file a change is saved to (NULL:
 * headless / test runs, nothing written).  Called once by rg-game after loading settings. */
void rg_cheats_attach(struct rg_settings *s, const char *save_path);
/* re-reads the effective values (rg-game: every field, before the game's field) */
void rg_cheats_sync(void);

int rg_cheats_enabled(void);          /* cheats.enabled (effective) */
int rg_cheat(int id);                 /* the value (bool 0/1, enum index); 0 when disabled */
float rg_cheat_mult(int id);          /* the enum's multiplier (1 = original); damage one-hit = 1e6 */

/* the in-game list (src/game/rg_cheats_game.c): setting rows by rg_cheat_id */
const char *rg_cheat_label(int id);
int rg_cheat_value_text(int id, char *out, int cap);   /* "On", "x2", ... (the setting's text) */
int rg_cheat_step(int id, int dir);                    /* LEFT / RIGHT; 1 = changed */
/* writes settings.ini if a change is pending (the in-game list calls it when it closes) */
void rg_cheats_save(void);
void rg_cheats_set_enabled(int on);

#ifdef __cplusplus
}
#endif
#endif
