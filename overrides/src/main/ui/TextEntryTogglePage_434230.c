/* rg-override: replaces game/src/main/ui/TextEntryTogglePage_434230.c sha256 523dfcdb67fb50da818eddd7349560630260a45249938c96829f2706ec52f493
 * why: the online battle's address pad has no letter pages: its page key ('A' cell) is Back and L2
 * does nothing (src/game/rg_textentry.c rg_addrpad_toggle); retail otherwise */
/* rgp:protos */
#define RGP_SELF_TextEntryTogglePage_434230 1
#include "port/game_protos.h"
#line 1
#include "types.h"

typedef struct Obj00434230 {
    u8 pad0[0xE0];
    s16 unkE0;
    s16 unkE2;
} Obj00434230;

/*rgp*/

extern int rg_addrpad_active(void);   /* rg-override: src/game/rg_textentry.c */
extern void rg_addrpad_toggle(void *entry);
void TextEntryTogglePage_434230(Obj00434230 *self)
{
    if (rg_addrpad_active()) {
        rg_addrpad_toggle(self);   /* rg-override */
        return;
    }
    s16 temp_6;

    temp_6 = self->unkE0;
    if ((temp_6 == 1) || (temp_6 == 3)) return;
    if (self->unkE2 == 0) {
        self->unkE2 = 1;
    } else {
        self->unkE2 = 0;
    }
    TextEntrySetPageTexts_434160(self, self->unkE2);
}
