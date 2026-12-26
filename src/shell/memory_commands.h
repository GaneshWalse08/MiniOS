/* Handlers for the memory commands; see commands.h. */
#ifndef MINIOS_SHELL_MEMORY_COMMANDS_H
#define MINIOS_SHELL_MEMORY_COMMANDS_H

#include "common/status.h"
#include "shell/shell.h"

MiniosStatus cmd_memory(Shell *shell, int argc, char *const argv[]);
MiniosStatus cmd_allocate(Shell *shell, int argc, char *const argv[]);
MiniosStatus cmd_deallocate(Shell *shell, int argc, char *const argv[]);
MiniosStatus cmd_page_table(Shell *shell, int argc, char *const argv[]);
MiniosStatus cmd_translate(Shell *shell, int argc, char *const argv[]);
MiniosStatus cmd_pagefault(Shell *shell, int argc, char *const argv[]);
MiniosStatus cmd_replacement(Shell *shell, int argc, char *const argv[]);

#endif
