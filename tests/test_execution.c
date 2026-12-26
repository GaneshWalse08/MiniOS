/* Tests of whole programs running under the kernel: interrupts, context
 * switches, I/O waits, pausing and resource release. */
#include "test.h"

#include "cpu/assembler.h"
#include "kernel/kernel.h"
#include "kernel/statistics.h"

static Kernel kernel;
static ExecutionReport report;
static char console_path[512];
static FILE *console;
static char printed[65536];

static void start(void)
{
    kernel_init(&kernel);
    console = fopen(console_path, "w+b");
    if (console == NULL) {
        perror(console_path);
        exit(EXIT_FAILURE);
    }
}

static void finish(void)
{
    rewind(console);
    size_t size = fread(printed, 1, sizeof printed - 1, console);
    printed[size] = '\0';
    fclose(console);
    kernel_destroy(&kernel);
}

static PCB *spawn(const char *source)
{
    Program *program = NULL;
    AsmError error;
    PCB *pcb = NULL;
    if (assembler_assemble(source, &program, &error) != MINIOS_OK ||
        kernel_spawn_program(&kernel, "test", 5, program, &pcb) != MINIOS_OK) {
        printf("cannot start test program: line %d: %s\n", error.line, error.message);
        exit(EXIT_FAILURE);
    }
    return pcb;
}

static MiniosStatus execute(int quantum, int ticks)
{
    return kernel_execute(&kernel, quantum, ticks, console, &report);
}

/* True if the log is exactly these "tick text" lines. */
static int log_is(const char *const *expected, size_t count)
{
    int same = eventlog_count(&kernel.log) == count;
    for (size_t i = 0; i < count && same; i++) {
        const Event *event = eventlog_get(&kernel.log, i);
        char line[160];
        snprintf(line, sizeof line, "%d %s", (int)event->tick, event->text);
        same = strcmp(line, expected[i]) == 0;
        if (!same)
            printf("  event %d expected: %s\n  actual: %s\n", (int)i, expected[i], line);
    }
    return same;
}

/* Two programs under quantum 2, followed step by step by hand. */
static void test_interrupt_sequence(void)
{
    start();
    PCB *a = spawn("ADD R1, R1, 1\nIO 3\nPRINT R1\nHALT");
    PCB *b = spawn("NOP\nNOP\nNOP\nHALT");
    CHECK(execute(2, 100) == MINIOS_OK);
    static const char *const expected[] = {
        "0 P101 created from test",
        "0 P102 created from test",
        "0 P101 dispatched at PC 0",
        "2 software interrupt: P101 waits 3 ticks for I/O",
        "2 P102 dispatched at PC 0 (context switch)",
        "4 timer interrupt: P102 continues, nothing else is ready",
        "5 I/O interrupt: P101 is ready",
        "6 termination interrupt: P102 halted",
        "6 P102 terminated: completed",
        "6 P101 dispatched at PC 2 (context switch)",
        "7 software interrupt: P101 PRINT 1",
        "8 termination interrupt: P101 halted",
        "8 P101 terminated: completed",
    };
    CHECK(log_is(expected, sizeof expected / sizeof expected[0]));
    CHECK(kernel.interrupt_counts[INTERRUPT_TIMER] == 1);
    CHECK(kernel.interrupt_counts[INTERRUPT_IO] == 1);
    CHECK(kernel.interrupt_counts[INTERRUPT_SOFTWARE] == 2);
    CHECK(kernel.interrupt_counts[INTERRUPT_TERMINATION] == 2);
    CHECK(kernel.context_switches == 2 && kernel.clock_ticks == 8);
    CHECK(a->cpu_time == 4 && b->cpu_time == 4);
    CHECK(report.completed == 2 && report.faulted == 0 && report.unfinished == 0);
    finish();
    CHECK_STR(printed, "[P102] program completed\n[P101] 1\n[P101] program completed\n");
}

static void test_idle_while_waiting(void)
{
    start();
    spawn("IO 10\nHALT");
    CHECK(execute(2, 100) == MINIOS_OK);
    CHECK(kernel.clock_ticks == 12 && report.ticks == 12 && report.idle_ticks == 10);
    SystemStats stats;
    statistics_collect(&kernel, &stats);
    CHECK(stats.completed == 1 && stats.average_turnaround == 12.0);
    CHECK(stats.average_waiting == 0.0); /* waiting for I/O is not READY time */
    CHECK(stats.cpu_utilization > 16.66 && stats.cpu_utilization < 16.67);
    finish();

    /* The limit can fall inside an idle period. */
    start();
    PCB *pcb = spawn("IO 10\nHALT");
    CHECK(execute(2, 4) == MINIOS_OK);
    CHECK(kernel.clock_ticks == 4 && pcb->state == PROCESS_WAITING);
    CHECK(report.unfinished == 1 && kernel.cpu.state == CPU_IDLE);
    CHECK(execute(2, 100) == MINIOS_OK);
    CHECK(kernel.clock_ticks == 12 && pcb->state == PROCESS_TERMINATED);
    finish();
}

