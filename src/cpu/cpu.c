#include "cpu/cpu.h"

#include <string.h>

void cpu_init(Cpu *cpu)
{
    memset(cpu, 0, sizeof *cpu);
    cpu->state = CPU_IDLE;
}

void cpu_save_context(const Cpu *cpu, CpuContext *out)
{
    *out = cpu->context;
}

void cpu_load_context(Cpu *cpu, const CpuContext *context)
{
    cpu->context = *context;
}

const char *cpu_fault_text(CpuFault fault)
{
    switch (fault) {
    case FAULT_NONE:            return "no fault";
    case FAULT_PC_OUT_OF_RANGE: return "ran past the end of the program (missing HALT?)";
    case FAULT_BAD_INSTRUCTION: return "invalid instruction";
    case FAULT_DIVIDE_BY_ZERO:  return "division by zero";
    case FAULT_BAD_ADDRESS:     return "invalid memory address";
    case FAULT_BAD_IO_TICKS:    return "invalid I/O duration";
    }
    return "unknown fault";
}
