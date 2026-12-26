#include "shell/shell.h"

#include <stdlib.h>
#include <string.h>

#include "common/utils.h"
#include "shell/commands.h"
#include "shell/parser.h"

typedef enum ReadResult {
    READ_LINE,
    READ_TOO_LONG,
    READ_NUL_BYTE,
    READ_END,
    READ_ERROR
} ReadResult;

Shell *shell_create(Kernel *kernel, const FileSystem *files, FILE *in, FILE *out)
{
    /* On the heap because the history makes this struct about 50 KB. */
    Shell *shell = calloc(1, sizeof *shell);
    if (shell == NULL)
        return NULL;
    shell->kernel = kernel;
    shell->files = files;
    shell->in = in;
    shell->out = out;
    shell->running = true;
    return shell;
}

void shell_destroy(Shell *shell)
{
    free(shell);
}

/* `line` must already have been checked to fit in MINIOS_MAX_LINE. */
static void history_add(ShellHistory *history, const char *line)
{
    strcpy(history->lines[history->total % MINIOS_HISTORY_SIZE], line);
    history->total++;
}

size_t shell_history_count(const Shell *shell)
{
    size_t total = shell->history.total;
    return total < MINIOS_HISTORY_SIZE ? total : MINIOS_HISTORY_SIZE;
}

const char *shell_history_get(const Shell *shell, size_t index)
{
    size_t count = shell_history_count(shell);
    if (index >= count)
        return NULL;
    size_t oldest = shell->history.total - count;
    return shell->history.lines[(oldest + index) % MINIOS_HISTORY_SIZE];
}

/*
 * Read one line into buffer, which holds MINIOS_MAX_LINE + 1 bytes.
 * A line that is too long is consumed up to its newline and rejected whole:
 * running its first part, or treating its tail as a new command, could do
 * something the user never typed. fgets() is not used because it cannot
 * report an embedded NUL byte.
 */
static ReadResult read_line(FILE *in, char *buffer)
{
    size_t length = 0;
    ReadResult result = READ_LINE;
    bool any = false;
    int c;

    while ((c = getc(in)) != EOF && c != '\n') {
        any = true;
        if (c == '\0' && result == READ_LINE)
            result = READ_NUL_BYTE;
        if (length < MINIOS_MAX_LINE)
            buffer[length++] = (char)c;
        else
            result = READ_TOO_LONG;
    }
    if (c == EOF && ferror(in))
        return READ_ERROR;
    if (c == EOF && !any)
        return READ_END;

    /* Accept Windows line endings in piped scripts. */
    if (length > 0 && buffer[length - 1] == '\r')
        length--;
    buffer[length] = '\0';
    return result;
}

MiniosStatus shell_ask_line(Shell *shell, const char *question,
                            char answer[MINIOS_MAX_LINE + 1])
{
    fputs(question, shell->out);
    if (fflush(shell->out) != 0)
        return MINIOS_ERR_IO;

    ReadResult result = read_line(shell->in, answer);
    if (result == READ_LINE && util_has_control_character(answer))
        result = READ_NUL_BYTE; /* refused for the same reason */
    switch (result) {
    case READ_LINE:
        return MINIOS_OK;
    case READ_TOO_LONG:
        fprintf(shell->out, "Error: the text is too long (limit: %d characters).\n",
                MINIOS_MAX_LINE);
        return MINIOS_ERR_INVALID;
    case READ_NUL_BYTE:
        fputs("Error: the text contains a control character.\n", shell->out);
        return MINIOS_ERR_INVALID;
    case READ_END:
        fputs("\nError: no text was entered.\n", shell->out);
        return MINIOS_ERR_INVALID;
    case READ_ERROR:
        break;
    }
    return MINIOS_ERR_IO;
}

static MiniosStatus dispatch(Shell *shell, const ParsedLine *parsed)
{
    const char *name = parsed->argv[0];
    int arg_count = parsed->argc - 1; /* the command name is not an argument */

    const CommandSpec *command = commands_find(name);
    if (command == NULL) {
        fprintf(shell->out, "Error: unknown command '%s'. Type 'help' for a list.\n",
                name);
        return MINIOS_ERR_UNKNOWN;
    }
    if (arg_count < command->min_args || arg_count > command->max_args) {
        fprintf(shell->out, "Error: %s arguments for '%s'.\nUsage: %s\n%s",
                arg_count < command->min_args ? "missing" : "too many",
                name, command->usage,
                command->details != NULL ? command->details : "");
        return MINIOS_ERR_INVALID;
    }

    MiniosStatus status = command->handler(shell, parsed->argc, parsed->argv);
    if (status == MINIOS_OK)
        shell->commands_run++;
    return status;
}

MiniosStatus shell_execute_line(Shell *shell, const char *line)
{
    ParsedLine parsed;
    ParseResult result = parser_parse(line, &parsed);

    if (result == PARSE_EMPTY)
        return MINIOS_OK;
    /* Remember mistyped lines too, but not ones that do not fit or that could
     * send escape codes to the terminal when displayed again. */
    if (result != PARSE_TOO_LONG && result != PARSE_CONTROL_CHAR)
        history_add(&shell->history, line);
    if (result != PARSE_OK) {
        fprintf(shell->out, "Error: %s.\n", parser_result_text(result));
        return MINIOS_ERR_INVALID;
    }
    return dispatch(shell, &parsed);
}

static void print_banner(const Shell *shell)
{
    const PhysicalMemory *memory = &shell->kernel->mmu.memory;

    fputs("=========================================\n"
          "              " MINIOS_NAME " v" MINIOS_VERSION "\n"
          "       " MINIOS_DESCRIPTION "\n"
          "=========================================\n\n"
          "CPU:       Simulated Single-Core Processor\n", shell->out);
    fprintf(shell->out, "Memory:    %d Bytes\nPage Size: %d Bytes\n",
            memory->frame_count * memory->page_size, memory->page_size);
    fputs("Scheduler: Round Robin\n\nType 'help' to get started.\n\n", shell->out);
}

MiniosStatus shell_run(Shell *shell)
{
    char line[MINIOS_MAX_LINE + 1];

    print_banner(shell);
    while (shell->running) {
        fputs(MINIOS_NAME "> ", shell->out);
        /* The prompt has no newline, so it must be flushed to be visible. */
        if (fflush(shell->out) != 0 || ferror(shell->out))
            return MINIOS_ERR_IO;

        switch (read_line(shell->in, line)) {
        case READ_LINE:
            /* The outcome was already shown; a failure is not fatal here. */
            (void)shell_execute_line(shell, line);
            break;
        case READ_TOO_LONG:
            fprintf(shell->out, "Error: %s (limit: %d characters).\n",
                    parser_result_text(PARSE_TOO_LONG), MINIOS_MAX_LINE);
            break;
        case READ_NUL_BYTE:
            fprintf(shell->out, "Error: %s.\n",
                    parser_result_text(PARSE_CONTROL_CHAR));
            break;
        case READ_END:
            fputc('\n', shell->out); /* leave the prompt line */
            shell->running = false;
            break;
        case READ_ERROR:
            return MINIOS_ERR_IO;
        }
    }

    fputs("MiniOS has shut down.\n", shell->out);
    return fflush(shell->out) == 0 ? MINIOS_OK : MINIOS_ERR_IO;
}
