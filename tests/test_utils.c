#include "test.h"

#include <limits.h>

#include "common/utils.h"

static void test_parse_int_valid(void)
{
    int v = 0;
    CHECK(util_parse_int("0", 0, 10, &v) == MINIOS_OK && v == 0);
    CHECK(util_parse_int("10", 0, 10, &v) == MINIOS_OK && v == 10);
    CHECK(util_parse_int("-5", -5, 5, &v) == MINIOS_OK && v == -5);
    CHECK(util_parse_int("+7", 0, 10, &v) == MINIOS_OK && v == 7);
    CHECK(util_parse_int("2147483647", INT_MIN, INT_MAX, &v) == MINIOS_OK && v == INT_MAX);
    CHECK(util_parse_int("-2147483648", INT_MIN, INT_MAX, &v) == MINIOS_OK && v == INT_MIN);
}

static void test_parse_int_rejected(void)
{
    static const char *const malformed[] = {
        "", " ", "abc", "12abc", "1.5", " 5", "5 ", "-", "+-3", "0x10"
    };
    int v = 42;
    for (size_t i = 0; i < sizeof malformed / sizeof malformed[0]; i++)
        CHECK(util_parse_int(malformed[i], INT_MIN, INT_MAX, &v) == MINIOS_ERR_INVALID);

    CHECK(util_parse_int("11", 0, 10, &v) == MINIOS_ERR_RANGE);
    CHECK(util_parse_int("-1", 0, 10, &v) == MINIOS_ERR_RANGE);
    CHECK(util_parse_int("2147483648", INT_MIN, INT_MAX, &v) == MINIOS_ERR_RANGE);
    CHECK(util_parse_int("99999999999999999999999", INT_MIN, INT_MAX, &v) == MINIOS_ERR_RANGE);
    CHECK(v == 42); /* untouched by every failure */
}

int main(void)
{
    test_parse_int_valid();
    test_parse_int_rejected();
    return test_summary("utils");
}
