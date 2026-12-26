#include "kernel/kernel.h"

#include <string.h>

void kernel_init(Kernel *kernel)
{
    memset(kernel, 0, sizeof *kernel);
    kernel->last_pid = KERNEL_NO_PID;
    process_table_init(&kernel->processes);
    mmu_init(&kernel->mmu);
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
    paging_init((*out)->space, (*out)->pid, kernel->mmu.memory.page_size);
    return pcb_set_state(*out, PROCESS_READY);
}

MiniosStatus kernel_spawn_program(Kernel *kernel, const char *name, int priority,
                                  Program *program, PCB **out)
{
    MiniosStatus status = process_create_program(&kernel->processes, name, priority,
                                                 program, kernel->clock_ticks, out);
    if (status != MINIOS_OK)
        return status;
    /* Neither step can fail: the address space is empty and the PCB is NEW. */
    int address = 0;
    paging_init((*out)->space, (*out)->pid, kernel->mmu.memory.page_size);
    status = paging_allocate((*out)->space, VIRTUAL_SIZE, &address);
    if (status == MINIOS_OK)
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
    if (pcb->state == PROCESS_TERMINATED)
        return MINIOS_ERR_STATE;
    mmu_release(&kernel->mmu, pcb->space, 0, pcb->space->page_count);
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

MiniosStatus kernel_configure_memory(Kernel *kernel, int total, int page_size)
{
    if (process_active_count(&kernel->processes) > 0)
        return MINIOS_ERR_STATE;
    return mmu_configure(&kernel->mmu, total, page_size);
}

PageLoad kernel_load_page(Kernel *kernel, PCB *pcb, int page)
{
    PageLoad load = mmu_load_page(&kernel->mmu, pcb->space, page);
    pcb->page_faults++;
    if (load.evicted)
        eventlog_add(&kernel->log, kernel->clock_ticks,
                     "page fault: P%d page %d into frame %d, replacing P%d page %d%s",
                     pcb->pid, page, load.frame, load.evicted_pid, load.evicted_page,
                     load.written_back ? " (written back)" : "");
    else
        eventlog_add(&kernel->log, kernel->clock_ticks,
                     "page fault: P%d page %d into free frame %d", pcb->pid, page,
                     load.frame);
    return load;
}

MiniosStatus kernel_deallocate(Kernel *kernel, PCB *pcb, int address)
{
    const Region *region = paging_find_region(pcb->space, address);
    if (region == NULL)
        return MINIOS_ERR_UNKNOWN;
    mmu_release(&kernel->mmu, pcb->space, region->first_page, region->page_count);
    paging_deallocate(pcb->space, region);
    return MINIOS_OK;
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
