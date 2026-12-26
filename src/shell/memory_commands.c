#include "shell/memory_commands.h"

#include <inttypes.h>
#include <limits.h>
#include <string.h>

#include "common/utils.h"
#include "memory/mmu.h"
#include "shell/arguments.h"

/* `replacement` shows every step only for lists that fit on one line. */
#define MAX_TRACED_REFERENCES 20

/* --- memory ------------------------------------------------------------- */

static void print_memory(Shell *shell)
{
    const Kernel *kernel = shell->kernel;
    const PhysicalMemory *memory = &kernel->mmu.memory;
    const MmuStats *stats = &kernel->mmu.stats;
    FILE *out = shell->out;
    int total = memory->frame_count * memory->page_size;
    int used = memory->used_frames * memory->page_size;

    fprintf(out, "Total Memory: %d bytes\n", total);
    fprintf(out, "Used Memory:  %d bytes (%d frames)\n", used, memory->used_frames);
    fprintf(out, "Free Memory:  %d bytes (%d frames)\n", total - used,
            memory->frame_count - memory->used_frames);
    fprintf(out, "Page Size:    %d bytes\n", memory->page_size);
    fprintf(out, "Total Frames: %d\n", memory->frame_count);

    int requested = 0;
    int wasted = 0;
    for (size_t i = 0; i < kernel->processes.count; i++) {
        const AddressSpace *space = kernel->processes.entries[i]->space;
        if (space == NULL)
            continue; /* terminated */
        for (int r = 0; r < space->region_count; r++)
            requested += space->regions[r].bytes;
        wasted += paging_wasted_bytes(space);
    }
    fprintf(out, "\nVirtual memory requested: %d bytes\n", requested);
    fprintf(out, "Internal fragmentation:   %d bytes\n", wasted);

    /* Each fault is followed by one completed access, which is not a hit. */
    uint64_t hits = stats->accesses - stats->faults;
    double rate = stats->accesses == 0
                      ? 0.0 : 100.0 * (double)stats->faults / (double)stats->accesses;
    fprintf(out, "\nReplacement policy: %s\n", replacement_name(kernel->mmu.policy));
    fprintf(out, "Accesses:           %" PRIu64 "\n", stats->accesses);
    fprintf(out, "Page hits:          %" PRIu64 "\n", hits);
    fprintf(out, "Page faults:        %" PRIu64 " (%.2f%%)\n", stats->faults, rate);
    fprintf(out, "Replacements:       %" PRIu64 " (%" PRIu64 " written back)\n",
            stats->replacements, stats->write_backs);
}

static void print_frames(Shell *shell)
{
    const PhysicalMemory *memory = &shell->kernel->mmu.memory;
    if (memory->used_frames == 0) {
        fputs("All frames are free.\n", shell->out);
        return;
    }
    fputs("FRAME  PROCESS  PAGE  DIRTY\n", shell->out);
    for (int i = 0; i < memory->frame_count; i++) {
        const Frame *frame = &memory->frames[i];
        if (frame->owner != NULL)
            fprintf(shell->out, "%5d  %7d  %4d  %s\n", i, frame->owner->pid, frame->page,
                    frame->owner->pages[frame->page].dirty ? "yes" : "no");
    }
    fprintf(shell->out, "Free frames: %d\n", memory->frame_count - memory->used_frames);
}

static MiniosStatus set_policy(Shell *shell, const char *name)
{
    if (strcmp(name, "fifo") == 0) {
        shell->kernel->mmu.policy = REPLACE_FIFO;
    } else if (strcmp(name, "lru") == 0) {
        shell->kernel->mmu.policy = REPLACE_LRU;
    } else {
        fprintf(shell->out, "Error: unknown policy '%s'. Use fifo or lru.\n", name);
        return MINIOS_ERR_UNKNOWN;
    }
    fprintf(shell->out, "Replacement policy: %s.\n",
            replacement_name(shell->kernel->mmu.policy));
    return MINIOS_OK;
}

