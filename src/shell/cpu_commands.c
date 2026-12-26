#include "shell/cpu_commands.h"

#include <inttypes.h>

#include "cpu/instructions.h"
#include "shell/arguments.h"

#define DEFAULT_MAX_TICKS 10000
#define LARGEST_MAX_TICKS 1000000
#define DEFAULT_LOG_COUNT 20

static void print_interrupt_counts(FILE *out, const uint64_t counts[INTERRUPT_TYPE_COUNT])
{
    for (int i = 0; i < INTERRUPT_TYPE_COUNT; i++)
        fprintf(out, "%s%s %" PRIu64, i == 0 ? "" : ", ",
                interrupt_name((InterruptType)i), counts[i]);
    fputc('\n', out);
}

MiniosStatus cmd_execute(Shell *shell, int argc, char *const argv[])
{
    int quantum = SCHED_DEFAULT_QUANTUM;
    int max_ticks = DEFAULT_MAX_TICKS;
    MiniosStatus status = MINIOS_OK;
    if (argc >= 2)
        status = argument_parse_number(shell, "quantum", argv[1], 1,
                                       SCHED_MAX_QUANTUM, &quantum);
    if (status == MINIOS_OK && argc == 3)
        status = argument_parse_number(shell, "ticks", argv[2], 1, LARGEST_MAX_TICKS,
                                       &max_ticks);
    if (status != MINIOS_OK)
        return status;

    ExecutionReport report;
    status = kernel_execute(shell->kernel, quantum, max_ticks, shell->out, &report);
    if (status == MINIOS_ERR_UNKNOWN) {
        fputs("Error: no program to execute. Load one with 'run <file.asm>'.\n",
              shell->out);
        return status;
    }
    if (status != MINIOS_OK) {
        fprintf(shell->out, "Error: execution stopped: %s.\n", minios_status_text(status));
        return status;
    }

    fprintf(shell->out, "\nRound Robin, quantum %d: %" PRIu64 " ticks (%" PRIu64
            " idle), clock now %" PRIu64 ".\n", quantum, report.ticks, report.idle_ticks,
            shell->kernel->clock_ticks);
    fprintf(shell->out, "Programs: %d completed, %d faulted, %d unfinished.\n",
            report.completed, report.faulted, report.unfinished);
    if (report.unfinished > 0)
        fputs("Paused at the tick limit. Use 'execute' to continue, or 'kill'.\n",
              shell->out);
    return MINIOS_OK;
}

static void print_owner(Shell *shell)
{
    const Kernel *kernel = shell->kernel;
    if (kernel->current != NULL)
        fprintf(shell->out, "Process:          %d (%s)\n", kernel->current->pid,
                kernel->current->name);
    else if (kernel->last_pid != KERNEL_NO_PID)
        fprintf(shell->out, "Process:          none (values left by %d)\n",
                kernel->last_pid);
    else
        fputs("Process:          none\n", shell->out);
}

MiniosStatus cmd_cpu(Shell *shell, int argc, char *const argv[])
{
    (void)argc;
    (void)argv;
    const Kernel *kernel = shell->kernel;
    const Cpu *cpu = &kernel->cpu;
    FILE *out = shell->out;

    char ir[INSTRUCTION_TEXT_SIZE] = "empty";
    if (cpu->ir_loaded && instruction_is_valid(&cpu->ir))
        instruction_format(&cpu->ir, ir);

    fputs("Simulated single-core CPU\n", out);
    fprintf(out, "State:            %s\n", cpu->state == CPU_BUSY ? "BUSY" : "IDLE");
    print_owner(shell);
    fprintf(out, "Program counter:  %d\n", cpu->context.pc);
    fprintf(out, "Instruction reg.: %s\n", ir);
    fprintf(out, "Clock:            %" PRIu64 " ticks (%" PRIu64 " idle)\n",
            kernel->clock_ticks, kernel->idle_ticks);
    fprintf(out, "Context switches: %" PRIu64 "\n", kernel->context_switches);
    fputs("Interrupts:       ", out);
    print_interrupt_counts(out, kernel->interrupt_counts);
    return MINIOS_OK;
}

MiniosStatus cmd_registers(Shell *shell, int argc, char *const argv[])
{
    (void)argc;
    (void)argv;
    const CpuContext *context = &shell->kernel->cpu.context;
    print_owner(shell);
    for (int i = 0; i < REGISTER_COUNT; i++)
        fprintf(shell->out, "%-3s = %d\n", register_name(i), (int)context->registers[i]);
    fprintf(shell->out, "PC  = %d\nZero flag = %d\n", context->pc, context->zero ? 1 : 0);
    return MINIOS_OK;
}

MiniosStatus cmd_logs(Shell *shell, int argc, char *const argv[])
{
    int requested = DEFAULT_LOG_COUNT;
    if (argc == 2) {
        MiniosStatus status = argument_parse_number(shell, "count", argv[1], 1,
                                                    EVENTLOG_SIZE, &requested);
        if (status != MINIOS_OK)
            return status;
    }

    const EventLog *log = &shell->kernel->log;
    size_t count = eventlog_count(log);
    if (count == 0) {
        fputs("No events.\n", shell->out);
        return MINIOS_OK;
    }
    size_t first = count > (size_t)requested ? count - (size_t)requested : 0;
    fputs("    TICK  EVENT\n", shell->out);
    for (size_t i = first; i < count; i++) {
        const Event *event = eventlog_get(log, i);
        fprintf(shell->out, "%8" PRIu64 "  %s\n", event->tick, event->text);
    }
    return MINIOS_OK;
}
