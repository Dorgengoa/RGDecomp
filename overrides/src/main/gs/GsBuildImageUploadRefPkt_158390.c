/* rg-override: replaces game/src/main/gs/GsBuildImageUploadRefPkt_158390.c sha256 00f01a7e8ddbab4ef50847eae2296eee242fdb093fc6b1574623f5e00fef023d
 * why: native renderer "API cut" step 3, first part (docs/NATIVE-RENDER.md "API cut 3", lane apicut3 2026-11-14;
 * RG_NR_API >= 3, default off; src/native/render/nr_api.h): the upload is noted where it is built (destination and the
 * game's source texels: the table texture handles are made from); otherwise the generated file unchanged.
 * emurt lane tex: the upload is a typed record of the native texture store (nr_texstore_upload_at, E1): no command
 * packet, no upload table; finisher r1: no transfer words written by this function in any build (the oracle twin's
 * record is written by nr_texstore.c's GS-model branch). */
/* rgp:protos */
#define RGP_SELF_GsBuildImageUploadRefPkt_158390 1
#include "port/game_protos.h"
#line 1
#pragma optimization_level 3
#pragma opt_propagation off
#pragma opt_pulloutconstants off
#include "types.h"

#include "port/rg_texstore.h"   /* (emurt tex) contract E1: nr_texstore_upload_at */
s32 GsBuildImageUploadRefPkt_158390(u32 *p, s32 dbp, s32 dpsm, s32 dbw, s32 addr, s32 qwc, s32 dsax, s32 dsay, s32 rrw, s32 rrh) {
    /* [port] (emurt tex, finisher r1) the upload is a typed record of the texture store at this place in the frame
     * list (contract E1): nothing is written into the game's buffer natively; the game's cursor advances by the words
     * returned.  The oracle twin's build writes the game's own transfer record there (nr_texstore.c). */
    nr_texref a = rg_texstore_area((u32)dbp, (u32)dbw, (u32)dpsm);
    return nr_texstore_upload_at((void *)p, 1, &a, dsax, dsay, rrw, rrh, (u32)addr, qwc > 0 ? (u32)qwc * 16u : 0u);
}
