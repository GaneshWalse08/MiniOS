#include "cpu/instructions.h"

#include <stdio.h>
#include <string.h>

/* Shorthand for the table below. */
enum {
    REG = OPERAND_REGISTER,
    VAL = OPERAND_REGISTER | OPERAND_IMMEDIATE,
    MEM = OPERAND_DIRECT | OPERAND_INDIRECT,
    TGT = OPERAND_TARGET
};

typedef struct OpcodeSpec {
    const char *name;
    int operand_count;
    int kinds[INSTRUCTION_MAX_OPERANDS];
} OpcodeSpec;

static const OpcodeSpec specs[OPCODE_COUNT] = {
    [OP_LOAD]  = { "LOAD",  2, { REG, VAL | MEM, 0 } },
    [OP_STORE] = { "STORE", 2, { REG, MEM, 0 } },
    [OP_ADD]   = { "ADD",   3, { REG, VAL, VAL } },
    [OP_SUB]   = { "SUB",   3, { REG, VAL, VAL } },
    [OP_MUL]   = { "MUL",   3, { REG, VAL, VAL } },
    [OP_DIV]   = { "DIV",   3, { REG, VAL, VAL } },
    [OP_MOV]   = { "MOV",   2, { REG, VAL, 0 } },
    [OP_CMP]   = { "CMP",   2, { VAL, VAL, 0 } },
    [OP_JMP]   = { "JMP",   1, { TGT, 0, 0 } },
    [OP_JZ]    = { "JZ",    1, { TGT, 0, 0 } },
    [OP_JNZ]   = { "JNZ",   1, { TGT, 0, 0 } },
    [OP_PRINT] = { "PRINT", 1, { VAL, 0, 0 } },
    [OP_IO]    = { "IO",    1, { VAL, 0, 0 } },
    [OP_NOP]   = { "NOP",   0, { 0, 0, 0 } },
    [OP_HALT]  = { "HALT",  0, { 0, 0, 0 } },
};

static bool opcode_is_valid(Opcode opcode)
{
    return (int)opcode >= 0 && (int)opcode < OPCODE_COUNT;
}

const char *opcode_name(Opcode opcode)
{
    return opcode_is_valid(opcode) ? specs[opcode].name : "?";
}

int opcode_operand_count(Opcode opcode)
{
    return specs[opcode].operand_count;
}

int opcode_operand_kinds(Opcode opcode, int position)
{
    return specs[opcode].kinds[position];
}

const char *register_name(int number)
{
    static const char *const names[REGISTER_COUNT] = { "R1", "R2", "R3", "R4", "ACC" };
    return names[number];
}

bool instruction_is_valid(const Instruction *instruction)
{
    if (!opcode_is_valid(instruction->opcode))
        return false;

    const OpcodeSpec *spec = &specs[instruction->opcode];
    for (int i = 0; i < spec->operand_count; i++) {
        const Operand *operand = &instruction->operands[i];
        if ((operand->kind & spec->kinds[i]) == 0)
            return false;
        bool names_register = operand->kind == OPERAND_REGISTER ||
                              operand->kind == OPERAND_INDIRECT;
        if (names_register && (operand->value < 0 || operand->value >= REGISTER_COUNT))
            return false;
    }
    return true;
}

void instruction_format(const Instruction *instruction,
                        char text[INSTRUCTION_TEXT_SIZE])
{
    const OpcodeSpec *spec = &specs[instruction->opcode];
    snprintf(text, INSTRUCTION_TEXT_SIZE, "%s", spec->name);

    for (int i = 0; i < spec->operand_count; i++) {
        const Operand *operand = &instruction->operands[i];
        int value = (int)operand->value;
        char part[16];
        if (operand->kind == OPERAND_REGISTER)
            snprintf(part, sizeof part, "%s", register_name(value));
        else if (operand->kind == OPERAND_INDIRECT)
            snprintf(part, sizeof part, "[%s]", register_name(value));
        else if (operand->kind == OPERAND_DIRECT)
            snprintf(part, sizeof part, "[%d]", value);
        else
            snprintf(part, sizeof part, "%d", value);

        size_t used = strlen(text);
        snprintf(text + used, INSTRUCTION_TEXT_SIZE - used, "%s%s",
                 i == 0 ? " " : ", ", part);
    }
}
