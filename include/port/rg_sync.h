/* SPDX-License-Identifier: CC0-1.0
 * include/port/rg_sync.h -- kernel boundary, synchronisation (emufinal contract C2, owner lane kern).
 *
 * Replaces the EE kernel semaphore API at the game's call sites (CreateSema / DeleteSema / WaitSema /
 * PollSema / SignalSema / iSignalSema / iPollSema / ReferSemaStatus).  Ids are the ones the game
 * stores: retail numbering is kept (the native kernel table's id rules, docs/VALIDATION.md 2c).
 * Plain C types only, so it can be included next to the game's types.h.
 *
 *   rg_sync_create(init, max, name)  CreateSema(&{init_count = init, max_count = max}); returns the id
 *                                    (< 0: none left, the site's own test is kept by the rewriter)
 *   rg_sync_delete(id)               DeleteSema / iDeleteSema
 *   rg_sync_wait(id)                 WaitSema: the flow parks (a driven step yields) exactly where WaitSema did
 *   rg_sync_poll(id)                 PollSema / iPollSema: the retail return convention (id on success,
 *                                    negative when the count was 0), so a site's test is unchanged
 *   rg_sync_signal(id)               SignalSema and iSignalSema (handler context is the loop's business)
 *   rg_sync_count(id)                ReferSemaStatus(id, &p) then p.currentCount (negative: no such id)
 */
#ifndef RG_PORT_RG_SYNC_H
#define RG_PORT_RG_SYNC_H

#ifdef __cplusplus
extern "C" {
#endif

int  rg_sync_create(int init, int max, const char *name);
void rg_sync_delete(int id);
void rg_sync_wait(int id);
int  rg_sync_poll(int id);
void rg_sync_signal(int id);
int  rg_sync_count(int id);

#ifdef __cplusplus
}
#endif
#endif
