#include "filesystem/filesystem.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common/platform.h"

/* Room for the root, a slash, the longest name and a terminator. */
#define PATH_SIZE (FS_MAX_ROOT + 1 + FS_MAX_NAME + 1)

/* New contents are written here first. The leading dot makes it an invalid
 * file name, so it can neither clash with a user's file nor be listed. */
#define TEMPORARY_NAME ".write.tmp"

MiniosStatus fs_init(FileSystem *fs, const char *root)
{
    size_t length = strlen(root);
    if (length == 0 || length > FS_MAX_ROOT)
        return MINIOS_ERR_RANGE;
    strcpy(fs->root, root);
    return MINIOS_OK;
}

static char to_lower(char c)
{
    return c >= 'A' && c <= 'Z' ? (char)(c - 'A' + 'a') : c;
}

/* Windows treats these as devices whatever extension follows them. */
static bool is_device_name(const char *name)
{
    static const char *const devices[] = { "con", "prn", "aux", "nul" };
    char base[5] = "";
    size_t length = strcspn(name, ".");
    if (length != 3 && length != 4)
        return false;
    for (size_t i = 0; i < length; i++)
        base[i] = to_lower(name[i]);

    for (size_t i = 0; i < sizeof devices / sizeof devices[0]; i++) {
        if (strcmp(base, devices[i]) == 0)
            return true;
    }
    bool numbered = strncmp(base, "com", 3) == 0 || strncmp(base, "lpt", 3) == 0;
    return numbered && base[3] >= '0' && base[3] <= '9';
}

bool fs_name_is_valid(const char *name)
{
    static const char allowed[] = "abcdefghijklmnopqrstuvwxyz"
                                  "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-.";
    size_t length = strlen(name);
    return length >= 1 && length <= FS_MAX_NAME && strspn(name, allowed) == length &&
           name[0] != '.' && name[length - 1] != '.' && !is_device_name(name);
}

static void build_path(const FileSystem *fs, const char *name, char path[PATH_SIZE])
{
    snprintf(path, PATH_SIZE, "%s/%s", fs->root, name);
}

/* Check the name and that it belongs to a regular file; build its path. */
static MiniosStatus locate(const FileSystem *fs, const char *name, char path[PATH_SIZE],
                           PlatformFileInfo *info)
{
    if (!fs_name_is_valid(name))
        return MINIOS_ERR_INVALID;
    build_path(fs, name, path);
    MiniosStatus status = platform_file_info(path, info);
    if (status != MINIOS_OK)
        return status;
    if (info->type == PLATFORM_MISSING)
        return MINIOS_ERR_UNKNOWN;
    return info->type == PLATFORM_REGULAR ? MINIOS_OK : MINIOS_ERR_IO;
}

MiniosStatus fs_create(const FileSystem *fs, const char *name)
{
    char path[PATH_SIZE];
    if (!fs_name_is_valid(name))
        return MINIOS_ERR_INVALID;
    MiniosStatus status = platform_make_directory(fs->root);
    if (status != MINIOS_OK)
        return status;
    build_path(fs, name, path);
    return platform_create_file(path);
}

/* Open, write everything and close, reporting an error from any step. A full
 * disk may only be noticed when the file is closed. */
static MiniosStatus store(const char *path, const char *mode, const char *data, size_t size)
{
    FILE *file = fopen(path, mode);
    if (file == NULL)
        return MINIOS_ERR_IO;
    bool written = fwrite(data, 1, size, file) == size;
    bool closed = fclose(file) == 0;
    return written && closed ? MINIOS_OK : MINIOS_ERR_IO;
}

MiniosStatus fs_write(const FileSystem *fs, const char *name, const char *data, size_t size)
{
    char path[PATH_SIZE];
    char temporary[PATH_SIZE];
    PlatformFileInfo info;
    MiniosStatus status = locate(fs, name, path, &info);
    if (status != MINIOS_OK)
        return status;
    if (size > FS_MAX_FILE_SIZE)
        return MINIOS_ERR_LIMIT;

    build_path(fs, TEMPORARY_NAME, temporary);
    status = store(temporary, "wb", data, size);
    if (status == MINIOS_OK)
        status = platform_replace_file(temporary, path);
    if (status != MINIOS_OK)
        (void)remove(temporary); /* tidy up; the first error is what matters */
    return status;
}

