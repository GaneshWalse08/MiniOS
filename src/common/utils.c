#include "common/utils.h"

#include <errno.h>
#include <stdlib.h>

bool util_is_blank(char c)
{
    return c == ' ' || c == '\t';
}

bool util_has_control_character(const char *text)
{
    for (; *text != '\0'; text++) {
        /* unsigned: plain char may be signed, making UTF-8 bytes negative */
        unsigned char c = (unsigned char)*text;
        if ((c < 0x20 && c != '\t') || c == 0x7f)
            return true;
    }
    return false;
}

MiniosStatus util_parse_int(const char *text, int min, int max, int *out)
{
    /* strtol() skips leading whitespace, so check the first character here. */
    const char *digits = text;
    if (*digits == '+' || *digits == '-')
        digits++;
    if (*digits < '0' || *digits > '9')
        return MINIOS_ERR_INVALID;

    char *end = NULL;
    errno = 0;
    long value = strtol(text, &end, 10);
    if (*end != '\0')
        return MINIOS_ERR_INVALID;
    if (errno == ERANGE || value < min || value > max)
        return MINIOS_ERR_RANGE;

    *out = (int)value;
    return MINIOS_OK;
}
