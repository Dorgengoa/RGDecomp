/* SPDX-License-Identifier: CC0-1.0
 * The native kernel table in port save states (kapi/ps2k_ss.h, docs/TEST-FIXTURES.md).
 *
 * The whole table NK is saved (thread objects, semaphores, handler chains, the event
 * list, the logic clock, the flows' fiber pointers: their stacks are in the fixed-address
 * arena, saved by src/savestate).  On load, what the loading PROCESS registered keeps its
 * value: the driver's host fiber, VBlank observers, devices, the pacing / trace /
 * violation hooks and the run-control part of the config.  The game-visible config
 * (VBlank line and enable, EIE model) must be equal, else the load is refused. */
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "rg_nk_internal.h"
#include "ps2k_ss.h"

#define NKSS_MAGIC 0x334B4E4Eu /* "NNK3" (emufinal: the native loop only, no T0..T3 model; "NNK1" / "NNK2"
                                 * states are refused with a message): not loadable into the HLE ("KSS1") or back */

typedef struct nkss_hdr {
    uint32_t magic;
    uint32_t bytes;
    uint32_t fiber_arena;
    uint32_t pad;
} nkss_hdr;

size_t ps2k_ss_size(void) { return sizeof(nkss_hdr) + sizeof(nkstate); }

int ps2k_ss_save(void *buf, size_t cap)
{
    if (cap < ps2k_ss_size() || NK.cur || NK.in_handler)
        return -1;
    nkss_hdr h = {NKSS_MAGIC, (uint32_t)sizeof(nkstate), (uint32_t)ps2k_fiber_arena_on(), 0};
    memcpy(buf, &h, sizeof h);
    memcpy((uint8_t *)buf + sizeof h, &NK, sizeof NK);
    return (int)ps2k_ss_size();
}

int ps2k_ss_load(const void *buf, size_t n)
{
    nkss_hdr h;
    if (n != ps2k_ss_size() || NK.cur || NK.in_handler || !NK.inited)
        return -1;
    memcpy(&h, buf, sizeof h);
    if ((h.magic & 0xFFFFFFu) == 0x4B4E4Eu && h.magic != NKSS_MAGIC) {
        static int told;
        if (!told++)
            fprintf(stderr, "save state: kernel table \"NNK%c\" from an older build cannot be loaded "
                            "(this build: NNK3, the native game loop); make a new state (memory-card saves "
                            "are unaffected)\n", (char)(h.magic >> 24));
        return -1;
    }
    if (h.magic == NKSS_MAGIC && h.bytes != sizeof(nkstate)) {
        static int told_size;
        if (!told_size++)
            fprintf(stderr, "save state: kernel table of %u bytes from another build (this build: %u; "
                            "an earlier emufinal build had a larger table); make a new state (memory-card saves "
                            "are unaffected)\n", (unsigned)h.bytes, (unsigned)sizeof(nkstate));
        return -1;
    }
    if (h.magic != NKSS_MAGIC || h.bytes != sizeof(nkstate) || !h.fiber_arena || !ps2k_fiber_arena_on())
        return -1;
    const nkstate *s = (const nkstate *)((const uint8_t *)buf + sizeof h);
    if (s->cfg.vblank_enable != NK.cfg.vblank_enable || s->cfg.vblank_start_line != NK.cfg.vblank_start_line ||
        s->cfg.eie_per_thread != NK.cfg.eie_per_thread || s->cfg.host_stack_size != NK.cfg.host_stack_size)
        return -1;

    ps2k_config cfg = NK.cfg;
    ps2k_fiber *sched = NK.sched;
    ps2k_pacing_fn pacing = NK.pacing;
    void *pacing_user = NK.pacing_user;
    nkobserver obs[PS2K_MAX_OBSERVERS];
    int nobs = NK.nobs, next_glue_id = NK.next_glue_id;
    memcpy(obs, NK.obs, sizeof obs);
    nkdevice dev[PS2K_MAX_DEVICES];
    int ndev = NK.ndev;
    memcpy(dev, NK.dev, sizeof dev);
    ps2k_trace_fn trace_hook = NK.trace_hook;
    void *trace_user = NK.trace_user;
    ps2k_violation_fn violation = NK.violation;

    memcpy(&NK, s, sizeof NK);

    NK.cfg = cfg;
    if (!sched)
        sched = ps2k_fiber_adopt_host(); /* this process never called ps2k_start */
    NK.sched = sched;
    NK.pacing = pacing;
    NK.pacing_user = pacing_user;
    memcpy(NK.obs, obs, sizeof obs);
    NK.nobs = nobs;
    memcpy(NK.dev, dev, sizeof dev);
    NK.ndev = ndev;
    NK.in_device_poll = 0;
    NK.next_glue_id = next_glue_id;
    NK.trace_hook = trace_hook;
    NK.trace_user = trace_user;
    NK.violation = violation;
    NK.cur = NULL;
    NK.in_handler = 0;
    NK.in_step = 0;
    return sched ? 0 : -1;
}
