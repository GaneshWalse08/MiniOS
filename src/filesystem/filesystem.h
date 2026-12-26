/*
 * Virtual file system: a flat collection of text files, stored as real files
 * in one host directory so that they survive a restart.
 *
 * It knows nothing about processes, memory or the shell. Every function takes a
 * file name, never a path, and checks it first. A valid name cannot contain a
 * slash, so no operation can reach outside the directory.
 *
 * Common errors: INVALID (bad name), UNKNOWN (no such file), IO (the host
 * failed, or the name belongs to something that is not a regular file).
 */
#ifndef MINIOS_FILESYSTEM_FILESYSTEM_H
#define MINIOS_FILESYSTEM_FILESYSTEM_H

#include <stdbool.h>
#include <stddef.h>
#include <time.h>

#include "common/status.h"

#define FS_MAX_NAME      63
#define FS_MAX_FILE_SIZE 65536
#define FS_MAX_ROOT      400

typedef struct FileSystem {
    char root[FS_MAX_ROOT + 1]; /* host directory */
} FileSystem;

typedef struct FileInfo {
    char name[FS_MAX_NAME + 1];
    size_t size; /* bytes */
    time_t modified;
} FileInfo;

/* Use a host directory. It is created when the first file is. RANGE if the
 * path is empty or too long. */
MiniosStatus fs_init(FileSystem *fs, const char *root);

/*
 * 1 to FS_MAX_NAME letters, digits, '_', '-' or '.', not starting or ending
 * with a dot. Names that Windows reserves for devices, such as CON or nul.txt,
 * are refused everywhere, so that storage can move between systems.
 */
bool fs_name_is_valid(const char *name);

/* Create an empty file. MINIOS_ERR_EXISTS if there is one already. */
MiniosStatus fs_create(const FileSystem *fs, const char *name);

/* Replace the contents of an existing file. If this fails, the old contents
 * remain. LIMIT if the size is above FS_MAX_FILE_SIZE. */
MiniosStatus fs_write(const FileSystem *fs, const char *name, const char *data, size_t size);

/* Add to the end of an existing file. LIMIT if it would become too large. */
MiniosStatus fs_append(const FileSystem *fs, const char *name, const char *data,
                       size_t size);

/* Read a whole file into a new buffer, released with free(). It is followed by
 * a NUL that *size does not count. Also LIMIT and NO_MEMORY. */
MiniosStatus fs_read(const FileSystem *fs, const char *name, char **data, size_t *size);

MiniosStatus fs_delete(const FileSystem *fs, const char *name);

MiniosStatus fs_info(const FileSystem *fs, const char *name, FileInfo *out);

/* All files sorted by name, in a new array released with free(). It is NULL if
 * there are none. Host files whose name is not valid here are left out. */
MiniosStatus fs_list(const FileSystem *fs, FileInfo **files, size_t *count);

#endif
