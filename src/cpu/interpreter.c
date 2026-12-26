/* The fetch-decode-execute cycle; declared in cpu.h. */
#include "cpu/cpu.h"

/* Operands after decoding: values are read, addresses are worked out. */
typedef struct Decoded {
    int32_t values[INSTRUCTION_MAX_OPERANDS]; /* registers, numbers, targets */
    int32_t *memory; /* the word named by a memory operand, if there is one */
} Decoded;

static CpuTrap trap(CpuTrapType type, int32_t value)
{
    return (CpuTrap){ type, value, FAULT_NONE };
}

static CpuTrap fault_trap(CpuFault fault)
{
    return (CpuTrap){ TRAP_FAULT, 0, fault };
}

static CpuFault fetch(Cpu *cpu, const Program *program)
{
    int pc = cpu->context.pc;
    if (pc < 0 || pc >= program->count)
        return FAULT_PC_OUT_OF_RANGE;
    cpu->ir = program->code[pc];
    cpu->ir_loaded = true;
    return FAULT_NONE;
}

static CpuFault decode(const Cpu *cpu, int32_t *data, Decoded *out)
{
    const Instruction *ir = &cpu->ir;
    if (!instruction_is_valid(ir))
        return FAULT_BAD_INSTRUCTION;

    *out = (Decoded){ { 0 }, NULL };
    for (int i = 0; i < opcode_operand_count(ir->opcode); i++) {
        Operand operand = ir->operands[i];
        bool uses_register = operand.kind == OPERAND_REGISTER ||
                             operand.kind == OPERAND_INDIRECT;
        int32_t value = uses_register ? cpu->context.registers[operand.value]
                                      : operand.value;
        if (operand.kind == OPERAND_DIRECT || operand.kind == OPERAND_INDIRECT) {
            if (value < 0 || value >= CPU_DATA_WORDS * CPU_WORD_SIZE ||
                value % CPU_WORD_SIZE != 0)
                return FAULT_BAD_ADDRESS;
            out->memory = &data[value / CPU_WORD_SIZE];
        } else {
            out->values[i] = value;
        }
    }
    return FAULT_NONE;
}

/*
 * Results that do not fit in 32 bits wrap around, as on most real CPUs. The
 * 64-bit calculation cannot overflow, which avoids undefined behaviour in C;
 * GCC defines the final narrowing as keeping the low 32 bits.
 */
static int32_t calculate(Opcode opcode, int64_t a, int64_t b)
{
    int64_t result = 0;
    switch (opcode) {
    case OP_ADD: result = a + b; break;
    case OP_SUB: result = a - b; break;
    case OP_MUL: result = a * b; break;
    case OP_DIV: result = a / b; break; /* rounds towards zero */
    default: break;
    }
    return (int32_t)result;
}

static CpuTrap execute(Cpu *cpu, const Decoded *decoded)
{
    CpuContext *context = &cpu->context;
    Opcode opcode = cpu->ir.opcode;
    /* Meaningful only when the first operand is a register. */
    int destination = cpu->ir.operands[0].value;
    const int32_t *values = decoded->values;
    int next_pc = context->pc + 1;
    CpuTrap result = trap(TRAP_NONE, 0);

    switch (opcode) {
    case OP_LOAD:
        context->registers[destination] =
            decoded->memory != NULL ? *decoded->memory : values[1];
        break;
    case OP_STORE:
        *decoded->memory = values[0];
        break;
    case OP_DIV:
        if (values[2] == 0)
            return fault_trap(FAULT_DIVIDE_BY_ZERO);
        /* fall through */
    case OP_ADD:
    case OP_SUB:
    case OP_MUL: {
        /* The accumulator receives every arithmetic result, and the
         * destination register gets a copy. */
        int32_t value = calculate(opcode, values[1], values[2]);
        context->registers[REG_ACC] = value;
        context->registers[destination] = value;
        context->zero = value == 0;
        break;
    }
    case OP_MOV:
        context->registers[destination] = values[1];
        break;
    case OP_CMP:
        context->zero = values[0] == values[1];
        break;
    case OP_JMP:
        next_pc = values[0];
        break;
    case OP_JZ:
        if (context->zero)
            next_pc = values[0];
        break;
    case OP_JNZ:
        if (!context->zero)
            next_pc = values[0];
        break;
    case OP_PRINT:
        result = trap(TRAP_PRINT, values[0]);
        break;
    case OP_IO:
        if (values[0] < 1 || values[0] > CPU_MAX_IO_TICKS)
            return fault_trap(FAULT_BAD_IO_TICKS);
        result = trap(TRAP_IO, values[0]);
        break;
    case OP_NOP:
        break;
    case OP_HALT:
        result = trap(TRAP_HALT, 0);
        break;
    case OPCODE_COUNT: /* not an opcode; rejected by decode() */
        return fault_trap(FAULT_BAD_INSTRUCTION);
    }

    context->pc = next_pc;
    return result;
}

CpuTrap cpu_step(Cpu *cpu, const Program *program, int32_t *data)
{
    CpuFault fault = fetch(cpu, program);
    if (fault != FAULT_NONE)
        return fault_trap(fault);

    Decoded decoded;
    fault = decode(cpu, data, &decoded);
    if (fault != FAULT_NONE)
        return fault_trap(fault);

    return execute(cpu, &decoded);
}
