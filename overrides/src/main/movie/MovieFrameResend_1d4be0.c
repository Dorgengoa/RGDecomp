/* rg-override: replaces game/src/main/movie/MovieFrameResend_1d4be0.c sha256 8b1cb1698138caa9b4deb2b6e39723c208c8a4627a8ce34d2e096f4e31b6c20c
 * why: (emufinal av, R19) the movie frame is a native texture (MovieFrameQueueSendNext_1d4b20 override,
 *      contract C4) that nothing else overwrites, so there is nothing to send again: the VoBuf tag walk,
 *      the VIF1 handler stop and the channel-2 DMA send / sync of the slot's GIF packet are gone. */
/* rgp:protos */
#define RGP_SELF_MovieFrameResend_1d4be0 1
#include "port/game_protos.h"
#line 1
#include "types.h"

void MovieFrameResend_1d4be0(void)
{
}
