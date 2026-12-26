#include "process/process.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

void process_table_init(ProcessTable *table)
{
    table->count = 0;
    table->next_pid = PROCESS_FIRST_PID;
}

static void release_resources(PCB *pcb)
{
    free(pcb->program);
    free(pcb->data);
    pcb->program = NULL;
    pcb->data = NULL;
}

static void free_pcb(PCB *pcb)
{
    release_resources(pcb);
    free(pcb);
}

void process_table_destroy(ProcessTable *table)
{
    for (size_t i = 0; i < table->count; i++)
        free_pcb(table->entries[i]);
    table->count = 0;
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
    free_pcb(table->entries[index]);
    table->count--;
    /* Close the gap, keeping the entries in PID order. */
    memmove(&table->entries[index], &table->entries[index + 1],
            (table->count - index) * sizeof table->entries[0]);
}

/* Add a zeroed PCB with the fields common to both kinds of process. */
static MiniosStatus add_process(ProcessTable *table, const char *name, int priority,
                                uint64_t arrival_time, PCB **out)
{
    if (!pcb_name_is_valid(name))
        return MINIOS_ERR_INVALID;
    if (priority < PCB_MIN_PRIORITY || priority > PCB_MAX_PRIORITY)
        return MINIOS_ERR_RANGE;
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
    strcpy(pcb->name, name); /* length checked by pcb_name_is_valid() */
    pcb->state = PROCESS_NEW;
    pcb->priority = priority;
    pcb->arrival_time = arrival_time;
    pcb->exit_reason = EXIT_REASON_NONE;

    table->entries[table->count++] = pcb;
    *out = pcb;
    return MINIOS_OK;
}

MiniosStatus process_create(ProcessTable *table, const ProcessSpec *spec, PCB **out)
{
    if (!pcb_name_is_valid(spec->name))
        return MINIOS_ERR_INVALID;
    if (spec->burst_time < PCB_MIN_BURST || spec->burst_time > PCB_MAX_BURST ||
        spec->arrival_time > PCB_MAX_ARRIVAL)
        return MINIOS_ERR_RANGE;

    PCB *pcb = NULL;
    MiniosStatus status =
        add_process(table, spec->name, spec->priority, spec->arrival_time, &pcb);
    if (status != MINIOS_OK)
        return status;
    pcb->burst_time = spec->burst_time;
    pcb->remaining_time = spec->burst_time;
    *out = pcb;
    return MINIOS_OK;
}

MiniosStatus process_create_program(ProcessTable *table, const char *name, int priority,
                                    Program *program, uint64_t now, PCB **out)
{
    int32_t *data = calloc(CPU_DATA_WORDS, sizeof *data);
    if (data == NULL)
        return MINIOS_ERR_NO_MEMORY;

    PCB *pcb = NULL;
    MiniosStatus status = add_process(table, name, priority, now, &pcb);
    if (status != MINIOS_OK) {
        free(data);
        return status;
    }
    pcb->has_program = true;
    pcb->program = program;
    pcb->data = data;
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
    release_resources(pcb);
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
