/* rg-override: replaces game/src/main/sound/SoundStreamSlotResume_1bcc30.c sha256 50ea8e0b9234f6d7592049ff379c4c5a87877244780703c88cec6898631bb06b
 * why: C2 kernel boundary (emufinal av): semaphores / delays as rg_sync / rg_loop calls */
/* rgp:protos */
#define RGP_SELF_SoundStreamSlotResume_1bcc30 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */

typedef struct Q1bcc30 {
    u8 pad00[0xC];
    s32 m0C;
    u8 pad10[0x40];
    u8 m50;
    u8 pad51[0x3];
    s32 m54;
    u32 m58;
    u8 m5C[0xCC];
} Q1bcc30;

extern Q1bcc30 D_004A25F0[];
extern s32 D_004814F0[2];

s32 SoundStreamSlotResume_1bcc30(s32 i)
{
    volatile s32 *volatile sem;
    volatile s32 *s;
    Q1bcc30 *q;
    u8 r;
    s32 t;

    if (i < 0 || i >= 4) {
        q = 0;
    } else {
        q = &D_004A25F0[i];
    }
    if (q != 0) {
        if (D_004814F0[i] == 0) {
            q = 0;
        }
    } else {
        q = 0;
    }
    if (q == 0) {
        return -1;
    }
    s = (volatile s32 *)&q->m0C;
    sem = s;
    if (q->m0C > 0) {
        rg_sync_wait(*s);
    }
    if (q->m50 == 0 && q->m54 == q->m58) {
        r = 0;
    } else {
        t = (s32)q->m58;
        q->m5C[t] = 3;
        q->m58 = (q->m58 + 1) % 0x18;
        q->m50 = 0;
        r = 1;
    }
    s = sem;
    if (*s > 0) {
        rg_sync_signal(*s);
    }
    return r;
}
