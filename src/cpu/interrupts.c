#include "cpu/interrupts.h"

#include <assert.h>

void interrupt_queue_init(InterruptQueue *queue)
{
    queue->count = 0;
    queue->next = 0;
}

void interrupt_raise(InterruptQueue *queue, Interrupt interrupt)
{
    assert(queue->count < INTERRUPT_QUEUE_SIZE);
    queue->entries[queue->count++] = interrupt;
}

bool interrupt_take(InterruptQueue *queue, Interrupt *out)
{
    if (queue->next == queue->count) {
        interrupt_queue_init(queue); /* empty: reuse the space */
        return false;
    }
    *out = queue->entries[queue->next++];
    return true;
}

const char *interrupt_name(InterruptType type)
{
    switch (type) {
    case INTERRUPT_TIMER:       return "timer";
    case INTERRUPT_TERMINATION: return "termination";
    case INTERRUPT_IO:          return "I/O";
    case INTERRUPT_SOFTWARE:    return "software";
    case INTERRUPT_PAGE_FAULT:  return "page fault";
    case INTERRUPT_TYPE_COUNT:  break;
    }
    return "unknown";
}
