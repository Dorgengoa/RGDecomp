/* rg-override: replaces game/src/main/chara/CharaSysEncounterDistTick_3a5890.c sha256 fc006cefba5d2fd6f2129c0e33a5e7bb97422b03868b8ba5afdbd11941d32950
 * why: cheats (docs/SETTINGS.md "Cheats", src/game/rg_cheats_game.c): the generated body renamed *_orig and wrapped; cheats off (rg_cheat() 0) = the generated body unchanged */
/* rgp:protos */
#define RGP_SELF_CharaSysEncounterDistTick_3a5890 1
#include "port/game_protos.h"
#line 1
#include "types.h"

typedef struct {
    u8 pad0[4];
    u8 f0 : 1;
    u8 f1 : 1;
    u8 f2 : 1;
    u8 pad5[0x1B];
    f64 d;
} Obj;

/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
extern u8 *D_004837C0;

f64 CharaSysEncounterDistTick_3a5890_orig(Obj *arg0, f32 x) {
    f64 d;

    if (D_004837C0 == NULL) {
        return 0.0;
    }
    if (*(*(u8 **)(D_004837C0 + 0x20) + 0x24C) & 1) {
        return 0.0;
    }
    if (!arg0->f0) {
        return 0.0;
    }
    if (!arg0->f2) {
        return 0.0;
    }
    if (GetGameMode_1f59c0() != 6) {
        return arg0->d;
    }
    d = arg0->d;
    if (((unsigned char)DoubleLess_1002b0(d, 0.0)) != 0) {
        return -1.0;
    }
    if (((unsigned char)DoubleEqual_1002f0(0.0, d)) != 0) {
        return 0.0;
    }
    if (PartyGetEncounterRec_3cb040(*(s32 *)(D_004837C0 + 0x18)) == 0) {
        return arg0->d;
    }
    d = arg0->d;
    arg0->d = d - x;
    if (((unsigned char)DoubleLessEqual_100280(arg0->d, 0.0)) != 0) {
        arg0->d = 0.0;
        CharaSysQueueEncounter_3a5730(arg0, -1, 0, 0);
    }
    return arg0->d;
}

/* (cheats) 5 = random encounters: the distance walked counts x0 (none) .. x4 */
int rg_cheat(int id);
float rg_cheat_mult(int id);
void rg_cheats_note_walk(float x);   /* (test log only: the distance walked) */
f64 CharaSysEncounterDistTick_3a5890(Obj *arg0, f32 x)
{
    rg_cheats_note_walk(x);
    if (rg_cheat(5)) {
        x = x * rg_cheat_mult(5);
    }
    return CharaSysEncounterDistTick_3a5890_orig(arg0, x);
}
