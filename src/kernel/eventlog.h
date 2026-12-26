/* Ring buffer of recent kernel events, shown by the `logs` command. */
#ifndef MINIOS_KERNEL_EVENTLOG_H
#define MINIOS_KERNEL_EVENTLOG_H

#include <stddef.h>
#include <stdint.h>

#define EVENTLOG_SIZE      200
#define EVENTLOG_TEXT_SIZE 96 /* longer messages are cut */

typedef struct Event {
    uint64_t tick;
    char text[EVENTLOG_TEXT_SIZE];
} Event;

typedef struct EventLog {
    Event events[EVENTLOG_SIZE];
    size_t total; /* events ever added; the next goes to total % size */
} EventLog;

void eventlog_init(EventLog *log);

/* Add an event, with printf-style formatting. */
__attribute__((format(printf, 3, 4)))
void eventlog_add(EventLog *log, uint64_t tick, const char *format, ...);

/* Number of events currently kept. */
size_t eventlog_count(const EventLog *log);

/* Event by age, 0 being the oldest kept; NULL if out of range. */
const Event *eventlog_get(const EventLog *log, size_t index);

#endif
