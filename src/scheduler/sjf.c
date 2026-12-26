/*
 * Shortest Job First, non-preemptive: when the CPU becomes free, pick the
 * ready process with the smallest declared burst and run it to completion.
 */
#include "scheduler/scheduler.h"

static bool shorter_burst(const PCB *a, const PCB *b)
{
    if (a->burst_time != b->burst_time)
        return a->burst_time < b->burst_time;
    return sched_arrived_before(a, b);
}

const SchedPolicy sched_sjf = {
    .key = "sjf",
    .name = "Shortest Job First",
    .before = shorter_burst,
};
