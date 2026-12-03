/* SPDX-License-Identifier: CC0-1.0 */
/* Cheats, the game side (lane cheats 2026-11-23; docs/SETTINGS.md "Cheats").
 *
 * - The in-game list: System > Settings, R1 = "Cheats".  It is the game's own Help list screen
 *   (HelpBoardListOpen_34f140 .. MenuHelpBoardCloseState_34e850, overridden) filled from the
 *   model below instead of the help entries: the same window, rows, cursor, scroll bar and font.
 *   Pages: the cheat list (toggles stepped with LEFT / RIGHT, the cheats.* settings), the item
 *   giver (group -> item -> quantity -> Yes / No), money, party (level, abilities), and the
 *   one-shot actions.
 * - The per-field part (rg_cheats_game_field, from rg_game_main.c fw_before): HP / AP kept full,
 *   instant win of random battles.
 * - Helpers the gameplay overrides call (rg_cheat_is_party, rg_cheats_note_encounter).
 *
 * Every game pointer is read as a 32-bit word (GP): the game's address space is below 2 GB on
 * both builds (docs/X64-PLAN.md strategy A), and the game's own structures hold 32-bit pointers.
 * Nothing here runs while cheats.enabled is off. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../settings/rg_cheats.h"
#include "port/vcall.h"

#define GP(a) ((uint8_t *)(uintptr_t)(uint32_t)(a))
#define W32(p, o) (*(uint32_t *)((uint8_t *)(p) + (o)))
#define I32(p, o) (*(int32_t *)((uint8_t *)(p) + (o)))
#define I16(p, o) (*(int16_t *)((uint8_t *)(p) + (o)))
#define U16(p, o) (*(uint16_t *)((uint8_t *)(p) + (o)))
#define U8(p, o) (*(uint8_t *)((uint8_t *)(p) + (o)))

/* game functions (prototypes as game/include/port/game_protos.h) */
void *GetGameData_1fede0(void);
int PartyGetSlotChara_3c2fb0(void *, int);
void *CharaMgrPoolFindById_3a8c60(void *, int);
long long PartyAddMoney_3c8e90(void *, long long);
void PartySetMoney_3c9720(void *, long long);
void *InvAddItemCoreMaybe_3c6540(void *, int, int, int, int, unsigned char, void *);
void MapApplySaveStateMaybe_1fe560(void);
int InvGetCageItem_3c8040(void *, void *);
void *InsectItemCreateWithRandomName_3cff30(int, int);
void CharaGetName_3ad2b0(void *, void *);
int CharaAddExp_3ac740(void *, int, int, int);
int CharaNextLevelExp_3ac780(void *, int, int, int);
unsigned char CharaLearnAbility_3ad460(void *, int, int, int);
int StateFlagSet_3ccb70(void *, int, void *, int);
int ItemDefGetDisplayName_40e470(void *, int, int);
int CharaApplyDamage_3b1ed0(void *, int, int, int);
int PoolGetUsedElem_36acb0(void *, int);
int BattleRecordDefeat_3a3410(void *, int, int, void *, void *);
int GetGameMode_1f59c0(void);
int EvtCurIsRunning_26abf0(void);
int rg_invsort_rank(int item_id);      /* src/game/rg_invsort_tab.c */
extern uint32_t D_00483890;            /* +0x10 story state, +0x14 the character pool */
extern uint32_t D_00483894;            /* +0x40 -> +0x8 the item table */
extern uint32_t D_004837C0;            /* battle context: +0x18 party, +0x1C enemies, +0x20 chara system */
extern uint32_t D_0048381C;            /* +0x44 -> +0xC the ability lists */
extern uint8_t D_004821B8;             /* in battle mode (IsInBattleMode) */
extern uint32_t D_004B51A0[], D_004B51E0[];   /* game mode, its phase */
extern int32_t D_0048276C;             /* pause step */
extern int16_t D_00453BD0[];           /* Help entries' flags (HelpBoardDebugUnlockAll_34f060), -1 ended */
extern int16_t D_00454560[];           /* Info Edge entries' flags (InfoEdgeDebugUnlockAll_399c10) */

static int g_cheat_logv = -1;
static int cheat_log(void)
{
    if (g_cheat_logv < 0) g_cheat_logv = getenv("RG_CHEAT_LOG") != NULL;
    return g_cheat_logv;
}

/* ------------------------------------------------------------------ game access */
static uint8_t *game_data(void) { return (uint8_t *)GetGameData_1fede0(); }
static uint8_t *party(void)
{
    uint8_t *g = game_data();
    return g ? GP(W32(g, 0x18)) : NULL;
}
static uint8_t *story_state(void)
{
    uint8_t *g = game_data();
    return g ? GP(W32(g, 0x10)) : NULL;
}
static uint8_t *chara_pool(void)
{
    uint8_t *m = GP(D_00483890);
    return m ? GP(W32(m, 0x14)) : NULL;
}
/* party slot i (active, then reserve; 0..9) */
static uint8_t *member(int i)
{
    uint8_t *p = party();
    return p && GP(D_00483890) ? GP(PartyGetSlotChara_3c2fb0(p, i)) : NULL;
}

/* a party character object (the character pool's object for its id): the overrides use it to
 * tell party members from enemies */
int rg_cheat_is_party(void *obj)
{
    uint8_t *c = (uint8_t *)obj, *pool = chara_pool();
    if (!c || !pool) return 0;
    int32_t id = I32(c, 0xC);
    return id >= 0 && id < 10 && (uint8_t *)CharaMgrPoolFindById_3a8c60(pool, id) == c;
}

static void *item_def(int id)
{
    uint8_t *sys = GP(D_00483894), *f40, *db;
    if (!sys || !(f40 = GP(W32(sys, 0x40))) || !(db = GP(W32(f40, 0x8)))) return NULL;
    return VCALL(db, 0, 0x70, void *, (void *, int, int, int), (int)(int16_t)id, 0, 0);
}

static int item_name(int id, char *out, int cap)
{
    char buf[256];
    void *d = item_def(id);
    out[0] = 0;
    if (!d || !W32(d, 0xC)) return 0;
    buf[0] = 0;
    ItemDefGetDisplayName_40e470(d, (int)(uintptr_t)buf, 0);
    snprintf(out, (size_t)cap, "%s", buf);
    return out[0] != 0;
}

/* a real item for the giver: named, not the table's placeholders ("Dummy", "(reserved)") */
static int item_listed(int id, char *out, int cap)
{
    return item_name(id, out, cap) && strcmp(out, "Dummy") != 0 && out[0] != '(';
}

/* gives n of item id the way chests do (InvAddItemRepeat_3c47b0 without its overflow to the
 * storage list); insects go into a Rearing Cage as the start-state command does
 * (WorldDataCmdAddItemMaybe_3b9d40).  Returns how many were added. */
