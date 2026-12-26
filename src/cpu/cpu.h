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
    FAULT_BAD_ADDRESS, /* misaligned, or not allocated to the program */
    FAULT_BAD_IO_TICKS
} CpuFault;

typedef enum CpuTrapType {
    TRAP_NONE,  /* carry on with the next instruction */
    TRAP_PRINT, /* system call: print `value` */
    TRAP_IO,    /* system call: wait `value` ticks for I/O */
    TRAP_HALT,  /* the program ended */
    TRAP_FAULT, /* the program did something illegal; see `fault` */
    TRAP_PAGE_FAULT /* address `value` is not in memory: load its page, then
                     * execute the same instruction again */
} CpuTrapType;

typedef struct CpuTrap {
    CpuTrapType type;
    int32_t value;
    CpuFault fault;
} CpuTrap;

typedef enum CpuMemoryResult {
    CPU_MEMORY_OK,
    CPU_MEMORY_PAGE_FAULT,
    CPU_MEMORY_INVALID
} CpuMemoryResult;

/* The CPU's connection to memory. It passes on virtual addresses and does not
 * know how they are translated. */
typedef struct CpuMemory {
    void *context; /* handed to both functions */
    CpuMemoryResult (*read)(void *context, int32_t address, int32_t *value);
    CpuMemoryResult (*write)(void *context, int32_t address, int32_t value);
} CpuMemory;

void cpu_init(Cpu *cpu);

void cpu_save_context(const Cpu *cpu, CpuContext *out);
void cpu_load_context(Cpu *cpu, const CpuContext *context);

/*
 * Fetch, decode and execute one instruction. After TRAP_FAULT or
 * TRAP_PAGE_FAULT, registers and memory are unchanged and the program counter
 * is still at the same instruction.
 */
CpuTrap cpu_step(Cpu *cpu, const Program *program, const CpuMemory *memory);

/* Explanation of a fault; never returns NULL. */
const char *cpu_fault_text(CpuFault fault);

#endif
