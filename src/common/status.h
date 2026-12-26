/* Result codes shared by all modules. Functions that can fail return one. */
#ifndef MINIOS_COMMON_STATUS_H
#define MINIOS_COMMON_STATUS_H

typedef enum MiniosStatus {
    MINIOS_OK = 0,
    MINIOS_ERR_INVALID,   /* malformed input or argument */
    MINIOS_ERR_RANGE,     /* well-formed number outside the allowed range */
    MINIOS_ERR_UNKNOWN,   /* no such command, process, file, ... */
    MINIOS_ERR_IO,        /* reading or writing a host stream failed */
    MINIOS_ERR_STATE,     /* not allowed in the current state */
    MINIOS_ERR_LIMIT,     /* a fixed capacity is used up */
    MINIOS_ERR_EXISTS,    /* the name is already in use */
    MINIOS_ERR_NO_MEMORY  /* the host could not allocate memory */
} MiniosStatus;

/* Short description of a status; never returns NULL. */
const char *minios_status_text(MiniosStatus status);

#endif
