/*
 * The MiniOS instruction set: opcodes, operands and the format of each
 * instruction. docs/CPU_SIMULATOR.md describes what each one does.
 */
#ifndef MINIOS_CPU_INSTRUCTIONS_H
#define MINIOS_CPU_INSTRUCTIONS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PROGRAM_MAX_INSTRUCTIONS 256
#define INSTRUCTION_MAX_OPERANDS 3
#define INSTRUCTION_TEXT_SIZE    64 /* enough for any formatted instruction */

typedef enum Opcode {
    OP_LOAD, OP_STORE, OP_ADD, OP_SUB, OP_MUL, OP_DIV, OP_MOV, OP_CMP,
    OP_JMP, OP_JZ, OP_JNZ, OP_PRINT, OP_IO, OP_NOP, OP_HALT,
    OPCODE_COUNT
} Opcode;

enum { REG_R1, REG_R2, REG_R3, REG_R4, REG_ACC, REGISTER_COUNT };

/* Bit flags, so that a set of permitted kinds fits in one integer. */
typedef enum OperandKind {
    OPERAND_NONE = 0,
    OPERAND_REGISTER = 1,  /* R1      value = register number */
    OPERAND_IMMEDIATE = 2, /* 10      value = the number */
    OPERAND_DIRECT = 4,    /* [20]    value = data address */
    OPERAND_INDIRECT = 8,  /* [R1]    value = register holding the address */
    OPERAND_TARGET = 16    /* loop    value = instruction index */
} OperandKind;

typedef struct Operand {
    OperandKind kind;
    int32_t value;
} Operand;

typedef struct Instruction {
    Opcode opcode;
    Operand operands[INSTRUCTION_MAX_OPERANDS]; /* unused ones are NONE */
    int line; /* line in the source file, for error messages */
} Instruction;

typedef struct Program {
    Instruction code[PROGRAM_MAX_INSTRUCTIONS];
    int count;
} Program;

/* Mnemonic of an opcode, or "?" if it is not a valid opcode. */
const char *opcode_name(Opcode opcode);

/* Number of operands a valid opcode takes. */
int opcode_operand_count(Opcode opcode);

/* Set of OperandKind flags a valid opcode permits at a position. */
int opcode_operand_kinds(Opcode opcode, int position);

/* Name of a valid register number. */
const char *register_name(int number);

/* Check opcode, operand kinds and register numbers. */
bool instruction_is_valid(const Instruction *instruction);

/* Write assembly text such as "ADD R3, R1, R2"; must be a valid instruction. */
void instruction_format(const Instruction *instruction,
                        char text[INSTRUCTION_TEXT_SIZE]);

#endif