static int give_item(int id, int n)
{
    uint8_t *p = party(), *d = (uint8_t *)item_def(id);
    int got = 0;
    if (!p || !d) return 0;
    if ((int8_t)U8(d, 2) == 0x14) {
        for (int k = 0; k < n; k++) {
            void *vb = NULL;
            for (int i = 0; i < 3 && !vb; i++) {
                int h = InvGetCageItem_3c8040(p, (void *)(uintptr_t)i);
                if (h) vb = InsectItemCreateWithRandomName_3cff30(h, I16(d, 0));
            }
            if (!vb) break;
            got++;
        }
        return got;
    }
    for (int k = 0; k < n; k++) {
        if (!InvAddItemCoreMaybe_3c6540(p, id, 0, 1, -1, 0, NULL)) break;
        got++;
    }
    if (got) MapApplySaveStateMaybe_1fe560();
    if (cheat_log()) fprintf(stderr, "CHEAT give item %d x%d -> %d\n", id, n, got);
    return got;
}

static long long money(void)
{
    uint8_t *p = party();
    return p ? *(int64_t *)(p + 0x160) : 0;
}

static int chara_level(uint8_t *c) { return c ? I32(c, 0x10) : 0; }

/* one level up through the game's experience (CharaAddExp_3ac740 -> the level-up virtual): the
 * stat increments of the level table apply as in a battle.  Returns 1 when the level rose. */
static int level_up(uint8_t *c)
{
    int lv = chara_level(c);
    /* the exp the next level needs: the virtual CharaApplyLevelUps_3ab070 compares with (slot 0x448,
     * func_003AB220); CharaNextLevelExp_3ac780 is a different figure */
    int need = VCALL0(c, 0, 0x448, int);
    int cur = I32(c, 0x4B8);
    if (need <= 0) return 0;
    CharaAddExp_3ac740(c, need - cur > 0 ? need - cur : 1, 0, 0);
    return chara_level(c) > lv;
}

/* every ability of the character's list (CharaLearnAbility_3ad460 per id, list order: a later
 * level of a family replaces the earlier one, as learning it on the board does) */
/* fills the character's Revelation Flow board as if every slot had been placed
 * (RevelationBoardPlaceItemMaybe_3e9b40 without the item): every slot tile's bit in the character's
 * board bitset (chara +0x2F0, 192 bits) is set, then each group whose slots are all set learns its
 * ability (CharaLearnAbility_3ad460), in board order as placing does.  No item is used.  Returns the
 * slots newly set; -1 when the board tables are not loaded (outside the main menu). */
void *RevelationBoardCellGetEntry_3eae10(void *, int, void *, int);
unsigned char CharaHasAbilityOrHigher_3adf10(void *, int, int, unsigned char);
int g_board_slots, g_board_groups;
static int bit_get(uint8_t *c, int pos) { return (int)((((uint64_t *)(c + 0x2F0))[pos >> 6] >> (pos & 63)) & 1); }
static int fill_board(uint8_t *c)
{
    uint8_t *g = game_data(), *sys, *s8c, *mapo, *map;
    int id, set = 0, groups = 0;
    if (!c || !g || !(sys = GP(W32(g, 8))) || !(s8c = GP(W32(sys, 0x8C))) || !(mapo = GP(W32(s8c, 0x10)))) return -1;
    id = I32(c, 4);   /* the data id (11001 Jaster ..) */
    map = (uint8_t *)VCALL(mapo, 0, 0x70, void *, (void *, int, int, int), (int)(int16_t)id, 0, 0);
    if (!map) return -1;
    for (int pass = 0; pass < 2; pass++) {
        for (int n = 0; n < 26 * 18; n++) {
            uint32_t t = W32(map, 4 + 4 * n);
            int kind = (t >> 9) & 0xF, idx = (t >> 6) & 7;
            uint16_t key = (uint16_t)(t & 0x1FFF);
            uint8_t *e;
            if (kind <= 9 || kind == 13 || kind == 14) continue;   /* not a slot (as placing refuses 13 / 14) */
            if (!(e = (uint8_t *)RevelationBoardCellGetEntry_3eae10(g, id, &key, 0))) continue;
            int cnt = I16(e, 0xC);
            uint8_t *bits = GP(W32(e, 0x10));
            if (!bits || idx >= cnt) continue;
            if (pass == 0) {
                int pos = I16(bits, idx * 4);
                if (pos < 0 || pos >= 192 || bit_get(c, pos)) continue;
                ((uint64_t *)(c + 0x2F0))[pos >> 6] |= (uint64_t)1 << (pos & 63);
                set++;
            } else if (idx == 0 && W32(e, 0)) {
                /* the group's first slot tile: all its bits set -> its ability, as the last placement does */
                int all = 1;
                for (int k = 0; k < cnt && all; k++) {
                    int pos = I16(bits, k * 4);
                    all = pos >= 0 && pos < 192 && bit_get(c, pos);
                }
                int ab = I16(GP(W32(e, 0)), 0);
                if (all && !CharaHasAbilityOrHigher_3adf10(c, ab, 0, 0) && CharaLearnAbility_3ad460(c, ab, 0, 0)) groups++;
            }
        }
    }
    g_board_slots += set;
    g_board_groups += groups;
    if (cheat_log()) fprintf(stderr, "CHEAT board chara %d: %d slots set, %d abilities from groups\n", id, set, groups);
    return set;
}

static int learn_all(uint8_t *c)
{
    uint8_t *m = GP(D_0048381C), *a, *mgr, *list, *arr;
    int n = 0;
    fill_board(c);
    if (!c || !m || !(a = GP(W32(m, 0x44))) || !(mgr = GP(W32(a, 0xC))) || !W32(c, 0x230)) return 0;
    list = (uint8_t *)VCALL(mgr, 0, 0x70, void *, (void *, int, int, int), (int)I16(GP(W32(c, 0x230)), 0), 0, 0);
    if (!list || !(arr = GP(W32(list, 0xC)))) return 0;
    int cnt = I32(list, 8);
    for (int i = 0; i < cnt; i++) {
        uint8_t *t = GP(W32(arr + 12 * i, 4));
        /* as the board refuses: an ability the character has (or a higher level of it) is kept */
        if (t && !CharaHasAbilityOrHigher_3adf10(c, I16(t, 0), 0, 0) && CharaLearnAbility_3ad460(c, I16(t, 0), 0, 0)) n++;
    }
    if (cheat_log()) fprintf(stderr, "CHEAT learn all chara %d: %d of %d\n", I32(c, 0xC), n, cnt);
    return n;
}

static int set_flags(const int16_t *f)
{
    uint8_t *st = story_state();
    int n = 0;
    if (!st) return 0;
    for (; *f != -1; f++, n++) StateFlagSet_3ccb70(st, *f, (void *)1, 0);
    return n;
}

/* the insects' GameRec records (party +0x174: 15 x 0x34, +0 bit 0 in use): level 5, the six
 * stats 100, HP full, satiety full (docs/SAVE-FORMAT.md "Insects and cages") */
static int max_insects(void)
{
    uint8_t *p = party(), *t;
    int n = 0;
    if (!p || !(t = GP(W32(p, 0x174)))) return 0;
    for (int i = 0; i < 15; i++) {
        uint8_t *r = t + 0x34 * i;
        if (!(U8(r, 0) & 1)) continue;
        I16(r, 0x16) = I16(r, 0x14);
        U8(r, 0x18) = 99;
        for (int k = 0; k < 6; k++) U8(r, 0x20 + k) = 100;
        U8(r, 0x27) = 5;
        n++;
    }
    return n;
}

