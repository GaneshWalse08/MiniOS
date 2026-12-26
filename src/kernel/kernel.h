/*
 * The Kernel owns all simulated operating system state. It is passed by
 * pointer to whatever needs it, so MiniOS has no mutable global variables.
 * Operations that involve more than one module belong here.
 */
#ifndef MINIOS_KERNEL_KERNEL_H
#define MINIOS_KERNEL_KERNEL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "common/status.h"
#include "cpu/cpu.h"
#include "cpu/interrupts.h"
#include "kernel/eventlog.h"
#include "memory/mmu.h"
#include "process/process.h"
#include "scheduler/scheduler.h"

#define KERNEL_NO_PID 0

typedef struct Kernel {
    /* Simulated time. One executed instruction takes one tick; MiniOS never
     * uses real time to make simulation decisions. */
    uint64_t clock_ticks;
    uint64_t idle_ticks; /* ticks in which every program was waiting for I/O */

    ProcessTable processes;
    Mmu mmu;

    Cpu cpu;
    PCB *current;   /* the RUNNING process, or NULL; owned by `processes` */
    int slice_used; /* ticks since `current` was dispatched or last timed out */
    int last_pid;   /* last process dispatched, or KERNEL_NO_PID */

    /* Processes with a program that are READY, front at index 0. */
    PCB *ready[PROCESS_TABLE_SIZE];
    size_t ready_count;

    InterruptQueue interrupts;
    uint64_t interrupt_counts[INTERRUPT_TYPE_COUNT];
    uint64_t context_switches;
    EventLog log;
} Kernel;

/* Put the kernel in its power-on state. Call before any other use. */
void kernel_init(Kernel *kernel);

/* Release everything the kernel owns, including all processes. */
void kernel_destroy(Kernel *kernel);

/*
 * Create a scheduling exercise and admit it: NEW -> READY. It has a declared
 * burst but no program, so it is used by simulations and never executed. It has
 * no memory until some is allocated to it.
 * Errors are those of process_create().
 */
MiniosStatus kernel_spawn(Kernel *kernel, const ProcessSpec *spec, PCB **out);

/*
 * Create a process that runs `program`, arriving now, and put it at the back
 * of the ready queue. All its virtual memory is allocated. The kernel takes ownership of `program` on success only.
 * Errors are those of process_create_program().
 */
MiniosStatus kernel_spawn_program(Kernel *kernel, const char *name, int priority,
                                  Program *program, PCB **out);

/*
 * Terminate a process at the user's request.
 * Errors: UNKNOWN (no such PID), STATE (already terminated).
 */
MiniosStatus kernel_kill(Kernel *kernel, int pid);

/*
 * End a process in any state: take it off the CPU and out of the ready queue,
 * and release its resources. MINIOS_ERR_STATE if it has already ended.
 */
MiniosStatus kernel_terminate(Kernel *kernel, PCB *pcb, ExitReason reason);

/*
 * Simulate scheduling all scheduling exercises that have not terminated.
 * Works on copies: no process and no kernel state changes. Errors are those of
 * scheduler_run(). Processes with a program are left out, as their burst is
 * unknown until they have run.
 */
MiniosStatus kernel_simulate_schedule(const Kernel *kernel, const SchedPolicy *policy,
                                      int quantum, SchedResult *out);

typedef struct ExecutionReport {
    uint64_t ticks;      /* simulated time that passed */
    uint64_t idle_ticks; /* part of it in which the CPU had no work */
    int completed;       /* programs that reached HALT */
    int faulted;
    int unfinished;      /* programs left when the tick limit was reached */
} ExecutionReport;

/*
 * Execute loaded programs under Round Robin until all have ended or
 * `max_ticks` have passed. PRINT output and program endings go to `console`.
 *
 * Reaching the limit pauses the system between two instructions. Calling this
 * again continues exactly where it stopped.
 *
 * Returns UNKNOWN if there is no program to execute, and RANGE if `quantum` or
 * `max_ticks` is below 1.
 */
MiniosStatus kernel_execute(Kernel *kernel, int quantum, int max_ticks, FILE *console,
                            ExecutionReport *report);

/*
 * Set the sizes of physical memory and pages, and reset memory statistics.
 * Errors: STATE (there are processes that have not terminated), RANGE.
 */
MiniosStatus kernel_configure_memory(Kernel *kernel, int total, int page_size);

/* Load a missing page for a process; counts and logs the page fault. */
PageLoad kernel_load_page(Kernel *kernel, PCB *pcb, int page);

/*
 * Free the allocation that starts at `address`, with its frames.
 * MINIOS_ERR_UNKNOWN if no allocation starts there.
 */
MiniosStatus kernel_deallocate(Kernel *kernel, PCB *pcb, int address);

/* Add a process to the back of the ready queue; it must be READY. */
void kernel_enqueue_ready(Kernel *kernel, PCB *pcb);

#endif
