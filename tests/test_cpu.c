/* Tests for the assembler and for single instructions on the CPU. */
#include "test.h"

#include <limits.h>

#include "cpu/assembler.h"
#include "cpu/cpu.h"

static Cpu cpu;

/* A flat 256-byte memory standing in for the MMU. Reading address 128 reports
 * a missing page while page_missing is set. */
static int32_t data[64];
static bool page_missing;

static CpuMemoryResult check(int32_t address)
{
    if (address < 0 || address >= 256 || address % 4 != 0)
        return CPU_MEMORY_INVALID;
    return page_missing && address == 128 ? CPU_MEMORY_PAGE_FAULT : CPU_MEMORY_OK;
}

static CpuMemoryResult flat_read(void *context, int32_t address, int32_t *value)
{
    CpuMemoryResult result = check(address);
    if (result == CPU_MEMORY_OK)
        *value = ((int32_t *)context)[address / 4];
    return result;
}

static CpuMemoryResult flat_write(void *context, int32_t address, int32_t value)
{
    CpuMemoryResult result = check(address);
    if (result == CPU_MEMORY_OK)
        ((int32_t *)context)[address / 4] = value;
    return result;
}

static const CpuMemory memory = { data, flat_read, flat_write };
static int steps; /* taken by the last run() */

/* Assemble and run a program alone, from a fresh CPU, until it traps (PRINT
 * included) or 1000 instructions have run. */
static CpuTrap run(const char *source)
{
    Program *program = NULL;
    AsmError error;
    CpuTrap trap = { TRAP_NONE, 0, FAULT_NONE };
    cpu_init(&cpu);
    memset(data, 0, sizeof data);
    steps = 0;

    MiniosStatus status = assembler_assemble(source, &program, &error);
    CHECK(status == MINIOS_OK);
    if (status != MINIOS_OK) {
        printf("  line %d: %s\n", error.line, error.message);
        return trap;
    }
    while (trap.type == TRAP_NONE && steps < 1000) {
        trap = cpu_step(&cpu, program, &memory);
        steps++;
    }
    free(program);
    return trap;
}

static int prints(const char *source, int32_t expected)
{
    CpuTrap trap = run(source);
    return trap.type == TRAP_PRINT && trap.value == expected;
}

static int faults(const char *source, CpuFault expected)
{
    CpuTrap trap = run(source);
    return trap.type == TRAP_FAULT && trap.fault == expected;
}

static void test_instructions(void)
{
    CHECK(run("LOAD R1, 10\nLOAD R2, 20\nADD R3, R1, R2\nHALT").type == TRAP_HALT);
    CHECK(cpu.context.registers[REG_R1] == 10 && cpu.context.registers[REG_R2] == 20);
    CHECK(cpu.context.registers[REG_R3] == 30 && cpu.context.registers[REG_ACC] == 30);
    CHECK(cpu.context.registers[REG_R4] == 0);
    CHECK(cpu.context.pc == 4 && steps == 4);

    CHECK(prints("SUB R1, 5, 8\nPRINT R1", -3));
    CHECK(prints("MUL R1, -4, 6\nPRINT ACC", -24));
    CHECK(prints("DIV R1, 7, 2\nPRINT R1", 3));
    CHECK(prints("DIV R1, -7, 2\nPRINT R1", -3)); /* towards zero */
    CHECK(prints("MOV R1, 9\nMOV R2, R1\nMOV ACC, R2\nPRINT ACC", 9));
    CHECK(prints("NOP\nPRINT 5", 5));

    CpuTrap trap = run("LOAD R1, 7\nIO R1");
    CHECK(trap.type == TRAP_IO && trap.value == 7);
}

static void test_memory(void)
{
    CHECK(prints("LOAD R1, 42\nSTORE R1, [252]\nLOAD R2, [252]\nPRINT R2", 42));
    CHECK(data[63] == 42);
    CHECK(prints("LOAD R1, 8\nLOAD R2, 5\nSTORE R2, [R1]\nLOAD R3, [ 8 ]\nPRINT R3", 5));
    CHECK(faults("LOAD R1, [256]", FAULT_BAD_ADDRESS));
    CHECK(faults("LOAD R1, [-4]", FAULT_BAD_ADDRESS));
    CHECK(faults("LOAD R1, [2]", FAULT_BAD_ADDRESS)); /* not a multiple of 4 */
    CHECK(faults("LOAD R1, 2147483644\nSTORE R1, [R1]", FAULT_BAD_ADDRESS));
}

