/* MiniOS entry point: create the kernel and shell, run, clean up. */
#include <stdio.h>
#include <stdlib.h>

#include "kernel/kernel.h"
#include "shell/shell.h"

int main(void)
{
    Kernel kernel;
    kernel_init(&kernel);

    Shell *shell = shell_create(&kernel, stdin, stdout);
    if (shell == NULL) {
        kernel_destroy(&kernel);
        fputs("minios: out of memory\n", stderr);
        return EXIT_FAILURE;
    }

    MiniosStatus status = shell_run(shell);
    shell_destroy(shell);
    kernel_destroy(&kernel);

    if (status != MINIOS_OK) {
        fprintf(stderr, "minios: %s\n", minios_status_text(status));
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
