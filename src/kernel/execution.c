/*
 * Program execution: the simulated machine's main loop, dispatcher and
 * interrupt handlers. Declared in kernel.h as kernel_execute().
 *
 * Each pass of the loop is one tick (or one idle period):
 *   1. If the CPU is free, dispatch the process at the front of the queue.
 *   2. Execute one instruction and advance the clock. If it needs a page that is
 *      not in memory, load the page and execute the instruction again.
 *   3. Raise the interrupts that this caused or that are now due.
 *   4. Handle them, which may take the process off the CPU.
 */
#include "kernel/kernel.h"

_Static_assert(INTERRUPT_QUEUE_SIZE > PROCESS_TABLE_SIZE,
               "every process must be able to have an interrupt pending");

/* One call of kernel_execute(). */
typedef struct Execution {
    Kernel *kernel;
    int quantum;
    uint64_t max_ticks;
    FILE *console;
    ExecutionReport *report;
} Execution;

/* What the CPU's memory functions need: the MMU and whose memory to use. */
typedef struct MemoryPort {
    Mmu *mmu;
    AddressSpace *space;
} MemoryPort;

static CpuMemoryResult to_cpu_result(MmuResult result)
{
    switch (result) {
    case MMU_OK:         return CPU_MEMORY_OK;
    case MMU_PAGE_FAULT: return CPU_MEMORY_PAGE_FAULT;
    case MMU_INVALID:    break;
    }
    return CPU_MEMORY_INVALID;
}

static CpuMemoryResult port_read(void *context, int32_t address, int32_t *value)
{
    MemoryPort *port = context;
    return to_cpu_result(mmu_read(port->mmu, port->space, (int)address, value));
}

static CpuMemoryResult port_write(void *context, int32_t address, int32_t value)
{
    MemoryPort *port = context;
    return to_cpu_result(mmu_write(port->mmu, port->space, (int)address, value));
}

static bool is_waiting(const PCB *pcb)
{
    return pcb->state == PROCESS_WAITING;
}

/* Give a free CPU to the next ready process, restoring its context. */
static MiniosStatus dispatch(Kernel *kernel)
{
    PCB *next = kernel->ready[0];
    kernel->ready_count--;
    for (size_t i = 0; i < kernel->ready_count; i++)
        kernel->ready[i] = kernel->ready[i + 1];

    MiniosStatus status = pcb_set_state(next, PROCESS_RUNNING);
    if (status != MINIOS_OK)
        return status;

    bool switched = kernel->last_pid != KERNEL_NO_PID && kernel->last_pid != next->pid;
    if (switched)
        kernel->context_switches++;
    kernel->last_pid = next->pid;

    if (!next->started) {
        next->started = true;
        next->first_run = kernel->clock_ticks;
    }

    cpu_load_context(&kernel->cpu, &next->context);
    kernel->cpu.state = CPU_BUSY;
    kernel->current = next;
    kernel->slice_used = 0;
    eventlog_add(&kernel->log, kernel->clock_ticks, "P%d dispatched at PC %d%s",
                 next->pid, next->context.pc, switched ? " (context switch)" : "");
    return MINIOS_OK;
}

/* Take the running process off the CPU. Its context is already saved. */
static MiniosStatus release_cpu(Kernel *kernel, ProcessState next_state)
{
    MiniosStatus status = pcb_set_state(kernel->current, next_state);
    if (status != MINIOS_OK)
        return status;
    kernel->current = NULL;
    kernel->cpu.state = CPU_IDLE;
    return MINIOS_OK;
}

static MiniosStatus handle_timer(Execution *ex)
{
    Kernel *kernel = ex->kernel;
    PCB *pcb = kernel->current;
    kernel->slice_used = 0;
    if (kernel->ready_count == 0) {
        eventlog_add(&kernel->log, kernel->clock_ticks,
                     "timer interrupt: P%d continues, nothing else is ready", pcb->pid);
        return MINIOS_OK;
    }
    eventlog_add(&kernel->log, kernel->clock_ticks, "timer interrupt: P%d preempted",
                 pcb->pid);
    MiniosStatus status = release_cpu(kernel, PROCESS_READY);
    if (status == MINIOS_OK)
        kernel_enqueue_ready(kernel, pcb);
    return status;
}

