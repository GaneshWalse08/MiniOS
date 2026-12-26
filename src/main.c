/* MiniOS entry point: create the kernel, file system and shell, run, clean up. */
#include <stdio.h>
#include <stdlib.h>

#include "common/constants.h"
#include "filesystem/filesystem.h"
#include "kernel/kernel.h"
#include "shell/shell.h"

int main(void)
{
    Kernel kernel;
    kernel_init(&kernel);

    FileSystem files;
    MiniosStatus status = fs_init(&files, MINIOS_STORAGE_DIR);

    Shell *shell =
        status == MINIOS_OK ? shell_create(&kernel, &files, stdin, stdout) : NULL;
    if (shell == NULL) {
        kernel_destroy(&kernel);
        if (status == MINIOS_OK)
            status = MINIOS_ERR_NO_MEMORY;
        fprintf(stderr, "minios: %s\n", minios_status_text(status));
        return EXIT_FAILURE;
    }

    status = shell_run(shell);
    shell_destroy(shell);
    kernel_destroy(&kernel);

    if (status != MINIOS_OK) {
        fprintf(stderr, "minios: %s\n", minios_status_text(status));
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
