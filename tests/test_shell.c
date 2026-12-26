/* Shell tests: single commands, then whole sessions through real streams. */
#include "test.h"

#include "shell/shell.h"

/* tmpfile() needs administrator rights on some Windows runtimes, so files are
 * created in the build directory given on the command line instead. */
static char in_path[512];
static char out_path[512];
static FileSystem files; /* in the build directory, not the real storage */
static char output[65536]; /* text written by the shell in the last run */

static FILE *open_or_die(const char *path)
{
    FILE *file = fopen(path, "w+b");
    if (file == NULL) {
        perror(path);
        exit(EXIT_FAILURE);
    }
    return file;
}

static void capture(FILE *out)
{
    rewind(out);
    size_t n = fread(output, 1, sizeof output - 1, out);
    output[n] = '\0';
}

/* Run a complete session with the given bytes as input. */
static MiniosStatus run_session(const char *input, size_t size)
{
    Kernel kernel;
    kernel_init(&kernel);
    FILE *in = open_or_die(in_path);
    FILE *out = open_or_die(out_path);
    CHECK(fwrite(input, 1, size, in) == size);
    rewind(in);

    Shell *shell = shell_create(&kernel, &files, in, out);
    CHECK(shell != NULL);
    MiniosStatus status = shell_run(shell);
    shell_destroy(shell);
    kernel_destroy(&kernel);

    capture(out);
    fclose(in);
    fclose(out);
    return status;
}

/* Execute one line in a fresh shell and capture what it printed. */
static MiniosStatus run_line(const char *line)
{
    Kernel kernel;
    kernel_init(&kernel);
    FILE *out = open_or_die(out_path);
    Shell *shell = shell_create(&kernel, &files, NULL, out);
    CHECK(shell != NULL);
    MiniosStatus status = shell_execute_line(shell, line);
    shell_destroy(shell);
    kernel_destroy(&kernel);
    capture(out);
    fclose(out);
    return status;
}

static int contains(const char *text)
{
    return strstr(output, text) != NULL;
}

static void test_valid_commands(void)
{
    CHECK(run_line("help") == MINIOS_OK);
    CHECK(contains("version") && contains("history [count]") && contains("exit"));
    CHECK(run_line("help exit") == MINIOS_OK);
    CHECK(contains("Usage: exit"));
    CHECK(run_line("version") == MINIOS_OK);
    CHECK_STR(output, "MiniOS v1.0\nOperating System Simulator\nWritten in C\n");
    CHECK(run_line("status") == MINIOS_OK);
    CHECK(contains("Simulated time: 0 ticks"));
}

static void test_invalid_commands(void)
{
    CHECK(run_line("launch") == MINIOS_ERR_UNKNOWN);
    CHECK(contains("unknown command 'launch'"));
    CHECK(run_line("HELP") == MINIOS_ERR_UNKNOWN);
    CHECK(run_line("\"\"") == MINIOS_ERR_UNKNOWN);
    CHECK(run_line("help launch") == MINIOS_ERR_UNKNOWN);
    CHECK(run_line("version now") == MINIOS_ERR_INVALID);
    CHECK(contains("too many arguments") && contains("Usage: version"));
    CHECK(run_line("help a b") == MINIOS_ERR_INVALID);
    CHECK(run_line("version \"x") == MINIOS_ERR_INVALID);
    CHECK(contains("missing closing quote"));
    CHECK(run_line("clear") == MINIOS_ERR_IO); /* a file, not a terminal */
}

static void test_empty_line(void)
{
    CHECK(run_line("") == MINIOS_OK);
    CHECK_STR(output, "");
    CHECK(run_line("  \t ") == MINIOS_OK);
    CHECK_STR(output, "");
}

