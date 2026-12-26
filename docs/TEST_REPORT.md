# Final test report

Date: 26 December 2026. All results come from runs on one Windows 11 laptop.

| | Linux | Windows |
|---|---|---|
| System | Ubuntu 26.04 on WSL2 | Windows 11 |
| Compiler | GCC 15.2.0, 64-bit | MinGW GCC 6.3.0, 32-bit |
| Warnings with `-Wall -Wextra -Wpedantic -Werror` | none | none |

## Automated tests

`make test` runs 2888 checks. All pass on both systems, in debug and release
builds.

| Program | Checks | Covers |
|---|---|---|
| `test_utils` | 21 | integer parsing |
| `test_parser` | 58 | tokens, quotes, limits |
| `test_process` | 232 | all 25 state transitions, PIDs, full table, cleanup |
| `test_cpu` | 221 | every instruction, faults, overflow, assembler errors |
| `test_memory` | 558 | translation, isolation, eviction, allocation |
| `test_filesystem` | 333 | names, contents, limits, listing |
| `test_scheduler` | 137 | five algorithms, metrics, Gantt charts |
| `test_execution` | 937 | interrupts, context switches, I/O, paging, pausing |
| `test_shell` | 391 | commands, their errors, whole sessions |

Some of these checks summarise many comparisons:

- **Scheduler:** 2000 random workloads for each of five algorithms match a
  separate simulator that works tick by tick.
- **Execution:** 200 random sets of programs finish at the same ticks, with the
  same averages, as the scheduling simulation.
- **Memory:** the MMU and the offline replacement simulator agree on each access
  of 400 random runs. Four processes sharing very little memory keep their data
  intact.

## Memory and undefined behaviour (Linux)

| Tool | Result |
|---|---|
| AddressSanitizer with leak detection | no errors, no leaks |
| UndefinedBehaviorSanitizer | no errors |
| Valgrind, all tests and five complete sessions | no errors, no leaks |

These tools are not available for the MinGW version used.

## Additional checks

These were run by hand with temporary scripts and are not part of `make test`.

| Check | Result |
|---|---|
| About 20000 random programs with 1 to 4 frames, under sanitizers | no failure |
| Random sessions of file commands, 8000 commands in total, under sanitizers | no failure |
| Forced allocation failures when loading programs and creating processes | reported, nothing leaked |
| Every write to storage fails, as on a full disk | reported, old contents intact |
| A file written in one run and read in the next, on both systems | found |
| A symbolic link in `storage/` that points outside | refused |
| Six example sessions on both systems | same output, apart from file dates |

Earlier phases also ran random shell input, process and scheduling sessions under
the sanitizers, without failures.

**Planted bugs.** In phases 2 to 6, 29 bugs were put into copies of the code on
purpose, such as a lost zero flag, a page that is not written back or a wrong
tie-break. The tests failed for every one of them.

## Not tested

- `clear` in an interactive Windows console. It was tested in a Linux terminal,
  and on Windows only with redirected output.
- Other systems and compilers, such as macOS, Clang and MSVC.
- Several copies of MiniOS using the same `storage/` directory at once.

## Repeating the tests

```sh
make test                 # both systems (mingw32-make on Windows)
make MODE=release test
make sanitize             # Linux
make valgrind             # Linux
```
