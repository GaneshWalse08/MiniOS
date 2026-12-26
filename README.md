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

MiniOS is built in six phases. **Only Phase 1 is implemented so far.**

| Phase | Content | State |
|---|---|---|
| 1 | Foundation, custom shell, command parser | Done |
| 2 | Process management | Planned |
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
| `status` | Show simulated time and the number of successful commands |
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

### Example session

```
MiniOS> version
MiniOS v1.0
Operating System Simulator
Written in C
MiniOS> launch
Error: unknown command 'launch'. Type 'help' for a list.
MiniOS> history 0
Error: count must be a whole number from 1 to 50.
MiniOS> exit
MiniOS has shut down.
```

## Architecture

```mermaid
flowchart LR
    main[main.c] --> shell[shell: read and dispatch]
    shell --> parser[parser: text to argv]
    shell --> commands[commands: table and handlers]
    commands --> kernel[Kernel: simulated state]
```

| Path | Responsibility |
|---|---|
| `src/main.c` | Startup, shutdown, exit code |
| `src/shell/shell.c` | Prompt, safe line reading, dispatch, history |
| `src/shell/parser.c` | Splits a line into arguments; performs no I/O |
| `src/shell/commands.c` | Command table and handlers |
| `src/kernel/kernel.c` | Owner of the simulated state; currently only the clock |
| `src/common/` | Limits, status codes, integer parsing, host-specific code |
| `tests/` | Test harness and one test program per area |

Every module may use `common`. The parser does not know which commands exist,
and `kernel` does not depend on the shell.

### Design decisions

- **Command table.** Each command is one row: name, usage, summary, argument
  limits and a function pointer. The dispatcher and `help` read the same rows,
  so the documented usage and the accepted commands stay together.
- **No mutable global state.** State lives in `Kernel` and `Shell` structs that
  are passed by pointer. Tests can therefore create a fresh system each time.
- **Streams as parameters.** The shell receives its input and output `FILE *`,
  so tests run complete sessions without a terminal.
- **Fixed-size buffers with checked limits.** The parser copies tokens into one
  buffer inside `ParsedLine`, so there is nothing to free on error paths. The
  only heap allocation is the `Shell` itself, which is about 50 KB because it
  contains the history.
- **Platform code in one file.** Clearing the screen needs a terminal check
  that ISO C lacks. `src/common/platform.c` uses `isatty()` on POSIX and the
  console API on Windows.

## Testing

`make test` checks integer parsing, tokenizing and quoting, input limits,
command errors, history, and complete sessions, including overlong lines, NUL
bytes and end of input. All code is compiled with
`-std=c11 -Wall -Wextra -Wpedantic -Werror` plus a few stricter warnings.

## Limitations

- There are no processes, scheduling, CPU, memory or files yet. Simulated time
  stays at 0 because nothing consumes it until instructions can run.
- History lasts for one session, and there is no arrow-key recall or line
  editing beyond what the terminal provides.
- The sanitizer and Valgrind targets need Linux or WSL.

## Licence

MIT, see [LICENSE](LICENSE).
