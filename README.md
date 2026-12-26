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

MiniOS is built in six phases. **Phases 1 and 2 are implemented so far.**

| Phase | Content | State |
|---|---|---|
| 1 | Foundation, custom shell, command parser | Done |
| 2 | Process management | Done |
| 3 | CPU scheduling | Planned |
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
| `make demo DEMO=process_session` | The same for another file in `examples/` |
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
| `run <name> <burst> [priority]` | Create a process |
| `ps` | List all processes, including terminated ones |
| `process <pid>` | Show one process in detail |
| `kill <pid>` | Terminate a process |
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

### Example session

```
MiniOS> version
MiniOS v1.0
Operating System Simulator
Written in C
MiniOS> run Calculator 5 2
Process 101 (Calculator) created: READY.
It will stay in this state: MiniOS cannot execute processes yet.
MiniOS> run Editor 3
Process 102 (Editor) created: READY.
It will stay in this state: MiniOS cannot execute processes yet.
MiniOS> kill 102
Process 102 terminated.
MiniOS> ps
PID         NAME          STATE       PRIORITY    BURST  REMAINING
101         Calculator    READY              2        5          5
102         Editor        TERMINATED         5        3          3
MiniOS> launch
Error: unknown command 'launch'. Type 'help' for a list.
MiniOS> exit
MiniOS has shut down.
```

## Process management

Each process is described by a Process Control Block (`PCB` in
`src/process/pcb.h`): PID, name, state, priority, arrival time, declared burst,
remaining time, and how and when it ended. Fields for scheduling metrics, saved
CPU context and memory will be added with the modules that maintain them.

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

`pcb_set_state()` enforces this diagram and refuses every other change. The
RUNNING and WAITING rules exist and are tested, but no command can reach those
states yet because nothing executes processes.

- **PIDs** start at 101, only increase, and are never reused in a session.
- **The process table** holds up to 64 records. Terminated records are kept for
  inspection. When the table is full, a new process replaces the terminated
  record with the lowest PID. If all 64 are active, `run` reports an error.
- **Memory:** each PCB is allocated separately, and is freed when its record is
  replaced or when MiniOS shuts down.

## Architecture

```mermaid
flowchart LR
    main[main.c] --> shell[shell: read and dispatch]
    shell --> parser[parser: text to argv]
    shell --> commands[commands: table and handlers]
    commands --> kernel[Kernel: simulated state]
    kernel --> process[process: PCBs and process table]
```

| Path | Responsibility |
|---|---|
| `src/main.c` | Startup, shutdown, exit code |
| `src/shell/shell.c` | Prompt, safe line reading, dispatch, history |
| `src/shell/parser.c` | Splits a line into arguments; performs no I/O |
| `src/shell/commands.c` | Command table and general handlers |
| `src/shell/process_commands.c` | Handlers for `run`, `ps`, `process` and `kill` |
| `src/kernel/kernel.c` | Owns the clock and process table; spawns and kills processes |
| `src/process/pcb.c` | PCB, state rules, name rules |
| `src/process/process.c` | Process table, PIDs, creation, lookup, termination |
| `src/common/` | Limits, status codes, integer parsing, host-specific code |
| `tests/` | Test harness and one test program per area |

Every module may use `common`. The parser does not know which commands exist,
and neither `kernel` nor `process` depends on the shell.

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
- **PCB pointers in the table.** The table stores pointers rather than PCBs, so
  a PCB's address stays valid when other entries move. Lookup is a linear
  search, which is enough for 64 entries.
- **Platform code in one file.** Clearing the screen needs a terminal check
  that ISO C lacks. `src/common/platform.c` uses `isatty()` on POSIX and the
  console API on Windows.

## Testing

`make test` checks integer parsing, tokenizing and quoting, input limits,
command errors, history, all 25 state transitions, process creation and
termination, a full process table, and complete sessions, including overlong lines, NUL
bytes and end of input. All code is compiled with
`-std=c11 -Wall -Wextra -Wpedantic -Werror` plus a few stricter warnings.

## Limitations

- Processes are records only: they are created, inspected and killed, but never
  execute. There is no scheduling, CPU, memory or file system yet.
- Simulated time stays at 0, so every process currently arrives at tick 0.
- History lasts for one session, and there is no arrow-key recall or line
  editing beyond what the terminal provides.
- The sanitizer and Valgrind targets need Linux or WSL.

## Licence

MIT, see [LICENSE](LICENSE).
