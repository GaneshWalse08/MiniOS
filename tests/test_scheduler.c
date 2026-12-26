/*
 * Scheduler tests: hand-calculated schedules, edge cases, then a comparison
 * with an independent, deliberately naive simulator on random workloads.
 */
#include "test.h"

#include "kernel/kernel.h"
#include "scheduler/scheduler.h"
#include "shell/gantt.h"

typedef struct Workload {
    PCB pcbs[SCHED_MAX_JOBS];
    const PCB *refs[SCHED_MAX_JOBS];
    size_t count;
} Workload;

static Workload load;
static SchedResult result;

static void clear_workload(void)
{
    memset(&load, 0, sizeof load);
}

/* Add a process; PIDs are 1, 2, 3, ... */
static void add(uint64_t arrival, int burst, int priority)
{
    PCB *pcb = &load.pcbs[load.count];
    pcb->pid = (int)load.count + 1;
    snprintf(pcb->name, sizeof pcb->name, "p%d", pcb->pid);
    pcb->state = PROCESS_READY;
    pcb->arrival_time = arrival;
    pcb->burst_time = burst;
    pcb->remaining_time = burst;
    pcb->priority = priority;
    load.refs[load.count++] = pcb;
}

static MiniosStatus run(const SchedPolicy *policy, int quantum)
{
    return scheduler_run(policy, quantum, load.refs, load.count, &result);
}

/* Compare the chart with "pid:end pid:end ..."; each slice starts where the
 * previous one ended, and the first starts at 0. Idle has PID 0. */
static int slices_are(const char *expected)
{
    char actual[1024] = "";
    uint64_t previous_end = 0;
    for (size_t i = 0; i < result.slice_count; i++) {
        const SchedSlice *slice = &result.slices[i];
        if (slice->start != previous_end || slice->end <= slice->start)
            return 0;
        previous_end = slice->end;
        size_t used = strlen(actual);
        snprintf(actual + used, sizeof actual - used, "%s%d:%d", i ? " " : "",
                 slice->pid, (int)slice->end);
    }
    if (strcmp(actual, expected) != 0)
        printf("  expected: %s\n  actual:   %s\n", expected, actual);
    return strcmp(actual, expected) == 0;
}

static int job_is(size_t i, int completion, int turnaround, int waiting, int response)
{
    const SchedJob *job = &result.jobs[i];
    return job->completion == (uint64_t)completion &&
           job->turnaround == (uint64_t)turnaround &&
           job->waiting == (uint64_t)waiting && job->response == (uint64_t)response &&
           job->pcb.state == PROCESS_TERMINATED && job->pcb.remaining_time == 0;
}

/* The workload of examples/scheduling_session.txt and docs/SCHEDULING.md. */
static void standard_workload(void)
{
    clear_workload();
    add(0, 5, 2);
    add(1, 3, 1);
    add(2, 8, 3);
    add(3, 6, 2);
}

/* All expected values below were worked out by hand. The averages are exact
 * in binary floating point because they are multiples of 1/4. */
static void test_hand_calculated(void)
{
    standard_workload();

    CHECK(run(&sched_fcfs, 0) == MINIOS_OK);
    CHECK(slices_are("1:5 2:8 3:16 4:22"));
    CHECK(job_is(0, 5, 5, 0, 0) && job_is(1, 8, 7, 4, 4));
    CHECK(job_is(2, 16, 14, 6, 6) && job_is(3, 22, 19, 13, 13));
    CHECK(result.average_waiting == 5.75 && result.average_turnaround == 11.25);
    CHECK(result.average_response == 5.75);
    CHECK(result.context_switches == 3);
    CHECK(result.total_time == 22 && result.busy_time == 22);
    CHECK(result.cpu_utilization == 100.0);
    /* Not exact in binary, and 32-bit x87 code keeps extra precision. */
    CHECK(result.throughput > 0.181818 && result.throughput < 0.181819);

    CHECK(run(&sched_sjf, 0) == MINIOS_OK);
    CHECK(slices_are("1:5 2:8 4:14 3:22"));
    CHECK(job_is(2, 22, 20, 12, 12) && job_is(3, 14, 11, 5, 5));
    CHECK(result.average_waiting == 5.25 && result.average_turnaround == 10.75);

    CHECK(run(&sched_round_robin, 2) == MINIOS_OK);
    CHECK(slices_are("1:2 2:4 3:6 1:8 4:10 2:11 3:13 1:14 4:16 3:18 4:20 3:22"));
    CHECK(job_is(0, 14, 14, 9, 0) && job_is(1, 11, 10, 7, 1));
    CHECK(job_is(2, 22, 20, 12, 2) && job_is(3, 20, 17, 11, 5));
    CHECK(result.average_waiting == 9.75 && result.average_turnaround == 15.25);
    CHECK(result.average_response == 2.0);
    CHECK(result.context_switches == 11);

    CHECK(run(&sched_priority, 0) == MINIOS_OK);
    CHECK(slices_are("1:5 2:8 4:14 3:22"));

    CHECK(run(&sched_priority_preemptive, 0) == MINIOS_OK);
    CHECK(slices_are("1:1 2:4 1:8 4:14 3:22"));
    CHECK(job_is(0, 8, 8, 3, 0) && job_is(1, 4, 3, 0, 0));
    CHECK(result.average_waiting == 5.0 && result.average_turnaround == 10.5);
    CHECK(result.context_switches == 4);
}

