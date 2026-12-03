/* SPDX-License-Identifier: CC0-1.0 */
/* Cheats: the cheats.* settings (docs/SETTINGS.md "Cheats", lane cheats 2026-11-23).
 * One registry entry per toggle so settings.ini keeps them, --set drives the headless tests and
 * the F1 overlay lists them on its "Cheats" page; the in-game list (System > Settings > R1,
 * src/game/rg_cheats_game.c) steps the same entries.  Every entry is a GAMEPLAY setting with its
 * Original value off, and nothing applies while cheats.enabled is off. */
#include "rg_cheats.h"
#include "rg_settings.h"
#include <stdio.h>
#include <string.h>

#define N(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define GPO (RG_SETF_GAMEPLAY | RG_SETF_HAS_ORIGINAL)

static const char *const k_dmg[] = { "x1", "x2", "x5", "x10", "one_hit" };
static const char *const k_dmg_l[] = { "x1", "x2", "x5", "x10", "One hit" };
static const char *const k_enc[] = { "original", "none", "half", "double", "x4" };
static const char *const k_enc_l[] = { "Original", "None", "Half", "Double", "x4" };
static const char *const k_mul[] = { "x1", "x2", "x5", "x10" };
static const char *const k_spd[] = { "x1", "x1.5", "x2", "x3" };

#define B(ID, LBL, HELP) \
    { .id = "cheats." ID, .type = RG_SET_BOOL, .label = LBL, .help = HELP, .flags = GPO, .def_i = 0, .orig_i = 0 }
#define E(ID, LBL, HELP, NM, LB) \
    { .id = "cheats." ID, .type = RG_SET_ENUM, .label = LBL, .help = HELP, .flags = GPO, .def_i = 0, .orig_i = 0, \
      .enum_names = NM, .enum_labels = LB, .enum_count = N(NM) }

/* [0] = cheats.enabled, then rg_cheat_id order */
static const rg_setting_def k_defs[] = {
    B("enabled", "Cheats",
      "turns the cheats on: they are listed in the game's own System > Settings screen (R1: Cheats) and on this page. Off = every cheat below does nothing"),
    B("invincible", "Invincible party", "party members take no damage and their HP stays full"),
    B("infinite_ap", "Infinite AP", "the party's AP stays full"),
    B("infinite_gauge", "Infinite action gauge", "attacking and items never drain the action gauge"),
    B("special_weapons", "Special weapons charged", "special weapons are charged again at once after each use"),
    E("damage", "Damage dealt", "damage the party deals to enemies", k_dmg, k_dmg_l),
    E("encounters", "Random encounters", "how often random battles start (story and fixed battles are unchanged)", k_enc, k_enc_l),
    B("instant_win", "Instant win (random battles)", "a random battle is won as soon as it starts: the enemies are defeated through the game's own damage, then the results (exp, money, drops) as usual. Story, boss and fixed battles are unchanged"),
    B("always_escape", "Always escape (random battles)", "in random battles running out of the battle area always offers the escape, even while enemies are near. Story, boss and fixed battles are unchanged"),
    E("exp_multiplier", "Experience", "experience from battles (the game's limit of 9999 per battle stays)", k_mul, NULL),
    E("money_multiplier", "Money from battles", "money the enemies drop", k_mul, NULL),
    B("always_drop", "Always drop items", "every item an enemy can drop is dropped (rare ones too)"),
    B("revelation_free", "Free Revelation placement", "placing an item on the Revelation Flow does not use it up"),
    E("field_speed", "Field game speed", "runs the whole game this many times as fast while you walk in the field (not in menus, events or battles; like gameplay.battle_speed)", k_spd, NULL),
};

static rg_settings *g_s;
static const char *g_path;
static int g_on;
static int g_v[RG_CHEAT_COUNT];
static int g_dirty;

int rg_cheats_register(rg_settings *s)
{
    return rg_settings_register(s, k_defs, N(k_defs));
}

void rg_cheats_attach(rg_settings *s, const char *save_path)
{
    g_s = s;
    g_path = save_path;
    rg_cheats_sync();
}

void rg_cheats_sync(void)
{
    if (!g_s || rg_settings_find(g_s, k_defs[0].id) < 0) {
        g_on = 0;
        return;
    }
    g_on = rg_settings_get_bool(g_s, k_defs[0].id);
    for (int i = 0; i < RG_CHEAT_COUNT; i++)
        g_v[i] = rg_settings_get_int(g_s, k_defs[i + 1].id);
}

int rg_cheats_enabled(void) { return g_on; }

int rg_cheat(int id)
{
    return g_on && id >= 0 && id < RG_CHEAT_COUNT ? g_v[id] : 0;
}

float rg_cheat_mult(int id)
{
    static const float mul[] = { 1.0f, 2.0f, 5.0f, 10.0f };
    static const float spd[] = { 1.0f, 1.5f, 2.0f, 3.0f };
    static const float enc[] = { 1.0f, 0.0f, 0.5f, 2.0f, 4.0f };
    int v = rg_cheat(id);
    switch (id) {
    case RG_CHEAT_DAMAGE: return v == 4 ? 1.0e6f : v >= 0 && v < 4 ? mul[v] : 1.0f;
    case RG_CHEAT_ENCOUNTERS: return v >= 0 && v < 5 ? enc[v] : 1.0f;
    case RG_CHEAT_EXP:
    case RG_CHEAT_MONEY: return v >= 0 && v < 4 ? mul[v] : 1.0f;
    case RG_CHEAT_FIELD_SPEED: return v >= 0 && v < 4 ? spd[v] : 1.0f;
    default: return 1.0f;
    }
}

const char *rg_cheat_label(int id)
{
    return id >= 0 && id < RG_CHEAT_COUNT ? k_defs[id + 1].label : "";
}

int rg_cheat_value_text(int id, char *out, int cap)
{
    if (cap <= 0) return 0;
    out[0] = 0;
    if (!g_s || id < 0 || id >= RG_CHEAT_COUNT) return 0;
    int i = rg_settings_find(g_s, k_defs[id + 1].id);
    if (i < 0) return 0;
    return (int)rg_settings_display_text(g_s, i, out, (size_t)cap);
}

int rg_cheat_step(int id, int dir)
{
    if (!g_s || id < 0 || id >= RG_CHEAT_COUNT) return 0;
    int i = rg_settings_find(g_s, k_defs[id + 1].id);
    if (i < 0 || rg_settings_step(g_s, i, dir) != RG_SET_OK) return 0;
    g_dirty = 1;
    rg_cheats_sync();
    return 1;
}

void rg_cheats_save(void)
{
    if (g_dirty && g_s && g_path && rg_settings_save(g_s, g_path, 0) == 0)
        g_dirty = 0;
}

/* a change of cheats.enabled from code (the F1 overlay's own path is the registry; tests use this) */
void rg_cheats_set_enabled(int on)
{
    if (!g_s) return;
    rg_settings_set_bool(g_s, k_defs[0].id, on != 0, RG_SRC_API);
    rg_cheats_sync();
}
