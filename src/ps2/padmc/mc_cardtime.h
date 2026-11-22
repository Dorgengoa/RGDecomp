/* SPDX-License-Identifier: CC0-1.0 */
/* ORACLE ONLY (rg_ps2_padmc; lane emurt dev): the card time model of the memory-card server HLE
 * (mcserv.c) and the test SDK's card client (tests/padmc/sdk/libmc.c): the virtual time a
 * memory-card operation takes on the PS2 bus clock, and the operations numbered as retail
 * libmc's RPC function numbers.  The shipping game has no card timing: its save calls complete
 * inside the call (src/native/saves/rg_save.h).  Moved here from src/native/saves/mc_time.c.
 * Placeholder values until a PCSX2 trace measures the game's load/save steps (docs/PADMC.md
 * "Open questions" 8). */
#ifndef RG_PS2_MC_CARDTIME_H
#define RG_PS2_MC_CARDTIME_H
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct mc_time_config {
    uint64_t op_cycles;           /* every operation (default 1 ms) */
    uint64_t read_cycles_per_kb;  /* default 2.5 ms per KB (~400 KB/s) */
    uint64_t write_cycles_per_kb; /* default 6 ms per KB (~170 KB/s) */
    uint64_t format_cycles;       /* default 2 s */
} mc_time_config;
void mc_time_default_config(mc_time_config *c);
void mc_time_configure(const mc_time_config *c); /* NULL = defaults */
const mc_time_config *mc_time_get_config(void);
/* Operations (numbered as retail libmc's RPC function numbers). */
enum {
    MC_OP_GETINFO = 0x01, MC_OP_OPEN = 0x02, MC_OP_CLOSE = 0x03, MC_OP_SEEK = 0x04,
    MC_OP_READ = 0x05, MC_OP_WRITE = 0x06, MC_OP_FLUSH = 0x0A, MC_OP_CHDIR = 0x0C,
    MC_OP_GETDIR = 0x0D, MC_OP_SETINFO = 0x0E, MC_OP_DELETE = 0x0F, MC_OP_FORMAT = 0x10,
    MC_OP_UNFORMAT = 0x11, MC_OP_ENTSPACE = 0x12, MC_OP_SLOTMAX = 0x15, MC_OP_INIT = 0xFE
};
/* Cost of `op` that returned `result` (bytes for READ / WRITE), in bus cycles. */
uint64_t mc_time_cost(int op, int result);

#ifdef __cplusplus
}
#endif
#endif
