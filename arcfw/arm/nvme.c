/*++

Module Name:

    nvme.c

Abstract:

    The NVMe drive on the PCI Express connector of a Raspberry Pi 5, for the
    firmware: the second disk of the firmware, scsi(0)disk(1)rdisk(0), which
    the loader reads Windows from when it was installed there (sdcard.c has
    the ARC device of both disks and calls this for the sectors of the
    second).

    The link and the controller's place on the bus are pcie.c's
    (PcieInitializeExternal): the registers of the controller are at
    0x1B_F8000000 of the processor, and what the controller reads and writes
    of memory it reaches at the memory's own addresses. Here the controller
    is reset and given an admin queue pair and one I/O queue pair, all in a
    block of this module, and namespace 1 is identified; a read or a write
    is one command for up to a megabyte of whole sectors, its end polled for
    (the firmware has no interrupts of devices). Buffers that are not
    aligned to a longword, or that cross a page in a way the two pointers of
    a command cannot say, go through a block of this module a page at a
    time.

    When Windows starts, its own driver (drivers\pixpnvme) resets the
    controller and sets it up again.

    Run in the emulated Pi 5 with an NVMe device on pcie1.0; not on a board
    (2026-12-24). 64-bit firmware only: the 32-bit port does not run on a
    Raspberry Pi 5.

--*/

#include "fwp.h"

#ifdef _ARM64_

extern ULONG FwPcieNvmeRegisters;     // pcie.c: the controller's registers on the bus; the bus is at 1B_00000000
#define NVME_REGISTERS          (0x1B00000000ui64 + FwPcieNvmeRegisters)
#define NVME_REG(Offset)        (*(volatile ULONG *)(NVME_REGISTERS + (Offset)))

#define NVME_CAP_LOW            0x00
#define NVME_CAP_HIGH           0x04
#define NVME_CC                 0x14
#define NVME_CSTS               0x1C
#define NVME_AQA                0x24
#define NVME_ASQ_LOW            0x28
#define NVME_ASQ_HIGH           0x2C
#define NVME_ACQ_LOW            0x30
#define NVME_ACQ_HIGH           0x34
#define NVME_INTMS              0x0C
#define NVME_DOORBELLS          0x1000

#define CC_ENABLE               0x00000001
#define CC_IOSQES_64            (6 << 16)
#define CC_IOCQES_16            (4 << 20)
#define CSTS_READY              0x00000001

#define ADMIN_DELETE_SQ         0x00
#define ADMIN_CREATE_SQ         0x01
#define ADMIN_CREATE_CQ         0x05
#define ADMIN_IDENTIFY          0x06
#define IO_WRITE                0x01
#define IO_READ                 0x02

#define NVME_PAGE               4096
#define QUEUE_ENTRIES           16
#define NVME_TIMEOUT            5000000     // microseconds, a command
#define NVME_READY_TIMEOUT      10000000    // the controller after its reset

typedef struct _NVME_COMMAND {
    ULONG Opcode;                   // and flags, and the command identifier in the high word
    ULONG NamespaceId;
    ULONG Reserved[2];
    ULONG MetadataLow;
    ULONG MetadataHigh;
    ULONG Prp1Low;
    ULONG Prp1High;
    ULONG Prp2Low;
    ULONG Prp2High;
    ULONG Cdw10;
    ULONG Cdw11;
    ULONG Cdw12;
    ULONG Cdw13;
    ULONG Cdw14;
    ULONG Cdw15;
} NVME_COMMAND, *PNVME_COMMAND;

typedef struct _NVME_COMPLETION {
    ULONG Result;
    ULONG Reserved;
    USHORT SqHead;
    USHORT SqId;
    USHORT CommandId;
    USHORT Status;                  // bit 0 the phase, the rest the status
} NVME_COMPLETION, *PNVME_COMPLETION;

//
// The memory of the queues and of what a command points at: pages, at an
// address of a page.
//

