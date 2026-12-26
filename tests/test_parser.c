#include "test.h"

#include "shell/parser.h"

static ParsedLine parsed;

static void test_tokens(void)
{
    CHECK(parser_parse("help", &parsed) == PARSE_OK);
    CHECK(parsed.argc == 1);
    CHECK_STR(parsed.argv[0], "help");
    CHECK(parsed.argv[1] == NULL);

    CHECK(parser_parse(" \t run  calc\t 5 ", &parsed) == PARSE_OK);
    CHECK(parsed.argc == 3);
    CHECK_STR(parsed.argv[0], "run");
    CHECK_STR(parsed.argv[1], "calc");
    CHECK_STR(parsed.argv[2], "5");
    CHECK(parsed.argv[3] == NULL);
}

static void test_quotes(void)
{
    CHECK(parser_parse("write \"Hello world\" 'a  b'", &parsed) == PARSE_OK);
    CHECK(parsed.argc == 3);
    CHECK_STR(parsed.argv[1], "Hello world");
    CHECK_STR(parsed.argv[2], "a  b");

    CHECK(parser_parse("a\"b c\"d \"\" 'say \"hi\"'", &parsed) == PARSE_OK);
    CHECK(parsed.argc == 3);
    CHECK_STR(parsed.argv[0], "ab cd");
    CHECK_STR(parsed.argv[1], "");
    CHECK_STR(parsed.argv[2], "say \"hi\"");

    /* Escapes work in double quotes only. */
    CHECK(parser_parse("\"a\\\"b\\\\c\\n\" 'x\\y' p\\q", &parsed) == PARSE_OK);
    CHECK(parsed.argc == 3);
    CHECK_STR(parsed.argv[0], "a\"b\\c\\n");
    CHECK_STR(parsed.argv[1], "x\\y");
    CHECK_STR(parsed.argv[2], "p\\q");
}

static void check_rejected(const char *line, ParseResult expected)
{
    CHECK(parser_parse(line, &parsed) == expected);
    CHECK(parsed.argc == 0);
    CHECK(parsed.argv[0] == NULL);
}

static void test_rejected(void)
{
    check_rejected("", PARSE_EMPTY);
    check_rejected(" \t ", PARSE_EMPTY);
    check_rejected("say \"oops", PARSE_UNCLOSED_QUOTE);
    check_rejected("say 'oops\"", PARSE_UNCLOSED_QUOTE);
    check_rejected("say \"ends with escape\\\"", PARSE_UNCLOSED_QUOTE);
    check_rejected("bad\x1b[31m", PARSE_CONTROL_CHAR);
    check_rejected("bad\x7f", PARSE_CONTROL_CHAR);
}

static void test_non_ascii_allowed(void)
{
    CHECK(parser_parse("say caf\xc3\xa9", &parsed) == PARSE_OK);
    CHECK_STR(parsed.argv[1], "caf\xc3\xa9");
}

static void test_limits(void)
{
    char line[MINIOS_MAX_LINE + 2];

    memset(line, 'x', sizeof line);
    line[MINIOS_MAX_LINE] = '\0';
    CHECK(parser_parse(line, &parsed) == PARSE_OK);
    CHECK(strlen(parsed.argv[0]) == MINIOS_MAX_LINE);

    line[MINIOS_MAX_LINE] = 'x';
    line[MINIOS_MAX_LINE + 1] = '\0';
    check_rejected(line, PARSE_TOO_LONG);

    /* "a a a ...": exactly the maximum number of tokens, then one more. */
    for (int i = 0; i <= MINIOS_MAX_TOKENS; i++)
        memcpy(line + 2 * i, "a ", 2);
    line[2 * MINIOS_MAX_TOKENS] = '\0';
    CHECK(parser_parse(line, &parsed) == PARSE_OK);
    CHECK(parsed.argc == MINIOS_MAX_TOKENS);
    CHECK(parsed.argv[MINIOS_MAX_TOKENS] == NULL);
    line[2 * MINIOS_MAX_TOKENS] = 'a';
    line[2 * MINIOS_MAX_TOKENS + 1] = '\0';
    check_rejected(line, PARSE_TOO_MANY_TOKENS);
}

int main(void)
{
    test_tokens();
    test_quotes();
    test_rejected();
    test_non_ascii_allowed();
    test_limits();
    return test_summary("parser");
}
