/* The only module containing host-specific (POSIX or Windows) code. */
#ifndef MINIOS_COMMON_PLATFORM_H
#define MINIOS_COMMON_PLATFORM_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

#include "common/status.h"

/*
 * Clear the screen if `out` is an interactive terminal.
 * Returns false, writing nothing, when it is a file or pipe, or when the
 * console does not support ANSI escape sequences.
 */
bool platform_clear_screen(FILE *out);

typedef enum PlatformFileType {
    PLATFORM_MISSING,
    PLATFORM_REGULAR,
    PLATFORM_OTHER /* directory, symbolic link, device, ... */
} PlatformFileType;

typedef struct PlatformFileInfo {
    PlatformFileType type;
    uint64_t size;   /* this and `modified` are valid only for REGULAR */
    time_t modified;
} PlatformFileInfo;

/* Examine a path. Symbolic links are not followed. */
MiniosStatus platform_file_info(const char *path, PlatformFileInfo *out);

/* Create an empty file; MINIOS_ERR_EXISTS if the path is taken. The check and
 * the creation are one step, so an existing file is never overwritten. */
MiniosStatus platform_create_file(const char *path);

/* Create a directory unless it already exists. */
MiniosStatus platform_make_directory(const char *path);

/* Rename a file, replacing any file already called `to`, in one step. */
MiniosStatus platform_replace_file(const char *from, const char *to);

/* Call visit() for each name in a directory, until it returns something other
 * than MINIOS_OK. A missing directory counts as empty. */
MiniosStatus platform_list_directory(const char *path,
                                     MiniosStatus (*visit)(void *context, const char *name),
                                     void *context);

#endif