static void test_history(void)
{
    Kernel kernel;
    kernel_init(&kernel);
    FILE *out = open_or_die(out_path);
    Shell *shell = shell_create(&kernel, &files, NULL, out);
    CHECK(shell != NULL);

    CHECK(shell_history_count(shell) == 0);
    CHECK(shell_history_get(shell, 0) == NULL);

    /* Blank and unsafe lines are not remembered; mistakes are. */
    shell_execute_line(shell, "   ");
    shell_execute_line(shell, "x\x1b[2J");
    CHECK(shell_history_count(shell) == 0);
    shell_execute_line(shell, "tpyo");
    CHECK(shell_history_count(shell) == 1);
    CHECK_STR(shell_history_get(shell, 0), "tpyo");

    /* Overfill the ring: line n is "cmd<n>", and the oldest are dropped. */
    char line[32];
    for (int i = 2; i <= MINIOS_HISTORY_SIZE + 3; i++) {
        snprintf(line, sizeof line, "cmd%d", i);
        shell_execute_line(shell, line);
    }
    CHECK(shell_history_count(shell) == MINIOS_HISTORY_SIZE);
    CHECK_STR(shell_history_get(shell, 0), "cmd4");
    snprintf(line, sizeof line, "cmd%d", MINIOS_HISTORY_SIZE + 3);
    CHECK_STR(shell_history_get(shell, MINIOS_HISTORY_SIZE - 1), line);
    CHECK(shell_history_get(shell, MINIOS_HISTORY_SIZE) == NULL);

    /* `history 2` shows the previous line and itself, numbered from the start. */
    rewind(out);
    CHECK(shell_execute_line(shell, "history 2") == MINIOS_OK);
    fputc('\0', out);
    capture(out);
    CHECK_STR(output, "   53  cmd53\n   54  history 2\n");

    CHECK(shell_execute_line(shell, "history 0") == MINIOS_ERR_RANGE);
    CHECK(shell_execute_line(shell, "history 51") == MINIOS_ERR_RANGE);
    CHECK(shell_execute_line(shell, "history two") == MINIOS_ERR_INVALID);

    shell_destroy(shell);
    kernel_destroy(&kernel);
    fclose(out);
}

static MiniosStatus run_script(const char *script)
{
    return run_session(script, strlen(script));
}

static void test_sessions(void)
{
    /* exit stops the session, so nothing after it runs. */
    CHECK(run_script("status\nexit\nversion\n") == MINIOS_OK);
    CHECK(contains("Type 'help' to get started."));
    CHECK(contains("MiniOS has shut down."));
    CHECK(!contains("Written in C"));

    /* End of input also shuts down, including with no final newline. */
    CHECK(run_script("") == MINIOS_OK);
    CHECK(contains("MiniOS has shut down."));
    CHECK(run_script("version") == MINIOS_OK);
    CHECK(contains("Written in C"));

    /* Errors do not end the session or count as commands run. */
    CHECK(run_script("nope\r\nversion\r\nstatus\r\nexit\r\n") == MINIOS_OK);
    CHECK(contains("unknown command 'nope'"));
    CHECK(contains("Commands run:   1\n"));
}

static void test_session_bad_input(void)
{
    /* An overlong line ending in a valid command: neither part may run. */
    static char big[MINIOS_MAX_LINE * 3];
    memset(big, ' ', sizeof big);
    const char tail[] = "version\nstatus\n";
    memcpy(big + sizeof big - (sizeof tail - 1), tail, sizeof tail - 1);
    CHECK(run_session(big, sizeof big) == MINIOS_OK);
    CHECK(contains("too long (limit: 1024 characters)"));
    CHECK(!contains("Written in C"));
    CHECK(contains("Simulated time")); /* the next line still works */

    /* A NUL byte must not hide the rest of the line. */
    static const char nul[] = "version\0junk\nstatus\n";
    CHECK(run_session(nul, sizeof nul - 1) == MINIOS_OK);
    CHECK(contains("control character"));
    CHECK(!contains("Written in C"));
    CHECK(contains("Simulated time"));
}

