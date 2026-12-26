# Memory management in MiniOS

Physical memory is an array of bytes. The MMU, page tables and the disk behind
them are simulated in software; nothing here uses the host's own MMU.

## Sizes

| | Default | Can be |
|---|---|---|
| Physical memory | 4096 bytes | up to 65536, a multiple of the page size |
| Page and frame size | 256 bytes | 64, 128, 256, 512 or 1024 |
| Frames | 16 | physical memory / page size |
| Virtual memory per process | 4096 bytes | fixed |

`memory config <bytes> <page size>` changes the first two. It is refused while a
process is active, because its page table would no longer make sense.

## Address translation

```mermaid
flowchart LR
    V[Virtual address] --> P[Page = address / page size]
    V --> O[Offset = address % page size]
    P --> T{Page table entry}
    T -- not allocated --> I[Invalid: the program is terminated]
    T -- allocated, not present --> F[Page fault: load it, then retry]
    T -- present --> A[Physical = frame × page size + offset]
    O --> A
```

Example with 256-byte pages: virtual address 250 is page 0, offset 250. If page
0 is in frame 1, the physical address is 1 × 256 + 250 = 506.

A page table entry holds four things: **allocated** (the process may use the
page), **present** (it is in a frame), **frame**, and **dirty** (it changed since
it was loaded).

## Allocation

- A program gets all 4096 bytes of its virtual memory. A scheduling exercise
  starts with none.
- `allocate <pid> <bytes>` finds the first run of free pages that is long enough,
  and `deallocate` frees it again. New memory always reads as zero.
- Allocating does not use physical memory. A page gets a frame when it is first
  accessed; this is demand paging.

**Fragmentation.** Whole pages are allocated, so 700 bytes take 3 pages and waste
68 bytes. This *internal* fragmentation is shown by `memory`. Physical memory has
no *external* fragmentation, since any free frame suits any page. Virtual memory
can have it: an allocation fails if its pages do not fit in one gap, even when
enough pages are free in total.

## Page faults

When a program accesses a page that is not present:

1. The CPU stops the instruction before it changes anything and reports a trap.
2. The kernel raises a page fault interrupt and saves the CPU context.
3. The MMU takes a free frame. If there is none, it evicts a page.
4. If the evicted page is dirty, it is copied to its backing store first. A
   clean page is simply dropped, because its copy is still correct.
5. The missing page is copied from its backing store into the frame, and both
   page tables are updated.
6. The context is restored and **the same instruction runs again**.

The backing store stands for a disk. Each process has its own, and it starts
filled with zeros.

Handling a fault takes no simulated time. On real hardware it is thousands of
times slower than a memory access, so the number of faults matters much more
there than the tick count here suggests.

## Page replacement

| Policy | Evicts | Used by |
|---|---|---|
| FIFO | the page loaded first | programs and `replacement` |
| LRU (default) | the page unused for longest | programs and `replacement` |
| Optimal | the page whose next use is furthest away | `replacement` only |

`memory policy fifo` or `memory policy lru` switches the policy for programs.
Replacement is **global**: a process can lose a page to another one.

LRU is exact: each access is numbered, and the smallest number loses. Real
hardware cannot afford that and uses approximations.

### Comparing policies

```
MiniOS> replacement 3 7,0,1,2,0,3,0,4,2,3,0,3,2,1,2,0,1,7,0,1
...
POLICY     FAULTS  HITS  FAULT RATE  REPLACEMENTS
FIFO           15     5      75.00%            12
LRU            12     8      60.00%             9
Optimal         9    11      45.00%             6
```

- Fault rate = faults / references × 100.
- Replacements = faults that had to evict a page. The first 3 faults here filled
  empty frames.
- Optimal needs the future, so it only shows how good a policy could be.

**Belady's anomaly.** More memory can make FIFO worse. With the references
`1,2,3,4,1,2,5,1,2,3,4,5`, FIFO has 9 faults with 3 frames and 10 with 4. LRU
never does this: it goes from 10 to 8.

**Loops can defeat LRU.** `programs/page_walk.asm` visits 16 pages in order,
twice. Run two copies at once and every access faults, because the page needed
next is always the one that was unused for longest.

## Protection

A process can only name virtual addresses, and they are looked up in its own
page table. That table refers only to frames the process owns, so no address
reaches another process's data.

- Using an address that is not allocated ends the program with a fault. Try
  `programs/bad_address.asm`.
- `LOAD` and `STORE` need addresses that are multiples of 4.
- A frame is overwritten completely when a page is loaded, so nothing of its
  previous owner can be read.
- When a process ends, its frames are free at once.

Protection works in whole pages. The unused end of an allocation's last page is
accessible, as on real systems.

## Commands

| Command | Shows or does |
|---|---|
| `memory` | sizes, use, fragmentation and page fault statistics |
| `memory frames` | which page is in each frame |
| `page-table <pid>` | the page table of a process |
| `translate [pid] <address>` | a translation, without causing a page fault |
| `pagefault [pid] <address>` | reads the address, loading its page if missing |
| `replacement <frames> <pages>` | FIFO, LRU and Optimal on a list of pages |

## Limits

- Only data is paged. Instructions are stored separately, so fetching them never
  causes a page fault.
- There is no translation cache (TLB), no shared memory, and pages have no
  read-only or execute permissions.
- The page table has one level. That suits 16 to 64 pages; real systems need
  several levels for their huge address spaces.
