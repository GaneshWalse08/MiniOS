# MiniOS interview guide

Every answer describes this code base. Read the answers next to the functions
they name, and practise saying them in your own words. An interviewer will
notice a memorised text at the first follow-up question.

- [1. The project in short](#1-the-project-in-short)
- [2. Finding your way in the code](#2-finding-your-way-in-the-code)
- [3. Easy questions](#3-easy-questions) (1 to 14)
- [4. Intermediate questions](#4-intermediate-questions) (15 to 32)
- [5. Difficult questions](#5-difficult-questions) (33 to 44)
- [6. Design trade-offs](#6-design-trade-offs) (45 to 51)
- [7. Debugging scenarios](#7-debugging-scenarios) (52 to 57)
- [8. Numbers and rules to remember](#8-numbers-and-rules-to-remember)

## 1. The project in short

**30 seconds.** "MiniOS is an operating system simulator in C11. Small assembly
programs run on a simulated CPU. A kernel schedules them with Round Robin,
handles timer, I/O and page fault interrupts, and gives each one its own paged
virtual memory. A shell controls it all, and there are tools to compare
scheduling and page replacement algorithms."

**What problem does it solve?** Operating systems hide their decisions. In MiniOS
you can stop after any instruction and look at the registers, the page table and
the event log.

**Why C?** Operating systems are mostly written in C, because it gives direct
control over memory layout and lifetime. For this project that meant deciding
who owns each allocation, instead of leaving it to a garbage collector.

**Why a simulator and not a real kernel?** A bootable kernel spends most of its
effort on hardware details: boot code, drivers, privilege levels. A simulator
isolates the ideas, is repeatable to the exact tick, and can be tested like any
other program. The price is that it says nothing about real performance.

## 2. Finding your way in the code

| To explain | Open | Look at |
|---|---|---|
| Startup and shutdown | `src/main.c` | `main` |
| Command loop | `src/shell/shell.c` | `shell_run`, `read_line`, `dispatch` |
| Command table | `src/shell/commands.c` | `command_table` |
| Tokenizing | `src/shell/parser.c` | `copy_token` |
| The PCB and its states | `src/process/pcb.h`, `pcb.c` | `PCB`, `transition_allowed` |
| Process table | `src/process/process.c` | `add_process`, `remove_entry` |
| Scheduling simulation | `src/scheduler/scheduler.c` | `simulate`, `run_turn` |
| One algorithm | `src/scheduler/sjf.c` | `shorter_burst` |
| CPU cycle | `src/cpu/interpreter.c` | `cpu_step`, `execute` |
| Assembler | `src/cpu/assembler.c` | `run_pass`, `parse_instruction` |
| Interrupts and context switch | `src/kernel/execution.c` | `run_until_done`, `handle_interrupt`, `dispatch` |
| Address translation | `src/memory/mmu.c` | `mmu_translate` |
| Page fault | `src/memory/mmu.c` | `mmu_load_page`, `evict` |
| FIFO, LRU, Optimal | `src/memory/replacement.c` | `replacement_choose_victim`, `choose_optimal` |
| Files | `src/filesystem/filesystem.c` | `fs_name_is_valid`, `fs_write` |

The most important structs are `Kernel` (all state), `PCB` (one process),
`CpuContext` (what a context switch saves), `AddressSpace` (one process's memory)
and `SchedPolicy` (one scheduling algorithm).

If you prepare only one file, take `src/kernel/execution.c`. It is where the CPU,
scheduling, interrupts and memory meet.

## 3. Easy questions

**1. What is the difference between a program and a process here?**
A program is a file such as `calculator.asm`, or the `Program` struct made from
it. A process is a running instance: a `PCB` with its own PID, state, registers
and memory. Running the same file twice gives two independent processes.

**2. What is a process compared with a thread?**
Threads of one process share its address space; processes do not share theirs.
MiniOS has processes only. Each PCB has its own `AddressSpace` and one
`CpuContext`. Threads would need several contexts for one address space.

**3. What is in your PCB?**
PID, name, state, priority and arrival time; the program and address space; the
saved CPU context; timing data such as `cpu_time`, `io_time` and `first_run`; and
how the process ended, including the fault and its source line.

**4. Which process states are there?**
NEW, READY, RUNNING, WAITING and TERMINATED. READY means it could run but another
process has the CPU. WAITING means it could not run even if the CPU were free,
because its I/O has not finished.

**5. How do you prevent an illegal state change?**
States change only through `pcb_set_state()`, which checks
`transition_allowed()`. WAITING to RUNNING, for instance, returns
`MINIOS_ERR_STATE`. A test tries all 25 combinations.

**6. What is a context switch?**
Saving the CPU state of one process and loading that of another. Here
`cpu_save_context()` copies the program counter, five registers and the zero flag
into the PCB, and `cpu_load_context()` copies another PCB's values back.

**7. What does an interrupt do in MiniOS?**
It makes the kernel take over from the running program. There are five types:
timer, termination, I/O, software and page fault. They are simulated: a queue of
structs, not hardware signals.

**8. What are the steps of the instruction cycle?**
Fetch copies the instruction at the PC into the instruction register. Decode
checks it and reads its operands. Execute does the work. Then the PC moves to the
next instruction or the jump target. See `cpu_step()`.

**9. What is a page, and what is a frame?**
A page is a fixed-size piece of virtual memory; a frame is a place of the same
size in physical memory. Both are 256 bytes by default. The page table records
which frame holds which page.

**10. Translate virtual address 700 with 256-byte pages.**
Page 700 / 256 = 2, offset 700 % 256 = 188. If page 2 is in frame 5, the physical
address is 5 × 256 + 188 = 1468.

**11. What is a page fault?**
An access to a page that belongs to the process but is not in physical memory.
It is not an error: the page is loaded and the instruction runs again. An address
that does not belong to the process is a different case, and ends the program.

**12. Explain FCFS, SJF and Round Robin in a sentence each.**
FCFS runs processes to completion in order of arrival. SJF, when the CPU becomes
free, picks the shortest declared burst among those that have arrived. Round
Robin gives each process at most one quantum and then puts it at the back of the
queue.

**13. Is a smaller priority number more or less important?**
More important: 1 is the highest and 10 the lowest. There is no universal
standard, so it is written down in `pcb.h` and in the documentation.

**14. How are files stored?**
As real files in the `storage/` directory, so they survive a restart. MiniOS
accepts only names, never paths.

## 4. Intermediate questions

**15. Walk me through a timer interrupt.**
After each instruction `run_instruction()` increases `slice_used`. When it
reaches the quantum, `raise_clock_interrupts()` queues a timer interrupt.
`handle_interrupt()` saves the context and calls `handle_timer()`. If another
process is ready, the current one becomes READY and goes to the back of the
queue, and the main loop dispatches the next. If nobody is waiting, it continues.

**16. How does a process wait for I/O without blocking the others?**
`IO 6` causes a software interrupt. The handler stores `wake_time` = now + 6 and
moves the process to WAITING, which frees the CPU. When the clock reaches
`wake_time`, an I/O interrupt moves it back to READY.

**17. What happens if every process is waiting?**
The CPU is idle. The loop does not count tick by tick: `idle_until()` moves the
clock to the earliest `wake_time` and records those ticks as idle.

**18. What are the formulas for turnaround, waiting and response time?**
Turnaround = completion - arrival. Waiting = turnaround - burst. Response = first
run - arrival. For real programs, waiting also subtracts I/O time, because a
process blocked on I/O is not waiting for the CPU.

**19. Why does Round Robin look worse than FCFS in your comparison?**
In the example its average waiting time is 9.75 against 5.75. Processes take
turns, so most of them finish late. But average response time is 2.00 against
5.75, and that is what makes an interactive system feel fast.

**20. How do you choose the quantum?**
If it is very large, Round Robin becomes FCFS; a test checks that. If it is very
small, there are many context switches. In MiniOS they cost no time, so a quantum
of 1 looks better than it would on real hardware.

**21. When does preemptive priority scheduling interrupt a process?**
Only when a process with a strictly higher priority arrives. For equal
priorities the earlier arrival wins, so the running process keeps the CPU.

**22. Can a process starve?**
Yes, in the SJF and priority simulations: a steady stream of better candidates
would keep one waiting. The usual cure is ageing, which raises the priority of
processes that wait long. MiniOS does not have it. `execute` uses Round Robin,
where every process gets a turn.

**23. Describe the steps of a page fault.**
The CPU stops the instruction before changing anything and returns
`TRAP_PAGE_FAULT`. The kernel saves the context. `mmu_load_page()` takes a free
frame or evicts a page, copies the missing page in and updates the page tables.
The context is restored, and the same instruction runs again.

**24. What is the dirty bit for?**
It tells whether a page changed since it was loaded. Only then must it be written
back when it is evicted; otherwise the copy in the backing store is still
correct. On a real disk that saves a slow write.

**25. How did you implement LRU?**
Every access gets the next number of a counter, stored for its frame. The victim
is the frame with the smallest number. That is exact LRU, found by a linear
search. Real hardware cannot store a number per access and approximates LRU, for
example with a reference bit and the clock algorithm.

**26. How are processes protected from each other?**
A program can only use virtual addresses, and they are looked up in its own page
table, which refers only to its own frames. There is no address it could write
that means another process's memory.

**27. Can a process read old data from a frame it receives?**
No. Loading a page overwrites the entire frame. A test writes a value in one
process, lets another use the same frame and checks that it reads zero.

**28. What kind of fragmentation do you have?**
Internal: 700 bytes need three pages, which wastes 68 bytes; `memory` shows it.
Physical memory has no external fragmentation because any frame suits any page.
Virtual memory can have it, since an allocation needs consecutive pages.

**29. Why does the assembler need two passes?**
Because of forward jumps. `JZ done` may come before the line `done:`. The first
pass records where each label is, and the second translates the instructions.

**30. How does the parser avoid a buffer overflow?**
It checks the length before copying anything. After that the output cannot be
longer than the input: quotes are dropped, and each token's terminator replaces
the blank after it. So a buffer of the maximum line length plus one is enough.

**31. How do you stop someone from reading files outside the storage directory?**
`fs_name_is_valid()` allows only letters, digits, `_`, `-` and `.`, with no dot at
either end. Without a slash or backslash, `../x` cannot be expressed. A list of
allowed characters is safer than a list of forbidden ones, because it fails
closed. Symbolic links are refused as well.

**32. How do you handle errors?**
Functions return a `MiniosStatus` and give results through pointers. The lower
modules do not print. The shell turns a status into a message, so the same code
can be used in tests.

## 5. Difficult questions

**33. Two interrupts are due on the same tick. What happens?**
The order is fixed. Interrupts caused by the instruction itself (termination or
software) are handled first, then I/O completions, then the timer. So a process
that has just blocked does not get a timer interrupt as well. And a process that
wakes up joins the queue before one that is preempted on the same tick.

**34. Why must the instruction restart after a page fault, and what makes that safe?**
The access did not happen, so continuing with the next instruction would lose
it. Restarting is safe because `execute()` performs the memory access before it
changes a register or the PC. `test_page_fault_restart()` checks that nothing
changed. An instruction that wrote part of its result first could not be
restarted so simply.

**35. Could that instruction cause a second page fault?**
Not here. An instruction accesses at most one word, a word must be aligned, and
page sizes are multiples of 4, so it lies in one page. Nothing else runs between
the load and the retry. On a CPU where one instruction uses several pages, there
must be enough frames for all of them, or it could fault forever.

**36. How do you know your scheduler is correct?**
In four ways. Small cases were calculated by hand. A second simulator in the
tests, which advances one tick at a time and shares no code, must agree on 2000
random workloads per algorithm. Real execution must finish 200 random sets of
programs at the same ticks as the simulation. And bugs planted on purpose had to
make the tests fail.

**37. What is Belady's anomaly? Can you show it?**
With FIFO, more frames can cause more page faults. `replacement 3
1,2,3,4,1,2,5,1,2,3,4,5` gives 9 and the same list with 4 frames gives 10. LRU
cannot do this: the pages it keeps with 3 frames are always a subset of those it
keeps with 4.

**38. Give an example where LRU is bad.**
Going round a loop that is slightly larger than memory. `page_walk.asm` visits
16 pages in order, twice. With two copies and 16 frames, every access faults,
because the page needed next is always the least recently used one.

**39. Your process table stores pointers. Why not an array of PCBs?**
Entries move when a terminated record is removed. The kernel's `current` pointer
and the ready queue refer to PCBs, so a PCB must keep its address. With an array
of structs those pointers would silently refer to another process. The cost is
one allocation per process.

**40. What order of operations matters when a process ends?**
Its frames must be released before its address space is freed, because the frame
table points to that address space. Otherwise a later eviction would write
through a dangling pointer. `kernel_terminate()` does it in the right order, also
when a waiting or ready process is killed.

**41. Why simulate the schedule on copies?**
So that a question like "what would SJF do?" changes nothing, and so that
`schedule compare` gives every algorithm the same starting point. In the copies
the owned pointers are set to NULL, because the original still owns that memory
and freeing it twice would be a serious bug.

**42. How do you deal with integer overflow?**
Signed overflow is undefined behaviour in C. `calculate()` works in 64 bits,
where no 32-bit operation can overflow, and then keeps the low 32 bits. Even
-2147483648 / -1 is safe. UndefinedBehaviorSanitizer checks this in the tests.

**43. How can you pause in the middle of execution without changing the result?**
The pause happens only between two instructions, and everything that matters is
kernel state: the clock, the used part of the quantum, the ready queue and the
CPU. The next `execute` simply continues the loop. A test pauses after every tick
and compares the event log with a run without pauses; they are identical.

**44. What would be needed to make this a real kernel?**
Boot code, privilege levels, real interrupt handlers in assembly, a hardware
timer, page tables in the format of the CPU, and drivers. The logic of the
scheduler, the state machine and page replacement would survive. The simulated
CPU would disappear, because the hardware would do that job.

## 6. Design trade-offs

**45. Why a table of function pointers for commands?**
Name, usage, argument limits and handler are together in one row, and `help` and
the dispatcher use the same row. A chain of `if` statements would repeat this
information and drift apart. The search is linear, which does not matter for 30
commands.

**46. Why does the CPU not know about processes or pages?**
`cpu_step()` gets memory through two function pointers and reports what it needs
as a trap. So the CPU tests use a plain 256-byte array instead of an MMU, and
paging was added later with few changes to the interpreter. This also mirrors
hardware, where the CPU does not know what a process is.

**47. Why one scheduling engine and not five functions?**
The five algorithms differ only in which process goes first and when it may be
interrupted. A policy is a comparison function and two flags. The clock, queue
and metrics exist once and are tested once.

**48. Why arrays and linear searches instead of better data structures?**
The process table has at most 64 entries, so a hash table would add code and no
visible speed. For thousands of processes I would use a hash table for PIDs and a
heap for wake-up times. The weakest spot now is the search for a free frame or a
victim, up to 1024 frames per page fault.

**49. Why are instructions not stored in paged memory?**
To keep page faults easy to follow: every one comes from a `LOAD` or `STORE` that
you can see in the program. The cost is realism, because in a real system code is
paged too. Changing it would mean encoding instructions as bytes and fetching
them through the MMU.

**50. Why does `write` use a temporary file?**
Opening a file for writing empties it first. If the disk is then full, both
versions are lost. Writing a temporary file and renaming it means that readers
see either the old or the new contents. `append` does not do this: if it fails,
part of the new text may have been added, but nothing old is lost.

**51. Why is `Kernel` one large struct?**
Its lifetime is then trivial: one init, one destroy, no globals, and tests can
create as many kernels as they like. It includes 64 KB for the largest possible
physical memory, so changing the memory size cannot fail. The drawback is that
every function with a `Kernel *` could touch everything; the module interfaces
limit that by convention, not by force.

## 7. Debugging scenarios

**52. A program prints the wrong result, but only when others run too. Where do you look?**
At the context switch: something is not saved or restored. I would run
`execute 1` to switch after every instruction and compare `registers` with a run
of the program alone. The zero flag is easily forgotten, because it matters only
if the switch falls between `CMP` and the jump. `test_context_and_data_isolation`
covers this with quantums 1 to 7.

**53. Data is wrong only when memory is small. What do you suspect?**
Eviction. Either a changed page was not marked dirty, or it was not written back.
I would use `memory config 256 256`, so that one frame makes nearly every access
fault, and then follow one page in `logs`.

**54. How would you find a memory leak?**
`make valgrind` or `make sanitize` prints the call stack of the lost allocation.
In this project the first suspects are the error paths of `process_create_program`
and `run_program`, because the program's owner depends on whether they succeed.

**55. The simulator crashes with a segmentation fault. What do you do?**
Build the default debug version, run `gdb build/linux-debug/minios` and use `run`
and `bt` to see the call stack, then `print *kernel->current`. If the cause is an
earlier memory error, AddressSanitizer usually reports it where it happened and
not where it crashed.

**56. Tell me about a real problem you had with portability.**
There were several. MinGW's `snprintf` rejected its own `PRIu64` format under
strict warnings. A test compared a double exactly and failed on 32-bit Windows,
where the x87 unit keeps extra precision. And creating a file where a directory
exists returns a different error code on Windows. All three were found because
every phase was tested on both systems.

**57. `execute` never returns. What could cause it, and what prevents it?**
Not an endless program, because `execute` stops after its tick limit. It would
have to be a tick in which time does not advance. Every pass of the loop either
executes an instruction or moves the clock to a later wake-up. An `IO 0` would
break that rule, which is one reason why the CPU treats it as a fault.

### And one about yourself

**"Did you use AI tools for this?"** Answer truthfully; the commit history names a
co-author. What counts is that you can explain the design, defend the trade-offs
and change the code. Before the interview, make a small change on your own, such
as a new instruction (`AND`, or `JG`) with its test, and be ready to describe it.

## 8. Numbers and rules to remember

| Item | Value |
|---|---|
| Process table | 64 records; PIDs from 101, never reused |
| Priority | 1 highest, 10 lowest, default 5 |
| Default quantum | 2 ticks |
| Instruction set | 15 instructions; R1 to R4, ACC, zero flag |
| Program size | 256 instructions |
| Default physical memory | 4096 bytes, 16 frames of 256 bytes |
| Virtual memory | 4096 bytes per process |
| Default page replacement | LRU |
| File size | up to 65536 bytes |
| Ties in scheduling | earlier arrival, then lower PID |
| Order on one tick | termination or software, I/O, timer |

**Limitations to admit freely:** context switches and page faults cost no time;
instructions are not paged; there is no TLB; `execute` offers only Round Robin;
there are no threads, no synchronisation and no communication between processes;
files have no directories or permissions.