/* Every program uses all registers, the zero flag and the same data address.
 * If a switch lost or mixed any of these, the results would change. */
static void test_context_and_data_isolation(void)
{
    enum { PROGRAMS = 8 };
    for (int quantum = 1; quantum <= 7; quantum++) {
        start();
        PCB *pcbs[PROGRAMS];
        char source[512];
        for (int i = 0; i < PROGRAMS; i++) {
            snprintf(source, sizeof source,
                     "LOAD R1, %d\nLOAD R4, %d\nSTORE R4, [0]\n"
                     "loop: LOAD R2, [0]\nADD R2, R2, R1\nSTORE R2, [0]\n"
                     "ADD R3, R3, 1\nSUB R1, R1, 1\nJNZ loop\nLOAD R2, [0]\nHALT",
                     i + 3, i * 1000);
            pcbs[i] = spawn(source);
        }
        CHECK(execute(quantum, 100000) == MINIOS_OK);
        CHECK(report.completed == PROGRAMS);
        for (int i = 0; i < PROGRAMS; i++) {
            const int32_t *r = pcbs[i]->context.registers;
            int n = i + 3;
            CHECK(r[REG_R1] == 0 && r[REG_R3] == n && r[REG_R4] == i * 1000);
            CHECK(r[REG_R2] == i * 1000 + n * (n + 1) / 2);
            CHECK(pcbs[i]->cpu_time == (uint64_t)(5 + 6 * n));
        }
        finish();
    }
}

static void spawn_mixture(void)
{
    spawn("LOAD R1, 4\nloop: PRINT R1\nIO 3\nSUB R1, R1, 1\nJNZ loop\nHALT");
    spawn("LOAD R1, 9\nloop: SUB R1, R1, 1\nJNZ loop\nPRINT 7\nHALT");
    spawn("IO 2\nIO 5\nDIV R1, 1, 0\nHALT");
}

/* Pausing after every tick must not change anything that happens. */
static void test_pause_is_invisible(void)
{
    static Event events[EVENTLOG_SIZE];
    static char first_output[sizeof printed];

    start();
    spawn_mixture();
    CHECK(execute(3, 100000) == MINIOS_OK);
    size_t count = eventlog_count(&kernel.log);
    for (size_t i = 0; i < count; i++)
        events[i] = *eventlog_get(&kernel.log, i);
    uint64_t clock = kernel.clock_ticks;
    uint64_t switches = kernel.context_switches;
    finish();
    strcpy(first_output, printed);

    start();
    spawn_mixture();
    int calls = 0;
    do {
        CHECK(execute(3, 1) == MINIOS_OK);
        calls++;
    } while (report.unfinished > 0 && calls < 1000);
    CHECK((uint64_t)calls == clock && kernel.clock_ticks == clock);
    CHECK(kernel.context_switches == switches);
    CHECK(eventlog_count(&kernel.log) == count);
    int differences = 0;
    for (size_t i = 0; i < count; i++) {
        const Event *event = eventlog_get(&kernel.log, i);
        differences += event == NULL || event->tick != events[i].tick ||
                       strcmp(event->text, events[i].text) != 0;
    }
    CHECK(differences == 0);
    finish();
    CHECK_STR(printed, first_output);
}

static int nearly_equal(double a, double b)
{
    return a - b < 1e-6 && b - a < 1e-6;
}

/*
 * The scheduler simulation (phase 3) and real execution are separate code.
 * For programs without I/O that all start at tick 0, both must finish every
 * process at the same tick and make the same number of context switches.
 */