/* ------------------------------------------------------------------ battles */
static int g_rand_pending, g_rand_battle, g_fight_run, g_killed;

/* CharaSysQueueEncounter_3a5730 override: a random encounter (arg1 < 0) was queued */
void rg_cheats_note_encounter(int random)
{
    g_rand_pending = random;
}
int rg_cheats_random_battle(void) { return g_rand_battle; }

static int fight_on(void)
{
    return D_004821B8 && D_004B51A0[0] == 7 && D_004B51E0[0] == 201 && !D_0048276C && !EvtCurIsRunning_26abf0();
}

/* defeats every enemy through the game's own damage (CharaApplyDamage_3b1ed0: death, drops and
 * the results follow as after a last hit) */
static int kill_enemies(void)
{
    uint8_t *ctx = GP(D_004837C0), *om, *pool, *sys, *p = party();
    int n = 0;
    if (!ctx || !(om = GP(W32(ctx, 0x1C))) || !(pool = GP(W32(om, 0x10)))) return 0;
    sys = GP(W32(ctx, 0x20));   /* the chara system: +0x23C defeat records, +0x240 their count */
    int cnt = I32(pool, 0x14);
    for (int i = 0; i < cnt; i++) {
        uint8_t *e = GP(PoolGetUsedElem_36acb0(pool, i));
        if (!e || rg_cheat_is_party(e)) continue;
        if (VCALL(e, 0, 0xC0, int, (void *, int, int, int), 0, 0, 0)) continue;   /* down already */
        int hp = I32(e, 0x14);
        if (hp > 0) {
            CharaApplyDamage_3b1ed0(e, hp, 0, 0);
            /* the defeat record the hit path writes (BattleUnitOnHit_3b2210 -> BattleRecordDefeat_3a3410),
             * credited to the leader: BattleCalcResults_3a2100 pays exp, money and drops from these */
            if (sys && p) BattleRecordDefeat_3a3410(sys, I32(e, 0xC), I16(p, 0x18E), NULL, NULL);
            n++;
        }
    }
    if (cheat_log())
        fprintf(stderr, "CHEAT instant win: %d enemies hit, %d defeat records\n", n, sys ? I32(sys, 0x240) : -1);
    return n;
}

void rg_cheats_dump_main(uint64_t k);
int InvCountById_3c78d0(void *, int, int, int);

/* the field distance the party walked (CharaSysEncounterDistTick_3a5890's x, before the
 * encounter scaling): RG_CHEAT_LOG prints it, (walking measurements).  Read only. */
static double g_walked;
void rg_cheats_note_walk(float x)
{
    if (x > 0) g_walked += x;
}

/* $RG_CHEAT_ACTIONS=FIELD:ACT[,ACT..] (TEST HOOK, like $RG_FORCE_ENCOUNTER; unset = nothing):
 * at FIELD run the in-game list's one-shot actions without the menu, cheats.enabled or not:
 * money=N, item=ID[xN], level=SLOT[xN], learn=SLOT, help, insects.  For the save-safety run
 * (a cheated state saved by the game, then loaded by a build without cheats). */
static int give_item(int id, int n);
static int level_up(uint8_t *c);
static int learn_all(uint8_t *c);
static int set_flags(const int16_t *f);
static int max_insects(void);
void *GetWorldDataMgr_1fedf0(void);
int WorldDataMgrNoRequestPending_3eef10(void *);
int WorldDataRequestKind_3f0960(void *, int);
int WorldDataRequestRelease_3f08f0(void *);
static int g_learn_pending, g_learn_req, g_learn_wait;
static void test_learn_pending(uint64_t k)
{
    uint8_t *wd;
    if (!g_learn_pending) return;
    wd = (uint8_t *)GetWorldDataMgr_1fedf0();
    if (!wd) return;
    if (!g_learn_req && *(int16_t *)GP(W32(wd, 0x28)) != 1) {
        WorldDataRequestKind_3f0960(wd, 1);
        g_learn_req = 1;
    }
    if (!WorldDataMgrNoRequestPending_3eef10(wd) || *(int16_t *)GP(W32(wd, 0x28)) != 1) {
        if (++g_learn_wait > 1500) { fprintf(stderr, "CHEATACT field=%llu learn: board data never loaded\n", (unsigned long long)k); g_learn_pending = 0; }
        return;
    }
    for (int i = 0; i < 10; i++)
        if (g_learn_pending & (1 << i))
            fprintf(stderr, "CHEATACT field=%llu learn=%d (board loaded) -> %d\n", (unsigned long long)k, i,
                    member(i) ? learn_all(member(i)) : 0);
    g_learn_pending = 0;
    if (g_learn_req) WorldDataRequestRelease_3f08f0(wd);
    g_learn_req = 0;
}

static void test_actions(uint64_t k)
{
    test_learn_pending(k);
    static long long at = -2;
    static char spec[512];
    if (at == -2) {
        const char *e = getenv("RG_CHEAT_ACTIONS");
        at = -1;
        if (e && strchr(e, ':')) {
            at = atoll(e);
            snprintf(spec, sizeof spec, "%s", strchr(e, ':') + 1);
        }
    }
    if ((long long)k != at) return;
    for (char *t = strtok(spec, ","); t; t = strtok(NULL, ",")) {
        int a = 0, b = 1, r = 0;
        if (sscanf(t, "money=%d", &a) == 1) {
            uint8_t *p = party();
            if (p) PartyAddMoney_3c8e90(p, a);
            r = p != NULL;
        } else if (sscanf(t, "item=%dx%d", &a, &b) >= 1) {
            r = give_item(a, b);
        } else if (sscanf(t, "level=%dx%d", &a, &b) >= 1) {
            for (int i = 0; i < b && member(a) && level_up(member(a)); i++) r++;
        } else if (sscanf(t, "learn=%d", &a) == 1) {
            /* the board tables are loaded with the main menu's world data: outside it, ask for them
             * (WorldDataRequestKind_3f0960 kind 1, as MenuTopSelectState_2953b0 does) and learn once
             * they are there (test_learn_pending) */
            if (a >= 0 && a < 10 && member(a)) {
                g_learn_pending |= 1 << a;
                r = -1;
            }
        } else if (!strcmp(t, "help")) {
            r = set_flags(D_00453BD0) + set_flags(D_00454560);
        } else if (!strcmp(t, "insects")) {
            r = max_insects();
        }
        fprintf(stderr, "CHEATACT field=%llu %s -> %d\n", (unsigned long long)k, t, r);
    }
}

