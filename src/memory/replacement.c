#include "memory/replacement.h"

#include <string.h>

int replacement_choose_victim(ReplacementPolicy policy, const FrameUse *uses, int count)
{
    int victim = 0;
    for (int i = 1; i < count; i++) {
        bool older = policy == REPLACE_FIFO ? uses[i].loaded < uses[victim].loaded
                                            : uses[i].used < uses[victim].used;
        if (older)
            victim = i;
    }
    return victim;
}

const char *replacement_name(ReplacementPolicy policy)
{
    switch (policy) {
    case REPLACE_FIFO:         return "FIFO";
    case REPLACE_LRU:          return "LRU";
    case REPLACE_OPTIMAL:      return "Optimal";
    case REPLACE_POLICY_COUNT: break;
    }
    return "unknown";
}

static int find_page(const int *pages, int count, int page)
{
    for (int i = 0; i < count; i++) {
        if (pages[i] == page)
            return i;
    }
    return -1;
}

/* Frame whose page is needed again last, or never. Ties go to the lowest
 * frame number; they do not affect the number of faults. */
static int choose_optimal(const int *resident, int frames, const int *future, int count)
{
    int victim = 0;
    int furthest = -1;
    for (int i = 0; i < frames; i++) {
        int next = find_page(future, count, resident[i]);
        if (next < 0)
            return i;
        if (next > furthest) {
            furthest = next;
            victim = i;
        }
    }
    return victim;
}

MiniosStatus replacement_simulate(ReplacementPolicy policy, int frames, const int *pages,
                                  int count, ReplacementResult *out)
{
    if (frames < 1 || frames > REPLACEMENT_MAX_FRAMES ||
        count < 1 || count > REPLACEMENT_MAX_REFERENCES)
        return MINIOS_ERR_RANGE;

    int resident[REPLACEMENT_MAX_FRAMES]; /* page in each frame in use */
    FrameUse uses[REPLACEMENT_MAX_FRAMES];
    int in_use = 0;

    memset(out, 0, sizeof *out);
    for (int i = 0; i < count; i++) {
        uint64_t now = (uint64_t)i;
        int frame = find_page(resident, in_use, pages[i]);
        if (frame >= 0) {
            out->hits++;
            uses[frame].used = now;
            continue;
        }

        out->faults++;
        out->was_fault[i] = true;
        if (in_use < frames) {
            frame = in_use++;
        } else {
            out->replacements++;
            frame = policy == REPLACE_OPTIMAL
                        ? choose_optimal(resident, frames, pages + i + 1, count - i - 1)
                        : replacement_choose_victim(policy, uses, frames);
        }
        resident[frame] = pages[i];
        uses[frame] = (FrameUse){ now, now };
    }
    return MINIOS_OK;
}
