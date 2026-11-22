/* rg-override: replaces game/src/main/sys/GameModeDispatch_27c670.c sha256 633b90d60b6437ff492250cd4a2a894f6718531c48919669c16ee0565759aa02
 * why: free camera (docs/INPUT.md "Free camera", src/game/rg_freecam.c): a free-camera frame is the
 * game's own pause path made stricter -- no game-mode update; the task flags pushed, every task
 * before the first draw task off (load + step), "Event Obj Lock" on (as the pause), the HUD /
 * menu / message / letterbox draw tasks off unless input.free_camera_hud, the pause step forced
 * to 2 for the frame (draw tasks act as in the pause), flags and pause step restored.  Without
 * a free camera the generated body runs unchanged. */
/* rgp:protos */
#define RGP_SELF_GameModeDispatch_27c670 1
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
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
extern u8 D_0045FEB0[];
extern u8 D_0045FED0[];
extern u8 D_0045FF78[];
extern u8 D_0045FFC8[];
extern u8 D_00460608[];
extern s32 D_004821E0;
extern s32 D_0048276C;          /* pause step (GetPauseStep_2f6660) */
extern u8 D_004D7FA0[];         /* the task table (TaskRunAll_27c280) */
/* (port, src/game/rg_freecam.c) */
int rg_freecam_frame_begin(void);
int rg_freecam_hide_hud(void);
typedef struct FcTask { s32 unk0; void (*unk4)(void); s32 pad[2]; } FcTask;

/* the draw tasks a free-camera frame hides: 2D over the scene (HUD, menus, messages, letterbox,
 * markers), not the scene, its effects or the screen fade */
static int FcIsHud(void (*fn)(void))
{
    return fn == (void (*)(void))TaskDrawStatus_2058b0 || fn == (void (*)(void))TaskDrawIconStealth_202630 ||
           fn == (void (*)(void))CompassHudDraw_1f6f60 || fn == (void (*)(void))MinimapDraw_1ffbc0 ||
           fn == (void (*)(void))TaskDrawMenuWarp_1ffb60 || fn == (void (*)(void))TaskDrawDebugAction_343070 ||
           fn == (void (*)(void))TaskDrawEvent1_27ab50 || fn == (void (*)(void))DrawEventFrameTask_27a870 ||
           fn == (void (*)(void))TaskDrawCaption_1ffb00 || fn == (void (*)(void))BattleMenuDraw_203e70 ||
           fn == (void (*)(void))TaskDrawMenuEasyChange_2030a0 || fn == (void (*)(void))TaskDrawMenuBtlChg_204ab0 ||
           fn == (void (*)(void))TaskDrawMenuMain_2049d0 || fn == (void (*)(void))TaskDrawMenuTrans_203830 ||
           fn == (void (*)(void))TaskDrawMenuSpace_2046f0 || fn == (void (*)(void))TaskDrawMenuShop_203720 ||
           fn == (void (*)(void))TaskDrawMenuThink_203620 || fn == (void (*)(void))TaskDrawMenuInsectEntry_203360 ||
           fn == (void (*)(void))TaskDrawMenuHelp_203280 || fn == (void (*)(void))TaskDrawMenuInsectCage_203180 ||
           fn == (void (*)(void))TaskDrawMenu7thMystery_203530 || fn == (void (*)(void))TaskDrawMenuCompleteCheck_203450 ||
           fn == (void (*)(void))TaskDrawMenuInsect_319dc0 || fn == (void (*)(void))TaskDrawMenuWin_204320 ||
           fn == (void (*)(void))TaskDrawMenuInsectVs_202e90 || fn == (void (*)(void))TaskDrawMenuInsectResultThunk_202dd0 ||
           fn == (void (*)(void))MenuTestDraw_2038f0 || fn == (void (*)(void))TaskDrawMenuFactory_204860 ||
           fn == (void (*)(void))TaskDrawMenuFactory2_204850 ||
           fn == (void (*)(void))LoadingIconDraw_2ee320 || fn == (void (*)(void))TaskDrawMessage_27a8b0 ||
           fn == (void (*)(void))TaskDrawPauseFilter_2f5ae0 || fn == (void (*)(void))DrawEventIconTask_27aac0 ||
           fn == (void (*)(void))TaskDrawTargetMng1_313590 || fn == (void (*)(void))TaskDrawTargetMng2_313580 ||
           fn == (void (*)(void))TaskDrawThinkCircle_345d50 || fn == (void (*)(void))TaskDrawObjectCursor_2cee40 ||
           fn == (void (*)(void))TaskDrawAttackChain2_1f93a0;
}

