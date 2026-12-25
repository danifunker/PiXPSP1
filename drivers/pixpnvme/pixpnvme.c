/*++

Module Name:

    pixpnvme.c

Abstract:

    This is a SCSI miniport driver for an NVM Express controller on the PCI
    bus (class 01, subclass 08, interface 02): the disk of a virtual machine
    (QEMU's nvme device, which the firmware of the machine starts from too),
    and of a board with a PCI Express slot. Windows XP has no driver for
    such a controller, and no storage port but the SCSI port for one of the
    port's own; the namespace is presented to the SCSI class drivers as a
    direct access device at target 0, as the ATAPI miniport presents IDE
    disks and bcmemmc the SD card.

    The controller: its registers are the first memory range of the
    function. The driver resets it, gives it an admin queue pair, identifies
    the controller and namespace 1, and makes one I/O queue pair, all by
    polling; from then on a command is a 64 byte entry written to the I/O
    submission queue and its tail doorbell, and its end a 16 byte entry of
    the completion queue, which the controller announces with its interrupt
    pin. The PCI driver of Windows XP knows no message signalled interrupts,
    so the pin is all there is: a controller without one is served by a
    timer of the port driver, which looks at the completion queue every few
    milliseconds while commands are out (and finds what an interrupt lost,
    on any controller).

    The data of a read or a write is described by the bus addresses of its
    pages: the first in the command, the second there too if there are two,
    else the address of a page that lists the others (a PRP list; one page
    of it holds 512, and the transfer length the driver names is far below
    that). Each command the driver has out owns such a page, in the memory
    the port driver gives the miniport for the controller to see (the
    uncached extension), with the queues.

    SCSI: INQUIRY, TEST UNIT READY, READ CAPACITY, READ and WRITE (6 and 10),
    VERIFY, SYNCHRONIZE CACHE (the Flush command), MODE SENSE (a header: no
    pages, not write protected), START STOP UNIT, REQUEST SENSE. A namespace
    beyond 2 TB is cut to what READ CAPACITY (10) can say.

    Not here: more than one namespace, more than one I/O queue, a crash dump
    through the controller, power states, and a block size other than 512
    bytes to 4 KB as a power of two (which is all there is).

Environment:

    kernel mode only

--*/

#include "miniport.h"
#include "scsi.h"

//
// The registers.
//

#define NVME_CAP_LOW            0x00
#define NVME_CAP_HIGH           0x04
#define NVME_INTMS              0x0C
#define NVME_INTMC              0x10
#define NVME_CC                 0x14
#define NVME_CSTS               0x1C
#define NVME_AQA                0x24
#define NVME_ASQ_LOW            0x28
#define NVME_ASQ_HIGH           0x2C
#define NVME_ACQ_LOW            0x30
#define NVME_ACQ_HIGH           0x34
#define NVME_DOORBELLS          0x1000

#define CC_ENABLE               0x00000001
#define CC_SHUTDOWN_NORMAL      0x00004000
#define CC_IOSQES_64            0x00060000
#define CC_IOCQES_16            0x00400000
#define CSTS_READY              0x00000001
#define CSTS_FATAL              0x00000002

//
// Where the start of a controller failed, on the debug output (the serial
// line of a Raspberry Pi 5 shows it): the step of NvmeStart by its number,
// and the status register.
//

ULONG __cdecl DbgPrint(PCHAR Format, ...);
#define NVME_FAIL(Step) \
    do { \
        DbgPrint("pixpnvme: start failed at step %d, CSTS %08lx CC %08lx\n", (Step), \
                 REG_READ(Extension, NVME_CSTS), REG_READ(Extension, NVME_CC)); \
        return FALSE; \
    } while (0)

#define NVME_REGISTER_LENGTH    0x2000

//
// The commands the driver sends.
//

#define ADMIN_CREATE_SQ         0x01
#define ADMIN_CREATE_CQ         0x05
#define ADMIN_IDENTIFY          0x06
#define ADMIN_SET_FEATURES      0x09
#define NVM_FLUSH               0x00
#define NVM_WRITE               0x01
#define NVM_READ                0x02

#define FEATURE_QUEUES          0x07
#define IDENTIFY_NAMESPACE      0
#define IDENTIFY_CONTROLLER     1

//
// The queues: each a page. The admin queues are used by one command at a
// time. The I/O submission queue is longer than the commands the driver has
// out, so it never fills.
//

#define NVME_PAGE               4096
#define ADMIN_ENTRIES           16
#define IO_ENTRIES              64
#define NVME_COMMANDS           16
#define NVME_NAMESPACE          1

//
// The transfer length the miniport names: 128 KB, 33 pages if the buffer
// does not start at the beginning of one.
//

#define NVME_MAXIMUM_TRANSFER   0x20000
#define NVME_MAXIMUM_PAGES      (NVME_MAXIMUM_TRANSFER / NVME_PAGE + 1)

