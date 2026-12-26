/*
 * Command-line parser: turns one line of text into an argument vector.
 * It performs no I/O and knows nothing about which commands exist.
 *
 * Rules:
 *   - Spaces and tabs separate tokens.
 *   - 'single' and "double" quotes keep blanks inside one token. Quoted and
 *     unquoted parts that touch are joined: a"b c"d is the token `ab cd`.
 *   - Inside double quotes only, \" means a quote and \\ means a backslash.
 *     Everywhere else a backslash is an ordinary character.
 */
#ifndef MINIOS_SHELL_PARSER_H
#define MINIOS_SHELL_PARSER_H

#include "common/constants.h"

typedef enum ParseResult {
    PARSE_OK = 0,
    PARSE_EMPTY,           /* nothing but blanks */
    PARSE_TOO_LONG,        /* more than MINIOS_MAX_LINE characters */
    PARSE_TOO_MANY_TOKENS, /* more than MINIOS_MAX_TOKENS tokens */
    PARSE_UNCLOSED_QUOTE,
    PARSE_CONTROL_CHAR     /* unprintable character, e.g. an escape code */
} ParseResult;

/*
 * argv points into `storage`, so do not copy this struct by value: the copy's
 * argv would still point into the original.
 */
typedef struct ParsedLine {
    int argc;
    char *argv[MINIOS_MAX_TOKENS + 1]; /* NULL-terminated, like main()'s */
    char storage[MINIOS_MAX_LINE + 1];
} ParsedLine;

/* Parse `line`. On anything but PARSE_OK, out->argc is 0. */
ParseResult parser_parse(const char *line, ParsedLine *out);

/* User-facing explanation of a result; never returns NULL. */
const char *parser_result_text(ParseResult result);

#endif