/* A page fault changes nothing, so the instruction can simply run again. */
static void test_page_fault_restart(void)
{
    static const char *const sources[] = { "LOAD R1, [128]\nHALT", "STORE R1, [128]\nHALT" };
    for (int i = 0; i < 2; i++) {
        Program *program = NULL;
        AsmError error;
        CHECK(assembler_assemble(sources[i], &program, &error) == MINIOS_OK);
        if (program == NULL)
            continue;
        cpu_init(&cpu);
        cpu.context.registers[REG_R1] = 5;
        data[32] = 77;
        page_missing = true;
        CpuTrap trap = cpu_step(&cpu, program, &memory);
        CHECK(trap.type == TRAP_PAGE_FAULT && trap.value == 128);
        CHECK(cpu.context.pc == 0 && cpu.context.registers[REG_R1] == 5 && data[32] == 77);
        page_missing = false;
        CHECK(cpu_step(&cpu, program, &memory).type == TRAP_NONE);
        CHECK(cpu.context.pc == 1);
        CHECK(cpu.context.registers[REG_R1] == (i == 0 ? 77 : 5));
        CHECK(data[32] == (i == 0 ? 77 : 5));
        free(program);
    }
}

static void test_flags_and_jumps(void)
{
    CHECK(prints("CMP 3, 3\nJZ yes\nPRINT 0\nyes: PRINT 1", 1));
    CHECK(prints("CMP 3, 4\nJZ yes\nPRINT 0\nyes: PRINT 1", 0));
    CHECK(prints("CMP 3, 4\nJNZ yes\nPRINT 0\nyes: PRINT 1", 1));
    CHECK(prints("CMP 3, 3\nJNZ yes\nPRINT 0\nyes: PRINT 1", 0));
    CHECK(prints("JMP 2\nPRINT 0\nPRINT 1", 1)); /* numeric target */
    /* MOV and LOAD leave the flag alone; arithmetic sets it. */
    CHECK(prints("CMP 1, 1\nMOV R1, 5\nLOAD R1, 5\nJZ yes\nPRINT 0\nyes: PRINT 1", 1));
    CHECK(prints("CMP 1, 1\nADD R1, 1, 1\nJZ yes\nPRINT 0\nyes: PRINT 1", 0));
    /* Backward jump: 1 + 2 + ... + 10. */
    CHECK(prints("LOAD R1, 10\nloop: ADD R2, R2, R1\nSUB R1, R1, 1\nJNZ loop\nPRINT R2", 55));
}

static void test_overflow_wraps(void)
{
    CHECK(prints("ADD R1, 2147483647, 1\nPRINT R1", INT32_MIN));
    CHECK(prints("SUB R1, -2147483648, 1\nPRINT R1", INT32_MAX));
    CHECK(prints("MUL R1, 65536, 65536\nPRINT R1", 0));
    CHECK(prints("DIV R1, -2147483648, -1\nPRINT R1", INT32_MIN));
}

static void test_faults(void)
{
    /* A fault changes nothing and leaves the PC on the instruction. */
    CHECK(faults("LOAD R1, 6\nDIV R1, R1, R2", FAULT_DIVIDE_BY_ZERO));
    CHECK(cpu.context.pc == 1 && cpu.context.registers[REG_R1] == 6);
    CHECK(cpu.context.registers[REG_ACC] == 0);
    CHECK(faults("NOP", FAULT_PC_OUT_OF_RANGE)); /* no HALT */
    CHECK(faults("IO 0", FAULT_BAD_IO_TICKS));
    CHECK(faults("IO -5", FAULT_BAD_IO_TICKS));
    CHECK(faults("IO 1000001", FAULT_BAD_IO_TICKS));
    CHECK(run("top: JMP top").type == TRAP_NONE && steps == 1000);
}

/* The CPU must stay safe even if it is given instructions that the assembler
 * would never produce. */
static void test_corrupt_instructions(void)
{
    static Program program;
    memset(&program, 0, sizeof program);
    program.count = 1;
    static const Instruction bad[] = {
        { (Opcode)99, { { OPERAND_NONE, 0 } }, 1 },
        { (Opcode)-1, { { OPERAND_NONE, 0 } }, 1 },
        { OPCODE_COUNT, { { OPERAND_NONE, 0 } }, 1 },
        { OP_PRINT, { { OPERAND_REGISTER, 5 } }, 1 },
        { OP_PRINT, { { OPERAND_REGISTER, -1 } }, 1 },
        { OP_PRINT, { { OPERAND_NONE, 0 } }, 1 },
        { OP_LOAD, { { OPERAND_REGISTER, 0 }, { OPERAND_INDIRECT, 77 } }, 1 },
        { OP_LOAD, { { OPERAND_IMMEDIATE, 0 }, { OPERAND_IMMEDIATE, 1 } }, 1 },
    };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        cpu_init(&cpu);
        program.code[0] = bad[i];
        CpuTrap trap = cpu_step(&cpu, &program, &memory);
        CHECK(trap.type == TRAP_FAULT && trap.fault == FAULT_BAD_INSTRUCTION);
    }

    /* A wild jump is caught by the next fetch. */
    cpu_init(&cpu);
    program.code[0] = (Instruction){ OP_JMP, { { OPERAND_TARGET, -7 } }, 1 };
    CHECK(cpu_step(&cpu, &program, &memory).type == TRAP_NONE);
    CHECK(cpu_step(&cpu, &program, &memory).fault == FAULT_PC_OUT_OF_RANGE);
}

