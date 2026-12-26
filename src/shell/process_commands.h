/* Handlers for the process management commands; see commands.h. */
#ifndef MINIOS_SHELL_PROCESS_COMMANDS_H
#define MINIOS_SHELL_PROCESS_COMMANDS_H

#include "common/status.h"
#include "shell/shell.h"

MiniosStatus cmd_run(Shell *shell, int argc, char *const argv[]);
MiniosStatus cmd_ps(Shell *shell, int argc, char *const argv[]);
MiniosStatus cmd_process(Shell *shell, int argc, char *const argv[]);
MiniosStatus cmd_kill(Shell *shell, int argc, char *const argv[]);

#endif
