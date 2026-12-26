#include "memory/memory.h"

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

MiniosStatus memory_configure(PhysicalMemory *memory, int total, int page_size)
{
    bool power_of_two = page_size > 0 && (page_size & (page_size - 1)) == 0;
    if (!power_of_two || page_size < PAGE_MIN_SIZE || page_size > PAGE_MAX_SIZE ||
        total < page_size || total > MEMORY_MAX_SIZE || total % page_size != 0)
        return MINIOS_ERR_RANGE;

    memset(memory, 0, sizeof *memory);
    memory->page_size = page_size;
    memory->frame_count = total / page_size;
    return MINIOS_OK;
}

int memory_find_free(const PhysicalMemory *memory)
{
    for (int i = 0; i < memory->frame_count; i++) {
        if (memory->frames[i].owner == NULL)
            return i;
    }
    return -1;
}

void memory_assign(PhysicalMemory *memory, int frame, AddressSpace *owner, int page)
{
    memory->frames[frame] = (Frame){ owner, page };
    memory->used_frames++;
}

void memory_free(PhysicalMemory *memory, int frame)
{
    memory->frames[frame] = (Frame){ NULL, 0 };
    memory->used_frames--;
}

uint8_t *memory_frame_bytes(PhysicalMemory *memory, int frame)
{
    return memory->bytes + (size_t)frame * (size_t)memory->page_size;
}
