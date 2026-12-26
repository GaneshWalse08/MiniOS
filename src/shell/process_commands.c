#include "shell/process_commands.h"

#include <inttypes.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include "common/utils.h"
#include "cpu/assembler.h"
#include "process/process.h"
#include "shell/arguments.h"

static MiniosStatus parse_pid(Shell *shell, const char *text, int *pid)
{
    MiniosStatus status = util_parse_int(text, 1, INT_MAX, pid);
    if (status != MINIOS_OK)
        fprintf(shell->out, "Error: '%s' is not a valid PID.\n", text);
    return status;
}

static void report_unknown_pid(Shell *shell, int pid)
{
    fprintf(shell->out, "Error: no process with PID %d.\n", pid);
}

static bool is_program_file(const char *name)
{
    static const char extension[] = ".asm";
    size_t length = strlen(name);
    size_t suffix = sizeof extension - 1;
    return length > suffix && strcmp(name + length - suffix, extension) == 0;
}

/* Report why a process could not be created. */
static void report_create_error(Shell *shell, MiniosStatus status)
{
    if (status == MINIOS_ERR_INVALID)
        fprintf(shell->out, "Error: a name needs 1 to %d letters, digits, '_', '-' "
                "or '.'.\n", PCB_MAX_NAME);
    else if (status == MINIOS_ERR_LIMIT)
        fprintf(shell->out, "Error: process limit reached (%d active).\n",
                PROCESS_TABLE_SIZE);
    else
        fprintf(shell->out, "Error: cannot create process: %s.\n",
                minios_status_text(status));
}

/* run <file.asm> [priority] */
static MiniosStatus run_program(Shell *shell, int argc, char *const argv[])
{
    const char *name = argv[1];
    int priority = PCB_DEFAULT_PRIORITY;
    MiniosStatus status = MINIOS_OK;

    if (argc > 3) {
        fputs("Error: too many arguments for a program.\n"
              "Usage: run <file.asm> [priority]\n", shell->out);
        return MINIOS_ERR_INVALID;
    }
    if (argc == 3)
        status = argument_parse_number(shell, "priority", argv[2], PCB_MIN_PRIORITY,
                                       PCB_MAX_PRIORITY, &priority);
    if (status != MINIOS_OK)
        return status;

    /* A valid name has no slashes, so the path cannot leave the directory. */
    if (!pcb_name_is_valid(name)) {
        report_create_error(shell, MINIOS_ERR_INVALID);
        return MINIOS_ERR_INVALID;
    }
    char path[sizeof MINIOS_PROGRAM_DIR + 1 + PCB_MAX_NAME];
    snprintf(path, sizeof path, "%s/%s", MINIOS_PROGRAM_DIR, name);

    Program *program = NULL;
    AsmError error;
    status = assembler_load_file(path, &program, &error);
    if (status != MINIOS_OK) {
        if (error.line > 0)
            fprintf(shell->out, "Error: %s, line %d: %s.\n", path, error.line,
                    error.message);
        else
            fprintf(shell->out, "Error: %s: %s.\n", path, error.message);
        return status;
    }

    int count = program->count;
    PCB *pcb = NULL;
    status = kernel_spawn_program(shell->kernel, name, priority, program, &pcb);
    if (status != MINIOS_OK) {
        free(program); /* the kernel takes ownership only on success */
        report_create_error(shell, status);
        return status;
    }
    fprintf(shell->out, "Process %d (%s) created: %s, %d instructions.\n"
            "Use 'execute' to run it.\n", pcb->pid, pcb->name,
            pcb_state_name(pcb->state), count);
    return MINIOS_OK;
}

/* run <name> <burst> [priority] [arrival] */
static MiniosStatus run_exercise(Shell *shell, int argc, char *const argv[])
{
    ProcessSpec spec = { argv[1], 0, PCB_DEFAULT_PRIORITY, 0 };
    int arrival = 0;

    if (argc < 3) {
        fprintf(shell->out, "Error: '%s' is not an .asm file, so it needs a burst.\n"
                "Usage: run <name> <burst> [priority] [arrival]\n", argv[1]);
        return MINIOS_ERR_INVALID;
    }
    MiniosStatus status = argument_parse_number(shell, "burst", argv[2], PCB_MIN_BURST,
                                                PCB_MAX_BURST, &spec.burst_time);
    if (status == MINIOS_OK && argc >= 4)
        status = argument_parse_number(shell, "priority", argv[3], PCB_MIN_PRIORITY,
                                       PCB_MAX_PRIORITY, &spec.priority);
    if (status == MINIOS_OK && argc == 5)
        status = argument_parse_number(shell, "arrival", argv[4], 0,
                                       PCB_MAX_ARRIVAL, &arrival);
    if (status != MINIOS_OK)
        return status;
    spec.arrival_time = (uint64_t)arrival;

    PCB *pcb = NULL;
    status = kernel_spawn(shell->kernel, &spec, &pcb);
    if (status != MINIOS_OK) {
        report_create_error(shell, status);
        return status;
    }
    fprintf(shell->out, "Process %d (%s) created: %s.\n"
            "It has no program, so it is never executed. Use 'schedule' to simulate it.\n",
            pcb->pid, pcb->name, pcb_state_name(pcb->state));
    return MINIOS_OK;
}