#define PAGE_ADMIN_SQ   0
#define PAGE_ADMIN_CQ   1
#define PAGE_IO_SQ      2
#define PAGE_IO_CQ      3
#define PAGE_DATA       4           // identify data, and the block for buffers a command cannot point at
#define PAGE_LIST       5           // the list of pages of a transfer of more than two
#define NVME_PAGES      6

static UCHAR NvmeMemory[(NVME_PAGES + 1) * NVME_PAGE];
static PUCHAR NvmeBase;
static ULONG NvmeDoorbellStride;
static USHORT NvmeTail[2];
static USHORT NvmeHead[2];
static USHORT NvmeNextId;
static BOOLEAN NvmeReady;
static ULONG NvmeSectors;
static ULONG NvmeSectorShift;       // log2 of the bytes of a block of the namespace

#define NVME_PAGE_AT(Index)     (NvmeBase + (Index) * NVME_PAGE)

static BOOLEAN
NvmeWait (
    IN ULONG Ready
    )
{
    ULONG Start = FwGetMicroseconds();

    while ((NVME_REG(NVME_CSTS) & CSTS_READY) != Ready) {
        if (FwGetMicroseconds() - Start >= NVME_READY_TIMEOUT) {
            return FALSE;
        }

        FwStallExecution(1000);
    }

    return TRUE;
}

static BOOLEAN
NvmeSubmit (
    IN ULONG Queue,
    IN PNVME_COMMAND Command
    )

/*++

Routine Description:

    One command on the admin queue (0) or the I/O queue (1), and its end
    waited for.

--*/

{
    PNVME_COMMAND Submission = (PNVME_COMMAND)NVME_PAGE_AT(Queue == 0 ? PAGE_ADMIN_SQ : PAGE_IO_SQ);
    PNVME_COMPLETION Completion = (PNVME_COMPLETION)NVME_PAGE_AT(Queue == 0 ? PAGE_ADMIN_CQ : PAGE_IO_CQ);
    PNVME_COMPLETION Entry;
    ULONG Start;
    USHORT Status;

    NvmeNextId += 1;
    Command->Opcode = (Command->Opcode & 0xFFFF) | ((ULONG)NvmeNextId << 16);
    Submission[NvmeTail[Queue]] = *Command;
    NvmeTail[Queue] = (USHORT)((NvmeTail[Queue] + 1) % QUEUE_ENTRIES);
    NVME_REG(NVME_DOORBELLS + (2 * Queue) * NvmeDoorbellStride) = NvmeTail[Queue];

    //
    // The completion queue entry at the head is new when its phase bit is
    // the one of this pass over the queue: the passes alternate, the first
    // has 1.
    //

    Entry = &Completion[NvmeHead[Queue] % QUEUE_ENTRIES];
    Start = FwGetMicroseconds();
    while ((Entry->Status & 1) != (((NvmeHead[Queue] / QUEUE_ENTRIES) & 1) ^ 1)) {
        if (FwGetMicroseconds() - Start >= NVME_TIMEOUT) {
            FwPrint("NVMe: command %02lx timed out\r\n", Command->Opcode & 0xFF);
            return FALSE;
        }
    }

    Status = (USHORT)(Entry->Status >> 1);
    NvmeHead[Queue] = (USHORT)((NvmeHead[Queue] + 1) % (2 * QUEUE_ENTRIES));
    NVME_REG(NVME_DOORBELLS + (2 * Queue + 1) * NvmeDoorbellStride) = NvmeHead[Queue] % QUEUE_ENTRIES;
    if (Status != 0) {
        FwPrint("NVMe: command %02lx status %04x\r\n", Command->Opcode & 0xFF, Status);
        return FALSE;
    }

    return TRUE;
}

BOOLEAN
NvmeDiskInitialize (
    VOID
    )

