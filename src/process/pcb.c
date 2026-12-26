#include "process/pcb.h"

#include <stddef.h>

static bool transition_allowed(ProcessState from, ProcessState to)
{
    switch (from) {
    case PROCESS_NEW:        /* admitted, or killed before admission */
        return to == PROCESS_READY || to == PROCESS_TERMINATED;
    case PROCESS_READY:      /* dispatched, or killed */
        return to == PROCESS_RUNNING || to == PROCESS_TERMINATED;
    case PROCESS_RUNNING:    /* preempted, blocked, or finished/killed */
        return to == PROCESS_READY || to == PROCESS_WAITING ||
               to == PROCESS_TERMINATED;
    case PROCESS_WAITING:    /* I/O finished, or killed */
        return to == PROCESS_READY || to == PROCESS_TERMINATED;
    case PROCESS_TERMINATED: /* final */
        return false;
    }
    return false;
}

MiniosStatus pcb_set_state(PCB *pcb, ProcessState next)
{
    if (!transition_allowed(pcb->state, next))
        return MINIOS_ERR_STATE;
    pcb->state = next;
    return MINIOS_OK;
}

/* Not isalnum(), whose answer depends on the host's locale. */
static bool name_char_is_valid(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.';
}

bool pcb_name_is_valid(const char *name)
{
    size_t length = 0;
    for (; name[length] != '\0'; length++) {
        if (length == PCB_MAX_NAME || !name_char_is_valid(name[length]))
            return false;
    }
    return length > 0;
}

const char *pcb_state_name(ProcessState state)
{
    switch (state) {
    case PROCESS_NEW:        return "NEW";
    case PROCESS_READY:      return "READY";
    case PROCESS_RUNNING:    return "RUNNING";
    case PROCESS_WAITING:    return "WAITING";
    case PROCESS_TERMINATED: return "TERMINATED";
    }
    return "UNKNOWN";
}

const char *pcb_exit_reason_name(ExitReason reason)
{
    switch (reason) {
    case EXIT_REASON_NONE:      return "none";
    case EXIT_REASON_COMPLETED: return "completed";
    case EXIT_REASON_FAULT:     return "fault";
    case EXIT_REASON_KILLED:    return "killed";
    }
    return "unknown";
}
