#include "shell/file_commands.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "filesystem/filesystem.h"

/* Print an error for a failed operation on `name`; returns the status. */
static MiniosStatus report(Shell *shell, const char *name, MiniosStatus status)
{
    FILE *out = shell->out;
    switch (status) {
    case MINIOS_ERR_INVALID:
        fprintf(out, "Error: '%s' is not a valid file name. Use 1 to %d letters, digits, "
                "'_', '-' or '.',\nwithout a dot at either end or a reserved name such as "
                "CON.\n", name, FS_MAX_NAME);
        break;
    case MINIOS_ERR_UNKNOWN:
        fprintf(out, "Error: there is no file '%s'.\n", name);
        break;
    case MINIOS_ERR_EXISTS:
        fprintf(out, "Error: file '%s' already exists.\n", name);
        break;
    case MINIOS_ERR_LIMIT:
        fprintf(out, "Error: '%s' would be larger than %d bytes.\n", name,
                FS_MAX_FILE_SIZE);
        break;
    default:
        fprintf(out, "Error: cannot access '%s': %s.\n", name, minios_status_text(status));
        break;
    }
    return status;
}

static void format_time(time_t time, char text[32])
{
    const struct tm *local = localtime(&time);
    if (local == NULL || strftime(text, 32, "%Y-%m-%d %H:%M:%S", local) == 0)
        strcpy(text, "unknown");
}

MiniosStatus cmd_files(Shell *shell, int argc, char *const argv[])
{
    (void)argc;
    (void)argv;
    FileInfo *files = NULL;
    size_t count = 0;
    MiniosStatus status = fs_list(shell->files, &files, &count);
    if (status != MINIOS_OK) {
        fprintf(shell->out, "Error: cannot list files: %s.\n", minios_status_text(status));
        return status;
    }
    if (count == 0) {
        fputs("No files.\n", shell->out);
        return MINIOS_OK;
    }

    int width = 16;
    size_t total = 0;
    for (size_t i = 0; i < count; i++) {
        int length = (int)strlen(files[i].name);
        width = length > width ? length : width;
        total += files[i].size;
    }
    fprintf(shell->out, "%-*s  %8s  %s\n", width, "FILENAME", "SIZE", "MODIFIED");
    for (size_t i = 0; i < count; i++) {
        char modified[32];
        format_time(files[i].modified, modified);
        fprintf(shell->out, "%-*s  %8zu  %s\n", width, files[i].name, files[i].size,
                modified);
    }
    fprintf(shell->out, "%zu file%s, %zu bytes\n", count, count == 1 ? "" : "s", total);
    free(files);
    return MINIOS_OK;
}

MiniosStatus cmd_file(Shell *shell, int argc, char *const argv[])
{
    (void)argc;
    FileInfo info;
    MiniosStatus status = fs_info(shell->files, argv[1], &info);
    if (status != MINIOS_OK)
        return report(shell, argv[1], status);
    char modified[32];
    format_time(info.modified, modified);
    fprintf(shell->out, "Name:      %s\nSize:      %zu bytes\nModified:  %s\n"
            "Host file: %s/%s\n", info.name, info.size, modified, shell->files->root,
            info.name);
    return MINIOS_OK;
}

MiniosStatus cmd_create(Shell *shell, int argc, char *const argv[])
{
    (void)argc;
    MiniosStatus status = fs_create(shell->files, argv[1]);
    if (status != MINIOS_OK)
        return report(shell, argv[1], status);
    fputs("File created successfully.\n", shell->out);
    return MINIOS_OK;
}

MiniosStatus cmd_read(Shell *shell, int argc, char *const argv[])
{
    (void)argc;
    char *data = NULL;
    size_t size = 0;
    MiniosStatus status = fs_read(shell->files, argv[1], &data, &size);
    if (status != MINIOS_OK)
        return report(shell, argv[1], status);

    if (size == 0)
        fputs("(empty file)\n", shell->out);
    for (size_t i = 0; i < size; i++) {
        /* The file may have been changed outside MiniOS: do not send escape
         * codes or other control characters to the terminal. */
        unsigned char c = (unsigned char)data[i];
        bool control = (c < 0x20 && c != '\n' && c != '\t') || c == 0x7f;
        fputc(control ? '?' : c, shell->out);
    }
    if (size > 0 && data[size - 1] != '\n')
        fputc('\n', shell->out);
    free(data);
    return MINIOS_OK;
}

typedef MiniosStatus (*StoreFunction)(const FileSystem *fs, const char *name,
                                      const char *data, size_t size);

/* Shared by write and append: get the text, end it with a newline, store it. */
static MiniosStatus store_text(Shell *shell, int argc, char *const argv[],
                               StoreFunction store, const char *done)
{
    const char *name = argv[1];
    char text[MINIOS_MAX_LINE + 2]; /* a line, its newline and a terminator */

    if (argc == 3) {
        strcpy(text, argv[2]); /* fits: it was part of a command line */
    } else {
        /* Find out about a wrong name before asking for the content. */
        FileInfo info;
        MiniosStatus status = fs_info(shell->files, name, &info);
        if (status != MINIOS_OK)
            return report(shell, name, status);
        status = shell_ask_line(shell, "Enter content: ", text);
        if (status != MINIOS_OK)
            return status;
    }

    size_t length = strlen(text);
    text[length++] = '\n';
    MiniosStatus status = store(shell->files, name, text, length);
    if (status != MINIOS_OK)
        return report(shell, name, status);
    fprintf(shell->out, "%s %zu bytes.\n", done, length);
    return MINIOS_OK;
}

MiniosStatus cmd_write(Shell *shell, int argc, char *const argv[])
{
    return store_text(shell, argc, argv, fs_write, "Wrote");
}

MiniosStatus cmd_append(Shell *shell, int argc, char *const argv[])
{
    return store_text(shell, argc, argv, fs_append, "Appended");
}

MiniosStatus cmd_delete(Shell *shell, int argc, char *const argv[])
{
    (void)argc;
    MiniosStatus status = fs_delete(shell->files, argv[1]);
    if (status != MINIOS_OK)
        return report(shell, argv[1], status);
    fputs("File deleted.\n", shell->out);
    return MINIOS_OK;
}
