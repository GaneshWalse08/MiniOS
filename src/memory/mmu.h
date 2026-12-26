/*
 * Memory management unit: translates virtual addresses, loads missing pages
 * and evicts others to make room.
 *
 * A process can only name addresses in its own AddressSpace, whose page table
 * refers only to frames that it owns. That is what isolates processes.
 */
#ifndef MINIOS_MEMORY_MMU_H
#define MINIOS_MEMORY_MMU_H

#include <stdbool.h>
#include <stdint.h>

#include "common/status.h"
#include "memory/memory.h"
#include "memory/paging.h"
#include "memory/replacement.h"

#define MMU_WORD_SIZE 4

typedef struct MmuStats {
    uint64_t accesses;     /* completed accesses, whether hit or fault */
    uint64_t faults;       /* accesses that first needed a page to be loaded */
    uint64_t replacements; /* faults that evicted another page */
    uint64_t write_backs;  /* evicted pages that were dirty */
} MmuStats;

typedef struct Mmu {
    PhysicalMemory memory;
    ReplacementPolicy policy; /* FIFO or LRU */
    uint64_t sequence;        /* numbers loads and accesses in order */
    MmuStats stats;
} Mmu;

typedef enum MmuResult {
    MMU_OK,
    MMU_PAGE_FAULT, /* allocated, but not in physical memory */
    MMU_INVALID     /* outside the allocated memory, or misaligned */
} MmuResult;

typedef struct Translation {
    int page;
    int offset;
    int frame;    /* this and `physical` are valid only with MMU_OK */
    int physical;
} Translation;

/* What loading a page involved. */
typedef struct PageLoad {
    int frame;
    bool evicted; /* another page had to leave; described below */
    int evicted_pid;
    int evicted_page;
    bool written_back;
} PageLoad;

/* Start with the default sizes and LRU. */
void mmu_init(Mmu *mmu);

/* Change the sizes, free all frames and reset the statistics. The policy is
 * kept. No page may be present. Errors are those of memory_configure(). */
MiniosStatus mmu_configure(Mmu *mmu, int total, int page_size);

/* Look up an address without accessing it; changes nothing. */
MmuResult mmu_translate(const Mmu *mmu, const AddressSpace *space, int address,
                        Translation *out);

/* Access the byte at an address without transferring data. */
MmuResult mmu_touch(Mmu *mmu, AddressSpace *space, int address);

/* Transfer a word. The address must be a multiple of MMU_WORD_SIZE. */
MmuResult mmu_read(Mmu *mmu, AddressSpace *space, int address, int32_t *value);
MmuResult mmu_write(Mmu *mmu, AddressSpace *space, int address, int32_t value);

/*
 * Resolve a page fault: load a page that is allocated but not present, evicting
 * another if no frame is free. The access that failed must then be repeated.
 */
PageLoad mmu_load_page(Mmu *mmu, AddressSpace *space, int page);

/* Free the frames of a range of pages, discarding their contents. */
void mmu_release(Mmu *mmu, AddressSpace *space, int first_page, int page_count);

#endif