//
// The timer that looks at the completion queue, in microseconds, and how
// long a command of the initialization may take, in units of 100
// microseconds.
//

#define NVME_POLL_INTERVAL      5000
#define NVME_ADMIN_TIMEOUT      50000
#define NVME_READY_TIMEOUT      300000

typedef struct _NVME_COMMAND {
    ULONG Command;                      // opcode, and the command identifier in the high half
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
    USHORT SubmissionHead;
    USHORT SubmissionQueue;
    USHORT CommandId;
    USHORT Status;                      // bit 0 the phase, the status above it
} NVME_COMPLETION, *PNVME_COMPLETION;

//
// The memory of the controller: the queues, a page for what Identify
// returns, and the list page of each command.
//

#define MEMORY_ADMIN_SQ         0
#define MEMORY_ADMIN_CQ         (1 * NVME_PAGE)
#define MEMORY_IO_SQ            (2 * NVME_PAGE)
#define MEMORY_IO_CQ            (3 * NVME_PAGE)
#define MEMORY_IDENTIFY         (4 * NVME_PAGE)
#define MEMORY_LISTS            (5 * NVME_PAGE)
#define MEMORY_SIZE             (MEMORY_LISTS + NVME_COMMANDS * NVME_PAGE)

typedef struct _HW_DEVICE_EXTENSION {
    PUCHAR Registers;
    PUCHAR Memory;
    ULONG MemoryLow;                    // the bus address of the memory
    ULONG MemoryHigh;
    ULONG DoorbellStride;               // bytes from one doorbell to the next
    ULONG AdminTail;
    ULONG AdminHead;
    ULONG IoTail;
    ULONG IoHead;
    ULONG BlockShift;                   // log2 of the block size
    ULONG LastBlock;                    // as READ CAPACITY (10) has it
    ULONG Outstanding;
    BOOLEAN Ready;
    BOOLEAN TimerRunning;
    PSCSI_REQUEST_BLOCK Srb[NVME_COMMANDS];
    UCHAR Model[40];
    UCHAR Revision[8];
} HW_DEVICE_EXTENSION, *PHW_DEVICE_EXTENSION;

ULONG
DriverEntry(
    IN PVOID DriverObject,
    IN PVOID Argument2
    );

static VOID
NvmeTimer(
    IN PVOID Context
    );

#define REG_READ(Extension, Offset) \
    ScsiPortReadRegisterUlong((PULONG)((Extension)->Registers + (Offset)))

#define REG_WRITE(Extension, Offset, Value) \
    ScsiPortWriteRegisterUlong((PULONG)((Extension)->Registers + (Offset)), (Value))

static VOID
NvmeZero(
    IN PVOID Buffer,
    IN ULONG Length
    )
{
    PUCHAR Byte = Buffer;

    while (Length != 0) {
        *Byte = 0;
        Byte += 1;
        Length -= 1;
    }
}

static VOID
NvmeDoorbell(
    IN PHW_DEVICE_EXTENSION Extension,
    IN ULONG Index,
    IN ULONG Value
    )

/*++

Routine Description:

    Writes a doorbell: index 0 is the tail of the admin submission queue, 1
    the head of the admin completion queue, 2 and 3 those of the I/O queues.

--*/

{
    REG_WRITE(Extension, NVME_DOORBELLS + Index * Extension->DoorbellStride, Value);
}

static BOOLEAN
NvmeWaitReady(
    IN PHW_DEVICE_EXTENSION Extension,
    IN ULONG Ready
    )
{
    ULONG Count;

    for (Count = 0; Count < NVME_READY_TIMEOUT; Count += 1) {
        if ((REG_READ(Extension, NVME_CSTS) & CSTS_READY) == Ready) {
            return TRUE;
        }
        ScsiPortStallExecution(100);
    }
    return FALSE;
}

static BOOLEAN
NvmeAdmin(
    IN PHW_DEVICE_EXTENSION Extension,
    IN PNVME_COMMAND Command,
    OUT PULONG Result OPTIONAL
    )

/*++

Routine Description:

    Sends a command on the admin queue and waits for its end, polling the
    completion queue (the interrupts of the controller are masked).

Return Value:

    TRUE if the command ended without an error.

--*/

