/* Small helpers with no dependency on other MiniOS modules. */
#ifndef MINIOS_COMMON_UTILS_H
#define MINIOS_COMMON_UTILS_H

#include <stdbool.h>

#include "common/status.h"

/* True for the characters that separate tokens: space and tab. */
bool util_is_blank(char c);

/* True if text holds a control character other than a tab. Such characters
 * could change the terminal when the text is displayed. */
bool util_has_control_character(const char *text);

/*
 * Parse a whole string as a decimal int within [min, max].
 * Unlike atoi(), this rejects empty text, leading spaces, trailing characters
 * and overflow. *out is written only on MINIOS_OK.
 */
MiniosStatus util_parse_int(const char *text, int min, int max, int *out);

#endif
