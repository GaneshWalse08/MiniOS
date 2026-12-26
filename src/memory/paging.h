/*
 * Virtual memory of one process: its page table, its allocations, and the
 * backing store that holds the contents of pages which are not in a frame.
 */
#ifndef MINIOS_MEMORY_PAGING_H
#define MINIOS_MEMORY_PAGING_H

#include <stdbool.h>
#include <stdint.h>

#include "common/status.h"

/* Every process has the same amount of virtual memory, in bytes. */
#define VIRTUAL_SIZE 4096

#define PAGE_MIN_SIZE     64
#define PAGE_MAX_SIZE     1024
#define PAGE_DEFAULT_SIZE 256
#define PAGE_MAX_COUNT    (VIRTUAL_SIZE / PAGE_MIN_SIZE)

typedef struct PageEntry {
    bool allocated; /* the process may use this page */
    bool present;   /* the page is in physical memory, in `frame` */
    bool dirty;     /* changed since it was loaded */
    int frame;      /* valid only if present */
} PageEntry;

/* One successful allocation. It always covers whole pages. */
typedef struct Region {
    int first_page;
    int page_count;
    int bytes; /* as requested; the rest of the last page is wasted */
} Region;

typedef struct AddressSpace {
    int pid;
    int page_size;
    int page_count;
    PageEntry pages[PAGE_MAX_COUNT]; /* the page table */
    Region regions[PAGE_MAX_COUNT];
    int region_count;
    uint8_t backing[VIRTUAL_SIZE]; /* simulated disk copy of every page */
} AddressSpace;

/* Set up an empty address space. page_size must divide VIRTUAL_SIZE. */
void paging_init(AddressSpace *space, int pid, int page_size);

/*
 * Allocate `bytes` in the first gap of consecutive free pages that is large
 * enough. The new memory reads as zero. No frame is used until it is accessed.
 *
 * Errors: RANGE (not 1 to VIRTUAL_SIZE bytes), LIMIT (no such gap).
 */
MiniosStatus paging_allocate(AddressSpace *space, int bytes, int *address);

/* Region that starts at exactly this address, or NULL. */
const Region *paging_find_region(const AddressSpace *space, int address);

/* Remove a region returned by paging_find_region() and clear its contents. Its
 * pages must no longer be present; see mmu_release(). */
void paging_deallocate(AddressSpace *space, const Region *region);

/* Allocated bytes that nobody asked for: internal fragmentation. */
int paging_wasted_bytes(const AddressSpace *space);

#endif