/*++

Routine Description:

    Brings the controller on the connector to where it reads and writes.

Return Value:

    TRUE if there is a drive with a namespace of 512 or 4096 byte blocks.

--*/

{
    NVME_COMMAND Command;
    PUCHAR Identify;
    ULONG64 Blocks;
    ULONG Format;

    if (!FwPcieExternalPresent || FwPcieNvmeRegisters == 0) {
        return FALSE;
    }

    NvmeBase = (PUCHAR)(((ULONG_PTR)NvmeMemory + NVME_PAGE - 1) & ~(ULONG_PTR)(NVME_PAGE - 1));
    RtlZeroMemory(NvmeBase, NVME_PAGES * NVME_PAGE);
    NvmeDoorbellStride = 4 << (NVME_REG(NVME_CAP_HIGH) & 0xF);

    NVME_REG(NVME_CC) = NVME_REG(NVME_CC) & ~CC_ENABLE;
    if (!NvmeWait(0)) {
        FwPrint("NVMe: the controller does not stop (%08lx)\r\n", NVME_REG(NVME_CSTS));
        return FALSE;
    }

    NVME_REG(NVME_INTMS) = 0xFFFFFFFF;
    NVME_REG(NVME_AQA) = ((QUEUE_ENTRIES - 1) << 16) | (QUEUE_ENTRIES - 1);
    NVME_REG(NVME_ASQ_LOW) = (ULONG)(ULONG_PTR)NVME_PAGE_AT(PAGE_ADMIN_SQ);
    NVME_REG(NVME_ASQ_HIGH) = (ULONG)((ULONG64)(ULONG_PTR)NVME_PAGE_AT(PAGE_ADMIN_SQ) >> 32);
    NVME_REG(NVME_ACQ_LOW) = (ULONG)(ULONG_PTR)NVME_PAGE_AT(PAGE_ADMIN_CQ);
    NVME_REG(NVME_ACQ_HIGH) = (ULONG)((ULONG64)(ULONG_PTR)NVME_PAGE_AT(PAGE_ADMIN_CQ) >> 32);
    NvmeTail[0] = NvmeTail[1] = 0;
    NvmeHead[0] = NvmeHead[1] = 0;
    NVME_REG(NVME_CC) = CC_IOSQES_64 | CC_IOCQES_16 | CC_ENABLE;
    if (!NvmeWait(CSTS_READY)) {
        FwPrint("NVMe: the controller does not start (%08lx)\r\n", NVME_REG(NVME_CSTS));
        return FALSE;
    }

    //
    // Namespace 1: its size, and the size of its blocks (the format in use
    // is the low four bits of byte 26; the formats start at byte 128, four
    // bytes each, the block size as a power of two in the third).
    //

    Identify = NVME_PAGE_AT(PAGE_DATA);
    RtlZeroMemory(&Command, sizeof(Command));
    Command.Opcode = ADMIN_IDENTIFY;
    Command.NamespaceId = 1;
    Command.Prp1Low = (ULONG)(ULONG_PTR)Identify;
    Command.Prp1High = (ULONG)((ULONG64)(ULONG_PTR)Identify >> 32);
    Command.Cdw10 = 0;
    if (!NvmeSubmit(0, &Command)) {
        return FALSE;
    }

    RtlCopyMemory(&Blocks, Identify, sizeof(ULONG64));
    Format = Identify[26] & 0xF;
    NvmeSectorShift = Identify[128 + 4 * Format + 2];
    if (Blocks == 0 || (NvmeSectorShift != 9 && NvmeSectorShift != 12)) {
        FwPrint("NVMe: namespace 1 has %lu blocks of 2^%lu bytes: not used\r\n", (ULONG)Blocks, NvmeSectorShift);
        return FALSE;
    }

    //
    // (the firmware and the loader count in sectors of 512 bytes, and in 32
    // bits of them: a namespace of 4096 byte blocks is eight sectors a
    // block, a drive above 2 TB is used to there)
    //

    Blocks <<= (NvmeSectorShift - 9);
    NvmeSectors = (Blocks > 0xFFFFFFFFui64) ? 0xFFFFFFFF : (ULONG)Blocks;

    //
    // One I/O queue pair, the completion queue first.
    //

    RtlZeroMemory(&Command, sizeof(Command));
    Command.Opcode = ADMIN_CREATE_CQ;
    Command.Prp1Low = (ULONG)(ULONG_PTR)NVME_PAGE_AT(PAGE_IO_CQ);
    Command.Prp1High = (ULONG)((ULONG64)(ULONG_PTR)NVME_PAGE_AT(PAGE_IO_CQ) >> 32);
    Command.Cdw10 = ((QUEUE_ENTRIES - 1) << 16) | 1;
    Command.Cdw11 = 1;              // physically contiguous, no interrupt
    if (!NvmeSubmit(0, &Command)) {
        return FALSE;
    }

    RtlZeroMemory(&Command, sizeof(Command));
    Command.Opcode = ADMIN_CREATE_SQ;
    Command.Prp1Low = (ULONG)(ULONG_PTR)NVME_PAGE_AT(PAGE_IO_SQ);
    Command.Prp1High = (ULONG)((ULONG64)(ULONG_PTR)NVME_PAGE_AT(PAGE_IO_SQ) >> 32);
    Command.Cdw10 = ((QUEUE_ENTRIES - 1) << 16) | 1;
    Command.Cdw11 = (1 << 16) | 1;  // its completion queue is 1; physically contiguous
    if (!NvmeSubmit(0, &Command)) {
        return FALSE;
    }

    NvmeReady = TRUE;
    FwPrint("NVMe: drive of %lu MB on the PCI Express connector\r\n", NvmeSectors / 2048);
    return TRUE;
}

