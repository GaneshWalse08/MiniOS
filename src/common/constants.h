/* Project-wide limits and identity strings. */
#ifndef MINIOS_COMMON_CONSTANTS_H
#define MINIOS_COMMON_CONSTANTS_H

#define MINIOS_NAME        "MiniOS"
#define MINIOS_VERSION     "1.0"
#define MINIOS_DESCRIPTION "Operating System Simulator"

/* Longest accepted command line, excluding the newline and terminator. */
#define MINIOS_MAX_LINE 1024

/* Most tokens in one command line, counting the command name. */
#define MINIOS_MAX_TOKENS 16

/* Directory holding assembly programs, relative to where MiniOS is started. */
#define MINIOS_PROGRAM_DIR "programs"

/* Host directory for MiniOS files, relative to where MiniOS is started. */
#define MINIOS_STORAGE_DIR "storage"

/* Command lines remembered by `history`; older ones are overwritten. */
#define MINIOS_HISTORY_SIZE 50

#endif
