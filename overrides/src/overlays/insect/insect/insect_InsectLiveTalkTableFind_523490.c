/* rg-override: replaces game/src/overlays/insect/insect/insect_InsectLiveTalkTableFind_523490.c sha256 d94e965f7ad81dda8336da296136b8a64ddf58e8b64e4f2c78e56088c1766922
 * why: a name the announcer table does not hold (a Dorgenark crew match, lane dorginsect) walks the whole table, and some entries' +0x2C name is NULL: strcmp(k, NULL) read address 0 (harmless on the EE, a crash on the host).  NULL names (and a NULL key) are skipped; every retail lookup hits a named entry first, so retail behaviour is unchanged */
/* rgp:protos */
#define RGP_SELF_insect_InsectLiveTalkTableFind_523490 1
#include "port/game_protos.h"
#line 1
#include "types.h"
/* insect 0x00523490 -- 164 bytes.  A cursor cache: try the remembered index
 * first, and only on a miss walk the table from the top.  The cursor advance
 * sits in the `for` INCREMENT after `i++`, which is the order retail puts in
 * the loop-test delay slot. */

typedef struct Ent {
    u8  pad00[0x2C];
    s32 f2C;                        /* +0x2C */
} Ent;

typedef struct Tbl {
    Ent *f00;                       /* +0x00 */
    u8   pad04[0x08 - 0x04];
    s32  f08;                       /* +0x08 */
    s32  f0C;                       /* +0x0C */
} Tbl;

extern s32 strcmp(s32 k, s32 v);

s32 insect_InsectLiveTalkTableFind_523490(Tbl *t, s32 k)
{
    Ent *p;
    s32 i;
    Ent *q;

    if (k == 0) {
        return -1;
    }
    p = t->f00;
    q = &p[t->f0C];
    if (q->f2C != 0 && strcmp(k, q->f2C) == 0) {
        return t->f0C;
    }
    for (i = 0; i < t->f08; i++, p++) {
        if (p->f2C != 0 && strcmp(k, p->f2C) == 0) {
            t->f0C = i;
            return i;
        }
    }
    return -1;
}
