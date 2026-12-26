/* Tests for virtual memory: allocation, translation, page faults and
 * replacement, without processes or a CPU. */
#include "test.h"

#include <stdbool.h>

#include "memory/mmu.h"

static Mmu mmu;
static AddressSpace spaces[4];

static void start(int frames, int page_size, ReplacementPolicy policy)
{
    mmu_init(&mmu);
    mmu.policy = policy;
    CHECK(mmu_configure(&mmu, frames * page_size, page_size) == MINIOS_OK);
    for (int i = 0; i < 4; i++)
        paging_init(&spaces[i], 101 + i, page_size);
}

static int allocate(AddressSpace *space, int bytes)
{
    int address = -1;
    return paging_allocate(space, bytes, &address) == MINIOS_OK ? address : -1;
}

/* Access with fault handling, as the kernel does it. */
static MmuResult write_word(AddressSpace *space, int address, int32_t value)
{
    MmuResult result = mmu_write(&mmu, space, address, value);
    if (result == MMU_PAGE_FAULT) {
        mmu_load_page(&mmu, space, address / mmu.memory.page_size);
        result = mmu_write(&mmu, space, address, value);
    }
    return result;
}

static MmuResult read_word(AddressSpace *space, int address, int32_t *value)
{
    MmuResult result = mmu_read(&mmu, space, address, value);
    if (result == MMU_PAGE_FAULT) {
        mmu_load_page(&mmu, space, address / mmu.memory.page_size);
        result = mmu_read(&mmu, space, address, value);
    }
    return result;
}

/* Page tables and the frame table must describe the same mappings. */
static int is_consistent(void)
{
    int used = 0;
    for (int f = 0; f < mmu.memory.frame_count; f++) {
        const Frame *frame = &mmu.memory.frames[f];
        if (frame->owner == NULL)
            continue;
        used++;
        const PageEntry *entry = &frame->owner->pages[frame->page];
        if (!entry->allocated || !entry->present || entry->frame != f)
            return 0;
    }
    int present = 0;
    for (int s = 0; s < 4; s++) {
        for (int p = 0; p < spaces[s].page_count; p++) {
            if (!spaces[s].pages[p].present)
                continue;
            present++;
            const Frame *frame = &mmu.memory.frames[spaces[s].pages[p].frame];
            if (frame->owner != &spaces[s] || frame->page != p)
                return 0;
        }
    }
    return used == present && used == mmu.memory.used_frames;
}

static void test_configuration(void)
{
    mmu_init(&mmu);
    CHECK(mmu.memory.frame_count == 16 && mmu.memory.page_size == 256);
    static const int bad[][2] = {
        { 4096, 0 }, { 4096, -256 }, { 4096, 32 }, { 4096, 2048 }, { 4096, 300 },
        { 4000, 256 }, { 0, 256 }, { 128, 256 }, { 65536 + 256, 256 }
    };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++)
        CHECK(mmu_configure(&mmu, bad[i][0], bad[i][1]) == MINIOS_ERR_RANGE);
    CHECK(mmu.memory.frame_count == 16); /* unchanged by failures */
    CHECK(mmu_configure(&mmu, 65536, 64) == MINIOS_OK && mmu.memory.frame_count == 1024);
}

static void test_allocation(void)
{
    start(16, 256, REPLACE_LRU);
    AddressSpace *s = &spaces[0];
    CHECK(paging_allocate(s, 0, &(int){ 0 }) == MINIOS_ERR_RANGE);
    CHECK(paging_allocate(s, VIRTUAL_SIZE + 1, &(int){ 0 }) == MINIOS_ERR_RANGE);

    CHECK(allocate(s, 1) == 0);      /* page 0 */
    CHECK(allocate(s, 256) == 256);  /* page 1: exactly full */
    CHECK(allocate(s, 257) == 512);  /* pages 2 and 3 */
    CHECK(paging_wasted_bytes(s) == 255 + 0 + 255);
    CHECK(allocate(s, 12 * 256) == 1024);
    CHECK(allocate(s, 1) == -1);     /* full */

    /* First fit reuses gaps, but only if the pages are consecutive. */
    paging_deallocate(s, paging_find_region(s, 0));
    paging_deallocate(s, paging_find_region(s, 512));
    CHECK(allocate(s, 3 * 256) == -1); /* 3 pages are free, in two gaps */
    CHECK(allocate(s, 2 * 256) == 512);
    CHECK(allocate(s, 10) == 0);
    CHECK(paging_find_region(s, 768) == NULL); /* inside a region */

    /* The smallest pages allow the most regions. */
    start(16, 64, REPLACE_LRU);
    int made = 0;
    while (allocate(s, 1) >= 0)
        made++;
    CHECK(made == PAGE_MAX_COUNT);
}

