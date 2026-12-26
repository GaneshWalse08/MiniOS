/* Minimal test harness. A failed check is reported and the test continues. */
#ifndef MINIOS_TESTS_TEST_H
#define MINIOS_TESTS_TEST_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks_run;
static int checks_failed;

static void check_impl(int passed, const char *text, const char *file, int line)
{
    checks_run++;
    if (!passed) {
        checks_failed++;
        printf("FAIL %s:%d: %s\n", file, line, text);
    }
}

#define CHECK(condition) check_impl((condition) ? 1 : 0, #condition, __FILE__, __LINE__)
#define CHECK_STR(actual, expected) CHECK(strcmp((actual), (expected)) == 0)

/* Print a summary and return main()'s exit code. */
static int test_summary(const char *suite)
{
    printf("%-12s %d checks, %d failed\n", suite, checks_run, checks_failed);
    return checks_failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

#endif