static void test_matches_scheduler(void)
{
    static SchedResult simulated;
    unsigned seed = 7;
    int mismatches = 0;
    for (int round = 0; round < 200; round++) {
        start();
        Kernel exercises;
        kernel_init(&exercises);
        PCB *pcbs[10];
        int count = 1 + (int)((seed = seed * 1103515245u + 12345u) >> 16) % 10;
        for (int i = 0; i < count; i++) {
            int length = 1 + (int)((seed = seed * 1103515245u + 12345u) >> 16) % 30;
            char source[256] = "";
            for (int j = 1; j < length; j++)
                strcat(source, "NOP\n");
            strcat(source, "HALT");
            pcbs[i] = spawn(source);
            ProcessSpec spec = { "x", length, 5, 0 };
            PCB *unused = NULL;
            mismatches += kernel_spawn(&exercises, &spec, &unused) != MINIOS_OK;
        }
        int quantum = 1 + (int)((seed = seed * 1103515245u + 12345u) >> 16) % 6;
        mismatches += execute(quantum, 100000) != MINIOS_OK;
        mismatches += kernel_simulate_schedule(&exercises, &sched_round_robin, quantum,
                                               &simulated) != MINIOS_OK;
        for (int i = 0; i < count; i++)
            mismatches += pcbs[i]->termination_time != simulated.jobs[i].completion;
        mismatches += kernel.context_switches != simulated.context_switches;
        mismatches += kernel.clock_ticks != simulated.total_time;

        /* The averages must agree as well; both add up the same integers. */
        SystemStats stats;
        statistics_collect(&kernel, &stats);
        mismatches += !nearly_equal(stats.average_turnaround, simulated.average_turnaround);
        mismatches += !nearly_equal(stats.average_waiting, simulated.average_waiting);
        mismatches += !nearly_equal(stats.average_response, simulated.average_response);
        kernel_destroy(&exercises);
        finish();
    }
    CHECK(mismatches == 0);
}

static void test_kill_in_every_state(void)
{
    start();
    PCB *running = spawn("top: JMP top");
    PCB *waiting = spawn("IO 50\nHALT");
    PCB *ready = spawn("top: JMP top");
    PCB *survivor = spawn("PRINT 9\nHALT");
    /* Two ticks of `running`, one for `waiting` to start I/O, then `ready` is
     * dispatched and the system pauses. */
    CHECK(execute(2, 3) == MINIOS_OK);
    CHECK(kernel.current == ready && waiting->state == PROCESS_WAITING);
    CHECK(running->state == PROCESS_READY);

    CHECK(kernel_kill(&kernel, ready->pid) == MINIOS_OK);   /* was RUNNING */
    CHECK(kernel.current == NULL && kernel.cpu.state == CPU_IDLE);
    CHECK(kernel_kill(&kernel, running->pid) == MINIOS_OK); /* was READY */
    CHECK(kernel_kill(&kernel, waiting->pid) == MINIOS_OK);
    CHECK(waiting->program == NULL && waiting->space == NULL); /* released */
    CHECK(kernel_kill(&kernel, waiting->pid) == MINIOS_ERR_STATE);

    CHECK(execute(2, 100) == MINIOS_OK);
    CHECK(report.completed == 1 && report.unfinished == 0);
    CHECK(survivor->exit_reason == EXIT_REASON_COMPLETED);
    CHECK(kernel.interrupt_counts[INTERRUPT_IO] == 0); /* nobody left to wake */
    finish();
    CHECK_STR(printed, "[P104] 9\n[P104] program completed\n");
}

static void test_faults_are_contained(void)
{
    start();
    PCB *bad = spawn("NOP\n\nSTORE R1, [5000]\nHALT");
    PCB *endless = spawn("NOP"); /* runs off its end */
    PCB *good = spawn("PRINT 3\nHALT");
    CHECK(execute(1, 100) == MINIOS_OK);
    CHECK(report.faulted == 2 && report.completed == 1);
    CHECK(bad->exit_reason == EXIT_REASON_FAULT && bad->fault == FAULT_BAD_ADDRESS);
    CHECK(bad->fault_line == 3);
    CHECK(endless->fault == FAULT_PC_OUT_OF_RANGE && endless->fault_line == 0);
    CHECK(good->exit_reason == EXIT_REASON_COMPLETED);
    finish();
    CHECK(strstr(printed, "[P101] fault at line 3: invalid memory address\n") != NULL);
    CHECK(strstr(printed, "[P102] fault: ran past the end") != NULL);
}

/* 64 waiting processes that all wake on the same tick fill the queue. */
static void test_simultaneous_wakeups(void)
{
    start();
    char source[64];
    for (int i = 0; i < PROCESS_TABLE_SIZE; i++) {
        snprintf(source, sizeof source, "IO %d\nHALT", 100 - i);
        spawn(source);
    }
    CHECK(execute(1, 1000) == MINIOS_OK);
    CHECK(report.completed == PROCESS_TABLE_SIZE);
    CHECK(kernel.interrupt_counts[INTERRUPT_IO] == PROCESS_TABLE_SIZE);
    CHECK(kernel.clock_ticks == 101 + PROCESS_TABLE_SIZE);
    finish();
}

