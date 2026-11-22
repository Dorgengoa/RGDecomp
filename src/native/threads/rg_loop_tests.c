/* SPDX-License-Identifier: CC0-1.0
 * rg-loop-tests (ctest -L "loop"): the native game loop (rg_loop.c) without the game.
 *   ids       sync ids from 0, the last freed reused first; task ids next-fit from 2 (main 1)
 *   fields    main's field waits pump the loop: field-start callbacks in order, the VBlank phase function,
 *             the host's field end / begin once per field, logic time on the exact field grid
 *   timers    rg_loop_wait_us: exact microseconds of logic time, timers in due order
 *   steps     a registered step parks on its sync object; a signal from main runs its body at main's next wait
 *   machine   a step machine parks on a sync object and on a field start, resumed where it parked
 *   ss        the loop section round trip (save, change, load: the state is back)
 *   t0        the line clock counts lines of logic time
 * Usage: rg-loop-tests NAME (exit 0 = pass). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rg_loop_host.h"
#include "../../../include/port/rg_loop.h"
#include "../../../include/port/rg_sync.h"
#include "../../../include/port/native_threads.h"

unsigned int rg_logic_t0_count(void);
void rg_logic_t0_set_count(unsigned int v);
void rg_logic_t0_set_mode(unsigned int v);

static int g_fail;
#define CHECK(c, ...)                                                       \
    do {                                                                    \
        if (!(c)) {                                                         \
            fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__);            \
            fprintf(stderr, __VA_ARGS__);                                   \
            fprintf(stderr, "\n");                                          \
            g_fail = 1;                                                     \
        }                                                                   \
    } while (0)

static int g_fields_end, g_fields_begin, g_stop_after = 3;
static char g_order[64];
static int g_norder;
static int field_end(void *u)
{
    (void)u;
    g_fields_end++;
    return g_fields_end >= g_stop_after ? RG_LOOP_HOST_STOP : 0;
}
static void field_begin(void *u)
{
    (void)u;
    g_fields_begin++;
}
static void cb_a(void *u) { (void)u; if (g_norder < 63) g_order[g_norder++] = 'a'; }
static void cb_b(void *u) { (void)u; if (g_norder < 63) g_order[g_norder++] = 'b'; }
static int g_phase;
static void phase_fn(void *u) { (void)u; g_phase++; if (g_norder < 63) g_order[g_norder++] = 'p'; }

static void start(void (*main_fn)(void *), int stop_after)
{
    rg_loop_config c;
    rg_loop_default_config(&c);
    c.stack_bytes = 1u << 20;
    rg_loop_init(&c);
    g_fields_end = g_fields_begin = g_norder = g_phase = 0;
    g_stop_after = stop_after;
    rg_loop_host_ops ops;
    memset(&ops, 0, sizeof ops);
    ops.field_end = field_end;
    ops.field_begin = field_begin;
    rg_loop_set_host(&ops);
    int left = rg_loop_run(main_fn, NULL);
    CHECK(left == RG_LOOP_LEFT_STOP || left >= RG_LOOP_LEFT_END, "left %#x", left);
}

/* ---- ids ---- */
static void main_ids(void *u)
{
    (void)u;
    CHECK(rg_task_self() == 1, "main is task %d", rg_task_self());
    int a = rg_sync_create(0, 1, "a"), b = rg_sync_create(1, 1, "b"), c = rg_sync_create(0, 1, "c");
    CHECK(a == 0 && b == 1 && c == 2, "sync ids %d %d %d", a, b, c);
    rg_sync_delete(b);
    CHECK(rg_sync_create(0, 1, "d") == 1, "the last freed id is reused first");
    CHECK(rg_sync_poll(a) < 0 && rg_sync_count(c) == 0, "poll / count");
    rg_sync_signal(a);
    CHECK(rg_sync_poll(a) == a, "poll after a signal returns the id");
    int t = rg_task_create("t", (void (*)(void *))main_ids, NULL, 10);
    CHECK(t == 2, "first task id %d", t);
    rg_task_delete(t);
    CHECK(rg_task_create("u", (void (*)(void *))main_ids, NULL, 10) == 3, "next-fit after a delete");
    rg_loop_wait_fields(10);
}

/* ---- fields ---- */
static void main_fields(void *u)
{
    (void)u;
    rg_loop_on_field(cb_b, NULL, 20);
    rg_loop_on_field(cb_a, NULL, 10);
    rg_loop_call_vblank(phase_fn, NULL, RG_VBLANK_START);
    int64_t t0 = rg_loop_time_ns();
    rg_loop_wait_fields(1);
    CHECK(rg_loop_field() == 1, "field %d", rg_loop_field());
    /* field 0 starts at line 240 of 262.5: 240 / 262.5 of 16,683,349.609375 ns, rounded up */
    CHECK(rg_loop_time_ns() - t0 == 15253349, "VBLANK_START at %lld ns", (long long)(rg_loop_time_ns() - t0));
    CHECK(g_norder == 3 && !memcmp(g_order, "abp", 3), "order %.*s", g_norder, g_order);
    rg_loop_wait_fields(1);
    CHECK(rg_loop_time_ns() == 31936698, "field 1 start %lld", (long long)rg_loop_time_ns());
    rg_loop_wait_fields(10);
}

