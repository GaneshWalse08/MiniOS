#include "test.h"

#include <limits.h>

#include "kernel/kernel.h"
#include "process/process.h"

static const ProcessSpec basic = { "calc", 5, 2, 7 };

static void test_transitions(void)
{
    /* allowed[from][to], in the order NEW READY RUNNING WAITING TERMINATED */
    static const int allowed[5][5] = {
        { 0, 1, 0, 0, 1 },
        { 0, 0, 1, 0, 1 },
        { 0, 1, 0, 1, 1 },
        { 0, 1, 0, 0, 1 },
        { 0, 0, 0, 0, 0 },
    };
    for (int from = 0; from < 5; from++) {
        for (int to = 0; to < 5; to++) {
            PCB pcb = { .state = (ProcessState)from };
            MiniosStatus status = pcb_set_state(&pcb, (ProcessState)to);
            CHECK(status == (allowed[from][to] ? MINIOS_OK : MINIOS_ERR_STATE));
            CHECK((int)pcb.state == (allowed[from][to] ? to : from));
        }
    }
}

static void test_names(void)
{
    CHECK(pcb_name_is_valid("a"));
    CHECK(pcb_name_is_valid("My_prog-2.asm"));
    CHECK(pcb_name_is_valid("1234567890123456789012345678901"));   /* 31 */
    CHECK(!pcb_name_is_valid("12345678901234567890123456789012")); /* 32 */
    CHECK(!pcb_name_is_valid(""));
    CHECK(!pcb_name_is_valid("a b"));
    CHECK(!pcb_name_is_valid("../x"));
    CHECK(!pcb_name_is_valid("caf\xc3\xa9"));
}

static void test_create(void)
{
    ProcessTable table;
    process_table_init(&table);
    PCB *a = NULL;
    PCB *b = NULL;

    CHECK(process_create(&table, &basic, &a) == MINIOS_OK);
    CHECK(process_create(&table, &basic, &b) == MINIOS_OK); /* same name is fine */
    CHECK(a->pid == PROCESS_FIRST_PID && b->pid == PROCESS_FIRST_PID + 1);
    CHECK_STR(a->name, "calc");
    CHECK(a->state == PROCESS_NEW);
    CHECK(a->priority == 2 && a->burst_time == 5 && a->remaining_time == 5);
    CHECK(a->arrival_time == 7);
    CHECK(a->exit_reason == EXIT_REASON_NONE);
    CHECK(process_find(&table, a->pid) == a);
    CHECK(process_find(&table, b->pid) == b);
    CHECK(process_find(&table, 0) == NULL);
    CHECK(process_find(&table, 103) == NULL);

    process_table_destroy(&table);
    CHECK(table.count == 0);
}

static void test_create_rejected(void)
{
    static const struct {
        ProcessSpec spec;
        MiniosStatus expected;
    } cases[] = {
        { { "", 5, 2, 0 }, MINIOS_ERR_INVALID },
        { { "a/b", 5, 2, 0 }, MINIOS_ERR_INVALID },
        { { "a", 0, 2, 0 }, MINIOS_ERR_RANGE },
        { { "a", -1, 2, 0 }, MINIOS_ERR_RANGE },
        { { "a", PCB_MAX_BURST + 1, 2, 0 }, MINIOS_ERR_RANGE },
        { { "a", 5, 0, 0 }, MINIOS_ERR_RANGE },
        { { "a", 5, PCB_MAX_PRIORITY + 1, 0 }, MINIOS_ERR_RANGE },
        { { "a", 5, 2, PCB_MAX_ARRIVAL + 1 }, MINIOS_ERR_RANGE },
    };
    ProcessTable table;
    process_table_init(&table);
    PCB *pcb = NULL;
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++)
        CHECK(process_create(&table, &cases[i].spec, &pcb) == cases[i].expected);
    CHECK(pcb == NULL && table.count == 0);
    CHECK(table.next_pid == PROCESS_FIRST_PID); /* failures use no PID */

    table.next_pid = INT_MAX - 1;
    CHECK(process_create(&table, &basic, &pcb) == MINIOS_OK);
    CHECK(process_create(&table, &basic, &pcb) == MINIOS_ERR_LIMIT);
    CHECK(table.count == 1);
    process_table_destroy(&table);
}

