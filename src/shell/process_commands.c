#include "shell/process_commands.h"

#include <inttypes.h>
#include <limits.h>
#include <string.h>

#include "common/utils.h"
#include "process/process.h"

/* Parse a numeric argument, reporting a problem under the given label. */
static MiniosStatus parse_number(Shell *shell, const char *label, const char *text,
                                 int min, int max, int *out)
{
    MiniosStatus status = util_parse_int(text, min, max, out);
    if (status != MINIOS_OK)
        fprintf(shell->out, "Error: %s must be a whole number from %d to %d.\n",
                label, min, max);
    return status;
}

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

MiniosStatus cmd_run(Shell *shell, int argc, char *const argv[])
{
    ProcessSpec spec = { argv[1], 0, PCB_DEFAULT_PRIORITY };

    MiniosStatus status = parse_number(shell, "burst", argv[2], PCB_MIN_BURST,
                                       PCB_MAX_BURST, &spec.burst_time);
    if (status == MINIOS_OK && argc == 4)
        status = parse_number(shell, "priority", argv[3], PCB_MIN_PRIORITY,
                              PCB_MAX_PRIORITY, &spec.priority);
    if (status != MINIOS_OK)
        return status;

    PCB *pcb = NULL;
    status = kernel_spawn(shell->kernel, &spec, &pcb);
    switch (status) {
    case MINIOS_OK:
        fprintf(shell->out, "Process %d (%s) created: %s.\n", pcb->pid, pcb->name,
                pcb_state_name(pcb->state));
        fputs("It will stay in this state: MiniOS cannot execute processes yet.\n",
              shell->out);
        break;
    case MINIOS_ERR_INVALID:
        fprintf(shell->out, "Error: a name needs 1 to %d letters, digits, '_', '-' "
                "or '.'.\n", PCB_MAX_NAME);
        break;
    case MINIOS_ERR_LIMIT:
        fprintf(shell->out, "Error: process limit reached (%d active).\n",
                PROCESS_TABLE_SIZE);
        break;
    default:
        fprintf(shell->out, "Error: cannot create process: %s.\n",
                minios_status_text(status));
        break;
    }
    return status;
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

    fprintf(shell->out, "%-10s  %-*s  %-10s  %8s  %7s  %9s\n", "PID", width, "NAME",
            "STATE", "PRIORITY", "BURST", "REMAINING");
    for (size_t i = 0; i < table->count; i++) {
        const PCB *pcb = table->entries[i];
        fprintf(shell->out, "%-10d  %-*s  %-10s  %8d  %7d  %9d\n", pcb->pid, width,
                pcb->name, pcb_state_name(pcb->state), pcb->priority,
                pcb->burst_time, pcb->remaining_time);
    }
    return MINIOS_OK;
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
    fprintf(out, "Burst:      %d ticks\n", pcb->burst_time);
    fprintf(out, "Remaining:  %d ticks\n", pcb->remaining_time);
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