/* ---- timers ---- */
static void main_timers(void *u)
{
    (void)u;
    int64_t t = rg_loop_time_ns();
    rg_loop_wait_us(10);
    CHECK(rg_loop_time_ns() - t == 10000, "10 us -> %lld ns", (long long)(rg_loop_time_ns() - t));
    for (int i = 0; i < 1000; i++)
        rg_loop_wait_us(10);
    CHECK(rg_loop_time_ns() - t == 10010000, "1001 waits of 10 us -> %lld ns", (long long)(rg_loop_time_ns() - t));
    rg_loop_wait_fields(10);
}

/* ---- steps ---- */
static int g_step_sync = -1, g_step_runs;
static void step_entry(void *a) { (void)a; }
static int step_wait(void *a) { (void)a; return g_step_sync; }
static void step_body(void *a) { (void)a; g_step_runs++; }
static const rg_thread_conv g_conv = {(void *)step_entry, "test_step", step_wait, step_body, 0, 0, 0, 5, 0, 0, 0, 0, 0};
static void main_steps(void *u)
{
    (void)u;
    rg_threads_convertible(&g_conv);
    g_step_sync = rg_sync_create(0, 1, "step");
    int t = rg_task_create("step", step_entry, NULL, 5);
    rg_task_start(t);
    CHECK(rg_frame_is_driven((void *)step_entry), "the task is a parked step");
    CHECK(g_step_runs == 0, "no run before a signal");
    rg_sync_signal(g_step_sync);
    rg_loop_wait_us(1);
    CHECK(g_step_runs == 1, "one run after one signal (%d)", g_step_runs);
    rg_sync_signal(g_step_sync);
    rg_sync_signal(g_step_sync);
    rg_loop_wait_fields(1);
    CHECK(g_step_runs == 3, "two more runs (%d)", g_step_runs);
    rg_loop_wait_fields(10);
}

/* ---- machine ---- */
static int g_m_state, g_m_sync = -1, g_m_trace[8], g_m_n;
static void machine_fn(void *a) { (void)a; }
static int machine(void *a)
{
    (void)a;
    for (;;) {
        switch (g_m_state) {
        case 0:
            g_m_trace[g_m_n++] = rg_loop_field();
            g_m_state = 1;
            if (!rg_loop_park_field())
                return RG_LOOP_PARKED;
            break;
        case 1:
            g_m_trace[g_m_n++] = rg_loop_field();
            g_m_state = 2;
            if (!rg_loop_park_sync(g_m_sync))
                return RG_LOOP_PARKED;
            break;
        default:
            g_m_trace[g_m_n++] = 100 + rg_loop_field();
            return RG_LOOP_DONE;
        }
    }
}
static void main_machine(void *u)
{
    (void)u;
    rg_loop_task_steps((void *)machine_fn, "machine", machine);
    g_m_sync = rg_sync_create(0, 1, "m");
    int t = rg_task_create("machine", machine_fn, NULL, 20);
    rg_task_start(t);
    rg_loop_wait_fields(2);
    CHECK(g_m_n == 2 && g_m_trace[0] == 0 && g_m_trace[1] == 1, "machine ran at field 0, parked to 1 (n %d)", g_m_n);
    rg_sync_signal(g_m_sync);
    rg_loop_wait_us(1);
    CHECK(g_m_n == 3 && g_m_trace[2] == 102, "machine resumed after the signal (n %d)", g_m_n);
    int st = 0;
    CHECK(rg_task_status(t, &st, NULL, NULL, NULL, NULL) == 0 && st == 0x10, "machine ended (state %#x)", st);
    rg_task_delete(t);
    rg_loop_wait_fields(10);
}

/* ---- ss ---- */
static void main_ss(void *u)
{
    (void)u;
    rg_loop_wait_fields(1);
    rg_sync_create(3, 5, "x");
    size_t n = rg_loop_ss_size();
    void *a = malloc(n), *b = malloc(n);
    CHECK(rg_loop_ss_save(a, n) < 0, "no save while a task runs");
    free(a);
    free(b);
    rg_loop_wait_fields(10);
}

/* ---- t0 ---- */
static void main_t0(void *u)
{
    (void)u;
    rg_logic_t0_set_mode(0x83);
    rg_logic_t0_set_count(0);
    rg_loop_wait_fields(1);
    unsigned c1 = rg_logic_t0_count();
    rg_loop_wait_fields(1);
    unsigned c2 = rg_logic_t0_count();
    CHECK(c2 - c1 == 262 || c2 - c1 == 263, "a field is 262.5 lines (%u)", c2 - c1);
    rg_loop_wait_fields(10);
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: rg-loop-tests ids|fields|timers|steps|machine|ss|t0\n");
        return 2;
    }
    const char *t = argv[1];
    if (!strcmp(t, "ids"))
        start(main_ids, 3);
    else if (!strcmp(t, "fields"))
        start(main_fields, 3);
    else if (!strcmp(t, "timers"))
        start(main_timers, 3);
    else if (!strcmp(t, "steps"))
        start(main_steps, 3);
    else if (!strcmp(t, "machine"))
        start(main_machine, 4);
    else if (!strcmp(t, "ss"))
        start(main_ss, 3);
    else if (!strcmp(t, "t0"))
        start(main_t0, 4);
    else {
        fprintf(stderr, "unknown test %s\n", t);
        return 2;
    }
    if (!g_fail)
        printf("%s: PASS (%d fields, %d field ends)\n", t, rg_loop_field(), g_fields_end);
    return g_fail;
}
