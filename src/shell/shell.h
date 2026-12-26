/*
 * Interactive shell: reads lines, parses them and dispatches commands.
 *
 * Streams are supplied by the caller, so tests can drive a complete session
 * through files. Errors go to the same stream as normal output, which keeps
 * a saved transcript in the order things happened.
 */
#ifndef MINIOS_SHELL_SHELL_H
#define MINIOS_SHELL_SHELL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "common/constants.h"
#include "common/status.h"
#include "filesystem/filesystem.h"
#include "kernel/kernel.h"

/* Ring buffer of recent command lines. */
typedef struct ShellHistory {
    char lines[MINIOS_HISTORY_SIZE][MINIOS_MAX_LINE + 1];
    size_t total; /* lines ever added; the next goes to total % size */
} ShellHistory;

typedef struct Shell {
    Kernel *kernel; /* borrowed: the caller keeps ownership */
    const FileSystem *files; /* borrowed */
    FILE *in;       /* borrowed */
    FILE *out;      /* borrowed */
    bool running;   /* cleared by the exit command */
    uint64_t commands_run; /* commands that completed successfully */
    ShellHistory history;
} Shell;

/* Allocate a shell. Returns NULL if out of memory. */
Shell *shell_create(Kernel *kernel, const FileSystem *files, FILE *in, FILE *out);

/* Free a shell; NULL is allowed. Does not close streams or touch the kernel. */
void shell_destroy(Shell *shell);

/*
 * Print the banner, then read and execute commands until `exit` or end of
 * input. A failing command does not end the session. Returns MINIOS_ERR_IO if
 * a stream fails, otherwise MINIOS_OK.
 */
MiniosStatus shell_run(Shell *shell);

/* Parse and execute one line. Problems are reported on shell->out. */
MiniosStatus shell_execute_line(Shell *shell, const char *line);

/*
 * Print a question and read one line of text as the answer. On failure, print
 * the reason and return INVALID (too long, control characters, or no input) or
 * IO.
 */
MiniosStatus shell_ask_line(Shell *shell, const char *question,
                            char answer[MINIOS_MAX_LINE + 1]);

/* Number of lines currently remembered (at most MINIOS_HISTORY_SIZE). */
size_t shell_history_count(const Shell *shell);

/* Remembered line by age, 0 being the oldest; NULL if out of range. */
const char *shell_history_get(const Shell *shell, size_t index);

#endif