s32 GameModeDispatch_27c670(void) {
    s32 a;
    s32 b;
    s32 h;
    s32 r;
    u8 ok;
    u8 *p;
    u8 *e;

    if (((unsigned char)GetGameExitRequest_1f57e0()) != 0) {
        DrawCtxVif1HandlerStop_15dc40();
        return 0;
    }
    if (rg_freecam_frame_begin() != 0) {   /* rg-override: free camera */
        FcTask *t;
        s32 ps = D_0048276C;
        TaskStatePushAll_27c220();
        for (t = (FcTask *)D_004D7FA0; t->unk0 != 0 && t->unk4 != (void (*)(void))TaskUpdateDrawInfo_2f6ff0; t++) {
            TaskSetFlag_1f5750(t, 0, 0);
        }
        TaskSetEnabled_27c2a0(1, D_0045FFC8);
        if (rg_freecam_hide_hud() != 0) {
            for (; t->unk0 != 0; t++) {
                if (FcIsHud(t->unk4)) {
                    TaskSetFlag_1f5750(t, 0, 0);
                }
            }
        }
        if (ps == 0) {
            D_0048276C = 2;
        }
        r = (u8)TaskRunAll_27c280();
        D_0048276C = ps;
        TaskStatePopAll_27c250();
        return r;
    }
    if (GetPauseStep_2f6660() == 0 || ((unsigned char)SaveIsBusy_376b00()) != 0) {
        do {
            if (((ReturnZero_207f40() != 0) ^ 1) == 0) {
                break;
            }
            h = ((s32)GetGameReqQueue_1f5bc0());
            Nop_209f40();
            if (GameReqListPeek_20a1e0(h, &a, &b) != 0) {
                ok = ((unsigned char)GetGameReqHold_1f5870());
                if (ok && a == 3 && GetGameMode_1f59c0() != 3) {
                    if (GetGameMode_1f59c0() != 7 || GetGameModePhase_1f59b0() >= 200) {
                        ok = 0;
                    }
                }
                if (!ok) {
                    switch (a) {
                    case 2:
                        SetGameExitRequest_1f57d0(1);
                        break;
                    case 0:
                        GameModeStackPop_1f58a0();
                        break;
                    case 11:
                        GameReqQueuePeekWarp_1f5a40(&D_004821E0);
                    default:
                        GameModeStackPush_1f58f0(a, b);
                        break;
                    }
                    GameReqListPopFront_20a0c0(h);
                }
            }
            r = 0;
            switch (GetGameMode_1f59c0()) {
            case 1: r = GameStartModeUpdate_2858f0(); break;
            case 3: r = LoadingModeUpdate_285450(); break;
            case 4: r = DiscChangeModeUpdate_2850b0(); break;
            case 5: r = MapWarpModeUpdate_284060(); break;
            case 6: r = FieldExploreModeUpdate_2833a0(); break;
            case 7: r = BattleModeUpdate_280220(); break;
            case 9: r = AttackChainModeUpdate_27f840(); break;
            case 10: r = AbilityModeUpdate_27f810(); break;
            case 11: r = TransporterWarpModeUpdate_27f140(); break;
            case 12: r = CharaInteractModeUpdateMaybe_27ec90(); break;
            case 13: r = TreasureBoxModeUpdate_27ea10(); break;
            case 14: r = InsectMenuModeUpdate_27e610(); break;
            case 15: r = InsectBattleModeUpdate_27e0d0(); break;
            case 16: r = FactoryModeUpdate_27db40(); break;
            case 17: r = MainMenuModeUpdate_27d460(); break;
            case 19: r = SpaceMenuModeUpdate_27d130(); break;
            case 20: r = TransporterMenuModeUpdate_27cc20(); break;
            case 21: r = DebugActionModeUpdate_27ca30(); break;
            }
        } while (r != 0);
    }
    if (GetPauseStep_2f6660() == 2 || GetPauseStep_2f6660() == 3) {
        if (((unsigned char)SaveIsBusy_376b00()) == 0) {
            TaskStatePushAll_27c220();
            TaskSetEnabled_27c2a0(0, D_0045FEB0);
            TaskSetEnabled_27c2a0(0, D_0045FED0);
            p = ((u8 *)TaskFind_27c2f0(D_0045FF78));
            e = ((u8 *)TaskFind_27c2f0(D_00460608));
            if (p != 0 && e != 0) {
                for (; p != e; p += 0x10) {
                    TaskSetFlag_1f5750(p, 0, 0);
                }
            }
            TaskSetEnabled_27c2a0(1, D_0045FFC8);
            r = (u8)TaskRunAll_27c280();
            TaskStatePopAll_27c250();
            return r;
        }
    }
    return TaskRunAll_27c280();
}
