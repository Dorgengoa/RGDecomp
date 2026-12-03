/* SPDX-License-Identifier: CC0-1.0 */
/* cheats.* settings (src/settings/rg_cheats.c, lane cheats 2026-11-23): all GAMEPLAY, off in
 * Original, nothing applies while cheats.enabled is off, the in-game list's step / text, and the
 * INI round trip.  MERGE: add to tests/settings/CMakeLists.txt (ctest settings.cheats). */
#include <stdio.h>
#include <string.h>
#include "rg_settings.h"
#include "rg_cheats.h"
#include "rg_menu.h"
#include <stdlib.h>

static int fails;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

int main(void)
{
    rg_settings *s = rg_settings_create();
    rg_settings_register_core(s);
    CHECK(rg_cheats_register(s) == 0);   /* 0 = every definition accepted */
    int n = 0;
    for (int i = 0; i < rg_settings_count(s); i++) {
        const rg_setting_def *d = rg_settings_def(s, i);
        if (strncmp(d->id, "cheats.", 7)) continue;
        n++;
        CHECK(d->flags & RG_SETF_GAMEPLAY);
        CHECK(d->flags & RG_SETF_HAS_ORIGINAL);
        CHECK(d->orig_i == 0 && d->def_i == 0);
        CHECK(!strcmp(rg_settings_category(s, i), "cheats"));
    }
    CHECK(n == 14);
    rg_cheats_attach(s, NULL);
    CHECK(!rg_cheats_enabled());
    /* values without the master switch do nothing */
    CHECK(rg_settings_override(s, "cheats.invincible=on") == 0);
    CHECK(rg_settings_override(s, "cheats.exp_multiplier=x5") == 0);
    rg_cheats_sync();
    CHECK(rg_cheat(RG_CHEAT_INVINCIBLE) == 0);
    CHECK(rg_cheat_mult(RG_CHEAT_EXP) == 1.0f);
    CHECK(rg_settings_override(s, "cheats.enabled=on") == 0);
    rg_cheats_sync();
    CHECK(rg_cheat(RG_CHEAT_INVINCIBLE) == 1);
    CHECK(rg_cheat_mult(RG_CHEAT_EXP) == 5.0f);
    CHECK(rg_cheat_mult(RG_CHEAT_ENCOUNTERS) == 1.0f);
    /* the in-game list: step, text, label */
    char t[32];
    CHECK(rg_cheat_step(RG_CHEAT_ENCOUNTERS, 1) == 1);
    rg_cheat_value_text(RG_CHEAT_ENCOUNTERS, t, sizeof t);
    CHECK(!strcmp(t, "None"));
    CHECK(rg_cheat_mult(RG_CHEAT_ENCOUNTERS) == 0.0f);
    CHECK(rg_cheat_step(RG_CHEAT_DAMAGE, -1) == 1);   /* wraps to one hit */
    CHECK(rg_cheat_mult(RG_CHEAT_DAMAGE) > 1000.0f);
    CHECK(!strcmp(rg_cheat_label(RG_CHEAT_FIELD_SPEED), "Field game speed"));
    /* Original: everything off again (the persistent layer; the command-line overrides cleared) */
    rg_settings_clear_overrides(s);
    CHECK(rg_settings_apply_preset(s, "original") == 0);
    rg_cheats_sync();
    CHECK(!rg_cheats_enabled());
    for (int i = 0; i < RG_CHEAT_COUNT; i++) CHECK(rg_cheat(i) == 0);
    /* INI: changed values only, round trip */
    CHECK(rg_settings_parse(s, "[cheats]\nenabled = on\nfield_speed = x2\n", "c.ini") == 0);
    rg_cheats_sync();
    CHECK(rg_cheat_mult(RG_CHEAT_FIELD_SPEED) == 2.0f);
    char buf[65536];
    rg_settings_format(s, buf, sizeof buf, RG_FMT_CHANGED_ONLY | RG_FMT_NO_COMMENTS);
    CHECK(strstr(buf, "[cheats]") && strstr(buf, "field_speed = x2") && strstr(buf, "enabled = true"));
    /* the F1 overlay: a "Cheats" page listing every cheat, flagged [gameplay] */
    {
        static rg_menu m;
        static rg_menu_line lines[200];
        int pg = -1;
        rg_menu_init(&m, s);
        for (int i = 0; i < m.npages; i++)
            if (!strcmp(m.pages[i], "cheats")) pg = i;
        CHECK(pg >= 0);
        m.open = true;
        while (m.page != pg) rg_menu_command(&m, RG_MENU_PAGE_NEXT, 0);
        int nl = rg_menu_render(&m, 0, lines, 200), title = 0, rows = 0;
        for (int i = 0; i < nl; i++) {
            if (strstr(lines[i].text, "Cheats")) title = 1;
            if (strstr(lines[i].text, "[gameplay]")) rows++;
            if (getenv("CHEATS_TEST_PRINT")) printf("%s\n", lines[i].text);
        }
        CHECK(title);
        CHECK(rows >= 14);
    }
    rg_settings_destroy(s);
    printf("cheats_tests: %s (%d failures)\n", fails ? "FAIL" : "PASS", fails);
    return fails != 0;
}