static void test_single_process(void)
{
    clear_workload();
    add(0, 7, 1);
    const SchedPolicy *policy;
    for (size_t i = 0; (policy = scheduler_policy_at(i)) != NULL; i++) {
        CHECK(run(policy, 2) == MINIOS_OK);
        CHECK(slices_are("1:7")); /* quantum expiries do not split it */
        CHECK(job_is(0, 7, 7, 0, 0));
        CHECK(result.context_switches == 0);
    }
}

static void test_idle_time(void)
{
    clear_workload();
    add(2, 2, 1);
    add(7, 1, 1);
    const SchedPolicy *policy;
    for (size_t i = 0; (policy = scheduler_policy_at(i)) != NULL; i++) {
        CHECK(run(policy, 2) == MINIOS_OK);
        CHECK(slices_are("0:2 1:4 0:7 2:8"));
        CHECK(result.busy_time == 3 && result.total_time == 8);
        CHECK(result.cpu_utilization == 37.5 && result.throughput == 0.25);
        CHECK(result.average_waiting == 0.0);
        CHECK(result.context_switches == 1); /* across the idle gap */
    }
}

static void test_ties(void)
{
    /* Identical, simultaneous processes run in PID order. */
    clear_workload();
    add(0, 2, 5);
    add(0, 2, 5);
    add(0, 2, 5);
    const SchedPolicy *policy;
    for (size_t i = 0; (policy = scheduler_policy_at(i)) != NULL; i++) {
        CHECK(run(policy, 2) == MINIOS_OK);
        CHECK(slices_are("1:2 2:4 3:6"));
    }

    /* Arrival order wins over PID order. */
    clear_workload();
    add(4, 2, 5);
    add(0, 5, 5);
    add(3, 2, 5);
    CHECK(run(&sched_fcfs, 0) == MINIOS_OK);
    CHECK(slices_are("2:5 3:7 1:9"));
    CHECK(run(&sched_sjf, 0) == MINIOS_OK);
    CHECK(slices_are("2:5 3:7 1:9"));

    /* An equal priority does not preempt. */
    CHECK(run(&sched_priority_preemptive, 0) == MINIOS_OK);
    CHECK(slices_are("2:5 3:7 1:9"));
}

static void test_round_robin_quantum(void)
{
    /* Process 2 arrives exactly when process 1's turn ends: it goes first. */
    clear_workload();
    add(0, 4, 1);
    add(2, 2, 1);
    CHECK(run(&sched_round_robin, 2) == MINIOS_OK);
    CHECK(slices_are("1:2 2:4 1:6"));
    CHECK(run(&sched_round_robin, 1) == MINIOS_OK);
    CHECK(slices_are("1:2 2:3 1:4 2:5 1:6"));

    /* A quantum longer than every burst behaves like FCFS. */
    standard_workload();
    CHECK(run(&sched_round_robin, 100) == MINIOS_OK);
    CHECK(slices_are("1:5 2:8 3:16 4:22"));
}

