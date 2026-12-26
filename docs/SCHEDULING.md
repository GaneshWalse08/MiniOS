# CPU scheduling in MiniOS

`schedule` answers one question: *if these processes were scheduled by this
algorithm, who would run when?* It works on copies of the scheduling exercises
(processes created with `run <name> <burst>`) and uses the burst each one
declared. It executes no instructions, and the exercises themselves stay READY
with nothing consumed.

Programs loaded from `.asm` files are left out, because their burst is unknown
until they have run. `execute` runs those, always under Round Robin; see
[CPU_SIMULATOR.md](CPU_SIMULATOR.md).

## How the engine works

All algorithms share one engine, `src/scheduler/scheduler.c`. It jumps from one
event to the next (an arrival, a completion or a timer expiry) instead of
counting every tick, and it never uses real time.

```mermaid
flowchart TD
    A[Admit every process that has arrived] --> B{Ready queue empty?}
    B -- no --> C[Policy picks a process]
    C --> D[Run it until it finishes, its quantum ends,<br/>or an arrival may preempt it]
    D --> E[Record the slice and advance the clock]
    E --> F[Admit new arrivals, then requeue<br/>the process if it is unfinished]
    F --> B
    B -- yes --> G{More arrivals to come?}
    G -- yes --> H[Record idle time up to the next arrival]
    H --> A
    G -- no --> I[Calculate metrics]
```

An algorithm is a `SchedPolicy`, a small constant struct:

| Policy | File | Picks | A turn ends |
|---|---|---|---|
| `fcfs` | `fcfs.c` | front of the queue | at completion |
| `sjf` | `sjf.c` | smallest declared burst | at completion |
| `rr` | `round_robin.c` | front of the queue | at completion or when the quantum expires |
| `priority` | `priority.c` | smallest priority number | at completion |
| `priority-p` | `priority.c` | smallest priority number | at completion or any arrival, then it picks again |

Each copy moves through the same enforced states as a real process
(NEW → READY → RUNNING → READY or TERMINATED), using `pcb_set_state()`.

## Rules

- **Priority:** 1 is the highest, 10 the lowest.
- **Ties:** the earlier arrival wins, then the lower PID. An arriving process
  therefore preempts only if its priority is strictly higher.
- **Round Robin at a boundary:** a process that arrives exactly when a turn ends
  enters the queue *before* the interrupted process. Some textbooks do the
  opposite and get different charts.
- **Quantum expiry with nobody waiting:** the same process continues. This is
  one slice in the chart and not a context switch.
- **SJF is non-preemptive**, and relies on the declared burst being right. A
  real system can only estimate it.

## Metrics

| Metric | Definition |
|---|---|
| Turnaround | completion - arrival |
| Waiting | turnaround - burst |
| Response | first time on the CPU - arrival |
| CPU utilization | busy ticks / total ticks × 100 |
| Throughput | processes / total ticks |
| Context switches | times the CPU went to a different process than the one that ran last |

Assumptions:

- Time starts at tick 0, so idle time before the first arrival counts towards
  the total. The total ends at the last completion.
- Context switches are counted but take no time. On real hardware they cost
  time, which would penalise Round Robin with a small quantum.
- The first dispatch is not a switch. Idle time between two different processes
  makes one switch, not two.
- Processes never wait for I/O in these simulations.

## Worked example

This is the workload in `examples/scheduling_session.txt`:

| Process | Arrival | Burst | Priority |
|---|---|---|---|
| P1 | 0 | 5 | 2 |
| P2 | 1 | 3 | 1 |
| P3 | 2 | 8 | 3 |
| P4 | 3 | 6 | 2 |

**FCFS** runs P1 0-5, P2 5-8, P3 8-16, P4 16-22.
Waiting times are 0, 4, 6 and 13, so the average is 23 / 4 = 5.75.

**SJF** starts P1, the only arrival at tick 0. At tick 5 it picks P2 (3), then
P4 (6), then P3 (8). Waiting is 0, 4, 12 and 5: average 21 / 4 = 5.25.

**Round Robin, quantum 2:**

| Turn | Runs | Queue afterwards |
|---|---|---|
| 0-2 | P1 | P2 P3 P1 |
| 2-4 | P2 | P3 P1 P4 P2 |
| 4-6 | P3 | P1 P4 P2 P3 |
| 6-8 | P1 | P4 P2 P3 P1 |
| 8-10 | P4 | P2 P3 P1 P4 |
| 10-11 | P2, done | P3 P1 P4 |
| 11-13 | P3 | P1 P4 P3 |
| 13-14 | P1, done | P4 P3 |
| 14-16 | P4 | P3 P4 |
| 16-18 | P3 | P4 P3 |
| 18-20 | P4, done | P3 |
| 20-22 | P3, done | |

Waiting is 9, 7, 12 and 11: average 39 / 4 = 9.75. Average response is only
2.00, against 5.75 for FCFS. That is the trade Round Robin makes: every process
starts soon, but most finish later.

**Preemptive priority** starts P1. P2 arrives at tick 1 with a higher priority
and takes the CPU until tick 4. P1 and P4 then have equal priority; P1 arrived
first, so it finishes (4-8), followed by P4 (8-14) and P3 (14-22). Average
waiting is 20 / 4 = 5.00.

## Limits

- The chart shows the first 256 slices and says so when there are more. The
  metrics always cover the whole run.
- Starvation is possible with SJF and priority scheduling. There is no aging.
- Round Robin with very large bursts and a tiny quantum is slow, because every
  turn is simulated. The worst case allowed (64 processes, 1000000 ticks each,
  quantum 1) is 64 million turns and takes several seconds.
