# MiniOS: Shell-Based Operating System Simulator

MiniOS is a terminal program, written in C11, that simulates how the parts of
an operating system work together.

It is an ordinary userspace program. It is **not** a bootable operating system
or a kernel: it does not control hardware or schedule real processes.
Everything it manages is simulated in software.

## Problem and objectives

Operating systems hide their internal work: choosing which process runs,
translating addresses, handling interrupts. MiniOS makes those
mechanisms visible and testable in a small, readable code base, controlled
through its own shell.

## Features

- **Shell** with quoting, history, input limits and clear error messages
- **Processes** with a PCB, enforced state transitions and a process table
- **Scheduling**: FCFS, SJF, Round Robin and Priority (both kinds), with Gantt
  charts, metrics and a comparison
- **CPU** with 15 instructions, an assembler, context switches and five kinds of
  simulated interrupt
- **Virtual memory** with paging, page faults, FIFO and LRU replacement, and a
  comparison with Optimal
- **Files** that survive a restart

Technologies: C11, GCC, Make, GDB, Valgrind and the GCC sanitizers. There are no
third-party libraries.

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
| `make demo DEMO=full_session` | A tour of all modules; other sessions are in `examples/` |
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
| `run <file.asm> [priority]` | Load a program from `programs/` as a process |
| `run <name> <burst> [priority] [arrival]` | Create a scheduling exercise, which has no program |
| `ps` | List all processes, including terminated ones |
| `process <pid>` | Show one process in detail |
| `kill <pid>` | Terminate a process |
| `execute [quantum] [ticks]` | Execute loaded programs under Round Robin |
| `cpu` | Show CPU state, clock, context switches and interrupt counts |
| `registers` | Show the CPU registers |
| `logs [count]` | Show recent kernel events, such as interrupts |
| `schedule <algorithm> [quantum]` | Simulate scheduling the exercises |
| `schedule compare [quantum]` | Compare all algorithms on the same processes |
| `memory` | Show memory use and page fault statistics |
| `memory frames` | Show which page is in each frame |
| `memory policy <fifo\|lru>` | Choose the page replacement policy |
| `memory config <bytes> <page size>` | Change the sizes while no process is active |
| `allocate <pid> <bytes>` | Allocate virtual memory |
| `deallocate <pid> <address>` | Free an allocation |
| `page-table <pid>` | Show the page table of a process |
| `translate [pid] <address>` | Translate a virtual address |
| `pagefault [pid] <address>` | Access an address, loading its page if missing |
| `replacement <frames> <pages>` | Compare FIFO, LRU and Optimal on a list of pages |
| `files` | List files |
| `file <name>` | Show size, date and location of a file |
| `create <name>` | Create an empty file |
| `read <name>` | Show the contents of a file |
| `write <name> [text]` | Replace the contents; asks for a line if there is no text |
| `append <name> [text]` | Add a line |
| `delete <name>` | Delete a file |
| `stats` | Show statistics about processes, CPU, memory and files |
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

Start MiniOS from the project directory, so that it finds `programs/`.

`run` arguments:

- `file.asm`: a file name in `programs/`, without a path.
- `name`: 1 to 31 letters, digits, `_`, `-` or `.`. Names may repeat; PIDs do not.
- `burst`: the CPU time the process declares it needs, 1 to 1000000 ticks.
- `priority`: 1 to 10, where **1 is the highest**. The default is 5.
- `arrival`: the tick at which `schedule` first sees the process, 0 to 1000000.
  The default is 0.

`schedule` algorithms: `fcfs`, `sjf`, `rr`, `priority` (non-preemptive) and
`priority-p` (preemptive). Only `rr` and `compare` accept a quantum; the default
is 2 ticks.

`execute` uses a quantum of 2 and stops after 10000 ticks unless told otherwise.
Stopping is only a pause: the next `execute` continues from the same instruction.
`execute 2 1` therefore runs a single tick.

### Example session

```
MiniOS> version
MiniOS v1.0
Operating System Simulator
Written in C
MiniOS> run sample_program.asm
Process 101 (sample_program.asm) created: READY, 5 instructions.
Use 'execute' to run it.
MiniOS> execute
[P101] 30
[P101] program completed

Round Robin, quantum 2: 5 ticks (0 idle), clock now 5.
Programs: 1 completed, 0 faulted, 0 unfinished.
MiniOS> registers
Process:          none (values left by 101)
R1  = 10
R2  = 20
R3  = 30
R4  = 0
ACC = 30
PC  = 5
Zero flag = 0
MiniOS> launch
Error: unknown command 'launch'. Type 'help' for a list.
MiniOS> exit
MiniOS has shut down.
```

## Process management

Each process is described by a Process Control Block (`PCB` in
`src/process/pcb.h`): PID, name, state, priority, arrival time, declared burst,
remaining time, saved CPU context, virtual memory, and how and when it ended.

