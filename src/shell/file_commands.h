/* Handlers for the file commands; see commands.h. */
#ifndef MINIOS_SHELL_FILE_COMMANDS_H
#define MINIOS_SHELL_FILE_COMMANDS_H

#include "common/status.h"
#include "shell/shell.h"

MiniosStatus cmd_files(Shell *shell, int argc, char *const argv[]);
MiniosStatus cmd_file(Shell *shell, int argc, char *const argv[]);
MiniosStatus cmd_create(Shell *shell, int argc, char *const argv[]);
MiniosStatus cmd_read(Shell *shell, int argc, char *const argv[]);
MiniosStatus cmd_write(Shell *shell, int argc, char *const argv[]);
MiniosStatus cmd_append(Shell *shell, int argc, char *const argv[]);
MiniosStatus cmd_delete(Shell *shell, int argc, char *const argv[]);

#endif