/* $RG_CHEAT_INV=ID: with RG_CHEAT_LOG, the count of item ID every 100 fields (read only) */
static void log_inv(uint64_t k)
{
    static int id = -2;
    uint8_t *p = party();
    if (id == -2) id = getenv("RG_CHEAT_INV") ? atoi(getenv("RG_CHEAT_INV")) : -1;
    if (id >= 0 && p && k % 100 == 0)
        fprintf(stderr, "CHEATINV field=%llu id=%d count=%d money=%lld walked=%.1f\n", (unsigned long long)k, id,
                InvCountById_3c78d0(p, id, 0, 0), money(), g_walked);
}
extern int32_t D_0047EA00;   /* the battle's escape area: 0 none, 1 / 2 (BattleModeUpdate_280220) */
extern float D_00482210, D_00482214;   /* its radius; the leave-the-area countdown */
extern float D_00482200[4];            /* its centre */
/* RG_CHEAT_LOG=1: every 60 fields in battle, the party's and the enemies' HP / AP (read only) */
static void log_battle(uint64_t k)
{
    uint8_t *ctx = GP(D_004837C0), *om, *pool;
    char line[512];
    int n = 0;
    float dist = -1.0f;
    if (party()) {
        float dx = *(float *)(party() + 0x90) - D_00482200[0], dz = *(float *)(party() + 0x98) - D_00482200[2];
        dist = dx * dx + dz * dz;
    }
    n += snprintf(line + n, sizeof line - n, "CHEATHP field=%llu mode=%u/%u rand=%d esc=%d/%.0f/%.2f d2=%.0f party",
                  (unsigned long long)k, D_004B51A0[0], D_004B51E0[0], g_rand_battle, (int)D_0047EA00, D_00482210,
                  D_00482214, dist);
    for (int i = 0; i < 3; i++) {
        uint8_t *c = member(i);
        if (c && n < (int)sizeof line - 40)
            n += snprintf(line + n, sizeof line - n, " %d:%d/%d ap%u/%u g%.0f", I32(c, 0xC), I32(c, 0x14), I32(c, 0x20),
                          U16(c, 0x18), U16(c, 0x26), *(float *)(c + 0x1C4));
    }
    if (ctx && (om = GP(W32(ctx, 0x1C))) && (pool = GP(W32(om, 0x10)))) {
        n += snprintf(line + n, sizeof line - n, " enemies");
        for (int i = 0; i < I32(pool, 0x14) && n < (int)sizeof line - 20; i++) {
            uint8_t *e = GP(PoolGetUsedElem_36acb0(pool, i));
            if (e) n += snprintf(line + n, sizeof line - n, " %d", I32(e, 0x14));
        }
    }
    fprintf(stderr, "%s\n", line);
}

void rg_cheats_game_field(uint64_t k)
{
    rg_cheats_sync();
    rg_cheats_dump_main(k);
    test_actions(k);
    {   /* $RG_CHEAT_TOGGLE=FIELD[,FIELD..] (TEST HOOK): flip cheats.enabled at those fields, as F1 does */
        static char tog[256];
        static int init;
        if (!init) {
            const char *e = getenv("RG_CHEAT_TOGGLE");
            init = 1;
            snprintf(tog, sizeof tog, ",%s,", e ? e : "");
        }
        if (tog[1]) {
            char key[32];
            snprintf(key, sizeof key, ",%llu,", (unsigned long long)k);
            if (strstr(tog, key)) {
                rg_cheats_set_enabled(!rg_cheats_enabled());
                fprintf(stderr, "CHEATTOGGLE field=%llu enabled=%d\n", (unsigned long long)k, rg_cheats_enabled());
            }
        }
    }
    if (cheat_log()) {
        log_inv(k);
        if (D_004821B8 && k % 60 == 0) log_battle(k);
        if (!D_004821B8 && k % 300 == 0)
            fprintf(stderr, "CHEATWALK field=%llu mode=%u/%u walked=%.1f money=%lld lv/exp %d/%d %d/%d %d/%d\n",
                    (unsigned long long)k, D_004B51A0[0], D_004B51E0[0], g_walked, money(),
                    member(0) ? chara_level(member(0)) : 0, member(0) ? I32(member(0), 0x4B8) : 0,
                    member(1) ? chara_level(member(1)) : 0, member(1) ? I32(member(1), 0x4B8) : 0,
                    member(2) ? chara_level(member(2)) : 0, member(2) ? I32(member(2), 0x4B8) : 0);
    }
    /* random-battle tracking runs always (cheap), so switching instant win on mid-game works */
    if (D_004821B8) {
        if (g_rand_pending) {
            g_rand_battle = 1;
            g_rand_pending = 0;
            g_killed = 0;
        }
    } else {
        g_rand_battle = 0;
        g_fight_run = 0;
    }
    if (!rg_cheats_enabled()) return;
    if (rg_cheat(RG_CHEAT_INVINCIBLE) || rg_cheat(RG_CHEAT_INF_AP)) {
        for (int i = 0; i < 10; i++) {
            uint8_t *c = member(i);
            if (!c) continue;
            if (rg_cheat(RG_CHEAT_INVINCIBLE) && I32(c, 0x14) > 0 && I32(c, 0x14) < I32(c, 0x20))
                I32(c, 0x14) = I32(c, 0x20);
            if (rg_cheat(RG_CHEAT_INF_AP) && U16(c, 0x18) < U16(c, 0x26)) U16(c, 0x18) = U16(c, 0x26);
        }
    }
    g_fight_run = fight_on() ? g_fight_run + 1 : 0;
    if (rg_cheat(RG_CHEAT_INSTANT_WIN) && g_rand_battle && g_fight_run >= 30 && (g_fight_run - 30) % 60 == 0 &&
        g_killed < 4) {
        g_killed++;
        if (cheat_log()) fprintf(stderr, "CHEAT field %llu: instant win\n", (unsigned long long)k);
        kill_enemies();
    }
}

/* ================================================================== the in-game list */
enum { PG_MAIN, PG_GROUPS, PG_ITEMS, PG_CONFIRM, PG_MONEY, PG_PARTY, PG_MEMBER, PG_DONE };
enum { A_ITEMS = 1000, A_MONEY, A_PARTY, A_HELP, A_INSECTS, A_BACK };

#define ROWS_MAX 1200
#define NGROUP 17
static const char *const k_group[NGROUP] = {
    "Key items", "Consumables", "Shields", "Jaster's equipment", "Kisala's equipment", "Zegram's equipment",
    "Simon's equipment", "Steve's equipment", "Lilika's equipment", "Jupis's equipment", "Deego's equipment",
    "Other equipment", "Insectron items", "Revelation items", "Materials", "Factory parts", "Other items",
};

static struct {
    int on;            /* the Help list shows the cheats (from Settings, R1) */
    int pending;       /* Settings is closing toward the cheats */
    int page;
    int rows[ROWS_MAX];
    int n;
    int group, item, qty, member;
    int sel;           /* the row the cursor starts on after a page change */
    int back_sel[8];   /* the row a page was left from (by page) */
    char title[128];
    char note[128];    /* the last action's result, shown in the title */
} U;

static char g_lab[10][96], g_val[10][48];

static int group_of(int id)
{
    int r = rg_invsort_rank(id);
    return r >= 64 || r < 0 ? 16 : r >> 2;
}

