#include "shell/commands.h"

#include <inttypes.h>
#include <string.h>

#include "common/platform.h"
#include "common/utils.h"
#include "process/process.h"
#include "shell/process_commands.h"
#include "shell/schedule_commands.h"

static MiniosStatus cmd_help(Shell *shell, int argc, char *const argv[]);
static MiniosStatus cmd_version(Shell *shell, int argc, char *const argv[]);
static MiniosStatus cmd_status(Shell *shell, int argc, char *const argv[]);
static MiniosStatus cmd_history(Shell *shell, int argc, char *const argv[]);
static MiniosStatus cmd_clear(Shell *shell, int argc, char *const argv[]);
static MiniosStatus cmd_exit(Shell *shell, int argc, char *const argv[]);

static const CommandSpec command_table[] = {
    /* name       usage              summary                              min max handler */
    { "help",    "help [command]",  "Display available commands",          0, 1, cmd_help },
    { "version", "version",         "Display version information",         0, 0, cmd_version },
    { "status",  "status",          "Display system status",               0, 0, cmd_status },
    { "history", "history [count]", "Display recent commands",             0, 1, cmd_history },
    { "run",     "run <name> <burst> [priority] [arrival]", "Create a process", 2, 4, cmd_run },
    { "ps",      "ps",              "List processes",                      0, 0, cmd_ps },
    { "process", "process <pid>",   "Display one process in detail",       1, 1, cmd_process },
    { "kill",    "kill <pid>",      "Terminate a process",                 1, 1, cmd_kill },
    { "schedule", "schedule <algorithm> [quantum]", "Simulate CPU scheduling", 1, 2, cmd_schedule },
    { "clear",   "clear",           "Clear the screen",                    0, 0, cmd_clear },
    { "exit",    "exit",            "Shut down MiniOS",                    0, 0, cmd_exit },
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
        fprintf(shell->out, "%s\nUsage: %s\n", command->summary, command->usage);
        return MINIOS_OK;
    }

    fputs("Available Commands:\n", shell->out);
    for (size_t i = 0; i < command_count; i++)
        fprintf(shell->out, "  %-40s %s\n", command_table[i].usage,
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