static MiniosStatus configure(Shell *shell, const char *total_text, const char *page_text)
{
    int total = 0;
    int page_size = 0;
    MiniosStatus status = argument_parse_number(shell, "total size", total_text,
                                                PAGE_MIN_SIZE, MEMORY_MAX_SIZE, &total);
    if (status == MINIOS_OK)
        status = argument_parse_number(shell, "page size", page_text, PAGE_MIN_SIZE,
                                       PAGE_MAX_SIZE, &page_size);
    if (status != MINIOS_OK)
        return status;

    status = kernel_configure_memory(shell->kernel, total, page_size);
    if (status == MINIOS_OK)
        fprintf(shell->out, "Memory: %d bytes in %d frames of %d bytes.\n", total,
                total / page_size, page_size);
    else if (status == MINIOS_ERR_STATE)
        fputs("Error: memory can be changed only while no process is active.\n",
              shell->out);
    else
        fputs("Error: the page size must be a power of two, and the total a multiple "
              "of it.\n", shell->out);
    return status;
}

MiniosStatus cmd_memory(Shell *shell, int argc, char *const argv[])
{
    if (argc == 1) {
        print_memory(shell);
        return MINIOS_OK;
    }
    if (argc == 2 && strcmp(argv[1], "frames") == 0) {
        print_frames(shell);
        return MINIOS_OK;
    }
    if (argc == 3 && strcmp(argv[1], "policy") == 0)
        return set_policy(shell, argv[2]);
    if (argc == 4 && strcmp(argv[1], "config") == 0)
        return configure(shell, argv[2], argv[3]);

    fputs("Error: invalid arguments. See 'help memory'.\n", shell->out);
    return MINIOS_ERR_INVALID;
}

/* --- allocate, deallocate, page-table ------------------------------------ */

/* Find a process that still has memory, reporting a problem if there is one. */
static MiniosStatus find_active(Shell *shell, const char *text, PCB **out)
{
    MiniosStatus status = argument_find_process(shell, text, out);
    if (status != MINIOS_OK)
        return status;
    if ((*out)->state == PROCESS_TERMINATED) {
        fprintf(shell->out, "Error: process %d has terminated and has no memory.\n",
                (*out)->pid);
        return MINIOS_ERR_STATE;
    }
    return MINIOS_OK;
}

static MiniosStatus parse_address(Shell *shell, const char *text, int *address)
{
    return argument_parse_number(shell, "address", text, 0, VIRTUAL_SIZE - 1, address);
}

MiniosStatus cmd_allocate(Shell *shell, int argc, char *const argv[])
{
    (void)argc;
    PCB *pcb = NULL;
    int bytes = 0;
    MiniosStatus status = find_active(shell, argv[1], &pcb);
    if (status == MINIOS_OK)
        status = argument_parse_number(shell, "size", argv[2], 1, VIRTUAL_SIZE, &bytes);
    if (status != MINIOS_OK)
        return status;

    int address = 0;
    status = paging_allocate(pcb->space, bytes, &address);
    if (status != MINIOS_OK) {
        fprintf(shell->out, "Error: process %d has no free virtual range of %d bytes.\n",
                pcb->pid, bytes);
        return status;
    }
    int page_size = pcb->space->page_size;
    int pages = (bytes + page_size - 1) / page_size;
    fprintf(shell->out, "Allocated %d bytes for process %d at virtual address %d: "
            "%d page%s, starting with page %d.\n", bytes, pcb->pid, address, pages,
            pages == 1 ? "" : "s", address / page_size);
    fputs("A page gets a frame when it is first accessed.\n", shell->out);
    return MINIOS_OK;
}

MiniosStatus cmd_deallocate(Shell *shell, int argc, char *const argv[])
{
    (void)argc;
    PCB *pcb = NULL;
    int address = 0;
    MiniosStatus status = find_active(shell, argv[1], &pcb);
    if (status == MINIOS_OK)
        status = parse_address(shell, argv[2], &address);
    if (status != MINIOS_OK)
        return status;

    status = kernel_deallocate(shell->kernel, pcb, address);
    if (status == MINIOS_OK)
        fprintf(shell->out, "Freed the allocation of process %d at address %d.\n",
                pcb->pid, address);
    else
        fprintf(shell->out, "Error: no allocation of process %d starts at address %d.\n",
                pcb->pid, address);
    return status;
}

