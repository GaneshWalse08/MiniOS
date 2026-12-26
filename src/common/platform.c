#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L /* fileno() and isatty() are not ISO C */
#endif

#include "common/platform.h"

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
#else
#include <unistd.h>

static bool terminal_accepts_ansi(FILE *out)
{
    return isatty(fileno(out)) != 0;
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