static void test_full_table(void)
{
    ProcessTable table;
    process_table_init(&table);
    PCB *pcb = NULL;
    for (int i = 0; i < PROCESS_TABLE_SIZE; i++)
        CHECK(process_create(&table, &basic, &pcb) == MINIOS_OK);
    PCB *last = pcb;

    /* Every record is active, so nothing may be discarded. */
    CHECK(process_create(&table, &basic, &pcb) == MINIOS_ERR_LIMIT);
    CHECK(table.count == PROCESS_TABLE_SIZE);
    CHECK(process_active_count(&table) == PROCESS_TABLE_SIZE);

    /* Of two terminated records, the lower PID makes room. */
    CHECK(process_terminate(process_find(&table, 120), EXIT_REASON_KILLED, 1) == MINIOS_OK);
    CHECK(process_terminate(process_find(&table, 110), EXIT_REASON_KILLED, 2) == MINIOS_OK);
    CHECK(process_create(&table, &basic, &pcb) == MINIOS_OK);
    CHECK(pcb->pid == PROCESS_FIRST_PID + PROCESS_TABLE_SIZE); /* 110 not reused */
    CHECK(process_find(&table, 110) == NULL);
    CHECK(process_find(&table, 120) != NULL);
    CHECK(process_find(&table, last->pid) == last); /* pointers stay valid */

    for (size_t i = 1; i < table.count; i++)
        CHECK(table.entries[i - 1]->pid < table.entries[i]->pid);
    process_table_destroy(&table);
}

static void test_kernel(void)
{
    Kernel kernel;
    kernel_init(&kernel);
    kernel.clock_ticks = 12;
    PCB *pcb = NULL;

    CHECK(kernel_spawn(&kernel, &basic, &pcb) == MINIOS_OK);
    CHECK(pcb->state == PROCESS_READY && pcb->arrival_time == 7);

    kernel.clock_ticks = 20;
    CHECK(kernel_kill(&kernel, 999) == MINIOS_ERR_UNKNOWN);
    CHECK(kernel_kill(&kernel, pcb->pid) == MINIOS_OK);
    CHECK(pcb->state == PROCESS_TERMINATED);
    CHECK(pcb->exit_reason == EXIT_REASON_KILLED && pcb->termination_time == 20);
    CHECK(process_active_count(&kernel.processes) == 0);

    /* A second kill fails and does not alter the record. */
    kernel.clock_ticks = 30;
    CHECK(kernel_kill(&kernel, pcb->pid) == MINIOS_ERR_STATE);
    CHECK(pcb->termination_time == 20);
    kernel_destroy(&kernel);
}

/* Create and kill far more processes than fit; sanitizers check for leaks. */
static void test_churn(void)
{
    Kernel kernel;
    kernel_init(&kernel);
    PCB *pcb = NULL;
    int failures = 0;
    for (int i = 0; i < 10000; i++) {
        failures += kernel_spawn(&kernel, &basic, &pcb) != MINIOS_OK;
        failures += pcb->pid != PROCESS_FIRST_PID + i;
        failures += kernel_kill(&kernel, pcb->pid) != MINIOS_OK;
    }
    CHECK(failures == 0);
    CHECK(kernel.processes.count == PROCESS_TABLE_SIZE);
    kernel_destroy(&kernel);
}

int main(void)
{
    test_transitions();
    test_names();
    test_create();
    test_create_rejected();
    test_full_table();
    test_kernel();
    test_churn();
    return test_summary("process");
}
