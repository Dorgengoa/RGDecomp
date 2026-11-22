/* rg-override: replaces game/src/main/movie/MoviePlayerStart_1d5b50.c sha256 4388e3ee33175f855616b7e3241be77e1f530080e8e2a3355c844e9c7bbe57ae
 * why: movie layer replaced by the port's movie service (docs/MOVIE.md "Override list"):
 * no movie threads, no VBLANK/DMAC handlers.  (emufinal av, R19) no GS upload packets either
 * (GsUploadImage16Blocks_1d27a0 per VoBuf slot): frames go to a native texture
 * (MovieFrameQueueSendNext_1d4b20 override). */
/* rgp:protos */
#define RGP_SELF_MoviePlayerStart_1d5b50 1
#include "port/game_protos.h"
#line 1
#include "types.h"

extern s32 D_004817E4;

void MoviePlayerStart_1d5b50(u8 *arg0, s32 arg1)
{
    if (*(u8 *)(arg0 + 0x17900) == 0) {
        AudioDecSetInputVolume_1d2b90(0);
        MovieSetTargetTexByName_1d5650((int)arg0, arg1); /* D_004817A8: the movie texture's node */
        D_004817E4 = 0;
        *(u8 *)(arg0 + 0x17900) = 1;
    }
}
