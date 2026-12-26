#include "shell/arguments.h"

#include <limits.h>

#include "common/utils.h"

MiniosStatus argument_parse_number(Shell *shell, const char *label, const char *text,
                                   int min, int max, int *out)
{
    MiniosStatus status = util_parse_int(text, min, max, out);
    if (status != MINIOS_OK)
        fprintf(shell->out, "Error: %s must be a whole number from %d to %d.\n",
                label, min, max);
    return status;
}

MiniosStatus argument_find_process(Shell *shell, const char *text, PCB **out)
{
    int pid = 0;
    MiniosStatus status = util_parse_int(text, 1, INT_MAX, &pid);
    if (status != MINIOS_OK) {
        fprintf(shell->out, "Error: '%s' is not a valid PID.\n", text);
        return status;
    }
    *out = process_find(&shell->kernel->processes, pid);
    if (*out == NULL) {
        fprintf(shell->out, "Error: no process with PID %d.\n", pid);
        return MINIOS_ERR_UNKNOWN;
    }
    return MINIOS_OK;
}