ULONG
NvmeDiskCapacity (
    VOID
    )
{
    return NvmeReady ? NvmeSectors : 0;
}

ULONG
NvmeDiskBlockSize (
    VOID
    )

/*++

Routine Description:

    The size of a block of the drive, 512 or 4096 bytes: what its partition
    table counts in, and the size of a sector to Windows. Zero with no drive.

--*/

{
    return NvmeReady ? (1UL << NvmeSectorShift) : 0;
}

static BOOLEAN
NvmePageTransfer (
    IN ULONG Lba,
    IN ULONG Count,
    IN PUCHAR Page,
    IN BOOLEAN Read
    )

/*++

Routine Description:

    Sectors of 512 bytes, a page of them at the most, to or from a page of
    this module's memory or any buffer that begins at a page.

--*/

{
    NVME_COMMAND Command;
    ULONG Shift = NvmeSectorShift - 9;

    RtlZeroMemory(&Command, sizeof(Command));
    Command.Opcode = Read ? IO_READ : IO_WRITE;
    Command.NamespaceId = 1;
    Command.Prp1Low = (ULONG)(ULONG_PTR)Page;
    Command.Prp1High = (ULONG)((ULONG64)(ULONG_PTR)Page >> 32);
    Command.Cdw10 = Lba >> Shift;
    Command.Cdw11 = 0;
    Command.Cdw12 = (Count >> Shift) - 1;
    return NvmeSubmit(1, &Command);
}

ARC_STATUS
NvmeDiskSectors (
    IN ULONG Lba,
    IN ULONG Count,
    IN OUT PVOID Buffer,
    IN BOOLEAN Read
    )

/*++

Routine Description:

    Reads or writes sectors of 512 bytes of the drive.

    Whole pages of a buffer that begins at a page go as they are, up to a
    megabyte a command (the first page by its address, the others by a list
    of their addresses); anything else goes a page at a time through the
    block of this module. A namespace of 4096 byte blocks is transferred in
    whole blocks; sectors that are a part of a block go through a read of
    that block (and, for a write, its change and write).

--*/