static void build(void)
{
    U.n = 0;
    switch (U.page) {
    case PG_MAIN:
        U.rows[U.n++] = A_ITEMS;
        U.rows[U.n++] = A_MONEY;
        U.rows[U.n++] = A_PARTY;
        for (int i = 0; i < RG_CHEAT_COUNT; i++) U.rows[U.n++] = i;
        U.rows[U.n++] = A_HELP;
        U.rows[U.n++] = A_INSECTS;
        break;
    case PG_GROUPS: {
        int cnt[NGROUP] = { 0 };
        char nm[96];
        for (int id = 16000; id <= 17114; id++)
            if (item_listed(id, nm, sizeof nm)) cnt[group_of(id)]++;
        for (int g = 0; g < NGROUP; g++)
            if (cnt[g]) U.rows[U.n++] = g;
        break;
    }
    case PG_ITEMS: {
        char nm[96];
        for (int id = 16000; id <= 17114 && U.n < ROWS_MAX; id++)
            if (group_of(id) == U.group && item_listed(id, nm, sizeof nm)) U.rows[U.n++] = id;
        break;
    }
    case PG_CONFIRM:
        U.rows[U.n++] = 1;   /* Yes */
        U.rows[U.n++] = 0;   /* No */
        break;
    case PG_MONEY:
        for (int i = 0; i < 5; i++) U.rows[U.n++] = i;
        break;
    case PG_PARTY:
        for (int i = 0; i < 10; i++)
            if (member(i)) U.rows[U.n++] = i;
        break;
    case PG_MEMBER:
        for (int i = 0; i < 4; i++) U.rows[U.n++] = i;
        break;
    }
}

static const char *page_title(void)
{
    char nm[96];
    switch (U.page) {
    case PG_GROUPS: snprintf(U.title, sizeof U.title, "Cheats: Give items"); break;
    case PG_ITEMS: snprintf(U.title, sizeof U.title, "%s   Quantity < %d >", k_group[U.group], U.qty); break;
    case PG_CONFIRM:
        item_name(U.item, nm, sizeof nm);
        snprintf(U.title, sizeof U.title, "Give %d x %s?", U.qty, nm);
        break;
    case PG_MONEY: snprintf(U.title, sizeof U.title, "Cheats: Money (%lld G)", money()); break;
    case PG_PARTY: snprintf(U.title, sizeof U.title, "Cheats: Party"); break;
    case PG_MEMBER: {
        uint8_t *c = member(U.member);
        nm[0] = 0;
        if (c) CharaGetName_3ad2b0(c, nm);
        snprintf(U.title, sizeof U.title, "%s  (Lv %d)", nm, chara_level(c));
        break;
    }
    default: snprintf(U.title, sizeof U.title, "Cheats"); break;
    }
    if (U.note[0] && U.page != PG_CONFIRM) {
        size_t l = strlen(U.title);
        snprintf(U.title + l, sizeof U.title - l, "  -  %s", U.note);
    }
    return U.title;
}

static void row_text(int r, char *lab, int lc, char *val, int vc)
{
    int v = U.rows[r];
    lab[0] = val[0] = 0;
    switch (U.page) {
    case PG_MAIN:
        if (v < RG_CHEAT_COUNT) {
            snprintf(lab, (size_t)lc, "%s", rg_cheat_label(v));
            rg_cheat_value_text(v, val, vc);
        } else {
            static const char *const a[] = { "Give items", "Money", "Party: levels and abilities",
                                             "Unlock all Help and Info Edge entries", "Max out all insects" };
            snprintf(lab, (size_t)lc, "%s", a[v - A_ITEMS]);
            if (v <= A_PARTY) snprintf(val, (size_t)vc, ">");
        }
        break;
    case PG_GROUPS: snprintf(lab, (size_t)lc, "%s", k_group[v]); snprintf(val, (size_t)vc, ">"); break;
    case PG_ITEMS:
        item_name(v, lab, lc);
        break;
    case PG_CONFIRM: snprintf(lab, (size_t)lc, "%s", v ? "Yes" : "No"); break;
    case PG_MONEY: {
        static const char *const m[] = { "+1,000 G", "+10,000 G", "+100,000 G", "+1,000,000 G", "Maximum (99,999,999 G)" };
        snprintf(lab, (size_t)lc, "%s", m[v]);
        break;
    }
    case PG_PARTY: {
        uint8_t *c = member(v);
        if (c) CharaGetName_3ad2b0(c, lab);
        snprintf(val, (size_t)vc, "Lv %d", chara_level(c));
        break;
    }
    case PG_MEMBER: {
        static const char *const m[] = { "Level +1", "Level +10", "Maximum level", "Learn all abilities" };
        snprintf(lab, (size_t)lc, "%s", m[v]);
        break;
    }
    }
}

/* ---- the interface of the Help list overrides (overrides/src/main/menu/HelpBoard*.c) ---- */
int rg_cheatui_on(void) { return U.on; }
int rg_cheatui_pending(void) { return U.pending; }

/* Settings select state, R1: start toward the list (the Settings screen closes first) */
void rg_cheatui_request(void)
{
    if (cheat_log()) fprintf(stderr, "CHEATUI request\n");
    U.pending = 1;
}

/* the list opens (HelpBoardListOpen_34f140 in cheat mode) */
void rg_cheatui_begin(void)
{
    if (cheat_log()) fprintf(stderr, "CHEATUI begin\n");
    U.pending = 0;
    U.on = 1;
    U.page = PG_MAIN;
    U.sel = 0;
    U.note[0] = 0;
    U.qty = 1;
    build();
}

/* the list has closed (MenuHelpBoardCloseState_34e850): back to Settings */
static void restore_values(void);
void rg_cheatui_end(void)
{
    if (cheat_log()) fprintf(stderr, "CHEATUI end\n");
    U.on = 0;
    restore_values();
    rg_cheats_save();
}

int rg_cheatui_count(void) { return U.n; }
int rg_cheatui_first_row(void) { return U.sel; }
const char *rg_cheatui_title(void) { return page_title(); }

/* the texts of the visible rows: rows [top, top + 9) -> slots 0..8 */
const char *rg_cheatui_label(int slot, int top)
{
    int r = top + slot;
    if (slot < 0 || slot >= 10 || r < 0 || r >= U.n) return NULL;
    row_text(r, g_lab[slot], sizeof g_lab[slot], g_val[slot], sizeof g_val[slot]);
    return g_lab[slot];
}
const char *rg_cheatui_value(int slot) { return slot >= 0 && slot < 10 ? g_val[slot] : ""; }

static void go(int page, int sel)
{
    if (U.page >= 0 && U.page < 8) U.back_sel[U.page] = sel;
    U.page = page;
    U.sel = 0;
    build();
}

/* input on row r (absolute).  cmd: 0 accept, 1 back, 2 left, 3 right.
 * returns 0 nothing (or only the row's text changed: refill), 1 the page changed (refill, cursor
 * to rg_cheatui_first_row), 2 leave the list, -1 refused (buzzer) */
