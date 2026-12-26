/* Argument parsing shared by the command handler files. */
#ifndef MINIOS_SHELL_ARGUMENTS_H
#define MINIOS_SHELL_ARGUMENTS_H

#include "common/status.h"
#include "shell/shell.h"

/*
 * Parse a whole number within [min, max]. On failure, print an error that
 * calls the argument `label`.
 */
MiniosStatus argument_parse_number(Shell *shell, const char *label, const char *text,
                                   int min, int max, int *out);

#endif
