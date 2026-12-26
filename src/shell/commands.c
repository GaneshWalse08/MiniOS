#include "shell/commands.h"

#include <inttypes.h>
#include <stdlib.h>
#include <string.h>

#include "common/platform.h"
#include "common/utils.h"
#include "kernel/statistics.h"
#include "process/process.h"
#include "shell/cpu_commands.h"
#include "shell/file_commands.h"
#include "shell/memory_commands.h"
#include "shell/process_commands.h"
#include "shell/schedule_commands.h"

static MiniosStatus cmd_help(Shell *shell, int argc, char *const argv[]);
static MiniosStatus cmd_version(Shell *shell, int argc, char *const argv[]);
static MiniosStatus cmd_status(Shell *shell, int argc, char *const argv[]);
static MiniosStatus cmd_stats(Shell *shell, int argc, char *const argv[]);
static MiniosStatus cmd_history(Shell *shell, int argc, char *const argv[]);
static MiniosStatus cmd_clear(Shell *shell, int argc, char *const argv[]);
static MiniosStatus cmd_exit(Shell *shell, int argc, char *const argv[]);

static const CommandSpec command_table[] = {
    { "help", "help [command]", "Display available commands",
      NULL, 0, 1, cmd_help },
    { "version", "version", "Display version information",
      NULL, 0, 0, cmd_version },
    { "status", "status", "Display system status",
      NULL, 0, 0, cmd_status },
    { "run", "run <file.asm> [priority]", "Create a process (see 'help run')",
      "       run <name> <burst> [priority] [arrival]\n"
      "The first form loads a program for 'execute'. The second creates a\n"
      "scheduling exercise for 'schedule', which has no program.\n",
      1, 4, cmd_run },
    { "ps", "ps", "List processes",
      NULL, 0, 0, cmd_ps },
    { "process", "process <pid>", "Display one process in detail",
      NULL, 1, 1, cmd_process },
    { "kill", "kill <pid>", "Terminate a process",
      NULL, 1, 1, cmd_kill },
    { "execute", "execute [quantum] [ticks]", "Execute loaded programs",
      "Runs until all programs end or the given ticks have passed (default 10000).\n",
      0, 2, cmd_execute },
    { "cpu", "cpu", "Display CPU status",
      NULL, 0, 0, cmd_cpu },
    { "registers", "registers", "Display CPU registers",
      NULL, 0, 0, cmd_registers },
    { "logs", "logs [count]", "Display recent kernel events",
      NULL, 0, 1, cmd_logs },
    { "schedule", "schedule <algorithm> [quantum]", "Simulate CPU scheduling",
      "Algorithms: fcfs, sjf, rr, priority, priority-p, compare.\n"
      "Only rr and compare use a quantum.\n",
      1, 2, cmd_schedule },
    { "memory", "memory", "Display memory status (see 'help memory')",
      "       memory frames                     List the frames in use\n"
      "       memory policy <fifo|lru>          Choose the page replacement policy\n"
      "       memory config <bytes> <page size> Change the sizes (no active process)\n",
      0, 3, cmd_memory },
    { "allocate", "allocate <pid> <bytes>", "Allocate virtual memory",
      NULL, 2, 2, cmd_allocate },
    { "deallocate", "deallocate <pid> <address>", "Free an allocation",
      "The address must be the start of an allocation.\n",
      2, 2, cmd_deallocate },
    { "page-table", "page-table <pid>", "Display a page table",
      NULL, 1, 1, cmd_page_table },
    { "translate", "translate [pid] <address>", "Translate a virtual address",
      "Changes nothing. Without a PID, the running process is used.\n",
      1, 2, cmd_translate },
    { "pagefault", "pagefault [pid] <address>", "Access an address, loading its page",
      "Without a PID, the running process is used.\n",
      1, 2, cmd_pagefault },
    { "replacement", "replacement <frames> <pages>", "Compare FIFO, LRU and Optimal",
      "Pages are separated by commas: replacement 3 7,0,1,2,0,3\n",
      2, 2, cmd_replacement },
    { "files", "files", "List files",
      NULL, 0, 0, cmd_files },
    { "file", "file <name>", "Display file details",
      NULL, 1, 1, cmd_file },
    { "create", "create <name>", "Create an empty file",
      NULL, 1, 1, cmd_create },
    { "read", "read <name>", "Display the contents of a file",
      NULL, 1, 1, cmd_read },
    { "write", "write <name> [text]", "Replace the contents of a file",
      "Put text with spaces in quotes. Without text, MiniOS asks for a line.\n",
      1, 2, cmd_write },
    { "append", "append <name> [text]", "Add a line to a file",
      "Put text with spaces in quotes. Without text, MiniOS asks for a line.\n",
      1, 2, cmd_append },
    { "delete", "delete <name>", "Delete a file",
      NULL, 1, 1, cmd_delete },
    { "stats", "stats", "Display system statistics",
      NULL, 0, 0, cmd_stats },
    { "history", "history [count]", "Display recent commands",
      NULL, 0, 1, cmd_history },
    { "clear", "clear", "Clear the screen",
      NULL, 0, 0, cmd_clear },
    { "exit", "exit", "Shut down MiniOS",
      NULL, 0, 0, cmd_exit },
};

static const size_t command_count = sizeof command_table / sizeof command_table[0];

const CommandSpec *commands_find(const char *name)
{
    for (size_t i = 0; i < command_count; i++) {
        if (strcmp(command_table[i].name, name) == 0)
            return &command_table[i];
    }
    return NULL;
}

