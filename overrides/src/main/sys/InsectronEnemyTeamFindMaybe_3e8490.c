/* rg-override: replaces game/src/main/sys/InsectronEnemyTeamFindMaybe_3e8490.c sha256 d7a149d2633b982827cb670383e95d2c4e40c6ee1eee8d08cc3fcef200cda89d
 * why: Dorgenark Insectron (lane dorginsect): during a crew match the enemy team is a copy of the retail record with the crew member's rows (src/game/rg_dorgins.c) */
/* rgp:protos */
#define RGP_SELF_InsectronEnemyTeamFindMaybe_3e8490 1
#include "port/game_protos.h"
#line 1
#include "types.h"

/*rgp*/
/*rgp*/

/* Tail value is TableFindFloorByKey_40b230's; the StateVarGet_3ccac0 result lands in argument
   three, so it is a named intermediate in the source. */

void *rg_dorgins_team(void *rec);

s32 InsectronEnemyTeamFindMaybe_3e8490(u8 *p, s32 a, s32 b)
{
    s32 r;

    r = ((short)StateVarGet_3ccac0(*(s32 *)(p + 0x10), 5));
    return (s32)(long)rg_dorgins_team((void *)(long)TableFindFloorByKey_40b230(*(s32 *)(*(u8 **)(p + 0x8) + 0xA0), a, r, b));
}
