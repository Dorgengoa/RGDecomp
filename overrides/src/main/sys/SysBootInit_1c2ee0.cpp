/* rg-override: replaces game/src/main/sys/SysBootInit_1c2ee0.cpp sha256 1f34d7b0be69826afd0fb0d853a42201e337f2048e559ea7c79131456294223e
 * why: native audio (emufinal av, R18 / R15): the boot step that was the pcm_mixer RPC setup
 *      (SoundRpcInit_1bc840: bind the IOP mixer, stage buffer, slot thread, VBlank handler) is the
 *      PCM stream service start here, a direct engine call plus the game's own stream-slot state
 *      (C2 semaphores, the slot step as an rg_task, the VBlank-end phase call).  Same order, same
 *      ids and names as the retail init; SoundRpcInit_1bc840 / SoundRpcShutdown_1bc760 left the link. */
/* rgp:protos */
#line 1
#include "types.h"
#include "port/native_audio.h" /* rg-override: direct PCM mixer calls (emufinal av) */
#include "port/rg_loop.h"      /* rg-override: C2 task / VBlank phase call (emufinal av) */
#include "port/rg_sync.h"      /* rg-override: C2 kernel boundary */

class VE {
    u8 pad_[0x4394];
public:
    VC_VPTR_MEMBER;
    void f0C() { VCM0(void, 0xC); }
};

/* Boot sequence.  `sltiu $1,$2,0x10` after strlen means strlen is declared to
   return u32 (an s32 return gives slti).
   Indirect call: table pointer at 0x4394 of the object returned by
   GetStaticScene_1c6c70, slot 0xC (C_table shape - the pointer is not at offset 0). */


extern "C" void PadOpenPorts_1c6bf0(void);
extern "C" void SysParamTableLoadDefaults_1c6b20(void);
extern "C" void PadUpdate_1843a0(void *);
extern "C" void IopHeapInitOnce_1c2310(void);
extern "C" void SoundIopInit_1b7160(void);
extern "C" s32 SysGetSoundThreadStack_1c3530(void);
extern "C" void SoundSysInit_1b6f70(void *);
extern "C" void SoundSpuInit_1bb710(s32);
extern "C" void CdDiskWatchInit_17ff70(s32);
extern "C" void MakeCdPath_17fe90(void *);
extern "C" void CdDiskWatchSetEnabled_17fe80(s32);
extern "C" void DiscStatusInit_39eed0(void);
extern "C" void SysTickThreadStart_1c3470(void);
extern "C" void GfxSysInit_15dd20(s32);
extern "C" s32 GameDataHeapInit_1fed00(void);
extern "C" s32 MenuResStackInit_206980(void);
extern "C" void *GetMainStack_1c6dc0(void);
extern "C" void *Memalign_130ba8(s32, s32);
extern "C" void MemStackInit_14d810(void *, void *, s32);
extern "C" void MemStackReset_14d830(void *);
extern "C" void *GetStaticScene_1c6c70(void);
extern "C" void SoundSetThreadedUpdate_1c3520(s32);
extern "C" void SysStateSetFlagRelated_1c6ac0(s32);
extern "C" void FrameCounterReset_1c6b10(void);
extern "C" void SetVblankCallback_15df10(void *);
extern "C" void SysVblankCallback_1c33a0(void);
extern "C" u32 strlen(char *);
extern "C" char *strcpy(char *, char *);

extern "C" u8 D_004B2570[];
extern "C" char D_0045B028[];
extern "C" char D_0045B038[];
extern "C" s32 D_0047DF30;
extern "C" s32 D_00481550;
extern "C" s32 D_0047E224;

/* ---- the PCM stream service (was SoundRpcInit_1bc840 / SoundRpcShutdown_1bc760) ---------------- */
extern "C" s32 SoundStreamSysInitMaybe_1bf790(s32);
extern "C" s32 SoundStreamSysShutdownMaybe_1bf780(void);
extern "C" s32 SoundVblankIntrHandler_1bd6f0(void);
extern "C" void SoundStreamSlotThreadMain_1bc520(void);
extern "C" s32 D_0047E210;          /* VBlank-end phase call registered */
extern "C" s32 D_0047E214;          /* slot wake semaphore */
extern "C" s32 D_0047E218;          /* mixer call lock (retail RPC lock; created, kept for the ids) */
extern "C" s32 D_0047E21C;          /* slot task id */
extern "C" s32 D_004814F0[4] __attribute__((section(".sdata")));
extern "C" s32 D_0048150C;
extern "C" volatile s32 D_00481500;
extern "C" volatile s32 D_00481504;