static MiniosStatus cmd_help(Shell *shell, int argc, char *const argv[])
{
    if (argc == 2) {
        const CommandSpec *command = commands_find(argv[1]);
        if (command == NULL) {
            fprintf(shell->out, "Error: no help for unknown command '%s'.\n", argv[1]);
            return MINIOS_ERR_UNKNOWN;
        }
        fprintf(shell->out, "%s\nUsage: %s\n%s", command->summary, command->usage,
                command->details != NULL ? command->details : "");
        return MINIOS_OK;
    }

    fputs("Available Commands:\n", shell->out);
    for (size_t i = 0; i < command_count; i++)
        fprintf(shell->out, "  %-31s %s\n", command_table[i].usage,
                command_table[i].summary);
    return MINIOS_OK;
}

static MiniosStatus cmd_version(Shell *shell, int argc, char *const argv[])
{
    (void)argc;
    (void)argv;
    fputs(MINIOS_NAME " v" MINIOS_VERSION "\n" MINIOS_DESCRIPTION "\nWritten in C\n",
          shell->out);
    return MINIOS_OK;
}

static MiniosStatus cmd_status(Shell *shell, int argc, char *const argv[])
{
    (void)argc;
    (void)argv;
    fprintf(shell->out, "System:         %s v%s\n", MINIOS_NAME, MINIOS_VERSION);
    fprintf(shell->out, "Simulated time: %" PRIu64 " ticks\n",
            shell->kernel->clock_ticks);
    const ProcessTable *processes = &shell->kernel->processes;
    size_t active = process_active_count(processes);
    fprintf(shell->out, "Processes:      %zu active, %zu terminated\n", active,
            processes->count - active);
    fprintf(shell->out, "Commands run:   %" PRIu64 "\n", shell->commands_run);
    return MINIOS_OK;
}

static MiniosStatus cmd_stats(Shell *shell, int argc, char *const argv[])
{
    (void)argc;
    (void)argv;
    const Kernel *kernel = shell->kernel;
    const MmuStats *memory = &kernel->mmu.stats;
    FILE *out = shell->out;
    SystemStats stats;
    statistics_collect(kernel, &stats);

    fputs("Processes in the table\n", out);
    for (int state = PROCESS_READY; state <= PROCESS_TERMINATED; state++)
        fprintf(out, "  %-19s %d\n", pcb_state_name((ProcessState)state),
                stats.by_state[state]);
    fprintf(out, "  Ended by            %d completed, %d fault, %d kill\n",
            stats.completed, stats.faulted, stats.killed);

    fputs("Completed programs (averages)\n", out);
    fprintf(out, "  Turnaround time     %.2f ticks\n", stats.average_turnaround);
    fprintf(out, "  Waiting time        %.2f ticks\n", stats.average_waiting);
    fprintf(out, "  Response time       %.2f ticks\n", stats.average_response);

    fputs("CPU\n", out);
    fprintf(out, "  Clock               %" PRIu64 " ticks (%" PRIu64 " idle)\n",
            kernel->clock_ticks, kernel->idle_ticks);
    fprintf(out, "  Utilization         %.2f%%\n", stats.cpu_utilization);
    fprintf(out, "  Context switches    %" PRIu64 "\n", kernel->context_switches);
    for (int i = 0; i < INTERRUPT_TYPE_COUNT; i++)
        fprintf(out, "  Interrupts: %-11s %" PRIu64 "\n", interrupt_name((InterruptType)i),
                kernel->interrupt_counts[i]);

    fputs("Memory\n", out);
    fprintf(out, "  Accesses            %" PRIu64 "\n", memory->accesses);
    fprintf(out, "  Page faults         %" PRIu64 "\n", memory->faults);
    fprintf(out, "  Replacements        %" PRIu64 "\n", memory->replacements);

    FileInfo *files = NULL;
    size_t count = 0;
    MiniosStatus status = fs_list(shell->files, &files, &count);
    if (status != MINIOS_OK) {
        fprintf(out, "Error: cannot list files: %s.\n", minios_status_text(status));
        return status;
    }
    size_t bytes = 0;
    for (size_t i = 0; i < count; i++)
        bytes += files[i].size;
    free(files);
    fprintf(out, "Files\n  Stored              %zu (%zu bytes)\n", count, bytes);
    return MINIOS_OK;
}

static MiniosStatus cmd_history(Shell *shell, int argc, char *const argv[])
{
    size_t count = shell_history_count(shell);
    size_t shown = count;

    if (argc == 2) {
        int requested = 0;
        MiniosStatus status =
            util_parse_int(argv[1], 1, MINIOS_HISTORY_SIZE, &requested);
        if (status != MINIOS_OK) {
            fprintf(shell->out, "Error: count must be a whole number from 1 to %d.\n",
                    MINIOS_HISTORY_SIZE);
            return status;
        }
        if ((size_t)requested < count)
            shown = (size_t)requested;
    }

    /* Number lines from the session start, even after old ones are dropped. */
    size_t first_number = shell->history.total - count + 1;
    for (size_t i = count - shown; i < count; i++)
        fprintf(shell->out, "%5zu  %s\n", first_number + i,
                shell_history_get(shell, i));
    return MINIOS_OK;
}

static MiniosStatus cmd_clear(Shell *shell, int argc, char *const argv[])
{
    (void)argc;
    (void)argv;
    if (!platform_clear_screen(shell->out)) {
        fputs("Error: cannot clear, output is not a supported terminal.\n", shell->out);
        return MINIOS_ERR_IO;
    }
    return MINIOS_OK;
}

static MiniosStatus cmd_exit(Shell *shell, int argc, char *const argv[])
{
    (void)argc;
    (void)argv;
    shell->running = false;
    return MINIOS_OK;
}