{
    PNVME_COMMAND Queue = (PNVME_COMMAND)(Extension->Memory + MEMORY_ADMIN_SQ);
    PNVME_COMPLETION Completion;
    ULONG Phase = (Extension->AdminHead / ADMIN_ENTRIES + 1) & 1;
    ULONG Count;
    USHORT Status;

    //
    // (The head counts on over the wraps of the queue, so its phase is told
    // from it: the first pass has phase 1.)
    //

    Completion = (PNVME_COMPLETION)(Extension->Memory + MEMORY_ADMIN_CQ) + (Extension->AdminHead % ADMIN_ENTRIES);
    ScsiPortMoveMemory(&Queue[Extension->AdminTail], Command, sizeof(NVME_COMMAND));
    Extension->AdminTail = (Extension->AdminTail + 1) % ADMIN_ENTRIES;
    NvmeDoorbell(Extension, 0, Extension->AdminTail);

    for (Count = 0; Count < NVME_ADMIN_TIMEOUT; Count += 1) {
        Status = Completion->Status;
        if ((ULONG)(Status & 1) == Phase) {
            break;
        }
        ScsiPortStallExecution(100);
    }

    if (Count == NVME_ADMIN_TIMEOUT) {
        return FALSE;
    }

    if (Result != NULL) {
        *Result = Completion->Result;
    }

    Extension->AdminHead += 1;
    NvmeDoorbell(Extension, 1, Extension->AdminHead % ADMIN_ENTRIES);
    return (BOOLEAN)((Status >> 1) == 0);
}

static BOOLEAN
NvmeStart(
    IN PHW_DEVICE_EXTENSION Extension
    )

/*++

Routine Description:

    Resets the controller and brings it to where it takes reads and writes:
    the admin queues, what the controller and the namespace are, and the I/O
    queue pair.

Return Value:

    TRUE if the controller is ready and has a namespace the driver can use.

--*/

{
    NVME_COMMAND Command;
    PUCHAR Identify = Extension->Memory + MEMORY_IDENTIFY;
    ULONG Capabilities;
    ULONG Index;
    ULONG Format;
    ULONG Size;
    ULONG SizeHigh;
    ULONG Shift;

    Extension->Ready = FALSE;
    Extension->Outstanding = 0;
    for (Index = 0; Index < NVME_COMMANDS; Index += 1) {
        Extension->Srb[Index] = NULL;
    }

    //
    // The stride of the doorbells, and the smallest page of the controller,
    // which must be 4 KB: the driver's page.
    //

    Capabilities = REG_READ(Extension, NVME_CAP_HIGH);
    Extension->DoorbellStride = 4 << (Capabilities & 0xF);
    if (((Capabilities >> 16) & 0xF) != 0) {
        NVME_FAIL(1);
    }

    REG_WRITE(Extension, NVME_CC, REG_READ(Extension, NVME_CC) & ~CC_ENABLE);
    if (!NvmeWaitReady(Extension, 0)) {
        NVME_FAIL(2);
    }

    NvmeZero(Extension->Memory, MEMORY_SIZE);
    Extension->AdminTail = 0;
    Extension->AdminHead = 0;
    Extension->IoTail = 0;
    Extension->IoHead = 0;

    REG_WRITE(Extension, NVME_INTMS, 0xFFFFFFFF);
    REG_WRITE(Extension, NVME_AQA, ((ADMIN_ENTRIES - 1) << 16) | (ADMIN_ENTRIES - 1));
    REG_WRITE(Extension, NVME_ASQ_LOW, Extension->MemoryLow + MEMORY_ADMIN_SQ);
    REG_WRITE(Extension, NVME_ASQ_HIGH, Extension->MemoryHigh);
    REG_WRITE(Extension, NVME_ACQ_LOW, Extension->MemoryLow + MEMORY_ADMIN_CQ);
    REG_WRITE(Extension, NVME_ACQ_HIGH, Extension->MemoryHigh);
    REG_WRITE(Extension, NVME_CC, CC_IOSQES_64 | CC_IOCQES_16 | CC_ENABLE);
    if (!NvmeWaitReady(Extension, CSTS_READY)) {
        NVME_FAIL(3);
    }

    //
    // The controller: its model and revision, for INQUIRY.
    //

    NvmeZero(&Command, sizeof(Command));
    Command.Command = ADMIN_IDENTIFY;
    Command.Prp1Low = Extension->MemoryLow + MEMORY_IDENTIFY;
    Command.Prp1High = Extension->MemoryHigh;
    Command.Cdw10 = IDENTIFY_CONTROLLER;
    if (!NvmeAdmin(Extension, &Command, NULL)) {
        NVME_FAIL(4);
    }

    ScsiPortMoveMemory(Extension->Model, Identify + 24, sizeof(Extension->Model));
    ScsiPortMoveMemory(Extension->Revision, Identify + 64, sizeof(Extension->Revision));

    //
    // The namespace: its size in blocks, and the size of a block from the
    // format in use.
    //

    NvmeZero(Identify, NVME_PAGE);
    Command.NamespaceId = NVME_NAMESPACE;
    Command.Cdw10 = IDENTIFY_NAMESPACE;
    if (!NvmeAdmin(Extension, &Command, NULL)) {
        NVME_FAIL(5);
    }

    Size = *(ULONG UNALIGNED *)Identify;
    SizeHigh = *(ULONG UNALIGNED *)(Identify + 4);
    Format = *(ULONG UNALIGNED *)(Identify + 128 + 4 * (Identify[26] & 0xF));
    Shift = (Format >> 16) & 0xFF;
    if (((Size == 0) && (SizeHigh == 0)) || (Shift < 9) || (Shift > 12)) {
        NVME_FAIL(6);
    }

    Extension->BlockShift = Shift;
    Extension->LastBlock = (SizeHigh != 0) ? 0xFFFFFFFF : Size - 1;

    //
    // One I/O queue pair: the completion queue first, with its interrupt.
    //

    NvmeZero(&Command, sizeof(Command));
    Command.Command = ADMIN_SET_FEATURES;
    Command.Cdw10 = FEATURE_QUEUES;
    Command.Cdw11 = 0;
    NvmeAdmin(Extension, &Command, NULL);

    NvmeZero(&Command, sizeof(Command));
    Command.Command = ADMIN_CREATE_CQ;
    Command.Prp1Low = Extension->MemoryLow + MEMORY_IO_CQ;
    Command.Prp1High = Extension->MemoryHigh;
    Command.Cdw10 = ((IO_ENTRIES - 1) << 16) | 1;
    Command.Cdw11 = 3;
    if (!NvmeAdmin(Extension, &Command, NULL)) {
        NVME_FAIL(7);
    }

    Command.Command = ADMIN_CREATE_SQ;
    Command.Prp1Low = Extension->MemoryLow + MEMORY_IO_SQ;
    Command.Cdw11 = (1 << 16) | 1;
    if (!NvmeAdmin(Extension, &Command, NULL)) {
        return FALSE;
    }

    REG_WRITE(Extension, NVME_INTMC, 0xFFFFFFFF);
    Extension->Ready = TRUE;
    return TRUE;
}