MiniosStatus cmd_page_table(Shell *shell, int argc, char *const argv[])
{
    (void)argc;
    PCB *pcb = NULL;
    MiniosStatus status = find_active(shell, argv[1], &pcb);
    if (status != MINIOS_OK)
        return status;

    const AddressSpace *space = pcb->space;
    int allocated = 0;
    int present = 0;
    fprintf(shell->out, "Page table of process %d (%s)\n", pcb->pid, pcb->name);
    for (int i = 0; i < space->page_count; i++) {
        const PageEntry *entry = &space->pages[i];
        if (!entry->allocated)
            continue;
        if (allocated++ == 0)
            fputs("PAGE  ADDRESSES    PRESENT  FRAME  DIRTY\n", shell->out);
        int start = i * space->page_size;
        fprintf(shell->out, "%4d  %4d - %4d  ", i, start, start + space->page_size - 1);
        if (entry->present) {
            present++;
            fprintf(shell->out, "yes      %5d  %s\n", entry->frame,
                    entry->dirty ? "yes" : "no");
        } else {
            fputs("no           -  -\n", shell->out);
        }
    }
    fprintf(shell->out, "%d of %d pages allocated, %d in memory. Page faults: %" PRIu64
            ".\n", allocated, space->page_count, present, pcb->page_faults);
    return MINIOS_OK;
}

/* --- translate, pagefault ------------------------------------------------ */

/* Parse "[pid] <address>"; without a PID, use the running process. */
static MiniosStatus parse_location(Shell *shell, int argc, char *const argv[],
                                   PCB **pcb, int *address)
{
    if (argc == 3) {
        MiniosStatus status = find_active(shell, argv[1], pcb);
        if (status != MINIOS_OK)
            return status;
    } else {
        *pcb = shell->kernel->current;
        if (*pcb == NULL) {
            fputs("Error: no process is running, so a PID is needed.\n", shell->out);
            return MINIOS_ERR_INVALID;
        }
    }
    return parse_address(shell, argv[argc - 1], address);
}

static void print_translation(FILE *out, const PCB *pcb, int address,
                              const Translation *where, bool present)
{
    fprintf(out, "Process:          %d\n", pcb->pid);
    fprintf(out, "Virtual Address:  %d\n", address);
    fprintf(out, "Page Number:      %d\n", where->page);
    fprintf(out, "Offset:           %d\n", where->offset);
    if (present) {
        fprintf(out, "Frame Number:     %d\n", where->frame);
        fprintf(out, "Physical Address: %d\n", where->physical);
    }
}

static MiniosStatus report_invalid(Shell *shell, const PCB *pcb, int address)
{
    fprintf(shell->out, "Error: address %d is not allocated to process %d.\n", address,
            pcb->pid);
    return MINIOS_ERR_INVALID;
}

MiniosStatus cmd_translate(Shell *shell, int argc, char *const argv[])
{
    PCB *pcb = NULL;
    int address = 0;
    MiniosStatus status = parse_location(shell, argc, argv, &pcb, &address);
    if (status != MINIOS_OK)
        return status;

    Translation where;
    MmuResult result = mmu_translate(&shell->kernel->mmu, pcb->space, address, &where);
    if (result == MMU_INVALID)
        return report_invalid(shell, pcb, address);
    print_translation(shell->out, pcb, address, &where, result == MMU_OK);
    if (result == MMU_PAGE_FAULT)
        fputs("Frame Number:     none. An access would cause a page fault;\n"
              "                  try 'pagefault'.\n", shell->out);
    return MINIOS_OK;
}

