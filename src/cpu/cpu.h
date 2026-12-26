/*
 * The simulated CPU and its fetch-decode-execute cycle.
 *
 * The CPU knows nothing about processes. It runs one instruction at a time
 * and reports, as a CpuTrap, anything that needs the operating system.
 */
#ifndef MINIOS_CPU_CPU_H
#define MINIOS_CPU_CPU_H

#include <stdbool.h>
#include <stdint.h>

#include "cpu/instructions.h"

/* Private data memory of a process. Addresses count bytes, and every value
 * takes 4 bytes, so valid addresses are 0, 4, 8, ... 252. */
#define CPU_WORD_SIZE  4
#define CPU_DATA_WORDS 64

/* Longest wait the IO instruction may ask for, in ticks. */
#define CPU_MAX_IO_TICKS 1000000

/* Everything that must be saved to resume a program later. */
typedef struct CpuContext {
    int pc; /* index of the next instruction */
    int32_t registers[REGISTER_COUNT];
    bool zero; /* zero flag: the last result or comparison was 0 */
} CpuContext;

typedef enum CpuState { CPU_IDLE, CPU_BUSY } CpuState;

typedef struct Cpu {
    CpuState state;
    CpuContext context;
    Instruction ir; /* instruction register: last instruction fetched */
    bool ir_loaded; /* false until the first fetch */
} Cpu;

typedef enum CpuFault {
    FAULT_NONE,
    FAULT_PC_OUT_OF_RANGE,
    FAULT_BAD_INSTRUCTION,
    FAULT_DIVIDE_BY_ZERO,
    FAULT_BAD_ADDRESS,
    FAULT_BAD_IO_TICKS
} CpuFault;

typedef enum CpuTrapType {
    TRAP_NONE,  /* carry on with the next instruction */
    TRAP_PRINT, /* system call: print `value` */
    TRAP_IO,    /* system call: wait `value` ticks for I/O */
    TRAP_HALT,  /* the program ended */
    TRAP_FAULT  /* the program did something illegal; see `fault` */
} CpuTrapType;

typedef struct CpuTrap {
    CpuTrapType type;
    int32_t value;
    CpuFault fault;
} CpuTrap;

void cpu_init(Cpu *cpu);

void cpu_save_context(const Cpu *cpu, CpuContext *out);
void cpu_load_context(Cpu *cpu, const CpuContext *context);

/*
 * Fetch, decode and execute one instruction. `data` has CPU_DATA_WORDS words.
 * On a fault, registers and data are unchanged and the program counter stays
 * at the offending instruction.
 */
CpuTrap cpu_step(Cpu *cpu, const Program *program, int32_t *data);

/* Explanation of a fault; never returns NULL. */
const char *cpu_fault_text(CpuFault fault);

#endif