There are two kinds of process. One created from an `.asm` file has a program and
is run by `execute`. One created from a name and a burst is a scheduling
exercise: `schedule` simulates it, and it is never executed.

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

`pcb_set_state()` enforces this diagram and refuses every other change.

- **PIDs** start at 101, only increase, and are never reused in a session.
- **The process table** holds up to 64 records. Terminated records are kept for
  inspection. When the table is full, a new process replaces the terminated
  record with the lowest PID. If all 64 are active, `run` reports an error.
- **Memory:** a program and its virtual memory are freed as soon as the process ends. The
  PCB itself is freed when its record is replaced or when MiniOS shuts down.

## CPU scheduling

`schedule` plays out the declared bursts of all scheduling exercises on a
simulated timeline, using copies. It prints a Gantt chart built from the decisions made,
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

## CPU and interrupts

The simulated CPU has a program counter, an instruction register, registers R1 to
R4, an accumulator (ACC) and a zero flag. Every instruction goes through fetch,
decode and execute, and takes one tick.

| Instruction | Effect |
|---|---|
| `LOAD Rd, x` | Rd = x, where x is a number, a register, `[address]` or `[Rn]` |
| `STORE Rs, [address]` | Write Rs to data memory; `[Rn]` also works |
| `ADD`, `SUB`, `MUL`, `DIV Rd, a, b` | Rd = ACC = the result; sets the zero flag |
| `MOV Rd, a` | Copy a value |
| `CMP a, b` | Set the zero flag if a equals b |
| `JMP`, `JZ`, `JNZ label` | Jump always, if zero, or if not zero |
| `PRINT a` | Print a value (system call) |
| `IO ticks` | Wait for simulated I/O (system call) |
| `NOP`, `HALT` | Do nothing; end the program |

Five kinds of simulated interrupt connect programs to the kernel: timer (the
quantum ran out), termination (HALT or a fault), I/O (a wait finished), software
(PRINT or IO) and page fault (a page must be loaded). None of them involves host
hardware interrupts.

A program that does something illegal, such as dividing by zero, is terminated
without affecting the others. [docs/CPU_SIMULATOR.md](docs/CPU_SIMULATOR.md) has
the full reference and a step-by-step interrupt trace.

## Memory management

Each process has 4096 bytes of virtual memory, divided into pages. Physical
memory has 16 frames of 256 bytes by default. The MMU translates every address
that a program uses:

```
page = address / page size      offset = address % page size
physical address = frame × page size + offset
```

A page is loaded when it is first accessed. If no frame is free, FIFO or LRU
chooses a page to evict; it is written back to a simulated disk if it changed.
Then the interrupted instruction runs again. An address outside a process's own
memory ends that program.

```
MiniOS> replacement 3 7,0,1,2,0,3,0,4,2,3,0,3,2,1,2,0,1,7,0,1
...
POLICY     FAULTS  HITS  FAULT RATE  REPLACEMENTS
FIFO           15     5      75.00%            12
LRU            12     8      60.00%             9
Optimal         9    11      45.00%             6
```

[docs/MEMORY_MANAGEMENT.md](docs/MEMORY_MANAGEMENT.md) has the translation
diagram, page fault steps, fragmentation, protection and limits.

## Files

```
MiniOS> create notes.txt
File created successfully.
MiniOS> write notes.txt
Enter content: Hello from MiniOS.
Wrote 19 bytes.
MiniOS> read notes.txt
Hello from MiniOS.
```

Files are stored as real files in `storage/`, which is created when needed and
ignored by Git. Commands accept names only, never paths, so they cannot reach
outside that directory. `write` and `append` end the text with a newline.

## Architecture

```mermaid
flowchart LR
    main[main.c] --> shell[shell: read and dispatch]
    shell --> parser[parser: text to argv]
    shell --> commands[commands: table and handlers]
    commands --> filesystem[filesystem: stored files]
    commands --> kernel[Kernel: simulated state]
    kernel --> process[process: PCBs and process table]
    kernel --> scheduler[scheduler: engine and policies]
    scheduler --> process
    kernel --> cpu[cpu: assembler, interpreter, interrupts]
    process --> cpu
    kernel --> memory[memory: MMU, paging, replacement]
    process --> memory
```

