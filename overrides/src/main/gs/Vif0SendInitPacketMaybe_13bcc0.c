/* rg-override: replaces game/src/main/gs/Vif0SendInitPacketMaybe_13bcc0.c sha256 2737a6d74d9832cb343f6d360cbd51ee7d60269ca536abe63ffb4eb51241f8bf
 * why: asm body (asmexclude); (emufinal finisher mesh r2) native: the VIF0 init chain (MAIN .data 0x445810, VU0
 * micro / data memory loads) has no consumer -- VU0 macros are plain C (RG_VU0_PLAIN) and nothing runs VU0 code --
 * so nothing is sent.  (Before: sceDmaGetChan(0) / sceDmaSend / sceDmaSync on channel 0, which libdma_native.c
 * counted and completed at the call.) */
#include "types.h"

/* Called once by GfxSysInit_15dd20. */
void Vif0SendInitPacketMaybe_13bcc0(void)
{
}
