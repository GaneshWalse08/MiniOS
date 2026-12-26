/*
 * Process table: owns every PCB and hands out PIDs.
 *
 * The table stores pointers to separately allocated PCBs, in PID order. A
 * PCB's address therefore stays the same while the table changes around it.
 *
 * Terminated processes keep their record so it can be inspected. When the
 * table is full, creating a process discards the terminated record with the
 * lowest PID. Active processes are never discarded.
 */
#ifndef MINIOS_PROCESS_PROCESS_H
#define MINIOS_PROCESS_PROCESS_H

#include <stddef.h>
#include <stdint.h>

#include "common/status.h"
#include "cpu/instructions.h"
#include "process/pcb.h"

#define PROCESS_TABLE_SIZE 64
#define PROCESS_FIRST_PID  101

typedef struct ProcessTable {
    PCB *entries[PROCESS_TABLE_SIZE]; /* the first `count` are in use */
    size_t count;
    int next_pid; /* PIDs only increase and are never reused */
} ProcessTable;

/* What the creator of a scheduling exercise chooses. */
typedef struct ProcessSpec {
    const char *name; /* copied */
    int burst_time;
    int priority;
    uint64_t arrival_time;
} ProcessSpec;

void process_table_init(ProcessTable *table);

/* Free every PCB. The table is empty but usable afterwards. */
void process_table_destroy(ProcessTable *table);

/*
 * Create a scheduling exercise in state NEW. Its address space is zeroed; the
 * caller sets it up with paging_init(). *out points to a PCB owned by the table; it
 * stays valid until the record is discarded.
 *
 * Errors: INVALID (name), RANGE (burst, priority or arrival), LIMIT (table
 * full of active processes, or PIDs used up), NO_MEMORY. The table is
 * unchanged on error.
 */
MiniosStatus process_create(ProcessTable *table, const ProcessSpec *spec,
                            PCB **out);

/*
 * Create a process in state NEW that will run `program`, with zeroed registers.
 * Ownership of `program` passes to the process on success only.
 * Errors are as above.
 */
MiniosStatus process_create_program(ProcessTable *table, const char *name, int priority,
                                    Program *program, uint64_t now, PCB **out);

/* Find by PID, terminated records included; NULL if there is none. */
PCB *process_find(const ProcessTable *table, int pid);

/* Terminate a process: free its program and address space, but keep its
 * record. Frames must be released before, with mmu_release().
 * MINIOS_ERR_STATE if it already is terminated. */
MiniosStatus process_terminate(PCB *pcb, ExitReason reason, uint64_t now);

/* Number of processes that have not terminated. */
size_t process_active_count(const ProcessTable *table);

#endif
