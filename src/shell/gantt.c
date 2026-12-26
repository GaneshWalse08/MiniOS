#include "shell/gantt.h"

#include <inttypes.h>

#define GANTT_WIDTH 78

/* Large enough for "P" and any int. */
#define LABEL_SIZE 16

/* Number of decimal digits. Counted by hand because old MinGW versions reject
 * their own PRIu64 in snprintf() under strict ISO C warnings. */
static int tick_width(uint64_t tick)
{
    int digits = 1;
    while (tick >= 10) {
        tick /= 10;
        digits++;
    }
    return digits;
}

static void format_label(const SchedSlice *slice, char label[LABEL_SIZE])
{
    if (slice->pid == SCHED_IDLE_PID)
        snprintf(label, LABEL_SIZE, "idle");
    else
        snprintf(label, LABEL_SIZE, "P%d", slice->pid);
}

/* Columns between a slice's opening bar and the next: enough for " label "
 * and for the start tick plus a space, so that ticks never run together. */
static int cell_width(const SchedSlice *slice)
{
    char label[LABEL_SIZE];
    format_label(slice, label);
    int for_label = snprintf(NULL, 0, "| %s ", label);
    int for_tick = tick_width(slice->start) + 1;
    return for_label > for_tick ? for_label : for_tick;
}

/* Index just past the last slice that fits on a row starting at `first`. */
static size_t row_end(const SchedResult *result, size_t first)
{
    int width = 0;
    size_t i = first;
    while (i < result->slice_count) {
        const SchedSlice *slice = &result->slices[i];
        width += cell_width(slice);
        if (i > first && width + tick_width(slice->end) > GANTT_WIDTH)
            break;
        i++;
    }
    return i;
}

static void print_row(FILE *out, const SchedSlice *slices, size_t count)
{
    for (size_t i = 0; i < count; i++)
        fprintf(out, "%-*" PRIu64, cell_width(&slices[i]), slices[i].start);
    fprintf(out, "%" PRIu64 "\n", slices[count - 1].end);

    for (size_t i = 0; i < count; i++) {
        char label[LABEL_SIZE];
        format_label(&slices[i], label);
        fprintf(out, "| %-*s", cell_width(&slices[i]) - 2, label);
    }
    fputs("|\n", out);
}

void gantt_print(FILE *out, const SchedResult *result)
{
    size_t first = 0;
    while (first < result->slice_count) {
        size_t end = row_end(result, first);
        print_row(out, &result->slices[first], end - first);
        first = end;
    }
    if (result->slice_total > result->slice_count)
        fprintf(out, "(chart shows the first %zu of %" PRIu64 " slices)\n",
                result->slice_count, result->slice_total);
}
