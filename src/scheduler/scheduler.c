#include "scheduler/scheduler.h"

#include <string.h>

/* Working state of one simulation. Jobs are referred to by their index in
 * result->jobs. */
typedef struct Engine {
    SchedResult *result;
    uint64_t now;
    size_t arrivals[SCHED_MAX_JOBS]; /* all jobs, sorted by arrival */
    size_t next_arrival;             /* first entry not yet admitted */
    size_t ready[SCHED_MAX_JOBS];    /* ready queue, front at index 0 */
    size_t ready_count;
    int slice_pid;   /* owner of the current slice; may be SCHED_IDLE_PID */
    int process_pid; /* last process to run; SCHED_IDLE_PID before the first */
} Engine;

bool sched_arrived_before(const PCB *a, const PCB *b)
{
    if (a->arrival_time != b->arrival_time)
        return a->arrival_time < b->arrival_time;
    return a->pid < b->pid;
}

/* Insertion sort: simple, and there are at most SCHED_MAX_JOBS entries. */
static void sort_arrivals(Engine *engine)
{
    const SchedJob *jobs = engine->result->jobs;
    for (size_t i = 0; i < engine->result->job_count; i++) {
        size_t pos = i;
        while (pos > 0 && sched_arrived_before(&jobs[i].pcb,
                                               &jobs[engine->arrivals[pos - 1]].pcb)) {
            engine->arrivals[pos] = engine->arrivals[pos - 1];
            pos--;
        }
        engine->arrivals[pos] = i;
    }
}

static bool arrivals_pending(const Engine *engine)
{
    return engine->next_arrival < engine->result->job_count;
}

/* Arrival tick of the next job; call only while arrivals are pending. */
static uint64_t next_arrival_time(const Engine *engine)
{
    size_t job = engine->arrivals[engine->next_arrival];
    return engine->result->jobs[job].pcb.arrival_time;
}

/* Move a job to READY and put it at the back of the queue. */
static MiniosStatus make_ready(Engine *engine, size_t job)
{
    MiniosStatus status = pcb_set_state(&engine->result->jobs[job].pcb, PROCESS_READY);
    if (status == MINIOS_OK)
        engine->ready[engine->ready_count++] = job;
    return status;
}

/* Admit every job that has arrived by the current tick. */
static MiniosStatus admit_arrivals(Engine *engine)
{
    MiniosStatus status = MINIOS_OK;
    while (status == MINIOS_OK && arrivals_pending(engine) &&
           next_arrival_time(engine) <= engine->now)
        status = make_ready(engine, engine->arrivals[engine->next_arrival++]);
    return status;
}

/* Remove and return the ready job that the policy wants to run next. */
static size_t take_next_ready(Engine *engine)
{
    const SchedPolicy *policy = engine->result->policy;
    const SchedJob *jobs = engine->result->jobs;
    size_t best = 0;

    if (policy->before != NULL) {
        for (size_t i = 1; i < engine->ready_count; i++) {
            if (policy->before(&jobs[engine->ready[i]].pcb,
                               &jobs[engine->ready[best]].pcb))
                best = i;
        }
    }

    size_t job = engine->ready[best];
    engine->ready_count--;
    memmove(&engine->ready[best], &engine->ready[best + 1],
            (engine->ready_count - best) * sizeof engine->ready[0]);
    return job;
}

/*
 * Advance the clock to `end`, recording who used the CPU. A process that
 * simply continues extends its slice, because no switch took place.
 */
static void advance(Engine *engine, int pid, uint64_t end)
{
    SchedResult *result = engine->result;

    if (result->slice_total == 0 || pid != engine->slice_pid) {
        if (result->slice_count < SCHED_MAX_SLICES)
            result->slices[result->slice_count++] =
                (SchedSlice){ pid, engine->now, end };
        result->slice_total++;
        engine->slice_pid = pid;
    } else if (result->slice_total == result->slice_count) {
        result->slices[result->slice_count - 1].end = end;
    }
    engine->now = end;
}

/* Tick at which the turn of a job starting now must end. */
static uint64_t turn_end(const Engine *engine, const PCB *pcb)
{
    const SchedResult *result = engine->result;
    uint64_t length = (uint64_t)pcb->remaining_time;

    if (result->policy->uses_quantum && (uint64_t)result->quantum < length)
        length = (uint64_t)result->quantum;
    if (result->policy->preempt_on_arrival && arrivals_pending(engine)) {
        /* Later than now, since everything up to now has been admitted. */
        uint64_t until_arrival = next_arrival_time(engine) - engine->now;
        if (until_arrival < length)
            length = until_arrival;
    }
    return engine->now + length;
}

