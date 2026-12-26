/* Simulated physical memory: an array of bytes divided into frames. */
#ifndef MINIOS_MEMORY_MEMORY_H
#define MINIOS_MEMORY_MEMORY_H

#include <stdint.h>

#include "common/status.h"
#include "memory/paging.h"
#include "memory/replacement.h"

#define MEMORY_DEFAULT_SIZE 4096
#define MEMORY_MAX_SIZE     65536
#define MEMORY_MAX_FRAMES   (MEMORY_MAX_SIZE / PAGE_MIN_SIZE)

typedef struct Frame {
    AddressSpace *owner; /* borrowed; NULL if the frame is free */
    int page;            /* page of the owner that it holds */
} Frame;

/* Sized for the largest configuration, so that changing it cannot fail for
 * lack of host memory. Only the first frame_count frames exist. */
typedef struct PhysicalMemory {
    int page_size;
    int frame_count;
    int used_frames;
    Frame frames[MEMORY_MAX_FRAMES];
    FrameUse uses[MEMORY_MAX_FRAMES]; /* kept apart for the policies */
    uint8_t bytes[MEMORY_MAX_SIZE];
} PhysicalMemory;

/*
 * Set the size and free every frame. MINIOS_ERR_RANGE unless page_size is a
 * power of two from PAGE_MIN_SIZE to PAGE_MAX_SIZE, and total is a multiple of
 * it, up to MEMORY_MAX_SIZE.
 */
MiniosStatus memory_configure(PhysicalMemory *memory, int total, int page_size);

/* Lowest-numbered free frame, or -1. */
int memory_find_free(const PhysicalMemory *memory);

void memory_assign(PhysicalMemory *memory, int frame, AddressSpace *owner, int page);
void memory_free(PhysicalMemory *memory, int frame);

/* Start of a frame's bytes. */
uint8_t *memory_frame_bytes(PhysicalMemory *memory, int frame);

#endif
