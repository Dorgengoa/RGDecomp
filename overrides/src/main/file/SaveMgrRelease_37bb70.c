/* rg-override: replaces game/src/main/file/SaveMgrRelease_37bb70.c sha256 998fbed00c81d2661be81b6bbcad42ef89918b86fa2cffe25c9ab0aecfc7e9eb
 * why: native save service (src/native/saves/rg_save.h, PLAN.md D9): the card session ends with rg_save_stop()
 *      directly instead of the sceMcEnd thunk (emufinal lane kern). */
/* rgp:protos */
#define RGP_SELF_SaveMgrRelease_37bb70 1
#include "port/game_protos.h"
#line 1
#include "types.h"

extern int rg_save_stop(void); /* src/native/saves/rg_save.h */

/*rgp*/
/*rgp*/
/*rgp*/

extern void *D_004831D0;
extern s32 D_004831D4;
extern s32 D_004831D8;
extern s32 D_004831F8;
extern u8 D_004831F0;

void SaveMgrRelease_37bb70(void)
{
    void *p;

    if (D_004831D0 != 0) {
        rg_save_stop();
    }
    p = GetGameData_1fede0();
    if (p != 0) {
        GameDataReleaseWorld_3e53e0(p);
    }
    D_004831D0 = 0;
    D_004831D4 = 0;
    D_004831D8 = 0;
    D_004831F8 = 0;
    D_004831F0 = 0;
}
