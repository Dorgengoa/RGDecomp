/* rg-override: replaces game/src/main/file/FileSysInit_1818e0.c sha256 83ab88cd513280e153a840b2b3244fd5c9cb3c6c24ce75b0f9ccfeb3cf9771f5
 * why: C2 kernel boundary (emufinal lane kern): semaphore / VBlank / delay sites are rg_sync_* / rg_loop_* calls (tools/native/rg_sync_rewrite.py) */
/* rgp:protos */
#define RGP_SELF_FileSysInit_1818e0 1
#include "port/game_protos.h"
#line 1
#include "types.h"
#include "port/rg_sync.h" /* rg-override: C2 kernel boundary */
/*rgp*/extern s32 D_0047E028,D_0047E02C,D_0048120C;
s32 FileSysInit_1818e0(void){s32 data[8] __attribute__((aligned(16)));s32 id;if(D_0048120C)return 0;data[2]=1;data[1]=1;data[5]=0;D_0047E02C=rg_sync_create(data[2], data[1], "FileSysInit_1818e0");id=rg_sync_create(data[2], data[1], "FileSysInit_1818e0");D_0047E028=id;if(id<0 || D_0047E02C<0){if(id>=0)rg_sync_delete(id);if(D_0047E02C>=0)rg_sync_delete(D_0047E02C);return 0;}FileAliasTableSet_1816a0(0,0);D_0048120C=1;return 1;}
