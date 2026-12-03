/* rg-override: replaces game/src/main/chara/CharaApplyDamage_3b1ed0.cpp sha256 57ed1fa694dbe08f200907edc4b7cf3444639adde83858bad09b2b2581c2cb82
 * why: cheats (docs/SETTINGS.md "Cheats", src/game/rg_cheats_game.c): the generated body renamed *_orig and wrapped; cheats off (rg_cheat() 0) = the generated body unchanged */
/* rgp:protos */
#line 1
#include "types.h"

class ClassX {
public:
    VC_VPTR_MEMBER;
    
    
    
    
    
    
    
    
    
    
    
    
    void v_13() { VCM0(void, 0x3C); }
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    s32 v_46(int rgp_fwd1 = 0, int rgp_fwd2 = 0, int rgp_fwd3 = 0) { return VCM(s32, (void *, int, int, int), 0xC0, rgp_fwd1, rgp_fwd2, rgp_fwd3); }
    
    
    
    
    
    
    
    
    
    
    
    s32 v_58() { return VCM0(s32, 0xF0); }
    
    void v_60(s32 a0) { VCM(void, (void *, s32), 0xF8, a0); }
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    void v_199(s32 a0) { VCM(void, (void *, s32), 0x324, a0); }
    
    
    void v_202(s32 a0) { VCM(void, (void *, s32), 0x330, a0); }
};

extern "C" s32 CharaApplyDamage_3b1ed0_orig(ClassX *arg0, s32 arg1, s32 arg2, int rgp_a3) {
    s32 temp_16;
    s32 temp_16_2;

    if (arg0->v_46((int)(long)(arg1), (int)(long)(arg2), (int)(long)(rgp_a3)) != 0) {
        return 0;
    }
    temp_16_2 = arg0->v_58();
    arg0->v_60(-arg1);
    arg0->v_13();
    temp_16 = temp_16_2 - arg0->v_58();
    if (arg2 != 0) {
        arg0->v_202(arg2);
    }
    if (arg0->v_46() != 0) {
        arg0->v_199(0);
    }
    return temp_16;
}

/* (cheats) rg_cheat ids: src/settings/rg_cheats.h (0 invincible, 4 damage) */
extern "C" int rg_cheat(int id);
extern "C" float rg_cheat_mult(int id);
extern "C" int rg_cheat_is_party(void *obj);
extern "C" s32 CharaApplyDamage_3b1ed0(ClassX *arg0, s32 arg1, s32 arg2, int rgp_a3) {
    if (rg_cheat(0) && rg_cheat_is_party(arg0)) {
        return 0;                                   /* invincible party: no damage, no hit */
    }
    if (arg1 > 0 && rg_cheat(4) && !rg_cheat_is_party(arg0)) {
        f32 d = (f32)arg1 * rg_cheat_mult(4);       /* damage dealt x N / one hit */
        arg1 = d >= 99999999.0f ? 99999999 : (s32)d;
    }
    return CharaApplyDamage_3b1ed0_orig(arg0, arg1, arg2, rgp_a3);
}