static void test_rejected(void)
{
    clear_workload();
    CHECK(run(&sched_fcfs, 0) == MINIOS_ERR_INVALID);
    add(0, 0, 1);
    CHECK(run(&sched_fcfs, 0) == MINIOS_ERR_RANGE); /* zero burst */
    clear_workload();
    add(0, 1, 1);
    CHECK(run(&sched_round_robin, 0) == MINIOS_ERR_RANGE);
    CHECK(run(&sched_round_robin, -1) == MINIOS_ERR_RANGE);
    CHECK(scheduler_run(&sched_fcfs, 0, load.refs, SCHED_MAX_JOBS + 1, &result) ==
          MINIOS_ERR_LIMIT);
    CHECK(scheduler_find_policy("rr") == &sched_round_robin);
    CHECK(scheduler_find_policy("RR") == NULL);
}

static void test_originals_unchanged(void)
{
    Kernel kernel;
    kernel_init(&kernel);
    PCB *a = NULL;
    PCB *b = NULL;
    PCB *killed = NULL;
    const ProcessSpec spec_a = { "a", 5, 2, 0 };
    const ProcessSpec spec_b = { "b", 3, 1, 1 };
    CHECK(kernel_spawn(&kernel, &spec_a, &a) == MINIOS_OK);
    CHECK(kernel_spawn(&kernel, &spec_b, &b) == MINIOS_OK);
    CHECK(kernel_spawn(&kernel, &spec_a, &killed) == MINIOS_OK);
    CHECK(kernel_kill(&kernel, killed->pid) == MINIOS_OK);
    PCB before[2] = { *a, *b };

    const SchedPolicy *policy;
    for (size_t i = 0; (policy = scheduler_policy_at(i)) != NULL; i++) {
        CHECK(kernel_simulate_schedule(&kernel, policy, 1, &result) == MINIOS_OK);
        CHECK(result.job_count == 2); /* the killed process is left out */
    }
    CHECK(memcmp(&before[0], a, sizeof *a) == 0);
    CHECK(memcmp(&before[1], b, sizeof *b) == 0);
    CHECK(a->state == PROCESS_READY && kernel.clock_ticks == 0);
    kernel_destroy(&kernel);
}

/*
 * Reference simulator: advances one tick at a time and rescans every process,
 * sharing no code or data structures with the engine. Writes completion ticks
 * and the owner of every tick.
 */
static void reference(char kind, int quantum, uint64_t *completion, int *owner)
{
    int left[SCHED_MAX_JOBS];
    long queued[SCHED_MAX_JOBS]; /* Round Robin queue position, larger = later */
    long stamp = 0;
    size_t unfinished = load.count;
    int current = -1;
    int used = 0;

    for (size_t i = 0; i < load.count; i++) {
        left[i] = load.pcbs[i].burst_time;
        queued[i] = -1;
    }
    for (uint64_t t = 0; unfinished > 0; t++) {
        for (size_t i = 0; i < load.count; i++) {
            if (load.pcbs[i].arrival_time == t)
                queued[i] = stamp++;
        }
        if (current >= 0 && kind == 'r' && used == quantum) {
            queued[current] = stamp++;
            current = -1;
        }
        if (current < 0 || kind == 'P') {
            current = -1;
            for (size_t i = 0; i < load.count; i++) {
                const PCB *p = &load.pcbs[i];
                if (left[i] == 0 || p->arrival_time > t)
                    continue;
                if (current < 0) {
                    current = (int)i;
                    continue;
                }
                const PCB *c = &load.pcbs[current];
                long a = 0;
                long b = 0;
                if (kind == 's') {
                    a = p->burst_time;
                    b = c->burst_time;
                } else if (kind == 'p' || kind == 'P') {
                    a = p->priority;
                    b = c->priority;
                } else if (kind == 'r') {
                    a = queued[i];
                    b = queued[current];
                }
                if (a == b) {
                    a = (long)p->arrival_time;
                    b = (long)c->arrival_time;
                }
                if (a < b) /* PID order breaks remaining ties */
                    current = (int)i;
            }
            used = 0;
        }
        owner[t] = current < 0 ? SCHED_IDLE_PID : load.pcbs[current].pid;
        if (current >= 0) {
            used++;
            if (--left[current] == 0) {
                completion[current] = t + 1;
                current = -1;
                unfinished--;
            }
        }
    }
}