static void test_translation(void)
{
    start(16, 256, REPLACE_LRU);
    AddressSpace *s = &spaces[0];
    Translation t;
    CHECK(allocate(s, 1024) == 0);
    CHECK(mmu_translate(&mmu, s, 250, &t) == MMU_PAGE_FAULT);
    CHECK(t.page == 0 && t.offset == 250);

    /* Load pages out of order, so that frame and page numbers differ. */
    CHECK(mmu_load_page(&mmu, s, 2).frame == 0);
    CHECK(mmu_load_page(&mmu, s, 0).frame == 1);
    CHECK(mmu_translate(&mmu, s, 250, &t) == MMU_OK);
    CHECK(t.page == 0 && t.offset == 250 && t.frame == 1 && t.physical == 506);
    CHECK(mmu_translate(&mmu, s, 512, &t) == MMU_OK && t.physical == 0);
    CHECK(mmu_translate(&mmu, s, 767, &t) == MMU_OK && t.physical == 255);
    CHECK(mmu_translate(&mmu, s, 768, &t) == MMU_PAGE_FAULT);

    CHECK(mmu_translate(&mmu, s, -1, &t) == MMU_INVALID);
    CHECK(mmu_translate(&mmu, s, 1024, &t) == MMU_INVALID); /* not allocated */
    CHECK(mmu_translate(&mmu, s, 4096, &t) == MMU_INVALID);
    CHECK(mmu_translate(&mmu, s, 2147483647, &t) == MMU_INVALID);
    CHECK(mmu.stats.accesses == 0); /* looking up is not accessing */

    int32_t value = 0;
    CHECK(mmu_read(&mmu, s, 2, &value) == MMU_INVALID); /* misaligned */
    CHECK(mmu_write(&mmu, s, 255, 1) == MMU_INVALID);
    CHECK(mmu_write(&mmu, s, -4, 1) == MMU_INVALID);
}

static void test_isolation(void)
{
    start(16, 256, REPLACE_LRU);
    int32_t value = -1;
    CHECK(allocate(&spaces[0], 256) == 0 && allocate(&spaces[1], 256) == 0);
    CHECK(write_word(&spaces[0], 0, 111) == MMU_OK);
    CHECK(read_word(&spaces[1], 0, &value) == MMU_OK && value == 0);
    CHECK(write_word(&spaces[1], 0, 222) == MMU_OK);
    CHECK(read_word(&spaces[0], 0, &value) == MMU_OK && value == 111);

    /* A frame passed on to another process shows nothing of its old contents. */
    start(1, 256, REPLACE_LRU);
    CHECK(allocate(&spaces[0], 256) == 0 && allocate(&spaces[1], 256) == 0);
    CHECK(write_word(&spaces[0], 4, 333) == MMU_OK);
    CHECK(read_word(&spaces[1], 4, &value) == MMU_OK && value == 0);
    CHECK(read_word(&spaces[0], 4, &value) == MMU_OK && value == 333);

    /* Nor does memory that is freed and allocated again. */
    mmu_release(&mmu, &spaces[0], 0, 1);
    paging_deallocate(&spaces[0], paging_find_region(&spaces[0], 0));
    CHECK(read_word(&spaces[0], 4, &value) == MMU_INVALID);
    CHECK(allocate(&spaces[0], 256) == 0);
    CHECK(read_word(&spaces[0], 4, &value) == MMU_OK && value == 0);
}

static void test_eviction(void)
{
    /* Pages 0, 1, 2 loaded, then 0 used again: FIFO evicts 0, LRU evicts 1. */
    for (int policy = REPLACE_FIFO; policy <= REPLACE_LRU; policy++) {
        start(3, 256, (ReplacementPolicy)policy);
        AddressSpace *s = &spaces[0];
        int32_t value = 0;
        CHECK(allocate(s, 1024) == 0);
        CHECK(read_word(s, 0, &value) == MMU_OK);
        CHECK(write_word(s, 256, 5) == MMU_OK);
        CHECK(read_word(s, 512, &value) == MMU_OK);
        CHECK(read_word(s, 0, &value) == MMU_OK);
        CHECK(mmu.stats.replacements == 0 && mmu.stats.faults == 3);

        PageLoad load = mmu_load_page(&mmu, s, 3);
        int victim = policy == REPLACE_FIFO ? 0 : 1;
        CHECK(load.evicted && load.evicted_pid == 101 && load.evicted_page == victim);
        CHECK(load.frame == victim);
        CHECK(load.written_back == (victim == 1)); /* only page 1 was changed */
        CHECK(!s->pages[victim].present && s->pages[3].present);
        CHECK(is_consistent());
    }
}

static int faults(ReplacementPolicy policy, int frames, const int *pages, int count)
{
    ReplacementResult result;
    CHECK(replacement_simulate(policy, frames, pages, count, &result) == MINIOS_OK);
    CHECK(result.hits + result.faults == count);
    return result.faults;
}