static void test_process_commands(void)
{
    CHECK(run_script("ps\nrun Calc 5 2\nrun Editor 3\nps\nprocess 102\n"
                     "kill 101\nkill 101\nprocess 101\nstatus\n") == MINIOS_OK);
    CHECK(contains("No processes."));
    CHECK(contains("Process 101 (Calc) created: READY."));
    CHECK(contains("It has no program, so it is never executed."));
    CHECK(contains("101         Calc          READY              2        0        5          5         -\n"));
    CHECK(contains("102         Editor        READY              5        0        3          3         -\n"));
    CHECK(contains("Name:       Editor\nState:      READY\n"));
    CHECK(contains("Process 101 terminated.\n"));
    CHECK(contains("process 101 has already terminated"));
    CHECK(contains("Terminated: tick 0 (killed)"));
    CHECK(contains("Processes:      1 active, 1 terminated"));
}

static void test_process_command_errors(void)
{
    CHECK(run_line("run") == MINIOS_ERR_INVALID);
    CHECK(contains("missing arguments") && contains("Usage: run <file.asm> [priority]\n       run <name> <burst>"));
    CHECK(run_line("run a") == MINIOS_ERR_INVALID);
    CHECK(run_line("run a 1 1 1 1") == MINIOS_ERR_INVALID);
    CHECK(run_line("run a 0") == MINIOS_ERR_RANGE);
    CHECK(contains("burst must be"));
    CHECK(run_line("run a five") == MINIOS_ERR_INVALID);
    CHECK(run_line("run a 5 11") == MINIOS_ERR_RANGE);
    CHECK(contains("priority must be"));
    CHECK(run_line("run a 5 1 -1") == MINIOS_ERR_RANGE);
    CHECK(contains("arrival must be"));
    CHECK(run_line("run a/b 5") == MINIOS_ERR_INVALID);
    CHECK(contains("a name needs"));
    CHECK(run_line("run \"\" 5") == MINIOS_ERR_INVALID);
    CHECK(run_line("ps all") == MINIOS_ERR_INVALID);
    CHECK(run_line("kill") == MINIOS_ERR_INVALID);
    CHECK(run_line("kill abc") == MINIOS_ERR_INVALID);
    CHECK(contains("'abc' is not a valid PID"));
    CHECK(run_line("kill -1") == MINIOS_ERR_RANGE);
    CHECK(run_line("kill 101") == MINIOS_ERR_UNKNOWN);
    CHECK(run_line("process 101") == MINIOS_ERR_UNKNOWN);
    CHECK(contains("no process with PID 101"));
}

static void test_schedule_command(void)
{
    CHECK(run_script("run A 5 2 0\nrun B 3 1 1\nrun Gone 9\nkill 103\n"
                     "schedule rr 2\nps\n") == MINIOS_OK);
    CHECK(contains("Algorithm: Round Robin (quantum 2)\n"));
    CHECK(contains("0      2      4      6      7      8\n"
                   "| P101 | P102 | P101 | P102 | P101 |\n"));
    CHECK(!contains("P103")); /* terminated processes are not scheduled */
    CHECK(contains("P101        0      5           8           8        3         0  A\n"));
    CHECK(contains("P102        1      3           7           6        3         1  B\n"));
    CHECK(contains("Average waiting time:    3.00 ticks\n"));
    CHECK(contains("Average turnaround time: 7.00 ticks\n"));
    CHECK(contains("Average response time:   0.50 ticks\n"));
    CHECK(contains("CPU utilization:         100.00% (busy 8 of 8 ticks)\n"));
    CHECK(contains("Throughput:              0.2500 processes per tick\n"));
    CHECK(contains("Context switches:        4\n"));
    /* The real processes are untouched. */
    CHECK(contains("101         A             READY              2        0        5          5         -\n"));

    CHECK(run_script("run A 5 2 0\nrun B 3 1 1\nschedule compare 2\n") == MINIOS_OK);
    CHECK(contains("First Come First Serve        2.00        6.00      2.00         1\n"));
    CHECK(contains("Round Robin (quantum 2)       3.00        7.00      0.50         4\n"));
    CHECK(contains("Priority (preemptive)         1.50        5.50      0.00         2\n"));
}