int rg_cheatui_input(int r, int cmd)
{
    int v = r >= 0 && r < U.n ? U.rows[r] : -1;
    if (cheat_log()) fprintf(stderr, "CHEATUI input page %d row %d cmd %d\n", U.page, r, cmd);
    if (cmd == 1) {
        int back = U.page == PG_ITEMS ? PG_GROUPS : U.page == PG_CONFIRM ? PG_ITEMS
                 : U.page == PG_MEMBER ? PG_PARTY : PG_MAIN;
        if (U.page == PG_MAIN) return 2;
        U.page = back;
        build();
        U.sel = U.back_sel[back] < U.n ? U.back_sel[back] : 0;
        return 1;
    }
    switch (U.page) {
    case PG_MAIN:
        if (v < 0) return 0;
        if (v < RG_CHEAT_COUNT) {
            if (cmd == 0) cmd = 3;
            return rg_cheat_step(v, cmd == 2 ? -1 : 1) ? 0 : -1;
        }
        if (cmd != 0) return 0;
        U.note[0] = 0;
        if (v == A_ITEMS) { go(PG_GROUPS, r); return 1; }
        if (v == A_MONEY) { go(PG_MONEY, r); return 1; }
        if (v == A_PARTY) { go(PG_PARTY, r); return 1; }
        if (v == A_HELP) {
            int n = set_flags(D_00453BD0) + set_flags(D_00454560);
            snprintf(U.note, sizeof U.note, "%d entries unlocked", n);
            return 0;
        }
        if (v == A_INSECTS) {
            snprintf(U.note, sizeof U.note, "%d insects maxed out", max_insects());
            return 0;
        }
        return 0;
    case PG_GROUPS:
        if (cmd != 0 || v < 0) return 0;
        U.group = v;
        U.qty = 1;
        go(PG_ITEMS, r);
        return 1;
    case PG_ITEMS:
        if (v < 0) return 0;
        U.sel = r;
        if (cmd == 2 || cmd == 3) {
            int q = U.qty + (cmd == 3 ? 1 : -1);
            U.qty = q < 1 ? 99 : q > 99 ? 1 : q;
            return 0;
        }
        if (cmd != 0) return 0;
        U.item = v;
        U.back_sel[PG_ITEMS] = r;
        U.page = PG_CONFIRM;
        build();
        U.sel = 1;   /* No */
        return 1;
    case PG_CONFIRM: {
        char nm[96];
        if (cmd != 0) return 0;
        U.page = PG_ITEMS;
        build();
        U.sel = U.back_sel[PG_ITEMS] < U.n ? U.back_sel[PG_ITEMS] : 0;
        if (v == 1) {
            int got = give_item(U.item, U.qty);
            item_name(U.item, nm, sizeof nm);
            if (got) snprintf(U.note, sizeof U.note, "got %d x %s", got, nm);
            else snprintf(U.note, sizeof U.note, "no room for %s", nm);
        } else {
            U.note[0] = 0;
        }
        return 1;
    }
    case PG_MONEY: {
        static const long long add[] = { 1000, 10000, 100000, 1000000 };
        uint8_t *p = party();
        if (cmd != 0 || v < 0 || !p) return 0;
        if (v < 4) PartyAddMoney_3c8e90(p, add[v]);
        else PartyAddMoney_3c8e90(p, 99999999LL - money());
        snprintf(U.note, sizeof U.note, "done");
        if (cheat_log()) fprintf(stderr, "CHEAT money row %d -> %lld\n", v, money());
        return 0;
    }
    case PG_PARTY:
        if (cmd != 0 || v < 0) return 0;
        U.member = v;
        U.note[0] = 0;
        go(PG_MEMBER, r);
        return 1;
    case PG_MEMBER: {
        uint8_t *c = member(U.member);
        int n = 0;
        if (cmd != 0 || !c) return 0;
        if (v == 0) n = level_up(c);
        else if (v == 1) for (int i = 0; i < 10 && level_up(c); i++) n++;
        else if (v == 2) for (int i = 0; i < 300 && level_up(c); i++) n++;
        else n = learn_all(c);
        if (cheat_log()) fprintf(stderr, "CHEAT member %d action %d -> %d (Lv %d)\n", U.member, v, n, chara_level(c));
        if (v == 3) snprintf(U.note, sizeof U.note, "%d abilities learned", n);
        else snprintf(U.note, sizeof U.note, n ? "level up" : "no more levels");
        return 0;
    }
    }
    return 0;
}

/* ------------------------------------------------------------------ widget texts */
void *UiFindWidget_290460(void *, int);
extern uint32_t D_00482360;   /* the main menu's sub-screen widget set (Settings, Help, ...) */

/* a widget's text elements: {s16 x, y; s32 string; u16 attr; s8 font; u8; u32 rgba}, x == -1 ends */
static uint8_t *widget_texts(int id)
{
    uint8_t *w = (uint8_t *)UiFindWidget_290460(GP(D_00482360), id);
    return w ? GP(W32(w, 0x28)) : NULL;
}

/* RG_CHEAT_DUMP=1: every widget of the set with its texts (stderr), to place the cheat texts */
static void dump_ui(uint32_t ui, const char *why, int sprites);
static void dump_widgets(const char *why) { dump_ui(D_00482360, why, 1); }
/* RG_CHEAT_DUMPMAIN=FIELD: the main menu's widget set (D_004DB1B0) with every sprite (the 9th-row
 * study: which pieces the top rows are made of) */
extern uint8_t D_004DB1B0[];
void rg_cheats_dump_main(uint64_t k)
{
    static long long at = -2;
    if (at == -2) at = getenv("RG_CHEAT_DUMPMAIN") ? atoll(getenv("RG_CHEAT_DUMPMAIN")) : -1;
    if ((long long)k == at) dump_ui((uint32_t)(uintptr_t)D_004DB1B0, "main menu", 1);
}
static void dump_ui(uint32_t ui, const char *why, int sprites)
{
    fprintf(stderr, "CHEATDUMP %s\n", why);
    for (int id = 0; id < 0x400; id++) {
        uint8_t *w = (uint8_t *)UiFindWidget_290460(GP(ui), id);
        if (!w) continue;
        uint8_t *sp = GP(W32(w, 0x20));
        uint8_t *t = GP(W32(w, 0x28));
        fprintf(stderr, "  w %#x pos %.0f,%.0f flags %#x\n", id, *(float *)(w + 0x14), *(float *)(w + 0x18),
                (unsigned)U16(w, 0x1C));
        for (int i = 0; sprites && sp && i < 32 && I16(sp, 0) != -1; i++, sp += 0x20)
            fprintf(stderr, "    spr[%d] tex %d +2 %d size %d,%d uv %d,%d uvsize %d,%d +10 %d,%d,%d,%d flags %#x\n", i,
                    I16(sp, 0), I16(sp, 2), I16(sp, 4), I16(sp, 6), I16(sp, 8), I16(sp, 0xA), I16(sp, 0xC),
                    I16(sp, 0xE), I16(sp, 0x10), I16(sp, 0x12), I16(sp, 0x14), I16(sp, 0x16), U16(sp, 0x1C));
        for (int i = 0; t && i < 32 && I16(t, 0) != -1; i++, t += 16) {
            const char *s = (const char *)GP(W32(t, 4));
            fprintf(stderr, "    [%d] %d,%d attr %#x font %d rgba %08x '%s'\n", i, I16(t, 0), I16(t, 2), U16(t, 8),
                    (int8_t)U8(t, 10), W32(t, 12), s ? s : "(null)");
        }
    }
}