static void record_completion(SchedJob *job, uint64_t now)
{
    job->completion = now;
    job->turnaround = job->completion - job->pcb.arrival_time;
    job->waiting = job->turnaround - (uint64_t)job->pcb.burst_time;
    job->response = job->first_run - job->pcb.arrival_time;
}

/* Give the CPU to a job until it finishes or its turn ends. */
static MiniosStatus run_turn(Engine *engine, size_t index)
{
    SchedResult *result = engine->result;
    SchedJob *job = &result->jobs[index];

    MiniosStatus status = pcb_set_state(&job->pcb, PROCESS_RUNNING);
    if (status != MINIOS_OK)
        return status;
    if (!job->started) {
        job->started = true;
        job->first_run = engine->now;
    }
    if (engine->process_pid != SCHED_IDLE_PID && engine->process_pid != job->pcb.pid)
        result->context_switches++;
    engine->process_pid = job->pcb.pid;

    uint64_t end = turn_end(engine, &job->pcb);
    uint64_t length = end - engine->now;
    job->pcb.remaining_time -= (int)length; /* length <= remaining_time */
    result->busy_time += length;
    advance(engine, job->pcb.pid, end);

    /* Processes that arrived during the turn, or exactly at its end, enter
     * the queue ahead of the process that was interrupted. */
    status = admit_arrivals(engine);
    if (status != MINIOS_OK)
        return status;
    if (job->pcb.remaining_time > 0)
        return make_ready(engine, index);

    record_completion(job, engine->now);
    return process_terminate(&job->pcb, EXIT_REASON_COMPLETED, engine->now);
}

static MiniosStatus simulate(Engine *engine)
{
    MiniosStatus status = admit_arrivals(engine);
    while (status == MINIOS_OK) {
        if (engine->ready_count > 0) {
            status = run_turn(engine, take_next_ready(engine));
        } else if (arrivals_pending(engine)) {
            advance(engine, SCHED_IDLE_PID, next_arrival_time(engine));
            status = admit_arrivals(engine);
        } else {
            break;
        }
    }
    return status;
}

/* Every job has completed, so total_time is at least one tick. */
static void summarize(SchedResult *result, uint64_t total_time)
{
    double turnaround = 0.0;
    double waiting = 0.0;
    double response = 0.0;
    for (size_t i = 0; i < result->job_count; i++) {
        turnaround += (double)result->jobs[i].turnaround;
        waiting += (double)result->jobs[i].waiting;
        response += (double)result->jobs[i].response;
    }

    double jobs = (double)result->job_count;
    result->total_time = total_time;
    result->average_turnaround = turnaround / jobs;
    result->average_waiting = waiting / jobs;
    result->average_response = response / jobs;
    result->cpu_utilization = 100.0 * (double)result->busy_time / (double)total_time;
    result->throughput = jobs / (double)total_time;
}

MiniosStatus scheduler_run(const SchedPolicy *policy, int quantum,
                           const PCB *const processes[], size_t count,
                           SchedResult *out)
{
    if (count == 0)
        return MINIOS_ERR_INVALID;
    if (count > SCHED_MAX_JOBS)
        return MINIOS_ERR_LIMIT;
    if (policy->uses_quantum && quantum < 1)
        return MINIOS_ERR_RANGE;

    memset(out, 0, sizeof *out);
    out->policy = policy;
    out->quantum = policy->uses_quantum ? quantum : 0;
    out->job_count = count;
    for (size_t i = 0; i < count; i++) {
        PCB *copy = &out->jobs[i].pcb;
        *copy = *processes[i];
        if (copy->burst_time < 1)
            return MINIOS_ERR_RANGE;
        /* The copy begins its own life: NEW until its arrival tick. */
        copy->state = PROCESS_NEW;
        copy->remaining_time = copy->burst_time;
        /* The original keeps ownership of anything it points to. */
        copy->program = NULL;
        copy->space = NULL;
    }

    Engine engine = { .result = out,
                      .slice_pid = SCHED_IDLE_PID,
                      .process_pid = SCHED_IDLE_PID };
    sort_arrivals(&engine);
    MiniosStatus status = simulate(&engine);
    if (status == MINIOS_OK)
        summarize(out, engine.now);
    return status;
}

const SchedPolicy *scheduler_policy_at(size_t index)
{
    static const SchedPolicy *const policies[] = {
        &sched_fcfs, &sched_sjf, &sched_round_robin,
        &sched_priority, &sched_priority_preemptive,
    };
    return index < sizeof policies / sizeof policies[0] ? policies[index] : NULL;
}

const SchedPolicy *scheduler_find_policy(const char *key)
{
    const SchedPolicy *policy;
    for (size_t i = 0; (policy = scheduler_policy_at(i)) != NULL; i++) {
        if (strcmp(policy->key, key) == 0)
            return policy;
    }
    return NULL;
}