/* Small fixed generator, so failures repeat on every platform. */
static unsigned next_random(unsigned *state)
{
    *state = (*state * 1103515245u + 12345u) & 0x7fffffffu;
    return *state >> 16;
}

static void test_against_reference(void)
{
    static const char kinds[] = { 'f', 's', 'r', 'p', 'P' }; /* policy order */
    static int owner[4096];
    uint64_t completion[SCHED_MAX_JOBS];
    unsigned seed = 1;
    int mismatches = 0;

    for (int round = 0; round < 2000; round++) {
        clear_workload();
        size_t count = 1 + next_random(&seed) % 8;
        for (size_t i = 0; i < count; i++) {
            uint64_t arrival = next_random(&seed) % 25;
            int burst = 1 + (int)(next_random(&seed) % 9);
            add(arrival, burst, 1 + (int)(next_random(&seed) % 4));
        }
        int quantum = 1 + (int)(next_random(&seed) % 5);

        for (size_t k = 0; k < sizeof kinds; k++) {
            reference(kinds[k], quantum, completion, owner);
            if (run(scheduler_policy_at(k), quantum) != MINIOS_OK) {
                mismatches++;
                continue;
            }
            for (size_t i = 0; i < count; i++)
                mismatches += result.jobs[i].completion != completion[i];
            for (size_t s = 0; s < result.slice_count; s++) {
                for (uint64_t t = result.slices[s].start; t < result.slices[s].end; t++)
                    mismatches += result.slices[s].pid != owner[t];
            }
        }
    }
    CHECK(mismatches == 0);
}

static void test_many_slices(void)
{
    /* 2 x 500 ticks alternating every tick: 1000 slices, 256 stored. */
    clear_workload();
    add(0, 500, 1);
    add(0, 500, 1);
    CHECK(run(&sched_round_robin, 1) == MINIOS_OK);
    CHECK(result.slice_total == 1000 && result.slice_count == SCHED_MAX_SLICES);
    CHECK(result.slices[SCHED_MAX_SLICES - 1].end == SCHED_MAX_SLICES);
    CHECK(result.jobs[0].completion == 999 && result.jobs[1].completion == 1000);
    CHECK(result.context_switches == 999 && result.busy_time == 1000);
}

static void check_gantt(FILE *file, const char *expected)
{
    char text[4096];
    rewind(file);
    gantt_print(file, &result);
    long size = ftell(file);
    rewind(file);
    size_t got = fread(text, 1, sizeof text - 1, file);
    CHECK(size >= 0 && got >= (size_t)size);
    text[size] = '\0';
    CHECK_STR(text, expected);
}

static void test_gantt(const char *dir)
{
    char path[512];
    snprintf(path, sizeof path, "%s/gantt.tmp", dir);
    FILE *file = fopen(path, "w+b");
    CHECK(file != NULL);
    if (file == NULL)
        return;

    clear_workload();
    add(3, 2, 1);
    add(4, 100000, 1);
    add(4, 1, 1);
    CHECK(run(&sched_fcfs, 0) == MINIOS_OK);
    check_gantt(file, "0      3    5    100005 100006\n"
                      "| idle | P1 | P2 | P3   |\n");

    /* 20 slices of 5 to 6 columns do not fit on one row. */
    clear_workload();
    add(0, 10, 1);
    add(0, 10, 1);
    CHECK(run(&sched_round_robin, 1) == MINIOS_OK);
    check_gantt(file,
        "0    1    2    3    4    5    6    7    8    9    10   11   12   13   14   15\n"
        "| P1 | P2 | P1 | P2 | P1 | P2 | P1 | P2 | P1 | P2 | P1 | P2 | P1 | P2 | P1 |\n"
        "15   16   17   18   19   20\n"
        "| P2 | P1 | P2 | P1 | P2 |\n");

    fclose(file);
    remove(path);
}

int main(int argc, char **argv)
{
    test_hand_calculated();
    test_single_process();
    test_idle_time();
    test_ties();
    test_round_robin_quantum();
    test_rejected();
    test_originals_unchanged();
    test_against_reference();
    test_many_slices();
    test_gantt(argc > 1 ? argv[1] : ".");
    return test_summary("scheduler");
}
