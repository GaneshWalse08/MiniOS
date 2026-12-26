#include "memory/paging.h"

#include <string.h>

void paging_init(AddressSpace *space, int pid, int page_size)
{
    memset(space, 0, sizeof *space);
    space->pid = pid;
    space->page_size = page_size;
    space->page_count = VIRTUAL_SIZE / page_size;
}

/* First page of the first run of `needed` free pages, or -1. */
static int find_gap(const AddressSpace *space, int needed)
{
    int run = 0;
    for (int page = 0; page < space->page_count; page++) {
        run = space->pages[page].allocated ? 0 : run + 1;
        if (run == needed)
            return page - needed + 1;
    }
    return -1;
}

MiniosStatus paging_allocate(AddressSpace *space, int bytes, int *address)
{
    if (bytes < 1 || bytes > VIRTUAL_SIZE)
        return MINIOS_ERR_RANGE;
    int needed = (bytes + space->page_size - 1) / space->page_size; /* round up */
    int first = find_gap(space, needed);
    if (first < 0)
        return MINIOS_ERR_LIMIT;

    for (int i = 0; i < needed; i++)
        space->pages[first + i].allocated = true;
    /* Regions never share a page, so there is always room for one more. */
    space->regions[space->region_count++] = (Region){ first, needed, bytes };
    *address = first * space->page_size;
    return MINIOS_OK;
}

const Region *paging_find_region(const AddressSpace *space, int address)
{
    for (int i = 0; i < space->region_count; i++) {
        if (space->regions[i].first_page * space->page_size == address)
            return &space->regions[i];
    }
    return NULL;
}

void paging_deallocate(AddressSpace *space, const Region *region)
{
    int page_size = space->page_size;
    for (int i = 0; i < region->page_count; i++)
        space->pages[region->first_page + i] = (PageEntry){ false, false, false, 0 };
    memset(space->backing + region->first_page * page_size, 0,
           (size_t)region->page_count * (size_t)page_size);

    int index = (int)(region - space->regions);
    space->region_count--;
    space->regions[index] = space->regions[space->region_count];
}

int paging_wasted_bytes(const AddressSpace *space)
{
    int wasted = 0;
    for (int i = 0; i < space->region_count; i++)
        wasted += space->regions[i].page_count * space->page_size -
                  space->regions[i].bytes;
    return wasted;
}