static BOOLEAN
NvmeService(
    IN PHW_DEVICE_EXTENSION Extension
    )

/*++

Routine Description:

    Takes the entries the controller has added to the I/O completion queue
    and ends their requests.

Return Value:

    TRUE if there was an entry.

--*/

{
    PNVME_COMPLETION Queue = (PNVME_COMPLETION)(Extension->Memory + MEMORY_IO_CQ);
    PNVME_COMPLETION Completion;
    PSCSI_REQUEST_BLOCK Srb;
    BOOLEAN Any = FALSE;
    USHORT Status;
    ULONG Id;

    if (!Extension->Ready) {
        return FALSE;
    }

    for (;;) {
        Completion = &Queue[Extension->IoHead % IO_ENTRIES];
        Status = Completion->Status;
        if ((ULONG)(Status & 1) != ((Extension->IoHead / IO_ENTRIES + 1) & 1)) {
            break;
        }

        Any = TRUE;
        Id = Completion->CommandId;
        Extension->IoHead += 1;
        if (Extension->IoHead == 2 * IO_ENTRIES) {
            Extension->IoHead = 0;
        }

        if ((Id < NVME_COMMANDS) && ((Srb = Extension->Srb[Id]) != NULL)) {
            Extension->Srb[Id] = NULL;
            Extension->Outstanding -= 1;
            if ((Status >> 1) == 0) {
                Srb->SrbStatus = SRB_STATUS_SUCCESS;
                Srb->ScsiStatus = SCSISTAT_GOOD;
            } else {
                Srb->SrbStatus = SRB_STATUS_ERROR;
                Srb->ScsiStatus = SCSISTAT_CHECK_CONDITION;
            }
            ScsiPortNotification(RequestComplete, Extension, Srb);
        }
    }

    if (Any) {
        NvmeDoorbell(Extension, 3, Extension->IoHead % IO_ENTRIES);
        ScsiPortNotification(NextLuRequest, Extension, 0, 0, 0);
    }

    return Any;
}

static BOOLEAN
NvmeInterrupt(
    IN PVOID Context
    )
{
    return NvmeService((PHW_DEVICE_EXTENSION)Context);
}

static VOID
NvmeTimer(
    IN PVOID Context
    )

/*++

Routine Description:

    The timer of the port driver: looks at the completion queue as the
    interrupt would, and comes again while commands are out.

--*/

{
    PHW_DEVICE_EXTENSION Extension = Context;

    NvmeService(Extension);
    if (Extension->Outstanding != 0) {
        ScsiPortNotification(RequestTimerCall, Extension, NvmeTimer, NVME_POLL_INTERVAL);
    } else {
        Extension->TimerRunning = FALSE;
    }
}

static BOOLEAN
NvmeSubmit(
    IN PHW_DEVICE_EXTENSION Extension,
    IN PSCSI_REQUEST_BLOCK Srb,
    IN ULONG Opcode,
    IN ULONG Block,
    IN ULONG Blocks
    )

/*++

Routine Description:

    Writes a command of a request to the I/O submission queue: a read or a
    write of the request's buffer, or a flush.

Return Value:

    FALSE if the request cannot be sent (its status is set).

--*/