MiniosStatus cmd_run(Shell *shell, int argc, char *const argv[])
{
    if (is_program_file(argv[1]))
        return run_program(shell, argc, argv);
    return run_exercise(shell, argc, argv);
}

MiniosStatus cmd_ps(Shell *shell, int argc, char *const argv[])
{
    (void)argc;
    (void)argv;
    const ProcessTable *table = &shell->kernel->processes;
    if (table->count == 0) {
        fputs("No processes.\n", shell->out);
        return MINIOS_OK;
    }

    /* Fit the name column to the longest name. */
    int width = 12;
    for (size_t i = 0; i < table->count; i++) {
        int length = (int)strlen(table->entries[i]->name);
        if (length > width)
            width = length;
    }

    fprintf(shell->out, "%-10s  %-*s  %-10s  %8s  %7s  %7s  %9s  %8s\n", "PID", width,
            "NAME", "STATE", "PRIORITY", "ARRIVAL", "BURST", "REMAINING", "CPU TIME");
    for (size_t i = 0; i < table->count; i++) {
        const PCB *pcb = table->entries[i];
        fprintf(shell->out, "%-10d  %-*s  %-10s  %8d  %7" PRIu64, pcb->pid, width,
                pcb->name, pcb_state_name(pcb->state), pcb->priority,
                pcb->arrival_time);
        /* A program's burst is unknown; an exercise never uses the CPU. */
        if (pcb->has_program)
            fprintf(shell->out, "  %7s  %9s  %8" PRIu64 "\n", "-", "-", pcb->cpu_time);
        else
            fprintf(shell->out, "  %7d  %9d  %8s\n", pcb->burst_time,
                    pcb->remaining_time, "-");
    }
    return MINIOS_OK;
}

static void print_program_details(FILE *out, const PCB *pcb)
{
    fprintf(out, "CPU time:   %" PRIu64 " ticks\n", pcb->cpu_time);
    fprintf(out, "Saved PC:   %d\n", pcb->context.pc);
    fputs("Registers: ", out);
    for (int i = 0; i < REGISTER_COUNT; i++)
        fprintf(out, " %s=%d", register_name(i), (int)pcb->context.registers[i]);
    fputc('\n', out);
    if (pcb->state == PROCESS_WAITING)
        fprintf(out, "I/O ends:   tick %" PRIu64 "\n", pcb->wake_time);
    if (pcb->exit_reason == EXIT_REASON_FAULT)
        fprintf(out, "Fault:      %s (line %d)\n", cpu_fault_text(pcb->fault),
                pcb->fault_line);
}

MiniosStatus cmd_process(Shell *shell, int argc, char *const argv[])
{
    (void)argc;
    int pid = 0;
    MiniosStatus status = parse_pid(shell, argv[1], &pid);
    if (status != MINIOS_OK)
        return status;

    const PCB *pcb = process_find(&shell->kernel->processes, pid);
    if (pcb == NULL) {
        report_unknown_pid(shell, pid);
        return MINIOS_ERR_UNKNOWN;
    }

    FILE *out = shell->out;
    fprintf(out, "PID:        %d\n", pcb->pid);
    fprintf(out, "Name:       %s\n", pcb->name);
    fprintf(out, "State:      %s\n", pcb_state_name(pcb->state));
    fprintf(out, "Priority:   %d (%d = highest, %d = lowest)\n", pcb->priority,
            PCB_MIN_PRIORITY, PCB_MAX_PRIORITY);
    fprintf(out, "Arrival:    tick %" PRIu64 "\n", pcb->arrival_time);
    if (pcb->has_program) {
        print_program_details(out, pcb);
    } else {
        fprintf(out, "Burst:      %d ticks\n", pcb->burst_time);
        fprintf(out, "Remaining:  %d ticks\n", pcb->remaining_time);
    }
    if (pcb->state == PROCESS_TERMINATED)
        fprintf(out, "Terminated: tick %" PRIu64 " (%s)\n", pcb->termination_time,
                pcb_exit_reason_name(pcb->exit_reason));
    return MINIOS_OK;
}

MiniosStatus cmd_kill(Shell *shell, int argc, char *const argv[])
{
    (void)argc;
    int pid = 0;
    MiniosStatus status = parse_pid(shell, argv[1], &pid);
    if (status != MINIOS_OK)
        return status;

    status = kernel_kill(shell->kernel, pid);
    if (status == MINIOS_OK)
        fprintf(shell->out, "Process %d terminated.\n", pid);
    else if (status == MINIOS_ERR_UNKNOWN)
        report_unknown_pid(shell, pid);
    else
        fprintf(shell->out, "Error: process %d has already terminated.\n", pid);
    return status;
}
