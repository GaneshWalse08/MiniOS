/* Handler for the schedule command; see commands.h. */
#ifndef MINIOS_SHELL_SCHEDULE_COMMANDS_H
#define MINIOS_SHELL_SCHEDULE_COMMANDS_H

#include "common/status.h"
#include "shell/shell.h"

MiniosStatus cmd_schedule(Shell *shell, int argc, char *const argv[]);

#endif
