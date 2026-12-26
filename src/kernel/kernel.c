#include "kernel/kernel.h"

#include <string.h>

void kernel_init(Kernel *kernel)
{
    memset(kernel, 0, sizeof *kernel);
    kernel->last_pid = KERNEL_NO_PID;
    process_table_init(&kernel->processes);
    cpu_init(&kernel->cpu);
    interrupt_queue_init(&kernel->interrupts);
    eventlog_init(&kernel->log);
}

void kernel_destroy(Kernel *kernel)
{
    kernel->current = NULL;
    kernel->ready_count = 0;
    process_table_destroy(&kernel->processes);
}

void kernel_enqueue_ready(Kernel *kernel, PCB *pcb)
{
    /* Cannot overflow: every process is in the queue at most once. */
    kernel->ready[kernel->ready_count++] = pcb;
}

static void remove_from_ready(Kernel *kernel, const PCB *pcb)
{
    for (size_t i = 0; i < kernel->ready_count; i++) {
        if (kernel->ready[i] == pcb) {
            kernel->ready_count--;
            memmove(&kernel->ready[i], &kernel->ready[i + 1],
                    (kernel->ready_count - i) * sizeof kernel->ready[0]);
            return;
        }
    }
}

MiniosStatus kernel_spawn(Kernel *kernel, const ProcessSpec *spec, PCB **out)
{
    MiniosStatus status = process_create(&kernel->processes, spec, out);
    if (status != MINIOS_OK)
        return status;
    return pcb_set_state(*out, PROCESS_READY);
}

MiniosStatus kernel_spawn_program(Kernel *kernel, const char *name, int priority,
                                  Program *program, PCB **out)
{
    MiniosStatus status = process_create_program(&kernel->processes, name, priority,
                                                 program, kernel->clock_ticks, out);
    if (status != MINIOS_OK)
        return status;
    status = pcb_set_state(*out, PROCESS_READY);
    if (status == MINIOS_OK) {
        kernel_enqueue_ready(kernel, *out);
        eventlog_add(&kernel->log, kernel->clock_ticks, "P%d created from %s",
                     (*out)->pid, (*out)->name);
    }
    return status;
}

MiniosStatus kernel_terminate(Kernel *kernel, PCB *pcb, ExitReason reason)
{
    MiniosStatus status = process_terminate(pcb, reason, kernel->clock_ticks);
    if (status != MINIOS_OK)
        return status;
    if (kernel->current == pcb) {
        kernel->current = NULL;
        kernel->cpu.state = CPU_IDLE;
    }
    remove_from_ready(kernel, pcb);
    eventlog_add(&kernel->log, kernel->clock_ticks, "P%d terminated: %s", pcb->pid,
                 pcb_exit_reason_name(reason));
    return MINIOS_OK;
}

MiniosStatus kernel_kill(Kernel *kernel, int pid)
{
    PCB *pcb = process_find(&kernel->processes, pid);
    if (pcb == NULL)
        return MINIOS_ERR_UNKNOWN;
    return kernel_terminate(kernel, pcb, EXIT_REASON_KILLED);
}

MiniosStatus kernel_simulate_schedule(const Kernel *kernel, const SchedPolicy *policy,
                                      int quantum, SchedResult *out)
{
    const ProcessTable *table = &kernel->processes;
    const PCB *exercises[PROCESS_TABLE_SIZE];
    size_t count = 0;

    for (size_t i = 0; i < table->count; i++) {
        const PCB *pcb = table->entries[i];
        if (!pcb->has_program && pcb->state != PROCESS_TERMINATED)
            exercises[count++] = pcb;
    }
    return scheduler_run(policy, quantum, exercises, count, out);
}
