/* The only module containing host-specific (POSIX or Windows) code. */
#ifndef MINIOS_COMMON_PLATFORM_H
#define MINIOS_COMMON_PLATFORM_H

#include <stdbool.h>
#include <stdio.h>

/*
 * Clear the screen if `out` is an interactive terminal.
 * Returns false, writing nothing, when it is a file or pipe, or when the
 * console does not support ANSI escape sequences.
 */
bool platform_clear_screen(FILE *out);

#endif
