/* rg-override: replaces game/src/main/item/ItemSpecialWeaponConsumeCharge_3d2c20.cpp sha256 4a2cb8c9f8ac0fe0690a9d9a61b5b4dfe525aa512cbe06f0d2112dcd392aba86
 * why: cheats (docs/SETTINGS.md "Cheats", src/game/rg_cheats_game.c): the generated body renamed *_orig and wrapped; cheats off (rg_cheat() 0) = the generated body unchanged */
/* rgp:protos */
#line 1
#include "types.h"

struct V3d2c20 {
    VC_VPTR_MEMBER;
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    s32 f5c() { return VCM0(s32, 0x5C); }
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    s32 f3b0() { return VCM0(s32, 0x3B0); }
    void f3b4(s32 a0) { VCM(void, (void *, s32), 0x3B4, a0); }
};

struct S3d2c20v {
    VC_VPTR_MEMBER;
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    
    s32 f108(s32 a0) { return VCM(s32, (void *, s32), 0x108, a0); }
};

struct S3d2c20 : S3d2c20v {
    u8 pad4[0xC];
    s32 m10;
    u8 pad14[0xC];
    f32 m20;
    s16 m24;
    s16 m26;
};

extern "C" {
V3d2c20 * PartyFindItemHolder_3d4c20(S3d2c20 *);
u8 *ItemDefGetSpecialWeaponData_40e0e0(s32);
extern f32 D_0047D258;
}

extern "C" s32 ItemSpecialWeaponConsumeCharge_3d2c20_orig(S3d2c20 *self)
{
    u8 *info;
    s32 n;
    s32 v;
    s32 rem;
    s16 t;
    V3d2c20 *o;

    info = ItemDefGetSpecialWeaponData_40e0e0(self->m10);
    if (info == NULL) {
        return 0;
    }
    if (!(self->m24 & 1)) {
        return 0;
    }
    n = *(s8 *)(info + 0x2D);
    v = (s32)(D_0047D258 + self->m20);
    if (v < n) {
        n = v;
    }
    rem = v - n;
    self->m20 = (f32)rem;
    self->m26 = 0;
    self->m24 &= ~5;
    if (rem < *(s8 *)(info + 0x2C)) {
        self->m24 &= ~0x20;
    }
    if (rem <= 0) {
        t = self->m24 | 0x10;
        self->m24 = t;
        self->m24 = t | 8;
        self->m20 = 0.0f;
        o = PartyFindItemHolder_3d4c20(self);
        if (o != NULL && self->f108(o->f5c()) != 0) {
            v = o->f3b0();
            if (v > 0) {
                o->f3b4(v - 1);
            }
        }
    } else {
        self->m24 |= 2;
    }
    return n;
}

/* (cheats) 3 = special weapons stay charged: after the game's use, filled again
 * (ItemSpecialWeaponGaugeFill_3d2f90, the fill a new special weapon gets) */
extern "C" int rg_cheat(int id);
extern "C" s32 ItemSpecialWeaponGaugeFill_3d2f90(void *, s32);
extern "C" s32 ItemSpecialWeaponConsumeCharge_3d2c20(S3d2c20 *self)
{
    s32 r = ItemSpecialWeaponConsumeCharge_3d2c20_orig(self);
    if (rg_cheat(3)) {
        ItemSpecialWeaponGaugeFill_3d2f90(self, 1);
    }
    return r;
}
