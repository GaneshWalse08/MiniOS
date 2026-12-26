#include "common/status.h"

const char *minios_status_text(MiniosStatus status)
{
    switch (status) {
    case MINIOS_OK:          return "success";
    case MINIOS_ERR_INVALID: return "invalid input";
    case MINIOS_ERR_RANGE:   return "value out of range";
    case MINIOS_ERR_UNKNOWN: return "not found";
    case MINIOS_ERR_IO:      return "input/output error";
    }
    return "unrecognised status";
}
