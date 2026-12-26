/*
 * Page replacement: which page to evict when every frame is in use.
 *
 * FIFO and LRU are used by the MMU. Optimal needs to know all future accesses,
 * so it exists only in replacement_simulate(), as a yardstick.
 */
#ifndef MINIOS_MEMORY_REPLACEMENT_H
#define MINIOS_MEMORY_REPLACEMENT_H

#include <stdbool.h>
#include <stdint.h>

#include "common/status.h"

typedef enum ReplacementPolicy {
    REPLACE_FIFO,    /* the page that was loaded first */
    REPLACE_LRU,     /* the page not used for the longest time */
    REPLACE_OPTIMAL, /* the page whose next use is furthest away */
    REPLACE_POLICY_COUNT
} ReplacementPolicy;

/* When a frame was filled and last accessed, as increasing sequence numbers. */
typedef struct FrameUse {
    uint64_t loaded;
    uint64_t used;
} FrameUse;

/* Frame to evict under FIFO or LRU; all `count` frames must be in use. */
int replacement_choose_victim(ReplacementPolicy policy, const FrameUse *uses, int count);

const char *replacement_name(ReplacementPolicy policy);

#define REPLACEMENT_MAX_FRAMES     64
#define REPLACEMENT_MAX_REFERENCES 512

typedef struct ReplacementResult {
    int hits;
    int faults;
    int replacements;
    bool was_fault[REPLACEMENT_MAX_REFERENCES]; /* for each reference */
} ReplacementResult;

/*
 * Play a list of page numbers against initially empty frames.
 * MINIOS_ERR_RANGE if `frames` or `count` is outside 1 to its maximum.
 */
MiniosStatus replacement_simulate(ReplacementPolicy policy, int frames, const int *pages,
                                  int count, ReplacementResult *out);

#endif