{
    PUCHAR Next = Buffer;
    PUCHAR Bounce = NVME_PAGE_AT(PAGE_DATA);
    PULONG64 List = (PULONG64)NVME_PAGE_AT(PAGE_LIST);
    ULONG PerPage = NVME_PAGE / 512;
    ULONG Granule = 1 << (NvmeSectorShift - 9);

    if (!NvmeReady || Count == 0 || Lba >= NvmeSectors || Count > NvmeSectors - Lba) {
        return EIO;
    }

    while (Count != 0) {
        ULONG Sectors;
        ULONG Pages;
        ULONG Index;
        NVME_COMMAND Command;

        if ((((ULONG_PTR)Next & (NVME_PAGE - 1)) == 0) && Count >= PerPage && (Lba % Granule) == 0) {

            //
            // Whole pages, straight from or to the caller's memory.
            //

            Pages = Count / PerPage;
            if (Pages > 256) {
                Pages = 256;
            }

            Sectors = Pages * PerPage;
            RtlZeroMemory(&Command, sizeof(Command));
            Command.Opcode = Read ? IO_READ : IO_WRITE;
            Command.NamespaceId = 1;
            Command.Prp1Low = (ULONG)(ULONG_PTR)Next;
            Command.Prp1High = (ULONG)((ULONG64)(ULONG_PTR)Next >> 32);
            if (Pages == 2) {
                Command.Prp2Low = (ULONG)(ULONG_PTR)(Next + NVME_PAGE);
                Command.Prp2High = (ULONG)((ULONG64)(ULONG_PTR)(Next + NVME_PAGE) >> 32);
            } else if (Pages > 2) {
                for (Index = 1; Index < Pages; Index += 1) {
                    List[Index - 1] = (ULONG64)(ULONG_PTR)(Next + Index * NVME_PAGE);
                }

                Command.Prp2Low = (ULONG)(ULONG_PTR)List;
                Command.Prp2High = (ULONG)((ULONG64)(ULONG_PTR)List >> 32);
            }

            Command.Cdw10 = Lba >> (NvmeSectorShift - 9);
            Command.Cdw12 = (Sectors >> (NvmeSectorShift - 9)) - 1;
            if (!NvmeSubmit(1, &Command)) {
                return EIO;
            }
        } else {

            //
            // Through the block: as many sectors as a page holds or are
            // left, whole blocks of the namespace.
            //

            Sectors = (Count < PerPage) ? Count : PerPage;
            if ((Lba % Granule) != 0 || (Sectors % Granule) != 0) {

                //
                // Sectors that are not whole blocks of the namespace (4096
                // byte blocks: the loader reads the first 512 bytes of the
                // disk for its partition table, a file system reads its boot
                // sector the same way): the one block that holds the first
                // of them is read, and for a write changed and written back.
                //

                ULONG Within = Lba % Granule;

                Sectors = Granule - Within;
                if (Sectors > Count) {
                    Sectors = Count;
                }

                if (!NvmePageTransfer(Lba - Within, Granule, Bounce, TRUE)) {
                    return EIO;
                }

                if (Read) {
                    RtlCopyMemory(Next, Bounce + Within * 512, Sectors * 512);
                } else {
                    RtlCopyMemory(Bounce + Within * 512, Next, Sectors * 512);
                    if (!NvmePageTransfer(Lba - Within, Granule, Bounce, FALSE)) {
                        return EIO;
                    }
                }

            } else {

                if (!Read) {
                    RtlCopyMemory(Bounce, Next, Sectors * 512);
                }

                if (!NvmePageTransfer(Lba, Sectors, Bounce, Read)) {
                    return EIO;
                }

                if (Read) {
                    RtlCopyMemory(Next, Bounce, Sectors * 512);
                }
            }
        }

        Lba += Sectors;
        Count -= Sectors;
        Next += Sectors * 512;
    }

    return ESUCCESS;
}

#endif // _ARM64_