static void test_known_reference_strings(void)
{
    /* Published textbook example: 15, 12 and 9 faults with 3 frames. */
    static const int book[] = { 7, 0, 1, 2, 0, 3, 0, 4, 2, 3, 0, 3, 2, 1, 2, 0, 1, 7, 0, 1 };
    CHECK(faults(REPLACE_FIFO, 3, book, 20) == 15);
    CHECK(faults(REPLACE_LRU, 3, book, 20) == 12);
    CHECK(faults(REPLACE_OPTIMAL, 3, book, 20) == 9);

    /* Belady's anomaly: FIFO does worse with 4 frames than with 3. */
    static const int belady[] = { 1, 2, 3, 4, 1, 2, 5, 1, 2, 3, 4, 5 };
    CHECK(faults(REPLACE_FIFO, 3, belady, 12) == 9);
    CHECK(faults(REPLACE_FIFO, 4, belady, 12) == 10);
    CHECK(faults(REPLACE_LRU, 3, belady, 12) == 10);
    CHECK(faults(REPLACE_LRU, 4, belady, 12) == 8);
    CHECK(faults(REPLACE_OPTIMAL, 4, belady, 12) == 6);

    ReplacementResult r;
    CHECK(replacement_simulate(REPLACE_LRU, 0, book, 20, &r) == MINIOS_ERR_RANGE);
    CHECK(replacement_simulate(REPLACE_LRU, 65, book, 20, &r) == MINIOS_ERR_RANGE);
    CHECK(replacement_simulate(REPLACE_LRU, 3, book, 0, &r) == MINIOS_ERR_RANGE);
}

/* Small fixed generator, so failures repeat on every platform. */
static unsigned seed = 1;
static int next_random(int limit)
{
    seed = (seed * 1103515245u + 12345u) & 0x7fffffffu;
    return (int)(seed >> 16) % limit;
}

/* The MMU and the offline comparison must agree on every single access, and no
 * policy may ever beat Optimal. */
static void test_mmu_matches_simulation(void)
{
    static int pages[300];
    static ReplacementResult expected[REPLACE_POLICY_COUNT];
    int mismatches = 0;
    for (int round = 0; round < 200; round++) {
        int frames = 1 + next_random(10);
        for (int i = 0; i < 300; i++)
            pages[i] = next_random(16);
        for (int p = 0; p < REPLACE_POLICY_COUNT; p++)
            mismatches += replacement_simulate((ReplacementPolicy)p, frames, pages, 300,
                                               &expected[p]) != MINIOS_OK;
        for (int p = REPLACE_FIFO; p <= REPLACE_LRU; p++) {
            mismatches += expected[p].faults < expected[REPLACE_OPTIMAL].faults;
            start(frames, 256, (ReplacementPolicy)p);
            mismatches += allocate(&spaces[0], VIRTUAL_SIZE) != 0;
            for (int i = 0; i < 300; i++) {
                uint64_t before = mmu.stats.faults;
                int32_t value = 0;
                mismatches += read_word(&spaces[0], pages[i] * 256, &value) != MMU_OK;
                mismatches += (mmu.stats.faults != before) != expected[p].was_fault[i];
            }
            mismatches += mmu.stats.replacements != (uint64_t)expected[p].replacements;
            mismatches += mmu.stats.accesses != 300;
        }
    }
    CHECK(mismatches == 0);
}

/* Random reads and writes by four processes, compared with plain arrays, for
 * several page sizes and very little memory. */
static void test_data_survives_paging(void)
{
    static int32_t shadow[4][VIRTUAL_SIZE / 4];
    int mismatches = 0;
    for (int page_size = PAGE_MIN_SIZE; page_size <= PAGE_MAX_SIZE; page_size *= 2) {
        for (int frames = 1; frames <= 9; frames += 4) {
            start(frames, page_size, frames == 5 ? REPLACE_FIFO : REPLACE_LRU);
            memset(shadow, 0, sizeof shadow);
            for (int s = 0; s < 4; s++)
                mismatches += allocate(&spaces[s], VIRTUAL_SIZE) != 0;
            for (int i = 0; i < 20000; i++) {
                int s = next_random(4);
                int word = next_random(VIRTUAL_SIZE / 4);
                if (next_random(2) == 0) {
                    mismatches += write_word(&spaces[s], word * 4, i) != MMU_OK;
                    shadow[s][word] = i;
                } else {
                    int32_t value = -1;
                    mismatches += read_word(&spaces[s], word * 4, &value) != MMU_OK;
                    mismatches += value != shadow[s][word];
                }
                if (i % 500 == 0)
                    mismatches += !is_consistent();
            }
            CHECK(mmu.stats.accesses == 20000);
            for (int s = 0; s < 4; s++)
                mmu_release(&mmu, &spaces[s], 0, spaces[s].page_count);
            CHECK(mmu.memory.used_frames == 0 && is_consistent());
        }
    }
    CHECK(mismatches == 0);
}

int main(void)
{
    test_configuration();
    test_allocation();
    test_translation();
    test_isolation();
    test_eviction();
    test_known_reference_strings();
    test_mmu_matches_simulation();
    test_data_survives_paging();
    return test_summary("memory");
}