{
    PNVME_COMMAND Command = (PNVME_COMMAND)(Extension->Memory + MEMORY_IO_SQ) + Extension->IoTail;
    SCSI_PHYSICAL_ADDRESS Physical;
    PULONG List;
    PUCHAR Buffer;
    ULONG Length;
    ULONG Chunk;
    ULONG Contiguous;
    ULONG Pages;
    ULONG Id;

    for (Id = 0; Id < NVME_COMMANDS; Id += 1) {
        if (Extension->Srb[Id] == NULL) {
            break;
        }
    }

    if (Id == NVME_COMMANDS) {
        Srb->SrbStatus = SRB_STATUS_BUSY;
        return FALSE;
    }

    NvmeZero(Command, sizeof(NVME_COMMAND));
    Command->Command = Opcode | (Id << 16);
    Command->NamespaceId = NVME_NAMESPACE;

    if (Opcode != NVM_FLUSH) {
        Length = Blocks << Extension->BlockShift;
        if ((Blocks == 0) || (Length > Srb->DataTransferLength) || (Length > NVME_MAXIMUM_TRANSFER) ||
            (Block > Extension->LastBlock) || (Blocks - 1 > Extension->LastBlock - Block)) {
            Srb->SrbStatus = SRB_STATUS_INVALID_REQUEST;
            return FALSE;
        }

        Command->Cdw10 = Block;
        Command->Cdw12 = Blocks - 1;

        //
        // The pages of the buffer: the first, which may start inside its
        // page, then whole pages, in the command or in the list page.
        //

        Buffer = Srb->DataBuffer;
        List = (PULONG)(Extension->Memory + MEMORY_LISTS + Id * NVME_PAGE);
        Pages = 0;
        while (Length != 0) {
            Physical = ScsiPortGetPhysicalAddress(Extension, Srb, Buffer, &Contiguous);
            if (Contiguous == 0) {
                Srb->SrbStatus = SRB_STATUS_ERROR;
                return FALSE;
            }

            Chunk = NVME_PAGE - (Physical.LowPart & (NVME_PAGE - 1));
            if ((Pages != 0) && (Chunk != NVME_PAGE)) {
                Srb->SrbStatus = SRB_STATUS_INVALID_REQUEST;
                return FALSE;
            }

            if (Chunk > Length) {
                Chunk = Length;
            }

            if (Pages == 0) {
                Command->Prp1Low = Physical.LowPart;
                Command->Prp1High = (ULONG)Physical.HighPart;
            } else {
                if (Pages > NVME_MAXIMUM_PAGES) {
                    Srb->SrbStatus = SRB_STATUS_INVALID_REQUEST;
                    return FALSE;
                }
                List[2 * (Pages - 1)] = Physical.LowPart;
                List[2 * (Pages - 1) + 1] = (ULONG)Physical.HighPart;
            }

            Pages += 1;
            Buffer += Chunk;
            Length -= Chunk;
        }

        if (Pages == 2) {
            Command->Prp2Low = List[0];
            Command->Prp2High = List[1];
        } else if (Pages > 2) {
            Command->Prp2Low = Extension->MemoryLow + MEMORY_LISTS + Id * NVME_PAGE;
            Command->Prp2High = Extension->MemoryHigh;
        }
    }

    Extension->Srb[Id] = Srb;
    Extension->Outstanding += 1;
    Extension->IoTail = (Extension->IoTail + 1) % IO_ENTRIES;
    NvmeDoorbell(Extension, 2, Extension->IoTail);

    if (!Extension->TimerRunning) {
        Extension->TimerRunning = TRUE;
        ScsiPortNotification(RequestTimerCall, Extension, NvmeTimer, NVME_POLL_INTERVAL);
    }

    return TRUE;
}

static VOID
NvmeCopyId(
    OUT PUCHAR Target,
    IN PUCHAR Source,
    IN ULONG Length,
    IN ULONG SourceLength
    )
{
    ULONG Index;

    for (Index = 0; Index < Length; Index += 1) {
        Target[Index] = ((Index < SourceLength) && (Source[Index] >= 0x20) && (Source[Index] < 0x7F)) ?
                            Source[Index] : ' ';
    }
}

static BOOLEAN
NvmeStartIo(
    IN PVOID Context,
    IN PSCSI_REQUEST_BLOCK Srb
    )

/*++

Routine Description:

    Starts a request of the port driver: the SCSI commands of the disk the
    namespace is, answered here or turned into a command of the controller.

Return Value:

    TRUE.

--*/

