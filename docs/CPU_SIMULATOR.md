# The simulated CPU and its interrupts

Everything here is software. MiniOS programs are written for an invented
instruction set, and no host CPU feature or hardware interrupt is involved.

## Components

| Part | In the code |
|---|---|
| Program counter (PC) | `CpuContext.pc`: index of the next instruction, from 0 |
| Instruction register (IR) | `Cpu.ir`: last instruction fetched |
| R1 to R4 | `CpuContext.registers`: 32-bit signed values |
| Accumulator (ACC) | Receives every arithmetic result; can be used like any register |
| Zero flag | Set when an arithmetic result is 0, or when CMP finds equal values |
| Clock | `Kernel.clock_ticks`: one tick per instruction |

`CpuContext` holds exactly what must be saved to resume a program.

## Program files

One instruction per line, in a file in `programs/`.

```asm
; Factorial of 5
        LOAD R1, 5
        LOAD R2, 1
loop:   MUL R2, R2, R1
        SUB R1, R1, 1     ; sets the zero flag when R1 reaches 0
        JNZ loop
        PRINT R2
        HALT
```

- `;` or `#` starts a comment. `name:` defines a label.
- Mnemonics and register names may be upper or lower case. Labels are
  case-sensitive.
- Limits: 256 instructions, 64 labels, 200 characters per line.
- Mistakes are reported with their line number, and nothing is loaded.

## Instruction reference

`a` and `b` are a register or a number. `m` is `[address]` or `[Rn]`.

| Instruction | Effect | Zero flag |
|---|---|---|
| `LOAD Rd, a` or `LOAD Rd, m` | Rd = value | unchanged |
| `STORE Rs, m` | memory = Rs | unchanged |
| `ADD Rd, a, b` | Rd = ACC = a + b | set from result |
| `SUB Rd, a, b` | Rd = ACC = a - b | set from result |
| `MUL Rd, a, b` | Rd = ACC = a × b | set from result |
| `DIV Rd, a, b` | Rd = ACC = a / b, rounded towards zero | set from result |
| `MOV Rd, a` | Rd = a | unchanged |
| `CMP a, b` | compare only | set if equal |
| `JMP t` | continue at t | unchanged |
| `JZ t`, `JNZ t` | jump if the flag is set, or not set | unchanged |
| `PRINT a` | system call: print a | unchanged |
| `IO a` | system call: wait a ticks, 1 to 1000000 | unchanged |
| `NOP` | nothing | unchanged |
| `HALT` | end the program | unchanged |

`t` is a label or an instruction number. Results that do not fit in 32 bits wrap
around.

**Data memory.** Each process has 4096 private bytes, zeroed at the start.
Addresses count bytes and each value takes 4, so valid addresses are 0, 4, 8, up
to 4092. They are virtual addresses, translated by the MMU; see
[MEMORY_MANAGEMENT.md](MEMORY_MANAGEMENT.md). Code is stored
separately and cannot be read or changed by programs.

## Fetch, decode, execute

`cpu_step()` in `src/cpu/interpreter.c` runs one instruction:

1. **Fetch:** check the PC and copy the instruction into the IR.
2. **Decode:** check the instruction, read its registers and work out addresses.
3. **Execute:** access memory, change registers or the flag.
4. **Update the PC:** next instruction, or the jump target.

The assembler has already turned the text into structs, so decoding means
reading operands, not unpacking bits.

If any step finds a problem, registers and memory stay as they were and the PC
stays at that instruction. The faults are: PC outside the program (often a
missing HALT), invalid instruction, division by zero, invalid address, and
invalid I/O duration.

A **page fault** is different: nothing is wrong with the program. It also leaves
everything unchanged, but the kernel then loads the page and the same
instruction runs again.

## Interrupts

| Type | Raised when | Handler |
|---|---|---|
| Software | PRINT or IO is executed | prints, or moves the process to WAITING |
| Termination | HALT is executed or a fault occurs | ends the process, frees its program and memory |
| Page fault | an instruction needs a page that is not in memory | loads the page; the instruction runs again |
| I/O | a waiting process's time is up | moves it to READY |
| Timer | the process has used its quantum | moves it to READY if another is ready; otherwise it continues |

```mermaid
flowchart TD
    A{CPU free and<br/>a process ready?} -- yes --> B[Dispatch: restore its context]
    A -- no --> C
    B --> C[Execute one instruction, clock + 1]
    C --> D[Raise interrupts caused by it]
    D --> E[Save context, identify type, run handler]
    E --> F{Still RUNNING?}
    F -- yes --> G[Restore context]
    F -- no --> A
    G --> A
```

If every program is waiting, the clock jumps to the next wake-up, and those ticks
are counted as idle.

Several interrupts can fall on the same tick. A page fault is handled while its
instruction is still running. After that the order is software or termination,
then I/O, then the timer. So:

- a process that has just blocked or ended gets no timer interrupt;
- a process that wakes up joins the queue ahead of one preempted at that tick,
  the same rule as for arrivals in [SCHEDULING.md](SCHEDULING.md).

A context switch is counted when the CPU goes to a different process than the
one that ran last. Switching takes no simulated time.

## Example trace

Two programs, quantum 2. This is checked by `test_interrupt_sequence()` in
`tests/test_execution.c`.

- P101: `ADD R1, R1, 1`, `IO 3`, `PRINT R1`, `HALT`
- P102: `NOP`, `NOP`, `NOP`, `HALT`

| Tick | Event |
|---|---|
| 0 | P101 dispatched |
| 2 | Software interrupt: P101 waits until tick 5. P102 dispatched |
| 4 | Timer interrupt: P102 continues, as nothing else is ready |
| 5 | I/O interrupt: P101 becomes READY |
| 6 | Termination interrupt: P102 halted. P101 dispatched at PC 2 |
| 7 | Software interrupt: P101 prints 1, so R1 survived the switch |
| 8 | Termination interrupt: P101 halted |

At tick 6, P102's second quantum also ran out, but no timer interrupt occurs
because HALT was handled first.

## Endless programs

`execute` stops after a tick limit (10000 by default). This is a pause between
two instructions: the running process stays RUNNING, its registers can be
inspected, and the next `execute` continues as if nothing had happened. Use
`kill` to end the program.