/* 2 programs touching 16 pages each, in memories from 1 to 32 frames. */
static void test_programs_share_memory(void)
{
    static const char walk[] =
        "LOAD R2, %d\nfill: STORE R2, [R1]\nADD R2, R2, 1\nADD R1, R1, 256\n"
        "CMP R1, 4096\nJNZ fill\nLOAD R1, 0\nread: LOAD R3, [R1]\nADD R4, R4, R3\n"
        "ADD R1, R1, 256\nCMP R1, 4096\nJNZ read\nHALT";
    uint64_t ticks = 0;
    for (int policy = REPLACE_FIFO; policy <= REPLACE_LRU; policy++) {
        for (int frames = 1; frames <= 32; frames++) {
            start();
            kernel.mmu.policy = (ReplacementPolicy)policy;
            CHECK(kernel_configure_memory(&kernel, frames * 256, 256) == MINIOS_OK);
            char source[512];
            snprintf(source, sizeof source, walk, 0);
            PCB *a = spawn(source);
            snprintf(source, sizeof source, walk, 100);
            PCB *b = spawn(source);
            CHECK(execute(3, 100000) == MINIOS_OK);
            CHECK(a->context.registers[REG_R4] == 120);
            CHECK(b->context.registers[REG_R4] == 1720);

            const MmuStats *stats = &kernel.mmu.stats;
            CHECK(stats->accesses == 64);
            CHECK(a->page_faults + b->page_faults == stats->faults);
            CHECK(kernel.interrupt_counts[INTERRUPT_PAGE_FAULT] == stats->faults);
            CHECK(frames < 32 ? stats->faults > 32 : stats->faults == 32);
            CHECK(kernel.mmu.memory.used_frames == 0); /* all released */
            /* Page faults take no simulated time. */
            CHECK(ticks == 0 || ticks == kernel.clock_ticks);
            ticks = kernel.clock_ticks;
            finish();
        }
    }
}

static void test_memory_and_processes(void)
{
    start();
    ProcessSpec spec = { "exercise", 5, 5, 0 };
    PCB *exercise = NULL;
    CHECK(kernel_spawn(&kernel, &spec, &exercise) == MINIOS_OK);
    CHECK(exercise->space->region_count == 0); /* starts without memory */
    CHECK(kernel_configure_memory(&kernel, 1024, 256) == MINIOS_ERR_STATE);

    /* Freeing memory under a paused program makes its next access illegal. */
    PCB *pcb = spawn("STORE R1, [0]\nSTORE R1, [0]\nHALT");
    CHECK(execute(2, 1) == MINIOS_OK);
    CHECK(kernel.mmu.memory.used_frames == 1);
    CHECK(kernel_deallocate(&kernel, pcb, 256) == MINIOS_ERR_UNKNOWN);
    CHECK(kernel_deallocate(&kernel, pcb, 0) == MINIOS_OK);
    CHECK(kernel.mmu.memory.used_frames == 0);
    CHECK(execute(2, 100) == MINIOS_OK);
    CHECK(pcb->fault == FAULT_BAD_ADDRESS && pcb->fault_line == 2);

    CHECK(kernel_kill(&kernel, exercise->pid) == MINIOS_OK);
    CHECK(kernel_configure_memory(&kernel, 1000, 256) == MINIOS_ERR_RANGE);
    CHECK(kernel_configure_memory(&kernel, 1024, 256) == MINIOS_OK);
    finish();
}

static void test_rejected(void)
{
    start();
    CHECK(execute(2, 100) == MINIOS_ERR_UNKNOWN);
    ProcessSpec spec = { "exercise", 5, 5, 0 };
    PCB *exercise = NULL;
    CHECK(kernel_spawn(&kernel, &spec, &exercise) == MINIOS_OK);
    CHECK(execute(2, 100) == MINIOS_ERR_UNKNOWN); /* it has no program */
    spawn("HALT");
    CHECK(execute(0, 100) == MINIOS_ERR_RANGE);
    CHECK(execute(2, 0) == MINIOS_ERR_RANGE);
    CHECK(execute(2, 100) == MINIOS_OK);
    CHECK(exercise->state == PROCESS_READY && exercise->remaining_time == 5);
    finish();
}

int main(int argc, char **argv)
{
    snprintf(console_path, sizeof console_path, "%s/console.tmp", argc > 1 ? argv[1] : ".");
    test_interrupt_sequence();
    test_idle_while_waiting();
    test_context_and_data_isolation();
    test_pause_is_invisible();
    test_matches_scheduler();
    test_kill_in_every_state();
    test_faults_are_contained();
    test_simultaneous_wakeups();
    test_programs_share_memory();
    test_memory_and_processes();
    test_rejected();
    remove(console_path);
    return test_summary("execution");
}