static void test_schedule_command_errors(void)
{
    CHECK(run_line("schedule") == MINIOS_ERR_INVALID);
    CHECK(run_line("schedule fcfs") == MINIOS_ERR_INVALID);
    CHECK(contains("no processes to schedule"));
    CHECK(run_line("schedule lottery") == MINIOS_ERR_UNKNOWN);
    CHECK(contains("fcfs, sjf, rr, priority, priority-p or compare"));
    CHECK(run_line("schedule fcfs 2") == MINIOS_ERR_INVALID);
    CHECK(contains("does not use a quantum"));
    CHECK(run_line("schedule rr 0") == MINIOS_ERR_RANGE);
    CHECK(run_line("schedule rr x") == MINIOS_ERR_INVALID);
    CHECK(contains("quantum must be"));
}

/* These tests read programs/, so they must start in the project directory. */
static void test_program_commands(void)
{
    CHECK(run_script("run sample_program.asm\nps\nexecute\nregisters\ncpu\nps\n"
                     "process 101\nlogs\n") == MINIOS_OK);
    CHECK(contains("Process 101 (sample_program.asm) created: READY, 5 instructions."));
    CHECK(contains("[P101] 30\n[P101] program completed\n"));
    CHECK(contains("Round Robin, quantum 2: 5 ticks (0 idle), clock now 5."));
    CHECK(contains("Programs: 1 completed, 0 faulted, 0 unfinished."));
    CHECK(contains("R1  = 10\nR2  = 20\nR3  = 30\nR4  = 0\nACC = 30\nPC  = 5\n"));
    CHECK(contains("State:            IDLE"));
    CHECK(contains("Instruction reg.: HALT"));
    CHECK(contains("Terminated: tick 5 (completed)"));
    CHECK(contains("software interrupt: P101 PRINT 30"));

    CHECK(run_script("run calculator.asm\nrun arithmetic.asm\nrun divide_by_zero.asm\n"
                     "run io_wait.asm\nexecute 3\nprocess 103\n") == MINIOS_OK);
    CHECK(contains("[P101] 120\n"));
    CHECK(contains("[P102] 26\n") && contains("[P102] 14\n"));
    CHECK(contains("[P102] 120\n") && contains("[P102] 3\n"));
    CHECK(contains("[P103] fault at line 4: division by zero\n"));
    CHECK(contains("[P104] 1\n") && contains("[P104] 2\n"));
    CHECK(contains("Programs: 3 completed, 1 faulted, 0 unfinished."));
    CHECK(contains("Fault:      division by zero (line 4)"));

    /* An endless program pauses, stays RUNNING, and can be killed. */
    CHECK(run_script("run infinite_loop.asm 1\nexecute 5 100\nps\ncpu\nkill 101\n"
                     "execute\nstatus\n") == MINIOS_OK);
    CHECK(contains("Paused at the tick limit."));
    CHECK(contains("RUNNING            1        0        -          -       100\n"));
    CHECK(contains("State:            BUSY\nProcess:          101 (infinite_loop.asm)"));
    CHECK(contains("no program to execute"));
    CHECK(contains("Simulated time: 100 ticks"));
}

