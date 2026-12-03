/* SPDX-License-Identifier: CC0-1.0 */
/* The item sort menu's two settings (lane sortmenu 2026-11-23, docs/SETTINGS.md "Sort items by
 * category"): gameplay.item_sort_order (the 16 groups' order, a comma list of the names below) and
 * gameplay.item_sort_tabs (off / group / whole: how the groups use the item tabs).  The menu itself is in
 * overrides/src/main/menu/MenuItemGridState_2b1e10.cpp; this file only reads, writes and saves the
 * two settings for it, through the host's settings registry (the same object and settings.ini the
 * F1 overlay uses; a run without a settings file (headless tests) keeps the change in memory).
 * $RG_ITEM_SORT_ORDER / $RG_ITEM_SORT_TABS (tests) override the settings on read. */
#include <stdlib.h>
#include <string.h>

#include "host.h"
#include "rg_menu.h"
#include "rg_runtime.h"
#include "rg_settings.h"

#define NGROUP 16

/* group ids in the default order = rg_invsort_rank() / 4 (src/game/rg_invsort_tab.c) */
static const char *const k_names[NGROUP] = {
    "key", "consumables", "shields", "jaster", "kisala", "zegram", "simon", "steve",
    "lilika", "jupis", "deego", "others", "insectron", "revelation", "materials", "factory",
};

static rg_settings *settings(const char **path)
{
    rg_host *h = rg_runtime_host();
    rg_menu *m = h ? rg_host_settings_menu(h) : NULL;
    if (path) *path = m ? m->save_path : NULL;
    return m ? m->s : NULL;
}

/* "a,b,c" -> order[16]: the named groups first (unknown names and repeats dropped), the missing
 * ones after them in the default order; so any text gives a full permutation */
static void parse(const char *text, int order[NGROUP])
{
    int used[NGROUP] = {0}, n = 0;
    const char *p = text ? text : "";
    while (*p && n < NGROUP) {
        const char *e = p;
        while (*e && *e != ',') e++;
        for (int g = 0; g < NGROUP; g++) {
            size_t l = strlen(k_names[g]);
            if (!used[g] && (size_t)(e - p) == l && !strncmp(p, k_names[g], l)) {
                used[g] = 1;
                order[n++] = g;
                break;
            }
        }
        p = *e ? e + 1 : e;
    }
    for (int g = 0; g < NGROUP; g++)
        if (!used[g]) order[n++] = g;
}

const char *rg_invsort_cfg_default_text(void)
{
    return "key,consumables,shields,jaster,kisala,zegram,simon,steve,lilika,jupis,deego,others,"
           "insectron,revelation,materials,factory";
}

/* the current order (16 group ids) and the tabs option; returns 1 when a settings object exists */
int rg_invsort_cfg_get(int order[NGROUP], int *tabs)
{
    rg_settings *s = settings(NULL);
    const char *eo = getenv("RG_ITEM_SORT_ORDER"), *et = getenv("RG_ITEM_SORT_TABS");
    const char *txt = NULL;
    int t = 0;
    if (s && rg_settings_find(s, "gameplay.item_sort_order") >= 0)
        txt = rg_settings_get_string(s, "gameplay.item_sort_order");
    if (s && rg_settings_find(s, "gameplay.item_sort_tabs") >= 0)
        t = rg_settings_get_enum(s, "gameplay.item_sort_tabs");
    if (eo && *eo) txt = eo;
    if (et && *et >= '0' && *et <= '2') t = *et - '0';
    parse(txt, order);
    if (tabs) *tabs = t;
    return s != NULL;
}

/* store both and write settings.ini (when the game has one); 0 = stored */
int rg_invsort_cfg_set(const int order[NGROUP], int tabs)
{
    const char *path = NULL;
    rg_settings *s = settings(&path);
    char buf[256];
    size_t n = 0;
    if (!s) return -1;
    buf[0] = 0;
    for (int i = 0; i < NGROUP; i++) {
        int g = order[i] >= 0 && order[i] < NGROUP ? order[i] : 0;
        size_t l = strlen(k_names[g]);
        if (n + l + 2 >= sizeof buf) break;
        if (i) buf[n++] = ',';
        memcpy(buf + n, k_names[g], l + 1);
        n += l;
    }
    if (rg_settings_find(s, "gameplay.item_sort_order") >= 0)
        rg_settings_set_string(s, "gameplay.item_sort_order", buf, RG_SRC_MENU);
    if (rg_settings_find(s, "gameplay.item_sort_tabs") >= 0)
        rg_settings_set_int(s, "gameplay.item_sort_tabs", tabs >= 0 && tabs <= 2 ? tabs : 0, RG_SRC_MENU);
    if (path && rg_settings_save(s, path, 0) != 0) return -2;
    return 0;
}

/* the runtime's field counter (the menu's prompt notices when the item grid state stops running) */
unsigned rg_invsort_cfg_field(void)
{
    const rg_runtime_stats *st = rg_runtime_get_stats();
    return st ? (unsigned)st->fields : 0;
}
