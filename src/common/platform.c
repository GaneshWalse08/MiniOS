#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L /* isatty(), lstat(), open() are not ISO C */
#endif

#include "common/platform.h"

#include <dirent.h> /* POSIX, but MinGW provides it as well */
#include <errno.h>

#ifdef _WIN32
#include <windows.h>

#ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING /* missing from old MinGW headers */
#define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
#endif

static bool terminal_accepts_ansi(FILE *out)
{
    if (out != stdout)
        return false;
    /* GetConsoleMode() fails for files and pipes, which is the check we need.
     * Older console windows ignore ANSI codes until this mode is enabled. */
    HANDLE console = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    return GetConsoleMode(console, &mode) &&
           SetConsoleMode(console, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
}

/* Windows counts 100 ns units from 1601; time_t counts seconds from 1970. */
static time_t to_time_t(FILETIME time)
{
    uint64_t units = ((uint64_t)time.dwHighDateTime << 32) | time.dwLowDateTime;
    return (time_t)(units / 10000000u - 11644473600u);
}

MiniosStatus platform_file_info(const char *path, PlatformFileInfo *out)
{
    WIN32_FILE_ATTRIBUTE_DATA data;
    *out = (PlatformFileInfo){ PLATFORM_MISSING, 0, 0 };
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &data)) {
        DWORD error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND
                   ? MINIOS_OK : MINIOS_ERR_IO;
    }
    if (data.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT |
                                 FILE_ATTRIBUTE_DEVICE)) {
        out->type = PLATFORM_OTHER;
        return MINIOS_OK;
    }
    out->type = PLATFORM_REGULAR;
    out->size = ((uint64_t)data.nFileSizeHigh << 32) | data.nFileSizeLow;
    out->modified = to_time_t(data.ftLastWriteTime);
    return MINIOS_OK;
}

MiniosStatus platform_create_file(const char *path)
{
    HANDLE file = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_NEW,
                              FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        /* The error code differs if the path is a directory, so ask directly. */
        bool exists = GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
        return exists ? MINIOS_ERR_EXISTS : MINIOS_ERR_IO;
    }
    return CloseHandle(file) ? MINIOS_OK : MINIOS_ERR_IO;
}

MiniosStatus platform_make_directory(const char *path)
{
    if (CreateDirectoryA(path, NULL) || GetLastError() == ERROR_ALREADY_EXISTS)
        return MINIOS_OK;
    return MINIOS_ERR_IO;
}

MiniosStatus platform_replace_file(const char *from, const char *to)
{
    return MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING) ? MINIOS_OK : MINIOS_ERR_IO;
}
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

static bool terminal_accepts_ansi(FILE *out)
{
    return isatty(fileno(out)) != 0;
}

MiniosStatus platform_file_info(const char *path, PlatformFileInfo *out)
{
    struct stat data;
    *out = (PlatformFileInfo){ PLATFORM_MISSING, 0, 0 };
    if (lstat(path, &data) != 0)
        return errno == ENOENT ? MINIOS_OK : MINIOS_ERR_IO;
    if (!S_ISREG(data.st_mode)) {
        out->type = PLATFORM_OTHER;
        return MINIOS_OK;
    }
    out->type = PLATFORM_REGULAR;
    out->size = (uint64_t)data.st_size;
    out->modified = data.st_mtime;
    return MINIOS_OK;
}

MiniosStatus platform_create_file(const char *path)
{
    int file = open(path, O_WRONLY | O_CREAT | O_EXCL, 0644);
    if (file < 0)
        return errno == EEXIST ? MINIOS_ERR_EXISTS : MINIOS_ERR_IO;
    return close(file) == 0 ? MINIOS_OK : MINIOS_ERR_IO;
}

MiniosStatus platform_make_directory(const char *path)
{
    return mkdir(path, 0755) == 0 || errno == EEXIST ? MINIOS_OK : MINIOS_ERR_IO;
}

MiniosStatus platform_replace_file(const char *from, const char *to)
{
    return rename(from, to) == 0 ? MINIOS_OK : MINIOS_ERR_IO;
}
#endif

bool platform_clear_screen(FILE *out)
{
    if (!terminal_accepts_ansi(out))
        return false;
    /* Erase the display, then move the cursor to the top-left corner. */
    fputs("\x1b[2J\x1b[H", out);
    return true;
}

MiniosStatus platform_list_directory(const char *path,
                                     MiniosStatus (*visit)(void *context, const char *name),
                                     void *context)
{
    DIR *directory = opendir(path);
    if (directory == NULL)
        return errno == ENOENT ? MINIOS_OK : MINIOS_ERR_IO;

    MiniosStatus status = MINIOS_OK;
    const struct dirent *entry;
    errno = 0; /* readdir() returns NULL both at the end and on an error */
    while (status == MINIOS_OK && (entry = readdir(directory)) != NULL) {
        status = visit(context, entry->d_name);
        errno = 0;
    }
    if (status == MINIOS_OK && errno != 0)
        status = MINIOS_ERR_IO;
    closedir(directory);
    return status;
}