static void check_error(const char *source, int line, const char *message)
{
    Program *program = NULL;
    AsmError error = { -1, "" };
    CHECK(assembler_assemble(source, &program, &error) == MINIOS_ERR_INVALID);
    CHECK(program == NULL);
    CHECK(error.line == line);
    CHECK(strstr(error.message, message) != NULL);
    if (strstr(error.message, message) == NULL)
        printf("  expected '%s', got '%s'\n", message, error.message);
}

static void test_assembler_errors(void)
{
    check_error("", 0, "no instructions");
    check_error("; only a comment\n\n", 0, "no instructions");
    check_error("NOP\nFLY R1", 2, "unknown instruction 'FLY'");
    check_error("ADD R1, R2", 1, "ADD needs 3 operands, found 2");
    check_error("HALT R1", 1, "HALT needs 0 operands, found 1");
    check_error("PRINT", 1, "PRINT needs 1 operand, found 0");
    check_error("ADD R1, , R2", 1, "operand 2 is empty");
    check_error("LOAD R5, 1", 1, "invalid register 'R5'");
    check_error("LOAD 5, 1", 1, "operand 1 has the wrong type");
    check_error("STORE R1, 8", 1, "operand 2 has the wrong type");
    check_error("PRINT [4]", 1, "operand 1 has the wrong type");
    check_error("LOAD R1, 12x", 1, "invalid operand '12x'");
    check_error("LOAD R1, 2147483648", 1, "does not fit in 32 bits");
    check_error("LOAD R1, [4", 1, "missing ']'");
    check_error("LOAD R1, []", 1, "invalid operand");
    check_error("LOAD R1, [", 1, "missing ']'");
    check_error("JMP nowhere", 1, "undefined label 'nowhere'");
    check_error("JMP 1", 1, "outside the program");
    check_error("JMP -1", 1, "undefined label");
    check_error("JMP end\nend:", 1, "outside the program");
    check_error("a: NOP\na: NOP", 2, "defined twice");
    check_error("1a: NOP", 1, "invalid label");
    check_error(": NOP", 1, "invalid label");
    check_error("NOP\nPRINT \x1b[2J", 2, "control character");
}

static void test_assembler_accepts(void)
{
    /* Case, comments, blanks, Windows line ends, several labels at once. */
    CHECK(prints("; intro\r\n\r\n\tload r1 , 5 ; five\r\na:\r\nb: print R1 # out\r\n", 5));

    /* The largest program allowed, then one instruction more. */
    static char source[4 * (PROGRAM_MAX_INSTRUCTIONS + 1) + 1];
    for (int i = 0; i <= PROGRAM_MAX_INSTRUCTIONS; i++)
        memcpy(source + 4 * i, "NOP\n", 4);
    source[4 * PROGRAM_MAX_INSTRUCTIONS] = '\0';
    CHECK(faults(source, FAULT_PC_OUT_OF_RANGE) && steps == PROGRAM_MAX_INSTRUCTIONS + 1);
    source[4 * PROGRAM_MAX_INSTRUCTIONS] = 'N';
    check_error(source, PROGRAM_MAX_INSTRUCTIONS + 1, "more than 256 instructions");

    char line[300];
    memset(line, ' ', sizeof line);
    strcpy(line + 210, "NOP");
    check_error(line, 1, "longer than 200");
}

static void test_format(void)
{
    static const char *const lines[] = {
        "LOAD R1, 10", "LOAD R2, [20]", "STORE R3, [R4]", "ADD R3, R1, ACC",
        "SUB R1, -2147483648, -2147483648", "CMP R1, 0", "JMP 0", "PRINT ACC", "HALT"
    };
    for (size_t i = 0; i < sizeof lines / sizeof lines[0]; i++) {
        Program *program = NULL;
        AsmError error;
        CHECK(assembler_assemble(lines[i], &program, &error) == MINIOS_OK);
        if (program == NULL)
            continue;
        char text[INSTRUCTION_TEXT_SIZE];
        instruction_format(&program->code[0], text);
        CHECK_STR(text, lines[i]);
        free(program);
    }
}

int main(void)
{
    test_instructions();
    test_memory();
    test_page_fault_restart();
    test_flags_and_jumps();
    test_overflow_wraps();
    test_faults();
    test_corrupt_instructions();
    test_assembler_errors();
    test_assembler_accepts();
    test_format();
    return test_summary("cpu");
}
