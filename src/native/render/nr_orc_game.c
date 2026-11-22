/* SPDX-License-Identifier: CC0-1.0 */
/* (lane orc) linked into rg-game-oracle only (cmake/game_link.cmake): hands the oracle twin's typed-3D adapter
 * (nr_orc3d.c) the game table it reads, the VU1 microcode table D_00491280 (filled by VuMicrocodeTableInitMaybe_152830).
 * The renderer library cannot name a game symbol itself (the tests link it without the game). */
extern unsigned char D_00491280[];
void nr_orc_set_game(const void *tab);
__attribute__((constructor)) static void nr_orc_game_bind(void) { nr_orc_set_game(D_00491280); }
