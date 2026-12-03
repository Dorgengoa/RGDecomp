/* rg-override: replaces game/src/main/map/TaskUpdateFogParam_201240.c sha256 f2ab3424bab423f2b443d2801b070b7d34e9d3fd1ab31ce254c44f460fe23383
 * why: Dorgenark Insectron (lane dorginsect): during a crew match (Insectron board, game mode 15, played on the ship) the fog comes from the battle stage's area (0x7D0) instead of the leader's ship area; with the ship's fog the far side of the board (the enemy's insects, their hit effects) was fogged out (src/game/rg_dorgins.c) */
/* rgp:protos */
#define RGP_SELF_TaskUpdateFogParam_201240 1
#include "port/game_protos.h"
#line 1
#include "types.h"

/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/

int rg_dorgins_match_active(void);
void rg_dorgins_field_frame(void);
int rg_dorgins_fog_off(void);

void TaskUpdateFogParam_201240(void)
{
    void *temp_16;
    s32 temp_2;
    s32 temp_2_2;
    s32 temp_16_2;
    s32 temp_16_3;

    rg_dorgins_field_frame();   /* the bar's Insectron table (lane dorginsect) */
    temp_16 = GetGameData_1fede0();
    temp_2 = ((s32)ActionMgrFindById_233b50(((s32)GetActionMgr_1fdb50()),
                           *(s16 *)((u8 *)*(void **)((u8 *)temp_16 + 0x18) + 0x18E)));
    if (temp_2 != 0) {
        temp_2_2 = ((s32)GetMapMgr_201a90());
        temp_16_2 = ((s32)MapGetEnvSlots_1e57a0(temp_2_2));
        temp_16_3 = CharaGetAreaId_213c90(temp_2);
        if (rg_dorgins_match_active() && GetGameMode_1f59c0() == 15) {
            temp_16_3 = 0x7D0;
            if (rg_dorgins_fog_off()) {   /* test: no fog at all during a crew match */
                MapEnvSlotsSetTarget_1e5e40((void *)(temp_2_2 + 0x68), 0x7D0, 0, 128.0f, 128.0f, 128.0f, 1.0f, 60000.0f, 0.0f, 0.0f);
                return;
            }
        }
        MapApplyAreaEnv_1e2bc0(temp_2_2, temp_16_3, !MapSlotsFindById_1e4b90(temp_2_2, MapEnvSlotGetId_1e5b50(temp_16_2, 1), 0));
    }
}
