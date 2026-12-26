# MiniOS: Shell-Based Operating System Simulator

MiniOS is a terminal program, written in C11, that simulates how the parts of
an operating system work together.

It is an ordinary userspace program. It is **not** a bootable operating system
or a kernel: it does not control hardware or schedule real processes.
Everything it manages is simulated in software.

## Problem and objectives

Operating systems hide their internal work: choosing which process runs,
translating addresses, handling interrupts. MiniOS aims to make those
mechanisms visible and testable in a small, readable code base, controlled
through its own shell.

## Status

MiniOS is built in six phases. **Phases 1 to 3 are implemented so far.**

| Phase | Content | State |
|---|---|---|
| 1 | Foundation, custom shell, command parser | Done |
| 2 | Process management | Done |
| 3 | CPU scheduling | Done |
| 4 | CPU interpreter and interrupts | Planned |
| 5 | Memory management and paging | Planned |
| 6 | Virtual file system and final integration | Planned |

Commands for later phases are not listed by `help` until they work.

## Build and run

The main development environment is Linux, including Ubuntu on WSL2. Native
Windows builds with MinGW are also supported.

**Linux / WSL**

```sh
sudo apt install gcc make gdb valgrind   # gdb and valgrind are optional
make
make run
```

**Windows (MinGW, from PowerShell or cmd)**

```bat
mingw32-make
mingw32-make run
```

On Windows, use `mingw32-make` wherever this file says `make`.

| Target | Purpose |
|---|---|
| `make` | Build the simulator |
| `make run` | Start the shell |
| `make demo` | Run the commands in `examples/basic_session.txt` |
| `make demo DEMO=scheduling_session` | The same for another file in `examples/` |
| `make test` | Build and run all tests |
| `make sanitize` | Run the tests with AddressSanitizer and UBSan (Linux) |
| `make valgrind` | Run the tests under Valgrind (Linux) |
| `make clean` | Delete `build/` |

Add `MODE=release` for an optimised build. Output goes to
`build/<platform>-<mode>/`, so different builds never mix.

## Commands

| Command | Description |
|---|---|
| `help [command]` | List commands, or show the usage of one |
| `version` | Show version information |
| `status` | Show simulated time, process counts and successful commands |
| `run <name> <burst> [priority] [arrival]` | Create a process |
| `ps` | List all processes, including terminated ones |
| `process <pid>` | Show one process in detail |
| `kill <pid>` | Terminate a process |
| `schedule <algorithm> [quantum]` | Simulate scheduling all active processes |
| `schedule compare [quantum]` | Compare all algorithms on the same processes |
| `history [count]` | Show up to 50 recent command lines |
| `clear` | Clear the screen |
| `exit` | Shut down MiniOS (end of input, Ctrl+D on Linux, also works) |

Command names are case-sensitive.

### Input rules

- Spaces and tabs separate words. Single or double quotes keep them together:
  `"two words"`.
- Inside double quotes, `\"` is a quote and `\\` is a backslash.
- A line may have up to 1024 characters and 16 words. A line that is too long
  is rejected whole; it is never shortened and run.
- Lines containing control characters are rejected.

`run` arguments:

- `name`: 1 to 31 letters, digits, `_`, `-` or `.`. Names may repeat; PIDs do not.
- `burst`: the CPU time the process declares it needs, 1 to 1000000 ticks.
- `priority`: 1 to 10, where **1 is the highest**. The default is 5.
- `arrival`: the tick at which `schedule` first sees the process, 0 to 1000000.
  The default is 0.

`schedule` algorithms: `fcfs`, `sjf`, `rr`, `priority` (non-preemptive) and
`priority-p` (preemptive). Only `rr` and `compare` accept a quantum; the default
is 2 ticks.

### Example session

```
MiniOS> version
MiniOS v1.0
Operating System Simulator
Written in C
MiniOS> run Calculator 5 2
Process 101 (Calculator) created: READY.
It will stay in this state: MiniOS cannot execute processes yet.
Use 'schedule' to simulate how it would be scheduled.
MiniOS> run Editor 3
Process 102 (Editor) created: READY.
It will stay in this state: MiniOS cannot execute processes yet.
Use 'schedule' to simulate how it would be scheduled.
MiniOS> kill 102
Process 102 terminated.
MiniOS> ps
PID         NAME          STATE       PRIORITY  ARRIVAL    BURST  REMAINING
101         Calculator    READY              2        0        5          5
102         Editor        TERMINATED         5        0        3          3
MiniOS> launch
Error: unknown command 'launch'. Type 'help' for a list.
MiniOS> exit
MiniOS has shut down.
```

## Process management

Each process is described by a Process Control Block (`PCB` in
`src/process/pcb.h`): PID, name, state, priority, arrival time, declared burst,
remaining time, and how and when it ended. Fields for the saved CPU context
and memory will be added with the modules that maintain them.

```mermaid
stateDiagram-v2
    [*] --> NEW
    NEW --> READY: admitted
    READY --> RUNNING: dispatched
    RUNNING --> READY: preempted
    RUNNING --> WAITING: waits for I/O
    WAITING --> READY: I/O complete
    RUNNING --> TERMINATED: finished or killed
    NEW --> TERMINATED: killed
    READY --> TERMINATED: killed
    WAITING --> TERMINATED: killed
    TERMINATED --> [*]
```

`pcb_set_state()` enforces this diagram and refuses every other change. Real
processes cannot reach RUNNING or WAITING yet because nothing executes them; the
copies used by scheduling simulations do pass through RUNNING.

