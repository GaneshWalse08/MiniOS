/* Text rendering of a schedule as a Gantt chart. */
#ifndef MINIOS_SHELL_GANTT_H
#define MINIOS_SHELL_GANTT_H

#include <stdio.h>

#include "scheduler/scheduler.h"

/*
 * Print the slices of a result, wrapping at the usual terminal width. Each
 * number marks the tick at the bar below it. Widths are not to scale.
 */
void gantt_print(FILE *out, const SchedResult *result);

#endif