static void test_program_command_errors(void)
{
    CHECK(run_line("run missing.asm") == MINIOS_ERR_UNKNOWN);
    CHECK(contains("programs/missing.asm: cannot open the file"));
    CHECK(run_line("run ../Makefile.asm") == MINIOS_ERR_INVALID);
    CHECK(run_line("run ..\\x.asm") == MINIOS_ERR_INVALID);
    CHECK(run_line("run C:x.asm") == MINIOS_ERR_INVALID);
    CHECK(contains("a name needs"));
    CHECK(run_line("run sample_program.asm 11") == MINIOS_ERR_RANGE);
    CHECK(run_line("run sample_program.asm 1 2") == MINIOS_ERR_INVALID);
    CHECK(run_line("execute") == MINIOS_ERR_UNKNOWN);
    CHECK(run_line("execute 0") == MINIOS_ERR_RANGE);
    CHECK(run_line("execute 2 0") == MINIOS_ERR_RANGE);
    CHECK(run_line("logs 0") == MINIOS_ERR_RANGE);
    CHECK(run_line("logs") == MINIOS_OK);
    CHECK(contains("No events."));
    CHECK(run_line("cpu") == MINIOS_OK);
    CHECK(contains("Process:          none\n") && contains("Instruction reg.: empty"));
    /* Programs have no declared burst, so they cannot be simulated. */
    CHECK(run_script("run sample_program.asm\nschedule fcfs\n") == MINIOS_OK);
    CHECK(contains("no processes to schedule"));
}

static void test_memory_commands(void)
{
    CHECK(run_script("memory config 512 256\nmemory policy fifo\nrun A 5\nallocate 101 700\n"
                     "translate 101 250\npagefault 101 250\ntranslate 101 250\n"
                     "pagefault 101 0\npagefault 101 256\npagefault 101 512\n"
                     "page-table 101\nmemory\nmemory frames\ndeallocate 101 0\n"
                     "translate 101 0\nmemory\n") == MINIOS_OK);
    CHECK(contains("Memory:    4096 Bytes\nPage Size: 256 Bytes\n")); /* banner */
    CHECK(contains("Memory: 512 bytes in 2 frames of 256 bytes."));
    CHECK(contains("Allocated 700 bytes for process 101 at virtual address 0: 3 pages"));
    CHECK(contains("Offset:           250\nFrame Number:     none."));
    CHECK(contains("Loaded into frame 0.\n"));
    CHECK(contains("Page Number:      0\nOffset:           250\n"
                   "Frame Number:     0\nPhysical Address: 250\n"));
    CHECK(contains("Page hit: the page is already in memory."));
    CHECK(contains("FIFO evicted page 0 of process 101 (unchanged, so not written back)"));
    CHECK(contains("   0     0 -  255  no           -  -\n"));
    CHECK(contains("   1   256 -  511  yes          1  no\n"));
    CHECK(contains("   2   512 -  767  yes          0  no\n"));
    CHECK(contains("3 of 16 pages allocated, 2 in memory. Page faults: 3."));
    CHECK(contains("Used Memory:  512 bytes (2 frames)"));
    CHECK(contains("Internal fragmentation:   68 bytes"));
    CHECK(contains("Accesses:           4\nPage hits:          1\n"
                   "Page faults:        3 (75.00%)\nReplacements:       1 (0 written back)"));
    CHECK(contains("    0      101     2  no\n"));
    CHECK(contains("address 0 is not allocated to process 101"));
    CHECK(contains("Used Memory:  0 bytes (0 frames)"));

    CHECK(run_line("replacement 3 7,0,1,2,0,3,0,4,2,3,0,3,2,1,2,0,1,7,0,1") == MINIOS_OK);
    CHECK(contains("FIFO           15     5      75.00%            12\n"));
    CHECK(contains("LRU            12     8      60.00%             9\n"));
    CHECK(contains("Optimal         9    11      45.00%             6\n"));

    /* Without a PID, the running (here: paused) process is used. */
    CHECK(run_script("run page_walk.asm\nexecute 2 3\ntranslate 0\nexecute\n") == MINIOS_OK);
    CHECK(contains("Process:          101\nVirtual Address:  0\n"));
    CHECK(contains("[P101] 120\n"));
    CHECK(run_script("run bad_address.asm\nexecute\n") == MINIOS_OK);
    CHECK(contains("[P101] fault at line 4: invalid memory address"));
}

