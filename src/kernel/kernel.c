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
    MiniosStatus status =
        process_create(&kernel->processes, spec, kernel->clock_ticks, out);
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