/* (emufinal av, C2) the VBlank-end handler as a phase call of the loop */
static void SoundPcmVblank(void *arg) { (void)arg; SoundVblankIntrHandler_1bd6f0(); }

static void SoundPcmStreamRelease(void)
{
    rg_audio_pcm_stop();
    rg_audio_pcm_shutdown();
    if (D_0047E210 >= 0) {
        rg_loop_call_vblank(0, 0, RG_VBLANK_END);
    }
    if (D_0047E21C >= 0) {
        D_00481500 = 1;
        if (D_00481504 == 0) {
            D_00481504 = 1;
            if (rg_sync_poll(D_0047E214) < 0) {
                rg_sync_signal(D_0047E214);
            }
            D_00481504 = 0;
        }
    }
    if (D_0047E214 >= 0) {
        rg_sync_delete(D_0047E214);
    }
    if (D_0047E218 >= 0) {
        rg_sync_delete(D_0047E218);
    }
    D_0047E21C = -1;
    D_0047E214 = -1;
    /* (emufinal av r3) the retail IOP heap free of the mixer stage buffer (D_004814D8) is gone: the
     * native PCM stream service never takes an IOP heap address (D_004814D8 stays 0) */
    SoundStreamSysShutdownMaybe_1bf780();
}

static s32 SoundPcmStreamStart(s32 prio)
{
    s32 i;

    /* the names are the retail creator's (kernel-object trace) */
    D_0047E214 = rg_sync_create(0, 1, "SoundRpcInit_1bc840");
    D_0047E218 = rg_sync_create(1, 1, "SoundRpcInit_1bc840");
    if (D_0047E214 < 0 || D_0047E218 < 0) {
        SoundPcmStreamRelease();
        return 0;
    }
    D_0047E21C = rg_task_create("SoundStreamSlotThreadMain_1bc520", (void (*)(void *))SoundStreamSlotThreadMain_1bc520, 0,
                                prio - 5);
    if (D_0047E21C < 0) {
        SoundPcmStreamRelease();
        return 0;
    }
    rg_task_start(D_0047E21C);
    rg_loop_call_vblank(SoundPcmVblank, 0, RG_VBLANK_END);
    D_0047E210 = 1; /* registered (the release removes it) */
    rg_audio_pcm_open(1, 0x1000, 3);
    SoundStreamSysInitMaybe_1bf790(prio);
    i = 0;
    do {
        D_004814F0[i] = 0;
        i++;
    } while (i < 4);
    D_0048150C = 0;
    return 1;
}

typedef struct {
    s32 a;
    s32 b;
    s32 c;
    s8 d;
} Cfg;

extern "C" void SysBootInit_1c2ee0(void)
{
    Cfg cfg __attribute__((aligned(16)));
    s32 a;
    s32 b;
    s32 n;
    char *buf;
    void *obj;

    PadOpenPorts_1c6bf0();
    SysParamTableLoadDefaults_1c6b20();
    PadUpdate_1843a0(D_004B2570);
    PadUpdate_1843a0(D_004B2570);
    IopHeapInitOnce_1c2310();
    SoundIopInit_1b7160();
    cfg.a = 5;
    cfg.b = 0;
    cfg.c = 0;
    cfg.d = 1;
    cfg.b = SysGetSoundThreadStack_1c3530();
    cfg.c = 0x2000;
    cfg.a = D_0047DF30 - 0xA;
    SoundSysInit_1b6f70(&cfg);
    SoundPcmStreamStart(D_0047DF30);
    SoundSpuInit_1bb710(4);
    CdDiskWatchInit_17ff70(D_0047DF30 - 5);
    MakeCdPath_17fe90(D_0045B028);
    CdDiskWatchSetEnabled_17fe80(1);
    DiscStatusInit_39eed0();
    SysTickThreadStart_1c3470();
    GfxSysInit_15dd20(2);
    a = GameDataHeapInit_1fed00();
    b = MenuResStackInit_206980();
    n = 0x19E000 - a - b;
    buf = (char *)GetMainStack_1c6dc0();
    if (strlen(D_0045B038) < 0x10) {
        strcpy(buf, D_0045B038);
    }
    MemStackInit_14d810(buf, Memalign_130ba8(0x10, n * 0x10), n);
    MemStackReset_14d830(buf);
    obj = GetStaticScene_1c6c70();
    ((VE *)obj)->f0C();
    D_00481550 = 0;
    SoundSetThreadedUpdate_1c3520(0);
    SysStateSetFlagRelated_1c6ac0(0);
    SysStateSetFlagRelated_1c6ac0(1);
    FrameCounterReset_1c6b10();
    SetVblankCallback_15df10((void *)SysVblankCallback_1c33a0);
    D_0047E224 = 0;
}
