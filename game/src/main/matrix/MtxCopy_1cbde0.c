/* rgp:protos */
#define RGP_SELF_MtxCopy_1cbde0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/vmath.h" /* was libvu0.h */

typedef rg_u128 u128;

void MtxCopy_1cbde0(u128 *d, u128 *s)
{  rg_u128 g_a1 = 0; rg_u128 g_a2 = 0; rg_u128 g_a3 = 0; rg_u128 g_t0 = 0;
    do { const char *rg_s_ = (const char *)(s); char *rg_d_ = (char *)(d);           g_a1 = rgv_ld(rg_s_ + 0x00); g_a2 = rgv_ld(rg_s_ + 0x10);           g_a3 = rgv_ld(rg_s_ + 0x20); g_t0 = rgv_ld(rg_s_ + 0x30);           rgv_st(rg_d_ + 0x00, g_a1); rgv_st(rg_d_ + 0x10, g_a2);           rgv_st(rg_d_ + 0x20, g_a3); rgv_st(rg_d_ + 0x30, g_t0); } while (0);
}
