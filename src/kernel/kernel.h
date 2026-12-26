/*
 * The Kernel owns all simulated operating system state. It is passed by
 * pointer to whatever needs it, so MiniOS has no mutable global variables.
 * Operations that involve more than one module belong here.
 */
#ifndef MINIOS_KERNEL_KERNEL_H
#define MINIOS_KERNEL_KERNEL_H

#include <stdint.h>

#include "common/status.h"
#include "process/process.h"

typedef struct Kernel {
    /* Simulated time. One executed instruction will take one tick; MiniOS
     * never uses real time to make simulation decisions. */
    uint64_t clock_ticks;
    ProcessTable processes;
} Kernel;

/* Put the kernel in its power-on state. Call before any other use. */
void kernel_init(Kernel *kernel);

/* Release everything the kernel owns, including all processes. */
void kernel_destroy(Kernel *kernel);

/*
 * Create a process arriving now and admit it: NEW -> READY.
 * Errors are those of process_create().
 */
MiniosStatus kernel_spawn(Kernel *kernel, const ProcessSpec *spec, PCB **out);

/*
 * Terminate a process at the user's request.
 * Errors: UNKNOWN (no such PID), STATE (already terminated).
 */
MiniosStatus kernel_kill(Kernel *kernel, int pid);

#endif
