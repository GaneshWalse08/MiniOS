/* Handlers for the CPU and execution commands; see commands.h. */
#ifndef MINIOS_SHELL_CPU_COMMANDS_H
#define MINIOS_SHELL_CPU_COMMANDS_H

#include "common/status.h"
#include "shell/shell.h"

MiniosStatus cmd_execute(Shell *shell, int argc, char *const argv[]);
MiniosStatus cmd_cpu(Shell *shell, int argc, char *const argv[]);
MiniosStatus cmd_registers(Shell *shell, int argc, char *const argv[]);
MiniosStatus cmd_logs(Shell *shell, int argc, char *const argv[]);

#endif
