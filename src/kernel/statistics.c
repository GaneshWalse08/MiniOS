#include "kernel/statistics.h"

#include <string.h>

void statistics_collect(const Kernel *kernel, SystemStats *out)
{
    memset(out, 0, sizeof *out);
    double turnaround = 0.0;
    double waiting = 0.0;
    double response = 0.0;

    for (size_t i = 0; i < kernel->processes.count; i++) {
        const PCB *pcb = kernel->processes.entries[i];
        out->by_state[pcb->state]++;
        out->faulted += pcb->exit_reason == EXIT_REASON_FAULT;
        out->killed += pcb->exit_reason == EXIT_REASON_KILLED;
        if (pcb->exit_reason != EXIT_REASON_COMPLETED)
            continue;
        out->completed++;
        uint64_t lifetime = pcb->termination_time - pcb->arrival_time;
        turnaround += (double)lifetime;
        /* A process is always READY, RUNNING or WAITING. */
        waiting += (double)(lifetime - pcb->cpu_time - pcb->io_time);
        response += (double)(pcb->first_run - pcb->arrival_time);
    }

    if (out->completed > 0) {
        out->average_turnaround = turnaround / out->completed;
        out->average_waiting = waiting / out->completed;
        out->average_response = response / out->completed;
    }
    if (kernel->clock_ticks > 0) {
        uint64_t busy = kernel->clock_ticks - kernel->idle_ticks;
        out->cpu_utilization = 100.0 * (double)busy / (double)kernel->clock_ticks;
    }
}
