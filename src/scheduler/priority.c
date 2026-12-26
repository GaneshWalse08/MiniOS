/*
 * Priority scheduling; a smaller number means a higher priority.
 *
 * The preemptive form chooses again at every arrival. Because ties go to the
 * earlier arrival, a newcomer takes the CPU only if its priority is strictly
 * higher than the running process's.
 */
#include "scheduler/scheduler.h"

static bool higher_priority(const PCB *a, const PCB *b)
{
    if (a->priority != b->priority)
        return a->priority < b->priority;
    return sched_arrived_before(a, b);
}

const SchedPolicy sched_priority = {
    .key = "priority",
    .name = "Priority (non-preemptive)",
    .before = higher_priority,
};

const SchedPolicy sched_priority_preemptive = {
    .key = "priority-p",
    .name = "Priority (preemptive)",
    .preempt_on_arrival = true,
    .before = higher_priority,
};