static void test_memory_command_errors(void)
{
    CHECK(run_line("memory bogus") == MINIOS_ERR_INVALID);
    CHECK(run_line("memory frames") == MINIOS_OK);
    CHECK(run_line("memory policy optimal") == MINIOS_ERR_UNKNOWN);
    CHECK(run_line("memory config 4096 100") == MINIOS_ERR_RANGE);
    CHECK(run_line("memory config 4000 256") == MINIOS_ERR_RANGE);
    CHECK(run_line("memory config 65537 256") == MINIOS_ERR_RANGE);
    CHECK(run_line("allocate 101 5") == MINIOS_ERR_UNKNOWN);
    CHECK(run_line("page-table x") == MINIOS_ERR_INVALID);
    CHECK(run_line("translate 0") == MINIOS_ERR_INVALID);
    CHECK(contains("a PID is needed"));
    CHECK(run_line("replacement 0 1,2") == MINIOS_ERR_RANGE);
    CHECK(run_line("replacement 3 1,,2") == MINIOS_ERR_INVALID);
    CHECK(run_line("replacement 3 1,2,") == MINIOS_ERR_INVALID);
    CHECK(run_line("replacement 3 \"\"") == MINIOS_ERR_INVALID);
    CHECK(run_line("replacement 3 1,-2") == MINIOS_ERR_INVALID);
    CHECK(run_script("run A 5\nmemory config 4096 256\nallocate 101 0\nallocate 101 4097\n"
                     "allocate 101 4096\nallocate 101 1\ndeallocate 101 8\n"
                     "translate 101 4096\ntranslate 101 -1\nkill 101\n"
                     "page-table 101\n") == MINIOS_OK);
    CHECK(contains("only while no process is active"));
    CHECK(contains("size must be a whole number from 1 to 4096"));
    CHECK(contains("no free virtual range of 1 bytes"));
    CHECK(contains("no allocation of process 101 starts at address 8"));
    CHECK(contains("address must be a whole number from 0 to 4095"));
    CHECK(contains("process 101 has terminated and has no memory"));
}

static void delete_all_files(void)
{
    FileInfo *list = NULL;
    size_t count = 0;
    CHECK(fs_list(&files, &list, &count) == MINIOS_OK);
    for (size_t i = 0; i < count; i++)
        CHECK(fs_delete(&files, list[i].name) == MINIOS_OK);
    free(list);
}

static void test_file_commands(void)
{
    CHECK(run_script("files\ncreate notes.txt\nread notes.txt\nwrite notes.txt\n"
                     "  Hello from \"MiniOS\".\nread notes.txt\n"
                     "append notes.txt \"second line\"\nfiles\nfile notes.txt\n") == MINIOS_OK);
    CHECK(contains("No files."));
    CHECK(contains("File created successfully."));
    CHECK(contains("(empty file)"));
    /* The answer to the question is taken literally, blanks and quotes too. */
    CHECK(contains("Enter content: Wrote 23 bytes.\n"));
    CHECK(contains("MiniOS>   Hello from \"MiniOS\".\n"));
    CHECK(contains("Appended 12 bytes."));
    CHECK(contains("notes.txt               35  "));
    CHECK(contains("1 file, 35 bytes"));
    CHECK(contains("Size:      35 bytes"));

    /* A new shell and kernel still see the file: it survives a restart. */
    CHECK(run_line("read notes.txt") == MINIOS_OK);
    CHECK_STR(output, "  Hello from \"MiniOS\".\nsecond line\n");
    CHECK(run_line("write notes.txt short") == MINIOS_OK);
    CHECK(run_line("read notes.txt") == MINIOS_OK);
    CHECK_STR(output, "short\n");
    CHECK(run_line("delete notes.txt") == MINIOS_OK);
    CHECK(run_line("files") == MINIOS_OK);
    CHECK_STR(output, "No files.\n");

    /* Control characters from outside MiniOS do not reach the terminal. */
    CHECK(run_line("create raw") == MINIOS_OK);
    CHECK(fs_write(&files, "raw", "a\x1b[2Jb", 6) == MINIOS_OK);
    CHECK(run_line("read raw") == MINIOS_OK);
    CHECK_STR(output, "a?[2Jb\n");
    CHECK(run_line("delete raw") == MINIOS_OK);
}

