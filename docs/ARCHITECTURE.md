# MiniOS architecture

MiniOS is one ordinary host program. It simulates a computer (CPU, physical
memory, interrupts, clock) and a small operating system that runs on it.

## Modules

```mermaid
flowchart TD
    main[main] --> shell
    main --> kernel
    main --> filesystem
    shell --> kernel
    shell --> filesystem
    kernel --> process
    kernel --> scheduler
    kernel --> memory
    kernel --> cpu
    scheduler --> process
    process --> cpu
    process --> memory
```

Arrows mean "uses". There are no cycles. All modules may also use `common`.

| Module | Knows about | Does not know about |
|---|---|---|
| `shell` | user input, command table, output format | how any feature works inside |
| `kernel` | how the modules cooperate | text commands |
| `process` | PCBs, states, PIDs | who runs next, and when |
| `scheduler` | ordering processes on a timeline | instructions, memory |
| `cpu` | instructions, registers, traps | processes, pages |
| `memory` | pages, frames, eviction | processes, instructions |
| `filesystem` | named files in one directory | everything else |
| `common` | limits, status codes, host-specific calls | everything else |

`process` uses `cpu` and `memory` only for the types stored in a PCB.

## Ownership

Knowing who frees what is the core of a C design.

| Owner | Owns | Released |
|---|---|---|
| `main` | the `Kernel`, `FileSystem` and `Shell` | at exit |
| `Kernel` | process table, CPU, MMU, event log | `kernel_destroy()` |
| `ProcessTable` | every PCB | when its record is replaced, or at exit |
| `PCB` | its program and address space | as soon as the process ends |

The ready queue and the frame table hold *borrowed* pointers. That is why
`kernel_terminate()` first gives back the frames, then removes the process from
the CPU and the ready queue.

There are no mutable global variables. All state hangs off the `Kernel` and
`Shell` structs, which are passed by pointer.

## Error handling

Functions that can fail return a `MiniosStatus`. Lower modules never print
errors: the command handler that called them turns the status into a message.
The kernel's only output is what programs print and how they ended.

## From a command to a result

`execute 2`, step by step:

1. `shell_run()` reads the line. A line that is too long is rejected whole.
2. `parser_parse()` splits it into arguments.
3. `dispatch()` finds the row in the command table, checks the number of
   arguments and calls `cmd_execute()`.
4. `cmd_execute()` checks the values and calls `kernel_execute()`.
5. `run_until_done()` repeats: dispatch a process, execute one instruction, raise
   interrupts, handle them.
6. The handler prints the summary.

## Process lifecycle

```mermaid
stateDiagram-v2
    [*] --> NEW
    NEW --> READY: admitted
    READY --> RUNNING: dispatched
    RUNNING --> READY: timer interrupt
    RUNNING --> WAITING: IO instruction
    WAITING --> READY: I/O interrupt
    RUNNING --> TERMINATED: HALT, fault or kill
    READY --> TERMINATED: kill
    WAITING --> TERMINATED: kill
    TERMINATED --> [*]
```

`pcb_set_state()` is the only place that changes a state, and it refuses
transitions that are not allowed. (It also permits NEW to TERMINATED, although
MiniOS admits processes at once.)

## Time

`Kernel.clock_ticks` is the only clock. One instruction takes one tick. MiniOS
never sleeps and never uses real time for a decision, so a run always gives the
same result and tests can check exact ticks. Host time appears only as the
modification date of files.

`schedule` has a timeline of its own, because it answers "what if" questions
without touching the real processes.

## File system

Files are real files in `storage/`, which is created when the first file is.
There are no subdirectories.

- **Names, not paths.** A name has 1 to 63 letters, digits, `_`, `-` or `.`, with
  no dot at either end. Without slashes, no name can leave the directory. Names
  that Windows reserves for devices, such as `CON`, are refused on every system.
- **Only regular files.** Symbolic links and directories are never followed.
- **Creating** is one step on the host (`O_EXCL` or `CREATE_NEW`), so an existing
  file cannot be overwritten by mistake.
- **Writing** goes to a temporary file that then replaces the old one. If the
  disk fills up, the old contents remain.
- **Reading** replaces control characters by `?`, so a file edited outside MiniOS
  cannot send commands to the terminal.
- A file can hold 65536 bytes.

On Windows, `Notes.txt` and `notes.txt` are the same file; on Linux they are
two. MiniOS leaves this to the host.

## Host-specific code

All of it is in `src/common/platform.c`: terminal detection, file information,
exclusive creation, atomic replacement and directory listing. Each function has
a POSIX and a Windows version, or uses `dirent.h`, which MinGW also provides.

## Other documents

[SCHEDULING.md](SCHEDULING.md), [CPU_SIMULATOR.md](CPU_SIMULATOR.md),
[MEMORY_MANAGEMENT.md](MEMORY_MANAGEMENT.md),
[TEST_REPORT.md](TEST_REPORT.md), [DEMO_SCRIPT.md](DEMO_SCRIPT.md) and
[INTERVIEW_GUIDE.md](INTERVIEW_GUIDE.md).
