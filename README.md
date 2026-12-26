# MiniOS

**An operating system simulator in C: processes, CPU scheduling, interrupts,
virtual memory and files, controlled from its own shell.**

![Language: C11](https://img.shields.io/badge/language-C11-blue)
![Platforms: Linux and Windows](https://img.shields.io/badge/platforms-Linux%20%7C%20Windows-lightgrey)
![Dependencies: none](https://img.shields.io/badge/dependencies-none-brightgreen)
[![Licence: MIT](https://img.shields.io/badge/licence-MIT-green)](LICENSE)

MiniOS runs small assembly programs on a simulated CPU. A kernel shares that CPU
between them, handles their interrupts and gives each one its own virtual
memory. You can pause after any instruction and look inside.

```
MiniOS> run calculator.asm
Process 101 (calculator.asm) created: READY, 11 instructions.
Use 'execute' to run it.
MiniOS> run io_wait.asm
Process 102 (io_wait.asm) created: READY, 4 instructions.
Use 'execute' to run it.
MiniOS> run divide_by_zero.asm
Process 103 (divide_by_zero.asm) created: READY, 5 instructions.
Use 'execute' to run it.
MiniOS> execute 3
[P102] 1
[P103] fault at line 4: division by zero
[P102] 2
[P102] program completed
[P101] 120
[P101] program completed

Round Robin, quantum 3: 38 ticks (0 idle), clock now 38.
Programs: 2 completed, 1 faulted, 0 unfinished.
```

Three programs share the CPU, three instructions at a time. One waits for I/O,
one crashes without harming the others, and one calculates 5! = 120.

> **MiniOS is a simulator, not a bootable kernel.** It is an ordinary program
> that does not control hardware or schedule real processes.

**Contents:** [Why](#why) · [Features](#features) · [Quick start](#quick-start) ·
[Commands](#commands) · [How it works](#how-it-works) ·
[Architecture](#architecture) · [Testing](#testing) ·
[Limitations](#limitations) · [Documentation](#documentation)

## Why

Operating systems make thousands of decisions per second and hide all of them:
which process runs next, which page leaves memory, what happens on an interrupt.
MiniOS makes these decisions visible, repeatable and testable in a small code
base that can be read from start to finish.

## Features

| Area | What is implemented |
|---|---|
| **Processes** | Process control blocks, five enforced states, a process table, context switches |
| **Scheduling** | FCFS, SJF, Round Robin, Priority (preemptive and not), Gantt charts, metrics |
| **CPU** | 15 instructions, a two-pass assembler, a fetch-decode-execute cycle |
| **Interrupts** | Timer, I/O, software, termination and page fault, all simulated |
| **Memory** | Paging, address translation, demand loading, FIFO and LRU replacement, protection |
| **Files** | Create, read, write, append and delete, kept across restarts |
| **Shell** | 30 commands, quoting, history, strict input checks |

Written in C11 with the standard library and a thin layer of host system calls.
Tools: GCC, Make, GDB, Valgrind and the GCC sanitizers.

## Quick start

**Linux or WSL**

```sh
sudo apt install git gcc make
git clone https://github.com/GaneshWalse08/MiniOS.git
cd MiniOS
make run
```

**Windows**, with [MinGW](https://sourceforge.net/projects/mingw/) in the `PATH`

```bat
git clone https://github.com/GaneshWalse08/MiniOS.git
cd MiniOS
mingw32-make run
```

Type `help` in MiniOS to see the commands. To watch a tour of every module
instead of typing:

```sh
make demo DEMO=full_session
```

| Target | Purpose |
|---|---|
| `make` | Build the simulator |
| `make run` | Build it and start the shell |
| `make demo DEMO=<name>` | Play a session from `examples/`, without `.txt` |
| `make test` | Build and run all tests |
| `make sanitize`, `make valgrind` | Run the tests with memory checkers (Linux) |
| `make clean` | Delete `build/` |

Add `MODE=release` for an optimised build. On Windows, type `mingw32-make`
instead of `make`. Start MiniOS from the project directory, so that it finds
`programs/`.

## Commands

The most useful ones:

| Command | Description |
|---|---|
| `run <file.asm>` | Load a program from `programs/` as a process |
| `execute [quantum] [ticks]` | Run the loaded programs; `execute 2 1` runs a single tick |
| `ps`, `registers`, `logs` | Inspect processes, the CPU and recent interrupts |
| `schedule compare` | Compare all scheduling algorithms |
| `memory`, `page-table <pid>` | Inspect physical and virtual memory |
| `help <command>` | Explain one command |

<details>
<summary><b>All commands</b></summary>

| Command | Description |
|---|---|
| **General** | |
| `help [command]` | List commands, or explain one |
| `version`, `status`, `stats` | Version, short status, detailed statistics |
| `history [count]` | Recent command lines |
| `clear`, `exit` | Clear the screen; shut down |
| **Processes** | |
| `run <file.asm> [priority]` | Load a program |
| `run <name> <burst> [priority] [arrival]` | Create a scheduling exercise, which has no program |
| `ps` | List processes, including terminated ones |
| `process <pid>` | Show one process in detail |
| `kill <pid>` | Terminate a process |
| **CPU** | |
| `execute [quantum] [ticks]` | Run programs under Round Robin (default: quantum 2, 10000 ticks) |
| `cpu`, `registers` | Show the CPU state and registers |
| `logs [count]` | Show interrupts, dispatches and context switches |
| **Scheduling** | |
| `schedule <algorithm> [quantum]` | `fcfs`, `sjf`, `rr`, `priority` or `priority-p` (preemptive) |
| `schedule compare [quantum]` | Compare all of them |
| **Memory** | |
| `memory` | Show use, fragmentation and page fault statistics |
| `memory frames` | Show which page is in each frame |
| `memory policy <fifo\|lru>` | Choose the replacement policy |
| `memory config <bytes> <page size>` | Change the sizes while no process is active |
| `allocate <pid> <bytes>`, `deallocate <pid> <address>` | Allocate and free virtual memory |
| `page-table <pid>` | Show a page table |
| `translate [pid] <address>` | Translate a virtual address |
| `pagefault [pid] <address>` | Access an address, loading its page if missing |
| `replacement <frames> <pages>` | Compare FIFO, LRU and Optimal on a list such as `7,0,1` |
| **Files** | |
| `files`, `file <name>` | List files; show details of one |
| `create`, `read`, `delete <name>` | Create, display or delete a file |
| `write`, `append <name> [text]` | Replace the contents or add a line; asks for the text if it is missing |

Priorities go from 1 (highest) to 10. Quotes keep words together:
`write notes.txt "two words"`.

</details>

## How it works

### Programs and interrupts

Programs are text files in `programs/`:

```asm
        LOAD R1, 5
        LOAD R2, 1
loop:   MUL R2, R2, R1
        SUB R1, R1, 1     ; sets the zero flag when R1 reaches 0
        JNZ loop
        PRINT R2          ; 120
        HALT
```

<details>
<summary><b>Instruction set</b></summary>

`a` and `b` are a register (R1 to R4, ACC) or a number. `m` is `[address]` or
`[Rn]`.

| Instruction | Effect |
|---|---|
| `LOAD Rd, a` or `LOAD Rd, m` | Load a value |
| `STORE Rs, m` | Store a register in memory |
| `ADD`, `SUB`, `MUL`, `DIV Rd, a, b` | Calculate; also sets ACC and the zero flag |
| `MOV Rd, a` | Copy a value |
| `CMP a, b` | Set the zero flag if they are equal |
| `JMP`, `JZ`, `JNZ label` | Jump always, if zero, if not zero |
| `PRINT a` | Print a value (system call) |
| `IO ticks` | Wait for simulated I/O (system call) |
| `NOP`, `HALT` | Do nothing; end the program |

</details>

Each instruction takes one tick of a simulated clock. When a timer or I/O
interrupt occurs, the kernel saves the registers in the process control block,
runs the handler, and restores them or switches to another process:

```mermaid
stateDiagram-v2
    [*] --> NEW
    NEW --> READY: admitted
    READY --> RUNNING: dispatched
    RUNNING --> READY: timer interrupt
    RUNNING --> WAITING: I/O request
    WAITING --> READY: I/O interrupt
    RUNNING --> TERMINATED: HALT, fault or kill
    READY --> TERMINATED: kill
    WAITING --> TERMINATED: kill
    TERMINATED --> [*]
```

More: [docs/CPU_SIMULATOR.md](docs/CPU_SIMULATOR.md)

### Scheduling

`schedule` answers "what if" questions. It simulates processes that have only an
arrival time, a burst and a priority, so it executes no instructions. The output
below is for four of them, created with `run A 5 2 0`, `run B 3 1 1`,
`run C 8 3 2` and `run D 6 2 3`; `...` marks lines left out.

```
MiniOS> schedule rr 2
...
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

- **FCFS** runs processes in order of arrival, **SJF** the shortest burst first.
- **Round Robin** gives every process a turn. Here most finish later, but they
  all start much sooner.
- **Priority** runs the most important first; the preemptive form lets a more
  important arrival interrupt.

More: [docs/SCHEDULING.md](docs/SCHEDULING.md), with this example worked through
by hand

### Virtual memory

Each process has 4096 bytes of virtual memory. Physical memory has 16 frames of
256 bytes by default.

```mermaid
flowchart LR
    V["Virtual address"] --> P["Page = address / page size"]
    V --> O["Offset = address % page size"]
    P --> T{"Page table"}
    T -- "in memory" --> A["Physical address =<br/>frame × page size + offset"]
    O --> A
    T -- "not in memory" --> F["Page fault: load the page,<br/>run the instruction again"]
    T -- "not allocated" --> X["Fault: end the program"]
```

If no frame is free, FIFO or LRU chooses a page to evict, and it is written back
if it changed. The policies can be compared on any list of pages:

```
MiniOS> replacement 3 7,0,1,2,0,3,0,4,2,3,0,3,2,1,2,0,1,7,0,1
...
POLICY     FAULTS  HITS  FAULT RATE  REPLACEMENTS
FIFO           15     5      75.00%            12
LRU            12     8      60.00%             9
Optimal         9    11      45.00%             6
...
```

More: [docs/MEMORY_MANAGEMENT.md](docs/MEMORY_MANAGEMENT.md)

### Files

Files are real files in `storage/`, so they survive a restart. Commands accept
names and never paths, so they cannot reach outside that directory.

```
MiniOS> create notes.txt
File created successfully.
MiniOS> write notes.txt "Hello from MiniOS."
Wrote 19 bytes.
MiniOS> read notes.txt
Hello from MiniOS.
```

## Architecture

```mermaid
flowchart TD
    main --> shell
    shell --> kernel
    shell --> filesystem
    kernel --> scheduler
    kernel --> process
    kernel --> cpu
    kernel --> memory
    scheduler --> process
    process --> cpu
    process --> memory
```

| Directory | Responsibility |
|---|---|
| `src/shell/` | Reads and parses commands, prints results |
| `src/kernel/` | Owns all simulated state; runs programs and handles interrupts |
| `src/process/` | Process control blocks, states and the process table |
| `src/scheduler/` | One simulation engine and a small policy file per algorithm |
| `src/cpu/` | Instruction set, assembler, interpreter, interrupt queue |
| `src/memory/` | Page tables, frames, address translation, replacement |
| `src/filesystem/` | Stored files and name checks |
| `src/common/` | Limits, status codes, and all host-specific code |
| `programs/`, `examples/` | Assembly programs, and sessions for `make demo` |
| `tests/` | One test program per area |

Some design decisions:

- **No mutable global state.** Everything hangs off structs passed by pointer, so
  every test starts with a fresh system.
- **The CPU knows nothing about processes or pages.** It reports a trap when it
  needs the kernel, much like real hardware.
- **Page faults restart the instruction**, so a program never notices them.
- **Commands are rows in a table**, which both the dispatcher and `help` use.

More: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md), including who owns and frees
each allocation

## Testing

`make test` runs more than 2800 checks. They pass on Ubuntu (GCC 15) and Windows
(MinGW GCC 6.3) with `-Wall -Wextra -Wpedantic -Werror`. AddressSanitizer,
UndefinedBehaviorSanitizer and Valgrind find no errors or leaks on Linux.

Besides hand-calculated examples, modules are checked against each other:

- The scheduler must agree with a second, much simpler simulator on 2000 random
  workloads per algorithm.
- Programs that really execute must finish at the ticks the scheduler predicts.
- Pausing after every tick must not change any event.
- Processes sharing very little memory must never lose or mix up data.

More: [docs/TEST_REPORT.md](docs/TEST_REPORT.md), including what was not tested

## Limitations

- Context switches and page faults are counted but take no simulated time.
- `execute` always uses Round Robin; the other algorithms exist in `schedule`.
- Only data is paged, not instructions, and there is no TLB.
- There are no threads, no synchronisation and no communication between
  processes.
- Files have no directories, owners or permissions.

**Possible improvements:** paging instructions as well, a configurable cost for
context switches and page faults, the other algorithms in `execute`, a TLB, and
semaphores with shared memory.

## Documentation

| Document | Content |
|---|---|
| [Architecture](docs/ARCHITECTURE.md) | Modules, ownership, control flow, file system |
| [CPU simulator](docs/CPU_SIMULATOR.md) | Instruction reference and an interrupt trace |
| [Scheduling](docs/SCHEDULING.md) | Rules, metrics and a worked example |
| [Memory management](docs/MEMORY_MANAGEMENT.md) | Translation, page faults and replacement |
| [Test report](docs/TEST_REPORT.md) | Results and gaps |

## Licence

[MIT](LICENSE) © 2026 Ganesh Walse