static MiniosStatus handle_termination(Execution *ex, const Interrupt *interrupt)
{
    Kernel *kernel = ex->kernel;
    PCB *pcb = kernel->current;

    if (interrupt->trap.type == TRAP_HALT) {
        eventlog_add(&kernel->log, kernel->clock_ticks,
                     "termination interrupt: P%d halted", pcb->pid);
        fprintf(ex->console, "[P%d] program completed\n", pcb->pid);
        ex->report->completed++;
        return kernel_terminate(kernel, pcb, EXIT_REASON_COMPLETED);
    }

    pcb->fault = interrupt->trap.fault;
    /* The PC stays at the faulting instruction unless it left the program. */
    bool has_line = pcb->context.pc >= 0 && pcb->context.pc < pcb->program->count;
    if (has_line)
        pcb->fault_line = pcb->program->code[pcb->context.pc].line;
    eventlog_add(&kernel->log, kernel->clock_ticks, "termination interrupt: P%d fault: %s",
                 pcb->pid, cpu_fault_text(pcb->fault));
    fprintf(ex->console, "[P%d] fault", pcb->pid);
    if (has_line)
        fprintf(ex->console, " at line %d", pcb->fault_line);
    fprintf(ex->console, ": %s\n", cpu_fault_text(pcb->fault));
    ex->report->faulted++;
    return kernel_terminate(kernel, pcb, EXIT_REASON_FAULT);
}

static MiniosStatus handle_software(Execution *ex, const Interrupt *interrupt)
{
    Kernel *kernel = ex->kernel;
    PCB *pcb = kernel->current;
    int value = (int)interrupt->trap.value;

    if (interrupt->trap.type == TRAP_PRINT) {
        eventlog_add(&kernel->log, kernel->clock_ticks, "software interrupt: P%d PRINT %d",
                     pcb->pid, value);
        fprintf(ex->console, "[P%d] %d\n", pcb->pid, value);
        return MINIOS_OK;
    }

    pcb->wake_time = kernel->clock_ticks + (uint64_t)value;
    pcb->io_time += (uint64_t)value;
    eventlog_add(&kernel->log, kernel->clock_ticks,
                 "software interrupt: P%d waits %d ticks for I/O", pcb->pid, value);
    return release_cpu(kernel, PROCESS_WAITING);
}

static MiniosStatus handle_io(Execution *ex, const Interrupt *interrupt)
{
    Kernel *kernel = ex->kernel;
    PCB *pcb = process_find(&kernel->processes, interrupt->pid);
    eventlog_add(&kernel->log, kernel->clock_ticks, "I/O interrupt: P%d is ready",
                 pcb->pid);
    MiniosStatus status = pcb_set_state(pcb, PROCESS_READY);
    if (status == MINIOS_OK)
        kernel_enqueue_ready(kernel, pcb);
    return status;
}

static MiniosStatus handle_page_fault(Execution *ex, const Interrupt *interrupt)
{
    Kernel *kernel = ex->kernel;
    int page = (int)interrupt->trap.value / kernel->mmu.memory.page_size;
    kernel_load_page(kernel, kernel->current, page);
    return MINIOS_OK;
}

/*
 * The interrupt sequence: save the CPU context, run the handler for this type,
 * then restore the context if the interrupted process still has the CPU. If it
 * does not, the main loop dispatches another one.
 */
static MiniosStatus handle_interrupt(Execution *ex, const Interrupt *interrupt)
{
    Kernel *kernel = ex->kernel;
    PCB *interrupted = kernel->current;
    if (interrupted != NULL)
        cpu_save_context(&kernel->cpu, &interrupted->context);
    kernel->interrupt_counts[interrupt->type]++;

    MiniosStatus status = MINIOS_ERR_INVALID;
    switch (interrupt->type) {
    case INTERRUPT_TIMER:       status = handle_timer(ex); break;
    case INTERRUPT_TERMINATION: status = handle_termination(ex, interrupt); break;
    case INTERRUPT_IO:          status = handle_io(ex, interrupt); break;
    case INTERRUPT_SOFTWARE:    status = handle_software(ex, interrupt); break;
    case INTERRUPT_PAGE_FAULT:  status = handle_page_fault(ex, interrupt); break;
    case INTERRUPT_TYPE_COUNT:  break; /* not an interrupt type */
    }

    if (status == MINIOS_OK && interrupted != NULL && kernel->current == interrupted)
        cpu_load_context(&kernel->cpu, &interrupted->context);
    return status;
}

static MiniosStatus handle_pending(Execution *ex)
{
    Interrupt interrupt;
    MiniosStatus status = MINIOS_OK;
    while (status == MINIOS_OK && interrupt_take(&ex->kernel->interrupts, &interrupt))
        status = handle_interrupt(ex, &interrupt);
    return status;
}

/* Execute one instruction of the running process: one tick, plus any page
 * fault, which takes no simulated time. */
