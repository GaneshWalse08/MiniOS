/* Figures about the whole system, calculated from the kernel's records. */
#ifndef MINIOS_KERNEL_STATISTICS_H
#define MINIOS_KERNEL_STATISTICS_H

#include "kernel/kernel.h"

typedef struct SystemStats {
    /* Records in the process table. Old terminated ones may be gone. */
    int by_state[PROCESS_TERMINATED + 1]; /* indexed by ProcessState */
    int completed;
    int faulted;
    int killed;

    double cpu_utilization; /* percent of all ticks; 0 before the first */

    /* Averages over the completed programs above; 0 if there are none. */
    double average_turnaround; /* end - arrival */
    double average_waiting;    /* time spent READY */
    double average_response;   /* first dispatch - arrival */
} SystemStats;

void statistics_collect(const Kernel *kernel, SystemStats *out);

#endif