- **PIDs** start at 101, only increase, and are never reused in a session.
- **The process table** holds up to 64 records. Terminated records are kept for
  inspection. When the table is full, a new process replaces the terminated
  record with the lowest PID. If all 64 are active, `run` reports an error.
- **Memory:** each PCB is allocated separately, and is freed when its record is
  replaced or when MiniOS shuts down.

## CPU scheduling

`schedule` plays out the declared bursts of all active processes on a simulated
timeline, using copies. It prints a Gantt chart built from the decisions made,
then the metrics. **It executes no instructions, and the real processes do not
change.**

```
MiniOS> schedule rr 2
Algorithm: Round Robin (quantum 2)
Simulated on copies from declared bursts; no instructions are executed.

Gantt chart (ticks, not to scale):
0      2      4      6      8      10     11     13     14     16     18
| P101 | P102 | P103 | P101 | P104 | P102 | P103 | P101 | P104 | P103 |
18     20     22
| P104 | P103 |
...
MiniOS> schedule compare 2
Averages in ticks for the same 4 processes:

ALGORITHM                  WAITING  TURNAROUND  RESPONSE  SWITCHES
First Come First Serve        5.75       11.25      5.75         3
Shortest Job First            5.25       10.75      5.25         3
Round Robin (quantum 2)       9.75       15.25      2.00        11
Priority (non-preemptive)     5.25       10.75      5.25         3
Priority (preemptive)         5.00       10.50      4.25         4
```

- **FCFS** runs processes in arrival order.
- **SJF** runs the shortest available declared burst first.
- **Round Robin** gives each process one quantum at a time.
- **Priority** runs the highest priority first; the preemptive form lets a
  higher-priority arrival interrupt the running process.

Turnaround = completion - arrival. Waiting = turnaround - burst. Response =
first run - arrival. [docs/SCHEDULING.md](docs/SCHEDULING.md) covers the
flowchart, tie-breaking rules, assumptions and a worked example.

## Architecture

```mermaid
flowchart LR
    main[main.c] --> shell[shell: read and dispatch]
    shell --> parser[parser: text to argv]
    shell --> commands[commands: table and handlers]
    commands --> kernel[Kernel: simulated state]
    kernel --> process[process: PCBs and process table]
    kernel --> scheduler[scheduler: engine and policies]
    scheduler --> process
```

| Path | Responsibility |
|---|---|
| `src/main.c` | Startup, shutdown, exit code |
| `src/shell/shell.c` | Prompt, safe line reading, dispatch, history |
| `src/shell/parser.c` | Splits a line into arguments; performs no I/O |
| `src/shell/commands.c` | Command table and general handlers |
| `src/shell/process_commands.c` | Handlers for `run`, `ps`, `process` and `kill` |
| `src/shell/schedule_commands.c`, `gantt.c` | `schedule` handler, chart drawing |
| `src/kernel/kernel.c` | Owns the clock and process table; connects the modules |
| `src/scheduler/scheduler.c` | Scheduling engine and metrics |
| `src/scheduler/fcfs.c`, `sjf.c`, ... | One policy per algorithm |
| `src/process/pcb.c` | PCB, state rules, name rules |
| `src/process/process.c` | Process table, PIDs, creation, lookup, termination |
| `src/common/` | Limits, status codes, integer parsing, host-specific code |
| `tests/` | Test harness and one test program per area |

Every module may use `common`. The parser does not know which commands exist,
and nothing outside `shell` depends on it.

### Design decisions

- **Command table.** Each command is one row: name, usage, summary, argument
  limits and a function pointer. The dispatcher and `help` read the same rows,
  so the documented usage and the accepted commands stay together.
- **No mutable global state.** State lives in `Kernel` and `Shell` structs that
  are passed by pointer. Tests can therefore create a fresh system each time.
- **Streams as parameters.** The shell receives its input and output `FILE *`,
  so tests run complete sessions without a terminal.
- **Fixed-size buffers with checked limits.** The parser copies tokens into one
  buffer inside `ParsedLine`, so there is nothing to free on error paths. Heap
  memory is used only for the `Shell`, which is about 50 KB because it contains
  the history, and for PCBs.
- **One scheduling engine, several policies.** An algorithm supplies only what
  makes it different: a comparison function and two flags. The clock, ready
  queue and metrics are written and tested once.
- **PCB pointers in the table.** The table stores pointers rather than PCBs, so
  a PCB's address stays valid when other entries move. Lookup is a linear
  search, which is enough for 64 entries.
- **Platform code in one file.** Clearing the screen needs a terminal check
  that ISO C lacks. `src/common/platform.c` uses `isatty()` on POSIX and the
  console API on Windows.

## Testing

`make test` checks integer parsing, tokenizing and quoting, input limits,
command errors, history, all 25 state transitions, process creation and
termination, a full process table, scheduling, and complete sessions, including overlong lines, NUL
bytes and end of input.

Schedules are checked against hand-calculated results. In addition, 2000 random
workloads per algorithm are compared, tick by tick, with a separate and
deliberately simple simulator in `tests/test_scheduler.c`.

All code is compiled with
`-std=c11 -Wall -Wextra -Wpedantic -Werror` plus a few stricter warnings.

## Limitations

- Processes never execute. `schedule` simulates timing from declared bursts
  only. There is no CPU, memory or file system yet.
- The system clock stays at 0; each scheduling simulation has its own timeline.
- Scheduling simulations do not include I/O waits or context-switch cost.
- History lasts for one session, and there is no arrow-key recall or line
  editing beyond what the terminal provides.
- The sanitizer and Valgrind targets need Linux or WSL.

## Licence

MIT, see [LICENSE](LICENSE).