static void test_file_command_errors(void)
{
    CHECK(run_line("create ../escape.txt") == MINIOS_ERR_INVALID);
    CHECK(contains("is not a valid file name"));
    CHECK(run_line("read ..\\..\\x") == MINIOS_ERR_INVALID);
    CHECK(run_line("delete /etc/passwd") == MINIOS_ERR_INVALID);
    CHECK(run_line("read none.txt") == MINIOS_ERR_UNKNOWN);
    CHECK(contains("there is no file 'none.txt'"));
    CHECK(run_line("write none.txt") == MINIOS_ERR_UNKNOWN); /* without asking */
    CHECK(run_line("append none.txt x") == MINIOS_ERR_UNKNOWN);
    CHECK(run_line("create a.txt") == MINIOS_OK);
    CHECK(run_line("create a.txt") == MINIOS_ERR_EXISTS);
    CHECK(contains("already exists"));
    CHECK(run_line("write a.txt two words") == MINIOS_ERR_INVALID);

    /* Problems with the answer leave the file alone and the session usable. */
    CHECK(run_script("write a.txt kept\nwrite a.txt\nbad\x1b[2J\nread a.txt\n"
                     "write a.txt") == MINIOS_OK);
    CHECK(contains("the text contains a control character"));
    CHECK(contains("MiniOS> kept\n"));
    CHECK(contains("no text was entered"));
    CHECK(contains("MiniOS has shut down."));
    CHECK(run_line("delete a.txt") == MINIOS_OK);
}

/* All six modules in one session; the numbers were followed by hand. */
static void test_everything_together(void)
{
    CHECK(run_script(
        "run sample_program.asm\nrun io_wait.asm\nrun divide_by_zero.asm\n"
        "run infinite_loop.asm\nrun Exercise 4\nexecute 2 40\nkill 104\n"
        "create log.txt\nwrite log.txt done\nschedule rr\nstats\n") == MINIOS_OK);
    CHECK(contains("[P101] 30\n"));
    CHECK(contains("[P103] fault at line 4: division by zero"));
    CHECK(contains("Programs: 2 completed, 1 faulted, 1 unfinished."));
    CHECK(contains("0      4\n| P105 |\n"));
    CHECK(contains("  READY               1\n"));
    CHECK(contains("  TERMINATED          4\n"));
    CHECK(contains("2 completed, 1 fault, 1 kill"));
    CHECK(contains("  Clock               40 ticks (0 idle)\n"));
    CHECK(contains("  Utilization         100.00%\n"));
    CHECK(contains("  Interrupts: termination 3\n"));
    CHECK(contains("  Interrupts: I/O         1\n"));
    CHECK(contains("  Interrupts: software    4\n"));
    CHECK(contains("  Stored              1 (5 bytes)\n"));
    CHECK(run_line("stats") == MINIOS_OK); /* nothing has run: no division by 0 */
    CHECK(contains("  Utilization         0.00%\n"));
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    snprintf(in_path, sizeof in_path, "%s/shell_in.tmp", dir);
    snprintf(out_path, sizeof out_path, "%s/shell_out.tmp", dir);

    char storage[512];
    snprintf(storage, sizeof storage, "%s/shell_storage", dir);
    CHECK(fs_init(&files, storage) == MINIOS_OK);
    delete_all_files();

    test_valid_commands();
    test_invalid_commands();
    test_empty_line();
    test_history();
    test_sessions();
    test_session_bad_input();
    test_process_commands();
    test_process_command_errors();
    test_schedule_command();
    test_schedule_command_errors();
    test_program_commands();
    test_program_command_errors();
    test_memory_commands();
    test_memory_command_errors();
    test_file_commands();
    test_file_command_errors();
    test_everything_together();
    delete_all_files();

    remove(in_path);
    remove(out_path);
    return test_summary("shell");
}
