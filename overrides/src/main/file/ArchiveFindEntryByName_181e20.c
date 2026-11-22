/* rg-override: replaces game/src/main/file/ArchiveFindEntryByName_181e20.c sha256 d528f448138935e57cbb0083473d39696ca0f950fd664cd4b93af1422aa2f59b
 * why: native renderer census (docs/NATIVE-RENDER.md "API cut 3D 5", lane cut3d5): every archive member
 *      lookup hands its name to the renderer (nr_api3d_member), which labels a mesh the decoder refuses with
 *      the model file it was built from (RG_NR_REFUSED=1, tools/native/cut3d_refused.py).  No other change. */
/* rgp:protos */
#define RGP_SELF_ArchiveFindEntryByName_181e20 1
#include "port/game_protos.h"
#line 1
#include "types.h"

/*rgp*/

extern void nr_api3d_member(const char *name);   /* (cut3d5) nr_api3d.h */

void *ArchiveFindEntryByName_181e20(void *arg0, s8 *arg1)
{
    s8 *name;
    u8 *e;
    s8 c;

    if (arg0 == NULL) {
        return NULL;
    }
    if (arg1 == NULL) {
        return NULL;
    }
    if (*arg1 == 0) {
        return NULL;
    }
    name = arg1;
    while ((c = *arg1) != 0) {
        if (c == 0x2F) {
            name = arg1 + 1;
        }
        arg1++;
    }
    nr_api3d_member((const char *)name);   /* (cut3d5) */
    for (e = (u8 *)arg0; *(s8 *)e != 0; e += *(s32 *)(e + 0x48)) {
        if (Strcasecmp_1345b8(e, name) == 0) {
            return e;
        }
    }
    return NULL;
}
