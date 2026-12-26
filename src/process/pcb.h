/*
 * Process Control Block: everything MiniOS knows about one process.
 *
 * A field is added in the phase whose code maintains it, so every value here
 * is real. The saved CPU context and memory mappings will join with the CPU and
 * memory modules. Scheduling metrics live in SchedJob, not here, because each
 * simulation of the same process produces different ones.
 */
#ifndef MINIOS_PROCESS_PCB_H
#define MINIOS_PROCESS_PCB_H

#include <stdbool.h>
#include <stdint.h>

#include "common/status.h"

#define PCB_MAX_NAME 31 /* characters, excluding the terminator */

/* A smaller number means a higher priority. */
#define PCB_MIN_PRIORITY     1
#define PCB_MAX_PRIORITY     10
#define PCB_DEFAULT_PRIORITY 5

#define PCB_MIN_BURST 1
#define PCB_MAX_BURST 1000000

#define PCB_MAX_ARRIVAL 1000000

typedef enum ProcessState {
    PROCESS_NEW,       /* PCB exists but is not yet admitted */
    PROCESS_READY,     /* able to run, waiting for the CPU */
    PROCESS_RUNNING,   /* owns the simulated CPU */
    PROCESS_WAITING,   /* blocked on simulated I/O */
    PROCESS_TERMINATED /* finished; only the record remains */
} ProcessState;

typedef enum ExitReason {
    EXIT_REASON_NONE,      /* has not terminated */
    EXIT_REASON_COMPLETED, /* ran to its end */
    EXIT_REASON_KILLED     /* stopped by the kill command */
} ExitReason;

typedef struct PCB {
    int pid;                     /* unique for the whole session */
    char name[PCB_MAX_NAME + 1]; /* label for the user; need not be unique */
    ProcessState state;          /* change only through pcb_set_state() */
    int priority;                /* smaller number = higher priority */
    uint64_t arrival_time;       /* tick at which scheduling first sees it */
    int burst_time;              /* declared CPU need, in ticks */
    int remaining_time;          /* part of burst_time not yet executed */
    ExitReason exit_reason;      /* why it terminated */
    uint64_t termination_time;   /* tick; valid only when TERMINATED */
} PCB;

/*
 * Change state if the process lifecycle allows it; otherwise return
 * MINIOS_ERR_STATE and leave the PCB unchanged.
 */
MiniosStatus pcb_set_state(PCB *pcb, ProcessState next);

/* 1 to PCB_MAX_NAME characters from: letters, digits, '_', '-' and '.'. */
bool pcb_name_is_valid(const char *name);

/* Display names; never return NULL. */
const char *pcb_state_name(ProcessState state);
const char *pcb_exit_reason_name(ExitReason reason);

#endif
