/* First Come First Serve: run in arrival order, each process to completion. */
#include "scheduler/scheduler.h"

const SchedPolicy sched_fcfs = {
    .key = "fcfs",
    .name = "First Come First Serve",
    .before = NULL, /* the ready queue is already in arrival order */
};
