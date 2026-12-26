/*
 * Simulated interrupts and the queue in which they wait to be handled.
 * The kernel decides what each one does (kernel/execution.c). These are
 * software simulations; no host hardware interrupt is involved.
 */
#ifndef MINIOS_CPU_INTERRUPTS_H
#define MINIOS_CPU_INTERRUPTS_H

#include <stdbool.h>

#include "cpu/cpu.h"

typedef enum InterruptType {
    INTERRUPT_TIMER,       /* the running process used up its quantum */
    INTERRUPT_TERMINATION, /* the running program halted or faulted */
    INTERRUPT_IO,          /* I/O that a process waits for has finished */
    INTERRUPT_SOFTWARE,    /* system call: PRINT or IO */
    INTERRUPT_PAGE_FAULT,  /* the running program needs a page loaded */
    INTERRUPT_TYPE_COUNT
} InterruptType;

typedef struct Interrupt {
    InterruptType type;
    int pid;      /* the process concerned */
    CpuTrap trap; /* details for TERMINATION, SOFTWARE and PAGE_FAULT */
} Interrupt;

/* Most that can be pending at once: one I/O completion for each of 64
 * processes, plus a timer. */
#define INTERRUPT_QUEUE_SIZE 65

/* First in, first out. */
typedef struct InterruptQueue {
    Interrupt entries[INTERRUPT_QUEUE_SIZE];
    int count;
    int next; /* first entry not yet taken */
} InterruptQueue;

void interrupt_queue_init(InterruptQueue *queue);

/* The kernel empties the queue every tick, so it cannot fill up; this is
 * checked with assert(). */
void interrupt_raise(InterruptQueue *queue, Interrupt interrupt);

/* Take the oldest pending interrupt; false if there is none. */
bool interrupt_take(InterruptQueue *queue, Interrupt *out);

const char *interrupt_name(InterruptType type);

#endif