static MiniosStatus run_instruction(Execution *ex)
{
    Kernel *kernel = ex->kernel;
    PCB *pcb = kernel->current;
    MemoryPort port = { &kernel->mmu, pcb->space };
    const CpuMemory memory = { &port, port_read, port_write };

    CpuTrap trap = cpu_step(&kernel->cpu, pcb->program, &memory);
    if (trap.type == TRAP_PAGE_FAULT) {
        interrupt_raise(&kernel->interrupts,
                        (Interrupt){ INTERRUPT_PAGE_FAULT, pcb->pid, trap });
        MiniosStatus status = handle_pending(ex);
        if (status != MINIOS_OK)
            return status;
        /* An instruction accesses one word, so it cannot fault again. */
        trap = cpu_step(&kernel->cpu, pcb->program, &memory);
    }

    kernel->clock_ticks++;
    ex->report->ticks++;
    pcb->cpu_time++;
    kernel->slice_used++;

    if (trap.type == TRAP_HALT || trap.type == TRAP_FAULT)
        interrupt_raise(&kernel->interrupts,
                        (Interrupt){ INTERRUPT_TERMINATION, pcb->pid, trap });
    else if (trap.type != TRAP_NONE)
        interrupt_raise(&kernel->interrupts,
                        (Interrupt){ INTERRUPT_SOFTWARE, pcb->pid, trap });
    return MINIOS_OK;
}

/* Raise what the clock has made due. I/O completions come before the timer, so
 * a process that wakes up now queues ahead of one preempted now. */
static void raise_clock_interrupts(Execution *ex)
{
    Kernel *kernel = ex->kernel;
    const CpuTrap no_trap = { TRAP_NONE, 0, FAULT_NONE };

    for (size_t i = 0; i < kernel->processes.count; i++) {
        const PCB *pcb = kernel->processes.entries[i];
        if (is_waiting(pcb) && pcb->wake_time <= kernel->clock_ticks)
            interrupt_raise(&kernel->interrupts,
                            (Interrupt){ INTERRUPT_IO, pcb->pid, no_trap });
    }
    if (kernel->current != NULL && kernel->slice_used >= ex->quantum)
        interrupt_raise(&kernel->interrupts,
                        (Interrupt){ INTERRUPT_TIMER, kernel->current->pid, no_trap });
}

/* The waiting process that wakes up first, or NULL if none is waiting. */
static const PCB *next_to_wake(const Kernel *kernel)
{
    const PCB *first = NULL;
    for (size_t i = 0; i < kernel->processes.count; i++) {
        const PCB *pcb = kernel->processes.entries[i];
        if (is_waiting(pcb) && (first == NULL || pcb->wake_time < first->wake_time))
            first = pcb;
    }
    return first;
}

/* No process can run: jump to the next wake-up, or to the tick limit. */
static void idle_until(Execution *ex, uint64_t wake_time)
{
    Kernel *kernel = ex->kernel;
    uint64_t ticks = wake_time - kernel->clock_ticks;
    uint64_t allowed = ex->max_ticks - ex->report->ticks;
    if (ticks > allowed)
        ticks = allowed;
    kernel->clock_ticks += ticks;
    kernel->idle_ticks += ticks;
    ex->report->ticks += ticks;
    ex->report->idle_ticks += ticks;
}

static int count_unfinished(const Kernel *kernel)
{
    int count = 0;
    for (size_t i = 0; i < kernel->processes.count; i++) {
        const PCB *pcb = kernel->processes.entries[i];
        if (pcb->has_program && pcb->state != PROCESS_TERMINATED)
            count++;
    }
    return count;
}

static MiniosStatus run_until_done(Execution *ex)
{
    Kernel *kernel = ex->kernel;
    MiniosStatus status = MINIOS_OK;

    while (status == MINIOS_OK) {
        if (kernel->current == NULL && kernel->ready_count > 0) {
            status = dispatch(kernel);
            if (status != MINIOS_OK)
                break;
        }
        const PCB *sleeper = kernel->current == NULL ? next_to_wake(kernel) : NULL;
        if (kernel->current == NULL && sleeper == NULL)
            break; /* every program has ended */
        if (ex->report->ticks >= ex->max_ticks)
            break; /* pause */

        if (kernel->current != NULL)
            status = run_instruction(ex);
        else
            idle_until(ex, sleeper->wake_time);

        /* System calls and endings first: a process that has just left the CPU
         * must not receive a timer interrupt as well. */
        if (status == MINIOS_OK)
            status = handle_pending(ex);
        if (status == MINIOS_OK) {
            raise_clock_interrupts(ex);
            status = handle_pending(ex);
        }
    }

    /* Let `process` show up-to-date registers while the system is paused. */
    if (kernel->current != NULL)
        cpu_save_context(&kernel->cpu, &kernel->current->context);
    return status;
}

MiniosStatus kernel_execute(Kernel *kernel, int quantum, int max_ticks, FILE *console,
                            ExecutionReport *report)
{
    *report = (ExecutionReport){ 0, 0, 0, 0, 0 };
    if (quantum < 1 || max_ticks < 1)
        return MINIOS_ERR_RANGE;
    if (count_unfinished(kernel) == 0)
        return MINIOS_ERR_UNKNOWN;

    Execution ex = { kernel, quantum, (uint64_t)max_ticks, console, report };
    MiniosStatus status = run_until_done(&ex);
    report->unfinished = count_unfinished(kernel);
    return status;
}
