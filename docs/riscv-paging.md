# RISC-V 64: page tables and address space

Design for step 3.1 of [riscv-plan.md](riscv-plan.md), written 2027-01-01. **Twin directories chosen by the user on 2027-01-01; they are for riscv64 alone.** The page-table part has been tried in QEMU (`tools/rv64/paging/run.sh`, all checks pass). No MM code has been written.

## In short

- MM keeps its page tables exactly as on ARM64, and its arithmetic on table addresses (`MiGetPteAddress` and its like) stays.
- The processor cannot use MM's directories, so each directory gets a **twin** in the form the processor wants. Only writes of directory entries have to keep the twin up to date.
- MM runs with three levels of tables, as it did on Itanium. That code is still in the source.
- Kernel and user each have 256 GB. Every region fits, several of them smaller than on ARM64.

## The problem

NT makes the top-level page table point to itself. All page tables then appear in one window of the address space, and MM finds the entry of any address by a shift and an addition. This needs one entry to serve both as a pointer to a table and as the entry of a page.

On RISC-V it cannot. An entry that allows reading, writing or executing is a page; one that allows none of them is a pointer to a table. A pointer with the accessed, dirty or user bit set is a page fault.

## The tables

MM's own tables use the page form everywhere:

| Table | Its entries |
|---|---|
| `Root`, one for each process | Map the directories, and `Root` itself |
| Directory, one for each GB in use | Map the page-table pages |
| Page table, one for each 2 MB in use | Map the pages |

The processor walks these instead:

| Table | Its entries |
|---|---|
| `Hardware`, one for each process, named by `satp` | Pointers to the twins; for the window, a pointer to `Map` |
| Twin, one for each directory | The directory's entries as pointers: frame and valid bit only |
| `Map`, one for each process | `Root`'s entries as pointers, to MM's own directories |

The last level is shared, so a write to an ordinary page-table entry costs nothing extra. An address in the window goes through `Map` and then MM's own directory, whose entries are pages at that depth. That makes the window right by construction: it shows a new page table as soon as MM has written the directory entry.

**Cost:** three pages for each process (`Hardware`, `Map`, the twin of hyperspace), and one for each GB of user space in use.

### Keeping the twins right

One routine writes the directory entry, then the twin. The macros that write entries (`MI_WRITE_VALID_PTE` and three others) call it when the address is in the directory part of the window, which is one comparison. About 40 statements in the shared code write through a directory pointer, and 12 of them do not use a macro; those 12 are changed to use one.

The twins are reached through a direct map of all RAM (below), not through the window.

**A directory of user space may have no twin.** MM makes a directory in places where it cannot allocate a second page. So the twin is made when the processor first needs it: the page fault goes to `MmAccessFault`, which makes the twin of a valid directory that has none (`MiMakeDirectoryTwin`) before anything else. No page is set aside for this; without pool the thread waits and tries again. System directories and their twins are all made when the system starts, because every process has copies of the entries.

| Twin of | Made | Freed |
|---|---|---|
| System space | At start-up | Never |
| User space | At the first fault | With the process |
| Hyperspace | With the process | With the process |
| Session space | With the session | With the last process of the session |

Who makes a twin publishes it, then copies the directory. Who makes a directory entry valid writes the directory, then looks for the twin. One of the two always sees the other. A valid entry is made invalid only with the PFN lock held, as is the copy.

`KPROCESS.DirectoryTableBase[0]` is the address of `Hardware` and never changes, also when the process is swapped out. MM finds its own top level table through `Map`.

After a page fault that MM resolved, the processor flushes its own translation buffer, all of it: it may remember the old entry, and a flush of one address does not cover the entry of a directory. This can be made cheaper later.

### Alternative

LiberNT has one set of tables and reaches them through the direct map. The processor's side is simpler, but every calculation MM does on the address of an entry would have to become a walk, in code shared with both ARM ports. Not recommended.

## The entry

| Bits | Processor | MM |
|---|---|---|
| 0 | Valid | Valid |
| 1 | Read | Always set in a valid entry |
| 2 | Write | Write |
| 3 | Execute | From the protection |
| 4 | User | Owner. Never set in an entry that maps a table, or user mode could read the page tables. |
| 5 | Global | Global |
| 6, 7 | Accessed, dirty | The same |
| 8 | Free for software | Copy-on-write |
| 9 | Free for software | Large page |
| 10–53 | Frame | Frame |
| 54–60 | Must be zero | |
| 61, 62 | Memory type (Svpbmt) | Cached, not cached, device. Zero on a processor without the extension. |
| 63 | Must be zero | |