{
    PHW_DEVICE_EXTENSION Extension = Context;
    PCDB Cdb = (PCDB)Srb->Cdb;
    PUCHAR Data = Srb->DataBuffer;
    PINQUIRYDATA Inquiry;
    ULONG Block;
    ULONG Blocks;
    ULONG Length;
    BOOLEAN Sent = FALSE;

    switch (Srb->Function) {
    case SRB_FUNCTION_EXECUTE_SCSI:
        if ((Srb->PathId != 0) || (Srb->TargetId != 0) || (Srb->Lun != 0) || !Extension->Ready) {
            Srb->SrbStatus = SRB_STATUS_SELECTION_TIMEOUT;
            break;
        }

        Srb->SrbStatus = SRB_STATUS_SUCCESS;
        Srb->ScsiStatus = SCSISTAT_GOOD;

        switch (Srb->Cdb[0]) {
        case SCSIOP_INQUIRY:
            Length = Srb->DataTransferLength;
            NvmeZero(Data, Length);
            if (Length >= INQUIRYDATABUFFERSIZE) {
                Inquiry = (PINQUIRYDATA)Data;
                Inquiry->DeviceType = DIRECT_ACCESS_DEVICE;
                Inquiry->Versions = 2;
                Inquiry->ResponseDataFormat = 2;
                Inquiry->AdditionalLength = INQUIRYDATABUFFERSIZE - 5;
                Inquiry->CommandQueue = 1;
                NvmeCopyId(Inquiry->VendorId, (PUCHAR)"NVMe    ", 8, 8);
                NvmeCopyId(Inquiry->ProductId, Extension->Model, 16, sizeof(Extension->Model));
                NvmeCopyId(Inquiry->ProductRevisionLevel, Extension->Revision, 4, sizeof(Extension->Revision));
                Srb->DataTransferLength = INQUIRYDATABUFFERSIZE;
            } else if (Length != 0) {
                Data[0] = DIRECT_ACCESS_DEVICE;
            }
            break;

        case SCSIOP_READ_CAPACITY:
            if (Srb->DataTransferLength < 8) {
                Srb->SrbStatus = SRB_STATUS_DATA_OVERRUN;
                break;
            }
            Block = Extension->LastBlock;
            Length = 1UL << Extension->BlockShift;
            Data[0] = (UCHAR)(Block >> 24);
            Data[1] = (UCHAR)(Block >> 16);
            Data[2] = (UCHAR)(Block >> 8);
            Data[3] = (UCHAR)Block;
            Data[4] = (UCHAR)(Length >> 24);
            Data[5] = (UCHAR)(Length >> 16);
            Data[6] = (UCHAR)(Length >> 8);
            Data[7] = (UCHAR)Length;
            Srb->DataTransferLength = 8;
            break;

        case SCSIOP_READ:
        case SCSIOP_WRITE:
            Block = ((ULONG)Cdb->CDB10.LogicalBlockByte0 << 24) | ((ULONG)Cdb->CDB10.LogicalBlockByte1 << 16) |
                    ((ULONG)Cdb->CDB10.LogicalBlockByte2 << 8) | Cdb->CDB10.LogicalBlockByte3;
            Blocks = ((ULONG)Cdb->CDB10.TransferBlocksMsb << 8) | Cdb->CDB10.TransferBlocksLsb;
            Sent = NvmeSubmit(Extension, Srb, Srb->Cdb[0] == SCSIOP_READ ? NVM_READ : NVM_WRITE, Block, Blocks);
            break;

        case SCSIOP_READ6:
        case SCSIOP_WRITE6:
            Block = ((ULONG)(Srb->Cdb[1] & 0x1F) << 16) | ((ULONG)Srb->Cdb[2] << 8) | Srb->Cdb[3];
            Blocks = Srb->Cdb[4] != 0 ? Srb->Cdb[4] : 256;
            Sent = NvmeSubmit(Extension, Srb, Srb->Cdb[0] == SCSIOP_READ6 ? NVM_READ : NVM_WRITE, Block, Blocks);
            break;

        case SCSIOP_SYNCHRONIZE_CACHE:
            Sent = NvmeSubmit(Extension, Srb, NVM_FLUSH, 0, 0);
            break;

        case SCSIOP_MODE_SENSE:
            Length = Srb->DataTransferLength;
            NvmeZero(Data, Length);
            if (Length >= 4) {
                Data[0] = 3;
                Srb->DataTransferLength = 4;
            }
            break;

        case SCSIOP_MODE_SENSE10:
            Length = Srb->DataTransferLength;
            NvmeZero(Data, Length);
            if (Length >= 8) {
                Data[1] = 6;
                Srb->DataTransferLength = 8;
            }
            break;

        case SCSIOP_REQUEST_SENSE:
            NvmeZero(Data, Srb->DataTransferLength);
            if (Srb->DataTransferLength >= 8) {
                Data[0] = 0x70;
                Data[7] = 10;
            }
            break;

        case SCSIOP_TEST_UNIT_READY:
        case SCSIOP_VERIFY:
        case SCSIOP_START_STOP_UNIT:
        case SCSIOP_MEDIUM_REMOVAL:
            break;

        default:
            Srb->SrbStatus = SRB_STATUS_INVALID_REQUEST;
            break;
        }
        break;

    case SRB_FUNCTION_FLUSH:
    case SRB_FUNCTION_SHUTDOWN:
        if (Extension->Ready && (Srb->PathId == 0) && (Srb->TargetId == 0) && (Srb->Lun == 0)) {
            Sent = NvmeSubmit(Extension, Srb, NVM_FLUSH, 0, 0);
            if (!Sent) {
                Srb->SrbStatus = SRB_STATUS_SUCCESS;
            }
        } else {
            Srb->SrbStatus = SRB_STATUS_SUCCESS;
        }
        break;

    case SRB_FUNCTION_ABORT_COMMAND:
        Srb->SrbStatus = SRB_STATUS_ABORT_FAILED;
        break;

    case SRB_FUNCTION_RESET_BUS:
    case SRB_FUNCTION_RESET_DEVICE:
        Srb->SrbStatus = SRB_STATUS_SUCCESS;
        break;

    default:
        Srb->SrbStatus = SRB_STATUS_INVALID_REQUEST;
        break;
    }

    if (!Sent) {
        ScsiPortNotification(RequestComplete, Extension, Srb);
    }

    //
    // The next request: of the logical unit while the driver has room for
    // another command, else when one ends (NvmeService).
    //

    if (Extension->Outstanding < NVME_COMMANDS) {
        ScsiPortNotification(NextLuRequest, Extension, 0, 0, 0);
    } else {
        ScsiPortNotification(NextRequest, Extension, NULL);
    }

    return TRUE;
}

