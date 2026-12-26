#include "memory/mmu.h"

#include <string.h>

void mmu_init(Mmu *mmu)
{
    memset(mmu, 0, sizeof *mmu);
    mmu->policy = REPLACE_LRU;
    /* Cannot fail: the defaults are valid. */
    (void)memory_configure(&mmu->memory, MEMORY_DEFAULT_SIZE, PAGE_DEFAULT_SIZE);
}

MiniosStatus mmu_configure(Mmu *mmu, int total, int page_size)
{
    MiniosStatus status = memory_configure(&mmu->memory, total, page_size);
    if (status == MINIOS_OK) {
        mmu->sequence = 0;
        mmu->stats = (MmuStats){ 0, 0, 0, 0 };
    }
    return status;
}

MmuResult mmu_translate(const Mmu *mmu, const AddressSpace *space, int address,
                        Translation *out)
{
    int page_size = mmu->memory.page_size;
    if (address < 0 || address >= VIRTUAL_SIZE)
        return MMU_INVALID;

    out->page = address / page_size;
    out->offset = address % page_size;
    const PageEntry *entry = &space->pages[out->page];
    if (!entry->allocated)
        return MMU_INVALID;
    if (!entry->present)
        return MMU_PAGE_FAULT;
    out->frame = entry->frame;
    out->physical = out->frame * page_size + out->offset;
    return MMU_OK;
}

/* Translate for a real access, and record it if it succeeds. */
static MmuResult access_byte(Mmu *mmu, AddressSpace *space, int address, Translation *out)
{
    MmuResult result = mmu_translate(mmu, space, address, out);
    if (result == MMU_OK) {
        mmu->stats.accesses++;
        mmu->memory.uses[out->frame].used = ++mmu->sequence;
    }
    return result;
}

MmuResult mmu_touch(Mmu *mmu, AddressSpace *space, int address)
{
    Translation where;
    return access_byte(mmu, space, address, &where);
}

/* An aligned word never crosses a page, as page sizes are multiples of it. */
MmuResult mmu_read(Mmu *mmu, AddressSpace *space, int address, int32_t *value)
{
    Translation where;
    if (address % MMU_WORD_SIZE != 0)
        return MMU_INVALID;
    MmuResult result = access_byte(mmu, space, address, &where);
    if (result == MMU_OK)
        memcpy(value, &mmu->memory.bytes[where.physical], sizeof *value);
    return result;
}

MmuResult mmu_write(Mmu *mmu, AddressSpace *space, int address, int32_t value)
{
    Translation where;
    if (address % MMU_WORD_SIZE != 0)
        return MMU_INVALID;
    MmuResult result = access_byte(mmu, space, address, &where);
    if (result == MMU_OK) {
        memcpy(&mmu->memory.bytes[where.physical], &value, sizeof value);
        space->pages[where.page].dirty = true;
    }
    return result;
}

/* Empty a frame, first saving its page if the backing store is out of date. */
static void evict(Mmu *mmu, int frame, PageLoad *load)
{
    PhysicalMemory *memory = &mmu->memory;
    size_t page_size = (size_t)memory->page_size;
    AddressSpace *owner = memory->frames[frame].owner;
    int page = memory->frames[frame].page;
    PageEntry *entry = &owner->pages[page];

    load->evicted = true;
    load->evicted_pid = owner->pid;
    load->evicted_page = page;
    load->written_back = entry->dirty;
    if (entry->dirty) {
        memcpy(owner->backing + (size_t)page * page_size,
               memory_frame_bytes(memory, frame), page_size);
        mmu->stats.write_backs++;
    }
    entry->present = false;
    entry->dirty = false;
    memory_free(memory, frame);
    mmu->stats.replacements++;
}

PageLoad mmu_load_page(Mmu *mmu, AddressSpace *space, int page)
{
    PhysicalMemory *memory = &mmu->memory;
    size_t page_size = (size_t)memory->page_size;
    PageLoad load = { 0, false, 0, 0, false };

    load.frame = memory_find_free(memory);
    if (load.frame < 0) {
        load.frame = replacement_choose_victim(mmu->policy, memory->uses,
                                               memory->frame_count);
        evict(mmu, load.frame, &load);
    }

    memcpy(memory_frame_bytes(memory, load.frame),
           space->backing + (size_t)page * page_size, page_size);
    memory_assign(memory, load.frame, space, page);
    mmu->sequence++;
    memory->uses[load.frame] = (FrameUse){ mmu->sequence, mmu->sequence };

    PageEntry *entry = &space->pages[page];
    entry->present = true;
    entry->dirty = false;
    entry->frame = load.frame;
    mmu->stats.faults++;
    return load;
}

void mmu_release(Mmu *mmu, AddressSpace *space, int first_page, int page_count)
{
    for (int i = first_page; i < first_page + page_count; i++) {
        PageEntry *entry = &space->pages[i];
        if (entry->present) {
            memory_free(&mmu->memory, entry->frame);
            entry->present = false;
            entry->dirty = false;
        }
    }
}
