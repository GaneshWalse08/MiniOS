#include "shell/parser.h"

#include <stdbool.h>
#include <stddef.h>

#include "common/utils.h"

/* Check length and characters before tokenizing, so the tokenizer can assume
 * that its output fits in ParsedLine.storage. */
static ParseResult validate(const char *line)
{
    bool has_control = false;
    size_t length = 0;

    for (; line[length] != '\0'; length++) {
        if (length == MINIOS_MAX_LINE)
            return PARSE_TOO_LONG;
        /* unsigned: plain char may be signed, making UTF-8 bytes negative */
        unsigned char c = (unsigned char)line[length];
        if ((c < 0x20 && c != '\t') || c == 0x7f)
            has_control = true;
    }
    return has_control ? PARSE_CONTROL_CHAR : PARSE_OK;
}

/*
 * Copy one token, without its quotes, from *read to *write, and terminate it.
 * Both pointers are advanced. Returns false if a quote is left open.
 */
static bool copy_token(const char **read, char **write)
{
    const char *in = *read;
    char *out = *write;
    char quote = '\0'; /* the open quote character, or '\0' outside quotes */

    while (*in != '\0' && (quote != '\0' || !util_is_blank(*in))) {
        if (quote == '\0' && (*in == '"' || *in == '\'')) {
            quote = *in++;
        } else if (quote != '\0' && *in == quote) {
            quote = '\0';
            in++;
        } else {
            if (quote == '"' && *in == '\\' && (in[1] == '"' || in[1] == '\\'))
                in++; /* drop the backslash, keep the character after it */
            *out++ = *in++;
        }
    }

    *out++ = '\0';
    *read = in;
    *write = out;
    return quote == '\0';
}

/* Produces no more bytes than strlen(line) + 1: each token's terminator takes
 * the place of the blank (or end of line) that follows the token. */
static ParseResult tokenize(const char *line, ParsedLine *out)
{
    const char *read = line;
    char *write = out->storage;

    for (;;) {
        while (util_is_blank(*read))
            read++;
        if (*read == '\0')
            break;
        if (out->argc == MINIOS_MAX_TOKENS)
            return PARSE_TOO_MANY_TOKENS;

        out->argv[out->argc] = write;
        if (!copy_token(&read, &write))
            return PARSE_UNCLOSED_QUOTE;
        out->argc++;
    }
    return out->argc == 0 ? PARSE_EMPTY : PARSE_OK;
}

ParseResult parser_parse(const char *line, ParsedLine *out)
{
    out->argc = 0;
    ParseResult result = validate(line);
    if (result == PARSE_OK)
        result = tokenize(line, out);
    if (result != PARSE_OK)
        out->argc = 0;
    out->argv[out->argc] = NULL;
    return result;
}

const char *parser_result_text(ParseResult result)
{
    switch (result) {
    case PARSE_OK:              return "success";
    case PARSE_EMPTY:           return "empty command";
    case PARSE_TOO_LONG:        return "command line is too long";
    case PARSE_TOO_MANY_TOKENS: return "too many words in command line";
    case PARSE_UNCLOSED_QUOTE:  return "missing closing quote";
    case PARSE_CONTROL_CHAR:    return "command line contains a control character";
    }
    return "unrecognised parser result";
}
