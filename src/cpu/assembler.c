#include "cpu/assembler.h"

#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common/utils.h"

#define MAX_LINE_LENGTH 200
#define MAX_LABELS      64
#define MAX_LABEL_NAME  31

typedef struct Label {
    char name[MAX_LABEL_NAME + 1];
    int index; /* of the instruction that follows it */
} Label;

/*
 * Jumps may refer to labels defined further down, so the text is read twice:
 * the first pass collects labels, the second translates instructions.
 */
typedef struct Assembler {
    Label labels[MAX_LABELS];
    int label_count;
    int total; /* instructions in the program, known after the first pass */
    Program *program;
    AsmError *error;
    int line; /* line being processed, from 1 */
} Assembler;

/* Record an error at the current line. Always returns false. */
__attribute__((format(printf, 2, 3)))
static bool fail(Assembler *as, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    as->error->line = as->line;
    vsnprintf(as->error->message, sizeof as->error->message, format, args);
    va_end(args);
    return false;
}

static bool is_letter(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

static bool is_digit(char c)
{
    return c >= '0' && c <= '9';
}

static char to_upper(char c)
{
    return c >= 'a' && c <= 'z' ? (char)(c - 'a' + 'A') : c;
}

static bool equal_ignoring_case(const char *a, const char *b)
{
    while (*a != '\0' && to_upper(*a) == to_upper(*b)) {
        a++;
        b++;
    }
    return *a == *b;
}

/* Remove blanks at both ends, in place. */
static char *trim(char *text)
{
    while (util_is_blank(*text))
        text++;
    size_t length = strlen(text);
    while (length > 0 && util_is_blank(text[length - 1]))
        length--;
    text[length] = '\0';
    return text;
}

/* Copy the next line, without its comment, and move the cursor past it. */
static bool read_line(Assembler *as, const char **cursor, char text[MAX_LINE_LENGTH + 1])
{
    const char *in = *cursor;
    size_t length = 0;
    bool comment = false;

    for (; *in != '\0' && *in != '\n'; in++) {
        if (*in == ';' || *in == '#')
            comment = true;
        if (comment || (*in == '\r' && (in[1] == '\n' || in[1] == '\0')))
            continue;
        /* Lines are quoted in error messages, so keep escape codes out. */
        if (((unsigned char)*in < 0x20 && *in != '\t') || *in == 0x7f)
            return fail(as, "control character in program text");
        if (length == MAX_LINE_LENGTH)
            return fail(as, "line is longer than %d characters", MAX_LINE_LENGTH);
        text[length++] = *in;
    }
    text[length] = '\0';
    *cursor = *in == '\n' ? in + 1 : in;
    return true;
}

static const Label *find_label(const Assembler *as, const char *name)
{
    for (int i = 0; i < as->label_count; i++) {
        if (strcmp(as->labels[i].name, name) == 0)
            return &as->labels[i];
    }
    return NULL;
}

static bool define_label(Assembler *as, const char *name, int index)
{
    size_t length = 0;
    while (is_letter(name[length]) || (length > 0 && is_digit(name[length])))
        length++;
    if (length == 0 || length > MAX_LABEL_NAME || name[length] != '\0')
        return fail(as, "invalid label '%.40s'", name);
    if (find_label(as, name) != NULL)
        return fail(as, "label '%s' is defined twice", name);
    if (as->label_count == MAX_LABELS)
        return fail(as, "more than %d labels", MAX_LABELS);

    Label *label = &as->labels[as->label_count++];
    strcpy(label->name, name); /* length checked above */
    label->index = index;
    return true;
}

/* Register number, or -1 if the text does not name one. */
static int parse_register(const char *text)
{
    for (int i = 0; i < REGISTER_COUNT; i++) {
        if (equal_ignoring_case(text, register_name(i)))
            return i;
    }
    return -1;
}

static bool parse_target(Assembler *as, const char *text, Operand *out)
{
    int index = 0;
    if (is_digit(text[0])) {
        if (util_parse_int(text, 0, INT_MAX, &index) != MINIOS_OK)
            return fail(as, "invalid jump target '%.40s'", text);
    } else {
        const Label *label = find_label(as, text);
        if (label == NULL)
            return fail(as, "undefined label '%.40s'", text);
        index = label->index;
    }
    if (index >= as->total)
        return fail(as, "jump target '%.40s' is outside the program", text);
    *out = (Operand){ OPERAND_TARGET, index };
    return true;
}

/* Parse a register, a number, or either of them in square brackets. */
static bool parse_value(Assembler *as, char *text, Operand *out)
{
    bool memory = false;
    size_t length = strlen(text);
    if (text[0] == '[') {
        if (text[length - 1] != ']')
            return fail(as, "missing ']' in '%.40s'", text);
        text[length - 1] = '\0';
        text = trim(text + 1);
        memory = true;
    }

    int number = parse_register(text);
    if (number >= 0) {
        *out = (Operand){ memory ? OPERAND_INDIRECT : OPERAND_REGISTER, number };
        return true;
    }
    if (is_letter(text[0]))
        return fail(as, "invalid register '%.40s'", text);

    MiniosStatus status = util_parse_int(text, INT_MIN, INT_MAX, &number);
    if (status == MINIOS_ERR_RANGE)
        return fail(as, "number '%.40s' does not fit in 32 bits", text);
    if (status != MINIOS_OK)
        return fail(as, "invalid operand '%.40s'", text);
    *out = (Operand){ memory ? OPERAND_DIRECT : OPERAND_IMMEDIATE, number };
    return true;
}

static bool parse_operand(Assembler *as, Opcode opcode, int position, char *text,
                          Operand *out)
{
    if (*text == '\0')
        return fail(as, "%s: operand %d is empty", opcode_name(opcode), position + 1);

    int allowed = opcode_operand_kinds(opcode, position);
    if (allowed == OPERAND_TARGET)
        return parse_target(as, text, out);
    if (!parse_value(as, text, out))
        return false;
    if ((out->kind & allowed) == 0)
        return fail(as, "%s: operand %d has the wrong type", opcode_name(opcode),
                    position + 1);
    return true;
}

static bool find_opcode(const char *name, Opcode *out)
{
    for (int i = 0; i < OPCODE_COUNT; i++) {
        if (equal_ignoring_case(name, opcode_name((Opcode)i))) {
            *out = (Opcode)i;
            return true;
        }
    }
    return false;
}

/* Translate trimmed, non-empty text such as "ADD R3, R1, R2". */
static bool parse_instruction(Assembler *as, char *text, Instruction *out)
{
    char *operands = text;
    while (*operands != '\0' && !util_is_blank(*operands))
        operands++;
    if (*operands != '\0')
        *operands++ = '\0';
    operands = trim(operands);

    memset(out, 0, sizeof *out);
    out->line = as->line;
    if (!find_opcode(text, &out->opcode))
        return fail(as, "unknown instruction '%.40s'", text);

    int found = *operands == '\0' ? 0 : 1;
    for (const char *c = operands; *c != '\0'; c++)
        found += *c == ',';
    int expected = opcode_operand_count(out->opcode);
    if (found != expected)
        return fail(as, "%s needs %d operand%s, found %d", opcode_name(out->opcode),
                    expected, expected == 1 ? "" : "s", found);

    for (int i = 0; i < expected; i++) {
        char *comma = strchr(operands, ',');
        if (comma != NULL)
            *comma = '\0';
        if (!parse_operand(as, out->opcode, i, trim(operands), &out->operands[i]))
            return false;
        if (comma != NULL)
            operands = comma + 1;
    }
    return true;
}

/* First pass (emit = false): collect labels and count instructions.
 * Second pass (emit = true): translate instructions into as->program. */
static bool run_pass(Assembler *as, const char *source, bool emit)
{
    int count = 0;
    as->line = 0;
    while (*source != '\0') {
        char text[MAX_LINE_LENGTH + 1];
        as->line++;
        if (!read_line(as, &source, text))
            return false;

        char *rest = text;
        char *colon = strchr(text, ':');
        if (colon != NULL) {
            *colon = '\0';
            rest = colon + 1;
            if (!emit && !define_label(as, trim(text), count))
                return false;
        }
        rest = trim(rest);
        if (*rest == '\0')
            continue;
        if (count == PROGRAM_MAX_INSTRUCTIONS)
            return fail(as, "more than %d instructions", PROGRAM_MAX_INSTRUCTIONS);
        if (emit && !parse_instruction(as, rest, &as->program->code[count]))
            return false;
        count++;
    }

    as->total = count;
    if (count == 0) {
        as->line = 0;
        return fail(as, "the program has no instructions");
    }
    return true;
}

MiniosStatus assembler_assemble(const char *source, Program **out, AsmError *error)
{
    Assembler as = { .error = error };
    as.program = calloc(1, sizeof *as.program);
    if (as.program == NULL) {
        fail(&as, "out of memory");
        return MINIOS_ERR_NO_MEMORY;
    }
    if (!run_pass(&as, source, false) || !run_pass(&as, source, true)) {
        free(as.program);
        return MINIOS_ERR_INVALID;
    }
    as.program->count = as.total;
    *out = as.program;
    return MINIOS_OK;
}

static MiniosStatus file_error(AsmError *error, MiniosStatus status, const char *message)
{
    error->line = 0;
    snprintf(error->message, sizeof error->message, "%s", message);
    return status;
}

MiniosStatus assembler_load_file(const char *path, Program **out, AsmError *error)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL)
        return file_error(error, MINIOS_ERR_UNKNOWN, "cannot open the file");

    /* One byte for the terminator and one to detect files that are too big. */
    char *text = malloc(ASSEMBLER_MAX_FILE_SIZE + 2);
    if (text == NULL) {
        fclose(file);
        return file_error(error, MINIOS_ERR_NO_MEMORY, "out of memory");
    }
    size_t size = fread(text, 1, ASSEMBLER_MAX_FILE_SIZE + 1, file);
    bool failed = ferror(file) != 0;
    fclose(file);
    text[size] = '\0';

    MiniosStatus status;
    if (failed)
        status = file_error(error, MINIOS_ERR_IO, "cannot read the file");
    else if (size > ASSEMBLER_MAX_FILE_SIZE)
        status = file_error(error, MINIOS_ERR_INVALID, "the file is too large");
    else if (memchr(text, '\0', size) != NULL)
        status = file_error(error, MINIOS_ERR_INVALID, "the file is not text");
    else
        status = assembler_assemble(text, out, error);
    free(text);
    return status;
}
