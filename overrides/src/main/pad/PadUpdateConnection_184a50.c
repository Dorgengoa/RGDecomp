/* rg-override: replaces game/src/main/pad/PadUpdateConnection_184a50.c sha256 2089793d114bd15965128860b0e06a04aae06779f880746b09b1bfb9e26f4dc3
 * why: the pad state is the game pad record (include/port/rg_pad.h, lane emurt dev).  The game's
 *      connection steps (its phase numbers 0x28 / 0x46 ..., the values it stores in `state` and
 *      `id`) are the game's own and stay; what they read is computed from the record:
 *        state     the value the game stores: 99 port closed, 5 opened and not reported yet,
 *                  6 a controller, 0 none (pad_state below)
 *        request   2 while the port is not reported yet, else 0 (a request applies in the call)
 *        kind      rg_gamepad_kind_of (4 digital, 7 analog; 0 while not ready); the game's
 *                  "listed mode" read is the same value
 *        counts    the DS2's modes / motors (rg_gamepad_ds2) while ready / connected. */
#include "port/rg_pad.h"
/* rgp:protos */
#define RGP_SELF_PadUpdateConnection_184a50 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */
typedef struct Pad {
    s32 f0;
    s32 f4;
    s32 f8;
    s32 fC;
    s32 f10;
    s32 phase;
    s32 state;
    s32 id;
    s32 cur;
    s32 prev;
    u8 pad28[6];
    u8 act[6];
} Pad;
/*rgp*/
extern s32 D_0047E03C;
/* the value the game stores in `state` */
static s32 pad_state(const rg_gamepad *g)
{
    if (!g || !g->open)
        return 99;
    if (g->fresh)
        return 5;
    return g->connected ? 6 : 0;
}
/* the game's request state: 2 pending (port not reported yet), 0 done */
static s32 pad_request(const rg_gamepad *g) { return g && g->open && g->fresh ? 2 : 0; }
s32 PadUpdateConnection_184a50(Pad *p, s32 port, s32 slot, s32 arg3)
{
    const rg_gamepad *g;
    s32 *phase;
    s32 *state;
    s32 *id;
    s32 *cur;
    s32 *prev;
    s32 ok;
    s32 m;
    s32 n;
    s32 i;
    ok = 0;
    id = &p->id;
    phase = &p->phase;
    state = &p->state;
    cur = &p->cur;
    prev = &p->prev;
    g = rg_gamepad_port(port);
    rg_sync_wait(D_0047E03C);
    *state = pad_state(g);
    if (*state == 0) {
        *phase = 0;
    }
    switch (*phase) {
    case 0:
        if (*state == 6 || *state == 2) {
            m = rg_gamepad_kind_of(g);
            if (m == 0) break;
            n = m; /* the listed mode's kind */
            *id = n;
            if (n > 0) m = n;
            switch (m) {
            case 4:
                *phase = 0x28;
                break;
            case 7:
                *phase = 0x46;
                break;
            default:
                *phase = 0x63;
                break;
            }
        }
        break;
    case 0x28:
        if (!rg_gamepad_ready(g) || rg_gamepad_ds2.modes == 0) {
            *phase = 0x63;
            break;
        }
        *phase = *phase + 1;
    case 0x29:
        if (rg_gamepad_request_mode(port, 1, RG_GP_ANALOG_LOCK) == 1) {
            *phase = *phase + 1;
        }
        break;
    case 0x2A:
        if (pad_request(g) == 0) {
            *phase = 0;
        }
        break;
    case 0x46:
        if (!(g && g->open && g->connected) || rg_gamepad_ds2.motors == 0) {
            *phase = 0x63;
        }
        p->act[0] = 0;
        p->act[1] = 1;
        for (i = 2; i < 6; i++) {
            p->act[i] = 0xFF;
        }
        if (rg_gamepad_request_motor_map(port, p->act) != 0) {
            *phase = *phase + 1;
        }
        break;
    case 0x47:
        if (pad_state(g) != 5) {
            *phase = 0x63;
        }
        break;
    default:
        if (*state == 6 || *state == 2) {
            if ((*cur = PadReadData_184df0(p, port, slot)) != 0) {
                if (*prev != 0 && *cur != *prev) {
                    *prev = 0;
                    *phase = 0;
                } else {
                    ok = 1;
                }
                *prev = *cur;
            }
        }
        break;
    }
    rg_sync_signal(D_0047E03C);
    if (*cur != 7) {
        p->f4 = 0x80;
        p->f8 = 0x80;
        p->fC = 0x80;
        p->f10 = 0x80;
    }
    if (ok == 0) {
        p->f0 = 0;
        p->f4 = 0x80;
        p->f8 = 0x80;
        p->fC = 0x80;
        p->f10 = 0x80;
    }
    return ok;
}
