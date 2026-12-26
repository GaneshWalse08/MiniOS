/*
 * CPU scheduling simulation.
 *
 * scheduler_run() takes copies of the given PCBs and plays out their declared
 * bursts on a simulated timeline that starts at tick 0. It executes no
 * instructions and never modifies the original processes.
 *
 * One engine serves every algorithm. A SchedPolicy tells it which ready
 * process to pick and when a running process may be interrupted.
 *
 * docs/SCHEDULING.md defines the tie-breaking rules and metrics.
 */
#ifndef MINIOS_SCHEDULER_SCHEDULER_H
#define MINIOS_SCHEDULER_SCHEDULER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "common/status.h"
#include "process/pcb.h"
#include "process/process.h"

#define SCHED_MAX_JOBS        PROCESS_TABLE_SIZE
#define SCHED_DEFAULT_QUANTUM 2
#define SCHED_MAX_QUANTUM     PCB_MAX_BURST

/* Gantt slices kept in a result. Later ones are counted but not stored;
 * metrics always cover the whole run. */
#define SCHED_MAX_SLICES 256

#define SCHED_IDLE_PID 0 /* pid of a slice in which the CPU had no work */

typedef struct SchedPolicy {
    const char *key;  /* name typed by the user */
    const char *name; /* name displayed */
    bool uses_quantum;       /* a timer ends each turn after `quantum` ticks */
    bool preempt_on_arrival; /* choose again whenever a process arrives */
    /* True if `a` must run before `b`. NULL means ready-queue order. */
    bool (*before)(const PCB *a, const PCB *b);
} SchedPolicy;

extern const SchedPolicy sched_fcfs;                /* fcfs.c */
extern const SchedPolicy sched_sjf;                 /* sjf.c */
extern const SchedPolicy sched_round_robin;         /* round_robin.c */
extern const SchedPolicy sched_priority;            /* priority.c */
extern const SchedPolicy sched_priority_preemptive; /* priority.c */

/* One process in a simulation. All times are in ticks. */
typedef struct SchedJob {
    PCB pcb; /* private copy, whose state and remaining_time change */
    bool started;
    uint64_t first_run;
    uint64_t completion;
    uint64_t turnaround;
    uint64_t waiting;
    uint64_t response;
} SchedJob;

/* An uninterrupted stretch of CPU time: [start, end). */
typedef struct SchedSlice {
    int pid; /* or SCHED_IDLE_PID */
    uint64_t start;
    uint64_t end;
} SchedSlice;

typedef struct SchedResult {
    const SchedPolicy *policy;
    int quantum; /* 0 if the policy does not use one */

    SchedJob jobs[SCHED_MAX_JOBS]; /* in the order they were supplied */
    size_t job_count;

    SchedSlice slices[SCHED_MAX_SLICES];
    size_t slice_count; /* slices stored */
    uint64_t slice_total; /* slices that occurred */

    uint64_t total_time; /* tick 0 to the last completion */
    uint64_t busy_time;
    uint64_t context_switches;

    double average_turnaround;
    double average_waiting;
    double average_response;
    double cpu_utilization; /* percent */
    double throughput;      /* completed processes per tick */
} SchedResult;

/*
 * Simulate `count` processes under a policy. `quantum` is ignored unless the
 * policy uses one.
 *
 * Errors: INVALID (no processes), LIMIT (more than SCHED_MAX_JOBS), RANGE
 * (quantum or a burst below 1). *out is meaningful only on MINIOS_OK.
 */
MiniosStatus scheduler_run(const SchedPolicy *policy, int quantum,
                           const PCB *const processes[], size_t count,
                           SchedResult *out);

/* The available policies by index, in display order; NULL past the end. */
const SchedPolicy *scheduler_policy_at(size_t index);

/* Find a policy by key; NULL if there is none. */
const SchedPolicy *scheduler_find_policy(const char *key);

/* Shared tie-breaker: earlier arrival first, then lower PID. */
bool sched_arrived_before(const PCB *a, const PCB *b);

#endif