static int16_t g_val_x0[10], g_val_saved;
#define VALUE_X_OFF 250   /* the value column, from the row text's x */

/* the value texts (0x216) moved to a column right of the labels (0x214); restored on leaving */
void rg_cheatui_place_values(void)
{
    uint8_t *v = widget_texts(0x216), *l = widget_texts(0x214);
    if (!v || !l) return;
    for (int i = 0; i < 10; i++) {
        if (I16(v + 16 * i, 0) == -1) break;
        if (!g_val_saved) g_val_x0[i] = I16(v + 16 * i, 0);
        I16(v + 16 * i, 0) = (int16_t)(I16(l + 16 * (i + 1), 0) + VALUE_X_OFF);
    }
    g_val_saved = 1;
    if (getenv("RG_CHEAT_DUMP")) dump_widgets("cheat list");
}

static void restore_values(void)
{
    uint8_t *v = widget_texts(0x216);
    if (!v || !g_val_saved) return;
    for (int i = 0; i < 10 && I16(v + 16 * i, 0) != -1; i++) I16(v + 16 * i, 0) = g_val_x0[i];
    g_val_saved = 0;
}

/* System > Settings opened: the R1 hint (cheats on) */
void rg_cheatui_settings_hint(void)
{
    if (getenv("RG_CHEAT_DUMP")) dump_widgets("settings");
}

/* ================================================================== the 9th main-menu row
 * (cheats.enabled on): "Cheats" below System, built from the game's own row pieces.  The top
 * menu's widget set (D_004DB1B0, resource 0x28) has 8 rows: bar 0x16+i, frame 0xD+i, word
 * 0x1E+i (a child of the bar), icon disc 0x39+i (its sprite's y is the row's), the rail's
 * connector pieces (0x42: one 56x39 piece per row) and its end piece with the fillet that joins
 * the last disc back to the rail (0x43 sprite 1, y 386 = 74 + 39 x 8).  Row 8 = copies of row 7's
 * bar / frame / word / icon under new ids (M9_*, added to the pool by the MenuMainInitMaybe_297ac0
 * override), the word drawn as game-font text, a 9th connector at y 386 and the end piece moved
 * one row down (y 425).  The overrides of the top-menu functions loop over rg_menu9_rows() rows
 * and take the ids from rg_menu9_*(); with cheats off: 8 rows and the game's own ids. */
#define M9_BAR 0x3F0
#define M9_FRAME 0x3F1
#define M9_WORD 0x3F2
#define M9_ICON 0x3F3
#define M9_ELEM 0x94
#define M9_SPR 0x20
void UiAddWidgets_2901d0(void *, void *, int);
int TopMenuLayoutEntries_294ad0(void *);
void *UiSetWidgetPos_290f60(int, int, int, int);
void *UiEntryListFindByTag_28ea40(void *, int);
void UiSetWidgetsVisibleById_291110(void *, int, int, int);
static uint8_t g_m9_elem[5][M9_ELEM];
static uint8_t g_m9_spr[3][10 * M9_SPR];     /* bar, frame, icon sprite copies */
static uint8_t g_m9_word_spr[M9_SPR];        /* the word: no sprite (terminator only) */
static uint8_t g_m9_word_txt[2][16];         /* the word: one game-font text */
static uint8_t g_m9_rail[10 * M9_SPR];       /* 0x42: 9 connectors + terminator */
static uint32_t g_m9_ui;                     /* the widget set the row was added to */
static int g_m9_added, g_m9_on;
static uint32_t g_m9_rail_orig;              /* 0x42's own sprite list */
static uint8_t *g_m9_fillet;                 /* 0x43 sprite 1 (moved while on) */
static const char k_m9_word[] = "Cheats";

int rg_menu9_rows(void) { return g_m9_on ? 9 : 8; }
int rg_menu9_bar(int i) { return i == 8 ? M9_BAR : 0x16 + i; }
int rg_menu9_frame(int i) { return i == 8 ? M9_FRAME : 0xD + i; }
int rg_menu9_word(int i) { return i == 8 ? M9_WORD : 0x1E + i; }
int rg_menu9_icon(int i) { return i == 8 ? M9_ICON : 0x39 + i; }
int rg_menu9_art(int i) { return i == 8 ? 7 : i; }   /* the row whose icon / table entries row 8 borrows */

/* the pool's extra entries for MenuMainInitMaybe_297ac0's UiInitWidgetPool_290390 */
int rg_menu9_extra(void) { return rg_cheats_enabled() ? 4 : 0; }

static uint8_t *m9_find(int id) { return (uint8_t *)UiFindWidget_290460(GP(g_m9_ui), id); }

static int m9_copy_spr(uint8_t *dst, uint32_t src, int max)
{
    int n = 0;
    uint8_t *s = GP(src);
    if (!s) { I16(dst, 0) = -1; return 0; }
    while (n < max - 1 && I16(s + n * M9_SPR, 0) != -1) n++;
    memcpy(dst, s, (size_t)(n + 1) * M9_SPR);   /* with the terminator */
    return n;
}

static void m9_rail(int on)
{
    uint8_t *r = m9_find(0x42), *e = m9_find(0x43), *s;
    if (!r || !e || !(s = GP(W32(e, 0x20)))) return;
    if (on) {
        if (W32(r, 0x20) != (uint32_t)(uintptr_t)g_m9_rail) {
            uint8_t *o = GP(W32(r, 0x20));
            if (!o) return;
            g_m9_rail_orig = W32(r, 0x20);
            /* the 9th connector (a copy of the first, one row lower), then the game's 8 */
            memcpy(g_m9_rail, o, M9_SPR);
            I16(g_m9_rail, 2) = (int16_t)(I16(o, 2) + 39);
            m9_copy_spr(g_m9_rail + M9_SPR, g_m9_rail_orig, 9);
            W32(r, 0x20) = (uint32_t)(uintptr_t)g_m9_rail;
        }
        if (!g_m9_fillet && I16(s + M9_SPR, 0) != -1) {
            g_m9_fillet = s + M9_SPR;
            I16(g_m9_fillet, 2) = (int16_t)(I16(g_m9_fillet, 2) + 39);
        }
    } else {
        if (W32(r, 0x20) == (uint32_t)(uintptr_t)g_m9_rail && g_m9_rail_orig) W32(r, 0x20) = g_m9_rail_orig;
        if (g_m9_fillet) I16(g_m9_fillet, 2) = (int16_t)(I16(g_m9_fillet, 2) - 39);
        g_m9_fillet = NULL;
    }
}

