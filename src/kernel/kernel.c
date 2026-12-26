#include "kernel/kernel.h"

void kernel_init(Kernel *kernel)
{
    kernel->clock_ticks = 0;
    process_table_init(&kernel->processes);
}

void kernel_destroy(Kernel *kernel)
{
    process_table_destroy(&kernel->processes);
}

MiniosStatus kernel_spawn(Kernel *kernel, const ProcessSpec *spec, PCB **out)
{
    MiniosStatus status = process_create(&kernel->processes, spec, out);
    if (status != MINIOS_OK)
        return status;
    return pcb_set_state(*out, PROCESS_READY);
}

MiniosStatus kernel_kill(Kernel *kernel, int pid)
{
    PCB *pcb = process_find(&kernel->processes, pid);
    if (pcb == NULL)
        return MINIOS_ERR_UNKNOWN;
    return process_terminate(pcb, EXIT_REASON_KILLED, kernel->clock_ticks);
}

MiniosStatus kernel_simulate_schedule(const Kernel *kernel, const SchedPolicy *policy,
                                      int quantum, SchedResult *out)
{
    const ProcessTable *table = &kernel->processes;
    const PCB *active[PROCESS_TABLE_SIZE];
    size_t count = 0;

    for (size_t i = 0; i < table->count; i++) {
        if (table->entries[i]->state != PROCESS_TERMINATED)
            active[count++] = table->entries[i];
    }
    return scheduler_run(policy, quantum, active, count, out);
}
