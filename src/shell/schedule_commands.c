#include "shell/schedule_commands.h"

#include <inttypes.h>
#include <string.h>

#include "scheduler/scheduler.h"
#include "shell/arguments.h"
#include "shell/gantt.h"

/* Longest policy name plus " (quantum 1000000)". */
#define TITLE_SIZE 64

static void format_title(const SchedResult *result, char title[TITLE_SIZE])
{
    if (result->policy->uses_quantum)
        snprintf(title, TITLE_SIZE, "%s (quantum %d)", result->policy->name,
                 result->quantum);
    else
        snprintf(title, TITLE_SIZE, "%s", result->policy->name);
}

static MiniosStatus simulate(Shell *shell, const SchedPolicy *policy, int quantum,
                             SchedResult *result)
{
    MiniosStatus status =
        kernel_simulate_schedule(shell->kernel, policy, quantum, result);
    if (status == MINIOS_ERR_INVALID)
        fputs("Error: no processes to schedule. Create some with "
              "'run <name> <burst>'.\n", shell->out);
    else if (status != MINIOS_OK)
        fprintf(shell->out, "Error: scheduling failed: %s.\n",
                minios_status_text(status));
    return status;
}

static void print_result(FILE *out, const SchedResult *result)
{
    char title[TITLE_SIZE];
    format_title(result, title);
    fprintf(out, "Algorithm: %s\n", title);
    fputs("Simulated on copies from declared bursts; no instructions are executed.\n\n"
          "Gantt chart (ticks, not to scale):\n", out);
    gantt_print(out, result);

    fputs("\nPID   ARRIVAL  BURST  COMPLETION  TURNAROUND  WAITING  RESPONSE  NAME\n", out);
    for (size_t i = 0; i < result->job_count; i++) {
        const SchedJob *job = &result->jobs[i];
        fprintf(out, "P%-4d %7" PRIu64 " %6d %11" PRIu64 " %11" PRIu64 " %8" PRIu64
                " %9" PRIu64 "  %s\n", job->pcb.pid, job->pcb.arrival_time,
                job->pcb.burst_time, job->completion, job->turnaround, job->waiting,
                job->response, job->pcb.name);
    }

    fprintf(out, "\nAverage waiting time:    %.2f ticks\n", result->average_waiting);
    fprintf(out, "Average turnaround time: %.2f ticks\n", result->average_turnaround);
    fprintf(out, "Average response time:   %.2f ticks\n", result->average_response);
    fprintf(out, "CPU utilization:         %.2f%% (busy %" PRIu64 " of %" PRIu64
            " ticks)\n", result->cpu_utilization, result->busy_time, result->total_time);
    fprintf(out, "Throughput:              %.4f processes per tick\n", result->throughput);
    fprintf(out, "Context switches:        %" PRIu64 "\n", result->context_switches);
}

static MiniosStatus compare_all(Shell *shell, int quantum)
{
    SchedResult result;
    const SchedPolicy *policy;

    for (size_t i = 0; (policy = scheduler_policy_at(i)) != NULL; i++) {
        MiniosStatus status = simulate(shell, policy, quantum, &result);
        if (status != MINIOS_OK)
            return status;
        if (i == 0)
            fprintf(shell->out, "Averages in ticks for the same %zu processes:\n\n"
                    "%-25s  %7s  %10s  %8s  %8s\n", result.job_count, "ALGORITHM",
                    "WAITING", "TURNAROUND", "RESPONSE", "SWITCHES");

        char title[TITLE_SIZE];
        format_title(&result, title);
        fprintf(shell->out, "%-25s  %7.2f  %10.2f  %8.2f  %8" PRIu64 "\n", title,
                result.average_waiting, result.average_turnaround,
                result.average_response, result.context_switches);
    }
    return MINIOS_OK;
}

MiniosStatus cmd_schedule(Shell *shell, int argc, char *const argv[])
{
    bool compare = strcmp(argv[1], "compare") == 0;
    const SchedPolicy *policy = compare ? NULL : scheduler_find_policy(argv[1]);
    if (!compare && policy == NULL) {
        fprintf(shell->out, "Error: unknown algorithm '%s'. Use fcfs, sjf, rr, priority, "
                "priority-p or compare.\n", argv[1]);
        return MINIOS_ERR_UNKNOWN;
    }

    int quantum = SCHED_DEFAULT_QUANTUM;
    if (argc == 3) {
        if (!compare && !policy->uses_quantum) {
            fprintf(shell->out, "Error: '%s' does not use a quantum.\n", argv[1]);
            return MINIOS_ERR_INVALID;
        }
        MiniosStatus status = argument_parse_number(shell, "quantum", argv[2], 1,
                                                    SCHED_MAX_QUANTUM, &quantum);
        if (status != MINIOS_OK)
            return status;
    }
    if (compare)
        return compare_all(shell, quantum);

    SchedResult result;
    MiniosStatus status = simulate(shell, policy, quantum, &result);
    if (status == MINIOS_OK)
        print_result(shell->out, &result);
    return status;
}
