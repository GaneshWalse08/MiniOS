#include "shell/arguments.h"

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