static BOOLEAN
NvmeResetBus(
    IN PVOID Context,
    IN ULONG PathId
    )

/*++

Routine Description:

    A request timed out: the controller is started anew and what was out is
    ended as reset, for the class driver to send again.

--*/

{
    PHW_DEVICE_EXTENSION Extension = Context;

    ScsiPortCompleteRequest(Extension, (UCHAR)PathId, SP_UNTAGGED, SP_UNTAGGED, SRB_STATUS_BUS_RESET);
    NvmeStart(Extension);
    ScsiPortNotification(NextRequest, Extension, NULL);
    return TRUE;
}

static BOOLEAN
NvmeInitialize(
    IN PVOID Context
    )
{
    PHW_DEVICE_EXTENSION Extension = Context;

    return NvmeStart(Extension);
}

static SCSI_ADAPTER_CONTROL_STATUS
NvmeAdapterControl(
    IN PVOID Context,
    IN SCSI_ADAPTER_CONTROL_TYPE ControlType,
    IN PVOID Parameters
    )

/*++

Routine Description:

    Plug and Play of the adapter: stopped, the controller is told of the
    shutdown, so that it has written what it holds.

--*/

{
    PHW_DEVICE_EXTENSION Extension = Context;
    PSCSI_SUPPORTED_CONTROL_TYPE_LIST List = Parameters;
    ULONG Count;

    switch (ControlType) {
    case ScsiQuerySupportedControlTypes:
        if (List->MaxControlType > ScsiQuerySupportedControlTypes) {
            List->SupportedTypeList[ScsiQuerySupportedControlTypes] = TRUE;
        }
        if (List->MaxControlType > ScsiStopAdapter) {
            List->SupportedTypeList[ScsiStopAdapter] = TRUE;
        }
        return ScsiAdapterControlSuccess;

    case ScsiStopAdapter:
        Extension->Ready = FALSE;
        REG_WRITE(Extension, NVME_INTMS, 0xFFFFFFFF);
        REG_WRITE(Extension, NVME_CC, REG_READ(Extension, NVME_CC) | CC_SHUTDOWN_NORMAL);
        for (Count = 0; Count < 20000; Count += 1) {
            if ((REG_READ(Extension, NVME_CSTS) & 0xC) == 0x8) {
                break;
            }
            ScsiPortStallExecution(100);
        }
        return ScsiAdapterControlSuccess;

    default:
        return ScsiAdapterControlUnsuccessful;
    }
}

static ULONG
NvmeFindAdapter(
    IN PVOID Context,
    IN PVOID HwContext,
    IN PVOID BusInformation,
    IN PCHAR ArgumentString,
    IN OUT PPORT_CONFIGURATION_INFORMATION ConfigInfo,
    OUT PBOOLEAN Again
    )

/*++

Routine Description:

    Takes the controller Plug and Play starts the driver for: maps its
    registers, tells the port driver what the adapter is, and gets the memory
    the controller and the driver share.

Return Value:

    SP_RETURN_FOUND, or SP_RETURN_NOT_FOUND where there is no controller the
    driver can use.

--*/