MiniosStatus cmd_pagefault(Shell *shell, int argc, char *const argv[])
{
    PCB *pcb = NULL;
    int address = 0;
    MiniosStatus status = parse_location(shell, argc, argv, &pcb, &address);
    if (status != MINIOS_OK)
        return status;

    Mmu *mmu = &shell->kernel->mmu;
    FILE *out = shell->out;
    MmuResult result = mmu_touch(mmu, pcb->space, address);
    if (result == MMU_INVALID)
        return report_invalid(shell, pcb, address);
    if (result == MMU_OK) {
        fputs("Page hit: the page is already in memory.\n", out);
    } else {
        int page = address / mmu->memory.page_size;
        PageLoad load = kernel_load_page(shell->kernel, pcb, page);
        fprintf(out, "Page fault: page %d was not in memory.\n", page);
        if (load.evicted)
            fprintf(out, "Memory is full: %s evicted page %d of process %d (%s).\n",
                    replacement_name(mmu->policy), load.evicted_page, load.evicted_pid,
                    load.written_back ? "changed, so written back"
                                      : "unchanged, so not written back");
        fprintf(out, "Loaded into frame %d.\n", load.frame);
        (void)mmu_touch(mmu, pcb->space, address); /* repeat the access */
    }

    Translation where;
    (void)mmu_translate(mmu, pcb->space, address, &where); /* now present */
    print_translation(out, pcb, address, &where, true);
    return MINIOS_OK;
}

/* --- replacement --------------------------------------------------------- */

/* Parse "7,0,1" in place. Returns the count, or 0 after reporting an error. */
static int parse_references(Shell *shell, char *text, int pages[REPLACEMENT_MAX_REFERENCES])
{
    int count = 0;
    while (text != NULL) {
        char *comma = strchr(text, ',');
        if (comma != NULL)
            *comma = '\0';
        if (count == REPLACEMENT_MAX_REFERENCES ||
            util_parse_int(text, 0, INT_MAX, &pages[count]) != MINIOS_OK) {
            fprintf(shell->out, "Error: pages must be 1 to %d numbers separated only by "
                    "commas, such as 7,0,1.\n", REPLACEMENT_MAX_REFERENCES);
            return 0;
        }
        count++;
        text = comma == NULL ? NULL : comma + 1;
    }
    return count;
}

/* One row per policy: F for a fault, a dot for a hit. */
static void print_trace(FILE *out, const int *pages, int count,
                        const ReplacementResult results[REPLACE_POLICY_COUNT])
{
    fputs("Page     ", out);
    for (int i = 0; i < count; i++)
        fprintf(out, " %2d", pages[i]);
    fputc('\n', out);
    for (int p = 0; p < REPLACE_POLICY_COUNT; p++) {
        fprintf(out, "%-9s", replacement_name((ReplacementPolicy)p));
        for (int i = 0; i < count; i++)
            fprintf(out, " %2s", results[p].was_fault[i] ? "F" : ".");
        fputc('\n', out);
    }
    fputs("(F = page fault, . = page hit)\n\n", out);
}

MiniosStatus cmd_replacement(Shell *shell, int argc, char *const argv[])
{
    (void)argc;
    int frames = 0;
    MiniosStatus status = argument_parse_number(shell, "frames", argv[1], 1,
                                                REPLACEMENT_MAX_FRAMES, &frames);
    if (status != MINIOS_OK)
        return status;
    int pages[REPLACEMENT_MAX_REFERENCES];
    int count = parse_references(shell, argv[2], pages);
    if (count == 0)
        return MINIOS_ERR_INVALID;

    ReplacementResult results[REPLACE_POLICY_COUNT];
    for (int p = 0; p < REPLACE_POLICY_COUNT; p++) {
        status = replacement_simulate((ReplacementPolicy)p, frames, pages, count,
                                      &results[p]);
        if (status != MINIOS_OK) {
            fprintf(shell->out, "Error: comparison failed: %s.\n",
                    minios_status_text(status));
            return status;
        }
    }

    FILE *out = shell->out;
    fprintf(out, "%d references, %d frames, all empty at the start.\n\n", count, frames);
    bool two_digits = true;
    for (int i = 0; i < count; i++)
        two_digits = two_digits && pages[i] < 100;
    if (count <= MAX_TRACED_REFERENCES && two_digits)
        print_trace(out, pages, count, results);

    fputs("POLICY     FAULTS  HITS  FAULT RATE  REPLACEMENTS\n", out);
    for (int p = 0; p < REPLACE_POLICY_COUNT; p++)
        fprintf(out, "%-9s  %6d  %4d  %9.2f%%  %12d\n",
                replacement_name((ReplacementPolicy)p), results[p].faults,
                results[p].hits, 100.0 * results[p].faults / count,
                results[p].replacements);
    fputs("Optimal needs to know future accesses, so no real system can use it.\n", out);
    return MINIOS_OK;
}
