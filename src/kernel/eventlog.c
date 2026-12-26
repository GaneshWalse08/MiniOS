#include "kernel/eventlog.h"

#include <stdarg.h>
#include <stdio.h>

void eventlog_init(EventLog *log)
{
    log->total = 0;
}

void eventlog_add(EventLog *log, uint64_t tick, const char *format, ...)
{
    Event *event = &log->events[log->total % EVENTLOG_SIZE];
    va_list args;
    va_start(args, format);
    vsnprintf(event->text, sizeof event->text, format, args);
    va_end(args);
    event->tick = tick;
    log->total++;
}

size_t eventlog_count(const EventLog *log)
{
    return log->total < EVENTLOG_SIZE ? log->total : EVENTLOG_SIZE;
}

const Event *eventlog_get(const EventLog *log, size_t index)
{
    size_t count = eventlog_count(log);
    if (index >= count)
        return NULL;
    return &log->events[(log->total - count + index) % EVENTLOG_SIZE];
}
