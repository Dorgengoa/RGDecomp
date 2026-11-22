/* rg-override: replaces game/src/overlays/insect/insect/insect_InsectPieceRollVsResist_512bf0.c sha256 0cf4069adae7f97fa1019c5d882c5a333e3305e694d183110a4c591670d909ed
 * why: online: the resist / status roll (site 3) is recorded / replayed */
/* rgp:protos */
#define RGP_SELF_insect_InsectPieceRollVsResist_512bf0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
/* insect 0x00512BF0 -- 132 bytes, 33 instructions.
 * `% 100` by a constant is a real `div` with no trap, so no
 * `#pragma divbyzerocheck` is needed.  The tail is `slt` + `xori 1`, i.e. the
 * two-return-constants fold of [[ixa03 lever 3]] written as a value.
 */

/*rgp*/
/*rgp*/

#ifdef __cplusplus
extern "C" {
#endif
int rg_insnet_hook(void *battle, int id);   /* rg-override: src/game/rg_insnet.c */
void rg_insnet_setstate(void *battle, int v, int level);
int rg_insnet_roll(int site);
void rg_insnet_roll_discard(void);
int rg_insnet_cursor_gate(void *cursor_set);
#ifdef __cplusplus
}
#endif
s32 insect_InsectPieceRollVsResist_512bf0(void *o, s32 a, s32 b)
{
    if (insect_InsectPieceTestStatus_513280(o, 0xD) != 0) {
        return 0;
    }
    if (b >= 0x2710) {
        return 1;
    }
    return (rg_insnet_roll(3) % 100) >= (a - ((b - 1) * 10));
}