MiniosStatus fs_append(const FileSystem *fs, const char *name, const char *data, size_t size)
{
    char path[PATH_SIZE];
    PlatformFileInfo info;
    MiniosStatus status = locate(fs, name, path, &info);
    if (status != MINIOS_OK)
        return status;
    if (size > FS_MAX_FILE_SIZE || info.size > FS_MAX_FILE_SIZE - size)
        return MINIOS_ERR_LIMIT;
    return store(path, "ab", data, size);
}

MiniosStatus fs_read(const FileSystem *fs, const char *name, char **data, size_t *size)
{
    char path[PATH_SIZE];
    PlatformFileInfo info;
    MiniosStatus status = locate(fs, name, path, &info);
    if (status != MINIOS_OK)
        return status;
    if (info.size > FS_MAX_FILE_SIZE)
        return MINIOS_ERR_LIMIT;

    FILE *file = fopen(path, "rb");
    if (file == NULL)
        return MINIOS_ERR_IO;
    char *buffer = malloc((size_t)info.size + 1);
    if (buffer == NULL) {
        fclose(file);
        return MINIOS_ERR_NO_MEMORY;
    }
    size_t length = fread(buffer, 1, (size_t)info.size, file);
    bool failed = ferror(file) != 0;
    fclose(file);
    if (failed) {
        free(buffer);
        return MINIOS_ERR_IO;
    }
    buffer[length] = '\0';
    *data = buffer;
    *size = length;
    return MINIOS_OK;
}

MiniosStatus fs_delete(const FileSystem *fs, const char *name)
{
    char path[PATH_SIZE];
    PlatformFileInfo info;
    MiniosStatus status = locate(fs, name, path, &info);
    if (status != MINIOS_OK)
        return status;
    return remove(path) == 0 ? MINIOS_OK : MINIOS_ERR_IO;
}

MiniosStatus fs_info(const FileSystem *fs, const char *name, FileInfo *out)
{
    char path[PATH_SIZE];
    PlatformFileInfo info;
    MiniosStatus status = locate(fs, name, path, &info);
    if (status != MINIOS_OK)
        return status;
    strcpy(out->name, name); /* length checked by fs_name_is_valid() */
    out->size = (size_t)info.size;
    out->modified = info.modified;
    return MINIOS_OK;
}

typedef struct Listing {
    const FileSystem *fs;
    FileInfo *files;
    size_t count;
    size_t capacity;
} Listing;

static MiniosStatus add_to_listing(void *context, const char *name)
{
    Listing *listing = context;
    FileInfo info;
    /* Skip what is not a MiniOS file: ".", "..", directories, other names. */
    if (fs_info(listing->fs, name, &info) != MINIOS_OK)
        return MINIOS_OK;

    if (listing->count == listing->capacity) {
        size_t capacity = listing->capacity == 0 ? 16 : listing->capacity * 2;
        FileInfo *larger = realloc(listing->files, capacity * sizeof *larger);
        if (larger == NULL)
            return MINIOS_ERR_NO_MEMORY; /* the old array is still valid */
        listing->files = larger;
        listing->capacity = capacity;
    }
    listing->files[listing->count++] = info;
    return MINIOS_OK;
}

static int compare_names(const void *a, const void *b)
{
    return strcmp(((const FileInfo *)a)->name, ((const FileInfo *)b)->name);
}

MiniosStatus fs_list(const FileSystem *fs, FileInfo **files, size_t *count)
{
    Listing listing = { fs, NULL, 0, 0 };
    MiniosStatus status = platform_list_directory(fs->root, add_to_listing, &listing);
    if (status != MINIOS_OK) {
        free(listing.files);
        return status;
    }
    if (listing.count > 0)
        qsort(listing.files, listing.count, sizeof *listing.files, compare_names);
    *files = listing.files;
    *count = listing.count;
    return MINIOS_OK;
}
