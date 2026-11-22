/* rg-override: replaces game/src/main/font/FontDrawGaiji_26dd50.c sha256 ec0ce4103002ff676bb60aae5e3b1a9ae9ba9bdf162b01031e558d45af7eefdd
 * why: emufinal lane api2d: GsPkt builder calls rewritten on the native 2D API (include/port/rg2d.h, contract C1; tools/native/rg2d_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_FontDrawGaiji_26dd50 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg2d.h"

typedef struct Rect {
    s32 a, b, c, d;
} Rect;

typedef struct Info {
    s16 m0;
    s16 m2;
    s16 m4;
    s16 m6;
    s8 m8;
    s8 m9;
    s8 mA;
} Info;

/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/
/*rgp*/

void FontDrawGaiji_26dd50(s32 arg0, s32 arg1, s32 arg2, s32 arg3, s32 arg4, s64 arg5)
{
    Info *p;

    p = ((Info *)FontFindGaijiMetric_26f8c0(arg0, arg2 & 0xFFFF));
    if (p != 0) {
        Rect r2 __attribute__((aligned(16)));
        Rect r1 __attribute__((aligned(16)));
        s32 e;
        s32 m2;
        s32 m4;
        s32 m6;
        s32 m8;
        s32 m9;
        s32 mA;

        m2 = p->m2;
        m4 = p->m4;
        m6 = p->m6;
        m9 = p->m9;
        m8 = p->m8;
        mA = p->mA;
        if (((signed char)TextStyleGetFontType_26ede0(arg0)) == 2) {
            mA++;
        }
        rg2d_texture_node(arg1, GaijiGetTex_270510());
        FontGetLineAdvance_26f390(arg0, &e);
        r1.a = m4;
        r1.b = m2;
        r1.c = m8;
        r1.d = m6;
        r2.a = arg4 + mA + (e - m8) / 2;
        r2.b = arg3 + m9;
        r2.c = m8;
        r2.d = m6;
        TextQuadEmitRgba_26fb00(arg1, &r2, &r1, &arg5);
    }
}