| Path | Responsibility |
|---|---|
| `src/main.c` | Startup, shutdown, exit code |
| `src/shell/shell.c` | Prompt, safe line reading, dispatch, history |
| `src/shell/parser.c` | Splits a line into arguments; performs no I/O |
| `src/shell/commands.c` | Command table and general handlers |
| `src/shell/process_commands.c` | Handlers for `run`, `ps`, `process` and `kill` |
| `src/shell/cpu_commands.c` | Handlers for `execute`, `cpu`, `registers` and `logs` |
| `src/shell/file_commands.c` | Handlers for the file commands |
| `src/shell/memory_commands.c` | Handlers for the memory commands |
| `src/shell/schedule_commands.c`, `gantt.c` | `schedule` handler, chart drawing |
| `src/kernel/kernel.c` | Owns the clock and process table; connects the modules |
| `src/kernel/execution.c` | Main execution loop, dispatcher, interrupt handlers |
| `src/kernel/eventlog.c` | Recent kernel events for `logs` |
| `src/cpu/instructions.c` | Instruction set table |
| `src/cpu/assembler.c` | Translates `.asm` text into instructions |
| `src/cpu/interpreter.c` | Fetch, decode, execute |
| `src/cpu/interrupts.c` | Interrupt types and queue |
| `src/memory/mmu.c` | Address translation, page loading and eviction |
| `src/memory/paging.c` | Page tables and virtual memory allocation |
| `src/memory/replacement.c` | FIFO, LRU and Optimal |
| `src/memory/memory.c` | Physical memory and frames |
| `src/filesystem/filesystem.c` | File names, storage and listing |
| `src/kernel/statistics.c` | Figures for `stats` |
| `src/scheduler/scheduler.c` | Scheduling engine and metrics |
| `src/scheduler/fcfs.c`, `sjf.c`, ... | One policy per algorithm |
| `src/process/pcb.c` | PCB, state rules, name rules |
| `src/process/process.c` | Process table, PIDs, creation, lookup, termination |
| `src/common/` | Limits, status codes, integer parsing, host-specific code |
| `tests/` | Test harness and one test program per area |

Every module may use `common`. The parser does not know which commands exist,
and nothing outside `shell` depends on it.

[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) explains dependencies, ownership and
the process lifecycle.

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
  the history, and for PCBs, programs and virtual memory.
- **One scheduling engine, several policies.** An algorithm supplies only what
  makes it different: a comparison function and two flags. The clock, ready
  queue and metrics are written and tested once.
- **The CPU does not know about processes.** `cpu_step()` runs one instruction
  and returns a trap when it needs the kernel. The kernel alone decides about
  processes, so the CPU can be tested without any.
- **The CPU does not know about paging either.** It passes virtual addresses to
  two functions supplied by the kernel, which connect it to the MMU.
- **PCB pointers in the table.** The table stores pointers rather than PCBs, so
  a PCB's address stays valid when other entries move. Lookup is a linear
  search, which is enough for 64 entries.
- **Platform code in one file.** ISO C cannot detect a terminal, list a directory
  or create a file exclusively. `src/common/platform.c` does this with POSIX calls
  on Linux and the Windows API on Windows.

## Testing

`make test` checks integer parsing, tokenizing and quoting, input limits,
command errors, history, all 25 state transitions, process creation and
termination, a full process table, scheduling, and complete sessions, including
overlong lines, NUL bytes and end of input.

Schedules are checked against hand-calculated results. In addition, 2000 random
workloads per algorithm are compared, tick by tick, with a separate and
deliberately simple simulator in `tests/test_scheduler.c`.

Real execution is cross-checked against the scheduling simulator: for 200 random
sets of programs, both must finish every process at the same tick. Another test
pauses after every tick and must see exactly the same events as without pauses.

The MMU is compared with the offline replacement simulator on every access of 400
random runs, and the data of four processes sharing very little memory is
compared with plain arrays.

All code is compiled with
`-std=c11 -Wall -Wextra -Wpedantic -Werror` plus a few stricter warnings.

## Limitations

- Only data is paged, not instructions. Page faults take no simulated time.
- `execute` always uses Round Robin. The other algorithms exist only in
  `schedule`, which has its own timeline and does not include programs.
- Every instruction takes one tick, and I/O devices never queue requests.
- Scheduling simulations do not include I/O waits or context-switch cost.
- History lasts for one session, and there is no arrow-key recall or line
  editing beyond what the terminal provides.
- The sanitizer and Valgrind targets need Linux or WSL.
- Files have no directories, owners or permissions. On Windows, names that differ
  only in case mean the same file.
- There are no threads, no synchronisation and no communication between
  processes.

## Possible improvements

- Fetch instructions through the MMU, so that code is paged too
- Let `execute` use the other scheduling algorithms, with ageing against
  starvation
- Give context switches and page faults a configurable cost
- Add a TLB and an approximation of LRU, such as the clock algorithm
- Add semaphores and shared memory

## More documentation

[Architecture](docs/ARCHITECTURE.md) ·
[Scheduling](docs/SCHEDULING.md) ·
[CPU](docs/CPU_SIMULATOR.md) ·
[Memory](docs/MEMORY_MANAGEMENT.md) ·
[Test report](docs/TEST_REPORT.md) ·
[Demo script](docs/DEMO_SCRIPT.md) ·
[Interview guide](docs/INTERVIEW_GUIDE.md)

## Licence

MIT, see [LICENSE](LICENSE).
#   M i n i O S  
 