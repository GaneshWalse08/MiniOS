#include "process/process.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

void process_table_init(ProcessTable *table)
{
    table->count = 0;
    table->next_pid = PROCESS_FIRST_PID;
}

void process_table_destroy(ProcessTable *table)
{
    for (size_t i = 0; i < table->count; i++)
        free(table->entries[i]);
    table->count = 0;
}

static MiniosStatus validate_spec(const ProcessSpec *spec)
{
    if (!pcb_name_is_valid(spec->name))
        return MINIOS_ERR_INVALID;
    if (spec->burst_time < PCB_MIN_BURST || spec->burst_time > PCB_MAX_BURST ||
        spec->priority < PCB_MIN_PRIORITY || spec->priority > PCB_MAX_PRIORITY ||
        spec->arrival_time > PCB_MAX_ARRIVAL)
        return MINIOS_ERR_RANGE;
    return MINIOS_OK;
}

/* Index of the terminated record with the lowest PID, or count if none. */
static size_t find_discardable(const ProcessTable *table)
{
    size_t i = 0;
    while (i < table->count && table->entries[i]->state != PROCESS_TERMINATED)
        i++;
    return i;
}

static void remove_entry(ProcessTable *table, size_t index)
{
    free(table->entries[index]);
    table->count--;
    /* Close the gap, keeping the entries in PID order. */
    memmove(&table->entries[index], &table->entries[index + 1],
            (table->count - index) * sizeof table->entries[0]);
}

MiniosStatus process_create(ProcessTable *table, const ProcessSpec *spec,
                            PCB **out)
{
    MiniosStatus status = validate_spec(spec);
    if (status != MINIOS_OK)
        return status;
    if (table->next_pid == INT_MAX) /* incrementing it would overflow */
        return MINIOS_ERR_LIMIT;

    bool full = table->count == PROCESS_TABLE_SIZE;
    size_t discard = full ? find_discardable(table) : 0;
    if (full && discard == table->count)
        return MINIOS_ERR_LIMIT;

    /* Allocate before discarding, so that failure changes nothing. */
    PCB *pcb = calloc(1, sizeof *pcb);
    if (pcb == NULL)
        return MINIOS_ERR_NO_MEMORY;
    if (full)
        remove_entry(table, discard);

    pcb->pid = table->next_pid++;
    strcpy(pcb->name, spec->name); /* length checked by validate_spec() */
    pcb->state = PROCESS_NEW;
    pcb->priority = spec->priority;
    pcb->arrival_time = spec->arrival_time;
    pcb->burst_time = spec->burst_time;
    pcb->remaining_time = spec->burst_time;
    pcb->exit_reason = EXIT_REASON_NONE;

    table->entries[table->count++] = pcb;
    *out = pcb;
    return MINIOS_OK;
}

PCB *process_find(const ProcessTable *table, int pid)
{
    for (size_t i = 0; i < table->count; i++) {
        if (table->entries[i]->pid == pid)
            return table->entries[i];
    }
    return NULL;
}

MiniosStatus process_terminate(PCB *pcb, ExitReason reason, uint64_t now)
{
    MiniosStatus status = pcb_set_state(pcb, PROCESS_TERMINATED);
    if (status != MINIOS_OK)
        return status;
    pcb->exit_reason = reason;
    pcb->termination_time = now;
    return MINIOS_OK;
}

size_t process_active_count(const ProcessTable *table)
{
    size_t active = 0;
    for (size_t i = 0; i < table->count; i++) {
        if (table->entries[i]->state != PROCESS_TERMINATED)
            active++;
    }
    return active;
}
