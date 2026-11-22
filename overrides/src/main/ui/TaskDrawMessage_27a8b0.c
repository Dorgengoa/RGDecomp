/* rg-override: replaces game/src/main/ui/TaskDrawMessage_27a8b0.c sha256 85dd50862eaab9484385a7431ed01e3d2ba9cf6b3fe073ea69421665a70eb181
 * why: while the online battle's address pad is up (src/game/rg_textentry.c) the stadium's help line,
 * a message window, is not drawn: it covered the pad's keys.  Drawing only; retail otherwise */
/* rgp:protos */
#define RGP_SELF_TaskDrawMessage_27a8b0 1
#include "port/game_protos.h"
#line 1
#include "types.h"

/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/

/* Decoded by the pass-11 symbolic executor (build/w1_gen11.py):
   stores in listing order, return value read off $v0 at the jr,
   field types by ACCESS WIDTH.  The BUILD arbitrates -- this unit
   is here because its bytes are retail's bytes. */

extern int rg_addrpad_active(void);   /* rg-override: src/game/rg_textentry.c */
void TaskDrawMessage_27a8b0(void)
{
    s32 r0;
    s32 rv2;
    s32 r1;
    s32 r3;
    s32 r4;

    if (rg_addrpad_active()) {
        return;   /* rg-override: the address pad is up */
    }
    r0 = GetCurEventPlayer_26b830();
    rv2 = 0;
    if (r0 != 0) {
        r1 = SysModeMsgIsKeyCapWarpStartMaybe_27bc40();
        if (r1 != 0) {
            return;
        }
        rv2 = r1;
    }
    r3 = ((s32)GetMesMgr_277e90());
    r4 = (MesMgrDrawAll_277a50(r3), (s32)0);
}