The two free bits are enough. MM does not need a second write bit as on ARM64, because a store to a page that is not dirty faults by itself. The working-set index is not kept in the entry on ARM64 either.

**Accessed and dirty** are set by software, in the fault handler, as MM already does for both on ARM64. The RVA22 profile requires processors to fault for this (`Svade`). Where a processor offers to set them itself (`Svadu`), it stays off.

Invalid entries have 63 free bits, so the page-file, transition and prototype forms carry over.

## Address space

Sv39: user addresses end at 256 GB. System addresses start at `FFFFFFC0'00000000`.

| From | Size | Use | On ARM64 |
|---|---|---|---|
| `00000000'00000000` | 256 GB less 64 KB | User | 8 TB |
| `FFFFFFC0'00000000` | 1 GB | Left empty | |
| `FFFFFFC0'40000000` | 1 GB | Page-table window | 512 GB |
| `FFFFFFC0'80000000` | 1 GB | Hyperspace, working-set lists | 512 GB |
| `FFFFFFC0'C0000000` | 1 GB | Shared user page, system cache working set | 512 GB |
| `FFFFFFC1'00000000` | 1 GB | Session: win32k, its pool and views | 512 GB |
| `FFFFFFC2'00000000` | 32 GB | System cache | 1 TB |
| `FFFFFFCA'00000000` | 32 GB | Paged pool, then system views | 128 GB |
| `FFFFFFD2'00000000` | 16 GB | System page-table entries | 128 GB |
| `FFFFFFD6'00000000` | 16 GB | Nonpaged pool | 128 GB |
| `FFFFFFE0'00000000` | 64 GB | Direct map of RAM, **new** | none |
| `FFFFFFF0'00000000` | 56 GB | What the loader maps: kernel, boot drivers | 1 TB |
| `FFFFFFFF'F8000000` | 128 MB | HAL | the same |

- **Limit:** 64 GB of RAM. The RV2's highest RAM address is 10 GB. The gaps leave room to raise it.
- The direct map uses 1 GB entries in `Hardware` only, readable and writable but not executable, and MM does not see it.
- `Hardware` must share the system half between processes, so all system directories and their twins are made at start-up: at most 2 MB.
- A processor with Sv48 runs in Sv39 mode, which the architecture requires it to have. One kernel serves all boards.
- Upper limits that assume more room must come down with the regions: nonpaged pool, system entries, system cache, session.

## Translation buffer

These come from the privileged architecture manual. QEMU is more forgiving than hardware, so **it cannot show a mistake here.**

1. **A flush of one address covers only its last-level entry.** When a directory entry changes, the whole address space is flushed. `KeFlushSingleTb` does this by itself for an address in the window.
2. **Nothing reaches other processors by itself.** Flushes go out as interprocessor interrupts, as on x86.
3. **A processor may remember that an entry was not valid.** An address just mapped can still fault once. For most code the fault handler flushes and returns. For a kernel stack it cannot, because the trap needs the stack: a flag for each processor (`KernelTbStale`) says that kernel mappings were added, and the context switch tests it before it goes over to the other stack. `KiCallUserMode` and `KeSwitchKernelStack`, which also change the stack, flush without asking. The trap entry needs no test: it only uses the stack of a thread that is already running, which came through one of the three.

## Order of work

| Step | Work | Shown by |
|---|---|---|
| 1 | The tables alone | Done: `tools/rv64/paging` |
| 2 | `miriscv64.h`, and the layout in the kernel header | Compiles; offsets checked by assertions |
| 3 | The loader builds the tables, twins included | The kernel's first instructions run in QEMU |
| 4 | `initriscv64.c`, then the directory writes in the shared code | MM starts; both ARM kernels still build the same |
| 5 | Processes and sessions | `smss`, then a second session |

Step 4 touches code the ARM ports share. There the macros stay what they are now, so the ARM kernels should come out byte for byte the same, and that is checked with `build/pixp.sh compare`.

## For the user to decide

1. Twins as described, or LiberNT's way? Twins are recommended.
2. Is 64 GB of RAM enough as the limit?
