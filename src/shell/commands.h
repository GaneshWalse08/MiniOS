/*
 * The command table. Each entry holds everything the dispatcher and `help`
 * need, so adding a command means writing a handler and adding one row.
 */
#ifndef MINIOS_SHELL_COMMANDS_H
#define MINIOS_SHELL_COMMANDS_H

#include <stddef.h>

#include "common/status.h"
#include "shell/shell.h"

/*
 * argv[0] is the command name. The dispatcher has already checked the number
 * of arguments; the handler checks their values and reports its own errors.
 */
typedef MiniosStatus (*CommandHandler)(Shell *shell, int argc, char *const argv[]);

typedef struct CommandSpec {
    const char *name;
    const char *usage;
    const char *summary;
    const char *details; /* extra help lines, each ending in \n; may be NULL */
    int min_args; /* not counting the command name */
    int max_args;
    CommandHandler handler;
} CommandSpec;

/* Look up a command by exact, case-sensitive name; NULL if there is none. */
const CommandSpec *commands_find(const char *name);

#endif