{
    PHW_DEVICE_EXTENSION Extension = Context;
    PACCESS_RANGE Range = &(*ConfigInfo->AccessRanges)[0];
    SCSI_PHYSICAL_ADDRESS Physical;
    ULONG Length;

    *Again = FALSE;
    if ((Range->RangeLength == 0) || Range->RangeInMemory == FALSE) {
        DbgPrint("pixpnvme: no adapter (%d), range %08lx%08lx length %lx memory %d\n", 1, (ULONG)Range->RangeStart.HighPart, Range->RangeStart.LowPart, Range->RangeLength, (int)Range->RangeInMemory);
        return SP_RETURN_NOT_FOUND;
    }

    Extension->Registers = ScsiPortGetDeviceBase(Extension,
                                                 ConfigInfo->AdapterInterfaceType,
                                                 ConfigInfo->SystemIoBusNumber,
                                                 Range->RangeStart,
                                                 NVME_REGISTER_LENGTH,
                                                 FALSE);
    if (Extension->Registers == NULL) {
        DbgPrint("pixpnvme: no adapter (%d), range %08lx%08lx length %lx memory %d\n", 2, (ULONG)Range->RangeStart.HighPart, Range->RangeStart.LowPart, Range->RangeLength, (int)Range->RangeInMemory);
        return SP_RETURN_ERROR;
    }

    ConfigInfo->MaximumTransferLength = NVME_MAXIMUM_TRANSFER;
    ConfigInfo->NumberOfPhysicalBreaks = NVME_MAXIMUM_PAGES;
    ConfigInfo->NumberOfBuses = 1;
    ConfigInfo->MaximumNumberOfTargets = 1;
    ConfigInfo->MaximumNumberOfLogicalUnits = 1;
    ConfigInfo->InitiatorBusId[0] = 7;
    ConfigInfo->ScatterGather = TRUE;
    ConfigInfo->Master = TRUE;
    ConfigInfo->Dma32BitAddresses = TRUE;
    ConfigInfo->CachesData = TRUE;
    ConfigInfo->TaggedQueuing = TRUE;
    ConfigInfo->MultipleRequestPerLu = TRUE;
    ConfigInfo->AlignmentMask = 0x3;
    if (ConfigInfo->Dma64BitAddresses == SCSI_DMA64_SYSTEM_SUPPORTED) {
        ConfigInfo->Dma64BitAddresses = SCSI_DMA64_MINIPORT_SUPPORTED;
    }

    Extension->Memory = ScsiPortGetUncachedExtension(Extension, ConfigInfo, MEMORY_SIZE);
    if (Extension->Memory == NULL) {
        DbgPrint("pixpnvme: no adapter (%d), range %08lx%08lx length %lx memory %d\n", 3, (ULONG)Range->RangeStart.HighPart, Range->RangeStart.LowPart, Range->RangeLength, (int)Range->RangeInMemory);
        return SP_RETURN_ERROR;
    }

    Physical = ScsiPortGetPhysicalAddress(Extension, NULL, Extension->Memory, &Length);
    if ((Length < MEMORY_SIZE) || ((Physical.LowPart & (NVME_PAGE - 1)) != 0)) {
        DbgPrint("pixpnvme: no adapter (%d), range %08lx%08lx length %lx memory %d\n", 4, (ULONG)Range->RangeStart.HighPart, Range->RangeStart.LowPart, Range->RangeLength, (int)Range->RangeInMemory);
        return SP_RETURN_ERROR;
    }

    Extension->MemoryLow = Physical.LowPart;
    Extension->MemoryHigh = (ULONG)Physical.HighPart;
    return SP_RETURN_FOUND;
}

ULONG
DriverEntry(
    IN PVOID DriverObject,
    IN PVOID Argument2
    )

/*++

Routine Description:

    Installable driver initialization entry point for system.

Arguments:

    DriverObject - Supplies the driver object.

    Argument2 - Supplies the registry path.

Return Value:

    Status from ScsiPortInitialize()

--*/

{
    HW_INITIALIZATION_DATA HwInitializationData;

    NvmeZero(&HwInitializationData, sizeof(HW_INITIALIZATION_DATA));
    HwInitializationData.HwInitializationDataSize = sizeof(HW_INITIALIZATION_DATA);
    HwInitializationData.AdapterInterfaceType = PCIBus;
    HwInitializationData.HwInitialize = NvmeInitialize;
    HwInitializationData.HwStartIo = NvmeStartIo;
    HwInitializationData.HwInterrupt = NvmeInterrupt;
    HwInitializationData.HwFindAdapter = NvmeFindAdapter;
    HwInitializationData.HwResetBus = NvmeResetBus;
    HwInitializationData.HwAdapterControl = NvmeAdapterControl;
    HwInitializationData.DeviceExtensionSize = sizeof(HW_DEVICE_EXTENSION);
    HwInitializationData.NumberOfAccessRanges = 1;
    HwInitializationData.NeedPhysicalAddresses = TRUE;
    HwInitializationData.TaggedQueuing = TRUE;
    HwInitializationData.MultipleRequestPerLu = TRUE;
    return ScsiPortInitialize(DriverObject, Argument2, &HwInitializationData, NULL);
}
