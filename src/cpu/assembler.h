/*
 * Assembler: turns program text into instructions.
 *
 * One instruction per line. `;` or `#` starts a comment. `name:` defines a
 * label, alone or before an instruction. Mnemonics and register names may be
 * upper or lower case; labels are case-sensitive.
 */
#ifndef MINIOS_CPU_ASSEMBLER_H
#define MINIOS_CPU_ASSEMBLER_H

#include "common/status.h"
#include "cpu/instructions.h"

#define ASSEMBLER_MAX_FILE_SIZE 65536

typedef struct AsmError {
    int line; /* 0 if the problem is not tied to a line */
    char message[128];
} AsmError;

/*
 * Assemble NUL-terminated text. On success *out is a new Program, released
 * with free(). Otherwise *error explains the first problem.
 * Errors: INVALID (bad program), NO_MEMORY.
 */
MiniosStatus assembler_assemble(const char *source, Program **out, AsmError *error);

/* Read and assemble a file. Also returns UNKNOWN (cannot open) and IO. */
MiniosStatus assembler_load_file(const char *path, Program **out, AsmError *error);

#endif
