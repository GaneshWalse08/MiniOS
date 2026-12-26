/*
 * Round Robin: serve the ready queue in order, but let a simulated timer end
 * each turn after one quantum. An unfinished process rejoins at the back.
 */
#include "scheduler/scheduler.h"

const SchedPolicy sched_round_robin = {
    .key = "rr",
    .name = "Round Robin",
    .uses_quantum = true,
    .before = NULL,
};