/* the widget list: links {u32 elem, u32 prev, u32 next} from the set's +0 head */
static uint8_t *m9_link(void *ui, int id)
{
    for (uint8_t *l = GP(W32(ui, 0)); l; l = GP(W32(l, 8))) {
        uint8_t *e = GP(W32(l, 0));
        if (!e) return NULL;
        if (U16(e, 0) == id) return l;
    }
    return NULL;
}
static void m9_move_after(void *ui, int id, int after)
{
    uint8_t *n = m9_link(ui, id), *a = m9_link(ui, after), *pv, *nx;
    if (!n || !a || n == a) return;
    pv = GP(W32(n, 4));
    nx = GP(W32(n, 8));
    if (pv) W32(pv, 8) = W32(n, 8); else W32(ui, 0) = W32(n, 8);
    if (nx) W32(nx, 4) = W32(n, 4);
    nx = GP(W32(a, 8));
    W32(n, 4) = (uint32_t)(uintptr_t)a;
    W32(n, 8) = W32(a, 8);
    if (nx) W32(nx, 4) = (uint32_t)(uintptr_t)n;
    W32(a, 8) = (uint32_t)(uintptr_t)n;
}

/* the top menu's row count in its entry list (tag 1: +0xE the last row, +0x12 the last index) */
static void m9_entry(void *list, int rows)
{
    uint8_t *e = (uint8_t *)UiEntryListFindByTag_28ea40(list, 1);
    if (!e) return;
    I16(e, 0xE) = (int16_t)(rows - 1);
    I16(e, 0x12) = (int16_t)(rows - 1);
    if (I16(e, 0x16) > rows - 1) I16(e, 0x16) = (int16_t)(rows - 1);
}

/* MenuMainInitMaybe_297ac0 override, after the resource's widgets were added (pool sized with
 * rg_menu9_extra()): cheats on -> the row's widgets; off -> nothing (the game's menu) */
void rg_menu9_init(void *ui)
{
    static const int src[4] = { 0x1D, 0x14, 0x25, 0x40 };
    static const int dst[4] = { M9_BAR, M9_FRAME, M9_WORD, M9_ICON };
    g_m9_ui = (uint32_t)(uintptr_t)ui;
    g_m9_added = g_m9_on = 0;
    g_m9_fillet = NULL;          /* the resource was (re)loaded: its pieces are the game's */
    g_m9_rail_orig = 0;
    if (!rg_cheats_enabled()) return;
    memset(g_m9_elem, 0, sizeof g_m9_elem);
    for (int k = 0; k < 4; k++) {
        uint8_t *o = m9_find(src[k]), *e = g_m9_elem[k];
        if (!o) return;
        memcpy(e, o, M9_ELEM);
        U16(e, 0) = (uint16_t)dst[k];
        for (int j = 0; j < 4; j++)
            if (U16(e, 2) == src[j]) U16(e, 2) = (uint16_t)dst[j];   /* the word's parent: the new bar */
    }
    m9_copy_spr(g_m9_spr[0], W32(g_m9_elem[0], 0x20), 10);
    W32(g_m9_elem[0], 0x20) = (uint32_t)(uintptr_t)g_m9_spr[0];
    m9_copy_spr(g_m9_spr[1], W32(g_m9_elem[1], 0x20), 10);
    W32(g_m9_elem[1], 0x20) = (uint32_t)(uintptr_t)g_m9_spr[1];
    m9_copy_spr(g_m9_spr[2], W32(g_m9_elem[3], 0x20), 10);
    W32(g_m9_elem[3], 0x20) = (uint32_t)(uintptr_t)g_m9_spr[2];
    I16(g_m9_spr[2], 2) = (int16_t)(I16(g_m9_spr[2], 2) + 39);   /* the disc one row lower */
    /* the word: the game font instead of the word art (no "Cheats" in the label atlas) */
    I16(g_m9_word_spr, 0) = -1;
    W32(g_m9_elem[2], 0x20) = (uint32_t)(uintptr_t)g_m9_word_spr;
    memset(g_m9_word_txt, 0, sizeof g_m9_word_txt);
    I16(g_m9_word_txt[0], 0) = 6;
    I16(g_m9_word_txt[0], 2) = 3;
    W32(g_m9_word_txt[0], 4) = (uint32_t)(uintptr_t)k_m9_word;
    U8(g_m9_word_txt[0], 10) = 2;                      /* the menus' font */
    W32(g_m9_word_txt[0], 12) = 0xFF404040;            /* bright, as the row words */
    I16(g_m9_word_txt[1], 0) = -1;
    W32(g_m9_elem[2], 0x28) = (uint32_t)(uintptr_t)g_m9_word_txt;
    U16(g_m9_elem[2], 0x1C) = (uint16_t)(U16(g_m9_elem[2], 0x1C) | 0x400);
    UiAddWidgets_2901d0(ui, g_m9_elem, 0);
    for (int k = 0; k < 4; k++) UiSetWidgetsVisibleById_291110(ui, dst[k], 1, 1);
    /* draw order = list order: each new widget right after its row-7 original (UiAddWidgets_2901d0
     * appends at the tail, which would draw the bar over the rail and above other screens) */
    for (int k = 0; k < 4; k++) m9_move_after(ui, dst[k], src[k]);
    g_m9_added = g_m9_on = 1;
    m9_rail(1);
    if (getenv("RG_CHEAT_DUMP")) dump_ui(g_m9_ui, "menu9", 1);
}

/* MenuMainInitMaybe_297ac0 override, after its entry list was loaded */
void rg_menu9_init_entry(void *list)
{
    if (g_m9_on) m9_entry(list, 9);
}

/* MenuTopSelectState_2953b0 override, every frame: F1 can switch cheats while the menu is open */
void rg_menu9_sync(void *list)
{
    int want = g_m9_added && rg_cheats_enabled();
    if (want == g_m9_on) return;
    g_m9_on = want;
    for (int k = 0; k < 4; k++)
        UiSetWidgetsVisibleById_291110(GP(g_m9_ui), M9_BAR + k, want, 1);
    m9_rail(want);
    {
        uint8_t *e = (uint8_t *)UiEntryListFindByTag_28ea40(list, 1);
        int was = e ? I16(e, 0x16) : 0;
        m9_entry(list, want ? 9 : 8);
        if (e && I16(e, 0x16) != was) {
            /* the cursor was on the row that went: on System now, laid out and the hand moved as a
             * cursor move does (TopMenuLayoutEntries_294ad0, the list's cursor callback) */
            TopMenuLayoutEntries_294ad0(e + 4);
            UiSetWidgetPos_290f60((int)g_m9_ui, 0x227, I16(e, 4), I16(e, 6) + I16(e, 0x16) * I16(e, 0xA));
        }
    }
}

/* the cheat list opened from the 9th row (not from Settings): it slides the row's own bar up as
 * its tab and goes back to the top menu (MenuTopSelectState_2953b0 case 8, the HelpBoard overrides) */
static int g_m9_from_row;
void rg_cheatui_request_row(void)
{
    rg_cheatui_request();
    g_m9_from_row = 1;
}
int rg_cheatui_from_row(void) { return g_m9_from_row && (rg_cheatui_on() || rg_cheatui_pending()); }
void rg_cheatui_row_done(void) { g_m9_from_row = 0; }
