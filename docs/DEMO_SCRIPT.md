# Demonstrating MiniOS in 5 to 10 minutes

Build before the meeting and start MiniOS in the project directory. Use a wide
terminal window. The same commands run without typing with
`make demo DEMO=full_session`; have its output ready as a backup.

## 0. Introduction (30 seconds)

> "MiniOS is an operating system simulator in C. It is not a kernel: it runs as a
> normal program and simulates a CPU, memory and interrupts, plus the operating
> system that manages them. I can show a program running, being interrupted and
> causing page faults."

## 1. Processes and context switches (2 to 3 minutes)

```
run calculator.asm
run io_wait.asm
run divide_by_zero.asm
ps
execute 3 8
ps
```

- `execute 3 8` means quantum 3, pause after 8 ticks. `ps` now shows processes in
  different states *in the middle of execution*.

```
registers
logs 12
```

- Walk through the log: dispatch, timer interrupt, context switch, software
  interrupt.
- Point out that registers are saved in the PCB and restored, not just reported.

```
execute 3
```

- The factorial prints 120 although it was interrupted many times.
- Dividing by zero ended one process and none of the others.

## 2. Virtual memory (2 minutes)

```
memory config 1024 256
run page_walk.asm
run page_walk.asm
execute 5 40
page-table 104
translate 104 0
execute 5
memory
```

- There are 4 frames, but the two programs use 32 pages.
- Both use the same virtual addresses and still print the correct sum, 120.
- Explain a page fault: trap, evict, write back if dirty, load, run the *same
  instruction* again.

## 3. Scheduling (1 to 2 minutes)

```
run P1 5 2 0
run P2 3 1 1
run P3 8 3 2
run P4 6 2 3
schedule rr 2
schedule compare 2
```

- These are exercises with a declared burst, not programs.
- Round Robin has the worst waiting time (9.75) and the best response time
  (2.00). Explain why.

## 4. Page replacement (1 minute)

```
replacement 3 7,0,1,2,0,3,0,4,2,3,0,3,2,1,2,0,1,7,0,1
```

- 15, 12 and 9 faults. Optimal needs the future, so it is only a yardstick.

## 5. Files (30 seconds)

```
create hello.txt
write hello.txt "Hello from MiniOS."
exit
```

Start MiniOS again and enter `read hello.txt`: the file survived. Then try
`read ../README.md` to show that names cannot leave the storage directory.

## 6. Close (30 seconds)

> "What I trust most is the testing. The scheduler and the real execution engine
> are separate code, and a test checks that they finish every process at the same
> tick. The main limitation is that it is a simulator: context switches and page
> faults cost no time."

## If there are only five minutes

Do sections 1 and 2, then `schedule compare 2` after adding the four exercises.

## Likely follow-up requests

| They ask | Do this |
|---|---|
| "Show me the context switch in the code" | `dispatch()` and `handle_interrupt()` in `src/kernel/execution.c` |
| "Run it one instruction at a time" | `execute 2 1`, then `registers`, repeatedly |
| "What if a program never ends?" | `run infinite_loop.asm`, `execute 2 100`, `ps`, `kill` |
| "Show me a test" | `test_interrupt_sequence()` in `tests/test_execution.c` |
| "How do you add a command?" | one handler and one row in `src/shell/commands.c` |
