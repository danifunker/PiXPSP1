/*++

Module Name:

    pixpahci.c

Abstract:

    This is a SCSI miniport driver for a Serial ATA controller in AHCI mode
    on the PCI bus (class 01, subclass 06, interface 01), for the ATAPI
    devices on it: the CD and DVD drive of a virtual machine (VMware Fusion
    puts its drive on such a controller; QEMU and UTM have one to offer).
    Windows XP has no driver for AHCI. The drive is presented to the SCSI
    class drivers as it is: an ATAPI device takes SCSI commands in packets,
    so a request's command block goes to the drive unchanged and the class
    driver of CD drives (cdrom.sys) does the rest.

    The controller: its registers are a memory range of the function (the
    AHCI base address, the last one: the driver takes the highest memory
    range it is given). There are up to 32 ports, of which the first eight
    that are implemented are targets 0 to 7 of one bus. A port has a list
    of 32 command headers and an area the controller writes received
    frames to, both in memory the driver gives it; a command header points
    to a command table: the frame sent to the device, the packet of an
    ATAPI command, and the list of the memory the data is in. The driver
    uses the first header of a port alone: one command at a time on a
    device, which is all a CD drive takes.

    A command is done when the controller clears its bit in the port's
    command issue register, with an interrupt of the pin. The PCI driver of
    Windows XP knows no message signalled interrupts, so the pin is all
    there is; a timer of the port driver looks at the ports every few
    milliseconds while commands are out, for a controller without a pin or
    an interrupt that was lost.

    A command the drive ends with an error is ended with a check condition
    and no sense data: the port driver then asks for the sense data with a
    REQUEST SENSE of its own, which goes to the drive like any command.
    After an error the port is stopped and started again, as AHCI wants it.

    Not here: disks (ATA devices) on the controller, which are seen and
    left alone; port multipliers; hot plug (a drive is found when the
    driver starts); native command queueing; power management of the link;
    a staggered spin-up; and the hand-over of the controller from firmware
    that keeps it (the BIOS/OS handoff).

Environment:

    kernel mode only

--*/

#include "miniport.h"
#include "scsi.h"

//
// The registers of the controller, and of a port (at 100h + 80h a port).
//

#define AHCI_CAP                0x00
#define AHCI_GHC                0x04
#define AHCI_IS                 0x08
#define AHCI_PI                 0x0C

#define GHC_RESET               0x00000001
#define GHC_INTERRUPTS          0x00000002
#define GHC_AHCI                0x80000000

#define AHCI_PORT(Port)         (0x100 + (Port) * 0x80)
#define PORT_CLB                0x00
#define PORT_CLBU               0x04
#define PORT_FB                 0x08
#define PORT_FBU                0x0C
#define PORT_IS                 0x10
#define PORT_IE                 0x14
#define PORT_CMD                0x18
#define PORT_TFD                0x20
#define PORT_SIG                0x24
#define PORT_SSTS               0x28
#define PORT_SCTL               0x2C
#define PORT_SERR               0x30
#define PORT_SACT               0x34
#define PORT_CI                 0x38

#define CMD_START               0x00000001
#define CMD_SPIN_UP             0x00000002
#define CMD_POWER_ON            0x00000004
#define CMD_FIS_RECEIVE         0x00000010
#define CMD_FIS_RUNNING         0x00004000
#define CMD_LIST_RUNNING        0x00008000
#define CMD_ATAPI               0x01000000

#define IS_TASK_FILE_ERROR      0x40000000
#define IE_WANTED               0x7D80000F     // every end of a command and every error

#define TFD_ERROR               0x01
#define TFD_REQUEST             0x08
#define TFD_BUSY                0x80

#define SIGNATURE_ATAPI         0xEB140101

#define AHCI_REGISTER_LENGTH    0x1100

//
// The memory the controller and the driver share, a page for each port the
// driver uses: the command list (its first header alone is used), the
// received frames, and the one command table with its list of memory.
//

#define AHCI_PORTS              8
#define AHCI_PAGE               4096
#define PORT_MEMORY_LIST        0x000
#define PORT_MEMORY_FRAMES      0x400
#define PORT_MEMORY_TABLE       0x500
#define TABLE_PACKET            0x40
#define TABLE_REGIONS           0x80
#define AHCI_REGIONS            32
#define MEMORY_SIZE             (AHCI_PORTS * AHCI_PAGE)

#define AHCI_MAXIMUM_TRANSFER   0x10000
#define AHCI_POLL_INTERVAL      5000            // microseconds
#define AHCI_STOP_TIMEOUT       5000            // times 100 microseconds

typedef struct _AHCI_PORT_STATE {
    ULONG Number;                       // the port of the controller
    BOOLEAN Present;                    // a device answers there
    BOOLEAN Atapi;
    PSCSI_REQUEST_BLOCK Srb;            // the request that is out
} AHCI_PORT_STATE, *PAHCI_PORT_STATE;

typedef struct _HW_DEVICE_EXTENSION {
    PUCHAR Registers;
    PUCHAR Memory;
    ULONG MemoryLow;                    // the bus address of the memory
    ULONG MemoryHigh;
    ULONG Ports;                        // how many of Port[] are used
    ULONG Outstanding;
    BOOLEAN TimerRunning;
    AHCI_PORT_STATE Port[AHCI_PORTS];
} HW_DEVICE_EXTENSION, *PHW_DEVICE_EXTENSION;

ULONG
DriverEntry(
    IN PVOID DriverObject,
    IN PVOID Argument2
    );

static VOID
AhciTimer(
    IN PVOID Context
    );

#define REG_READ(Extension, Offset) \
    ScsiPortReadRegisterUlong((PULONG)((Extension)->Registers + (Offset)))

#define REG_WRITE(Extension, Offset, Value) \
    ScsiPortWriteRegisterUlong((PULONG)((Extension)->Registers + (Offset)), (Value))

#define PORT_READ(Extension, Port, Offset) \
    REG_READ(Extension, AHCI_PORT(Port) + (Offset))

#define PORT_WRITE(Extension, Port, Offset, Value) \
    REG_WRITE(Extension, AHCI_PORT(Port) + (Offset), Value)


static VOID
AhciZero(
    IN PVOID Buffer,
    IN ULONG Length
    )
{
    PUCHAR Bytes = Buffer;

    while (Length != 0) {
        *Bytes++ = 0;
        Length -= 1;
    }
}


static VOID
AhciStopPort(
    IN PHW_DEVICE_EXTENSION Extension,
    IN ULONG Port
    )

/*++

Routine Description:

    Stops a port: no commands taken and no frames received, and waits
    until the controller says both have ended.

--*/

{
    ULONG Count;

    PORT_WRITE(Extension, Port, PORT_CMD, PORT_READ(Extension, Port, PORT_CMD) & ~CMD_START);
    for (Count = 0; Count < AHCI_STOP_TIMEOUT; Count += 1) {
        if ((PORT_READ(Extension, Port, PORT_CMD) & CMD_LIST_RUNNING) == 0) {
            break;
        }

        ScsiPortStallExecution(100);
    }

    PORT_WRITE(Extension, Port, PORT_CMD, PORT_READ(Extension, Port, PORT_CMD) & ~CMD_FIS_RECEIVE);
    for (Count = 0; Count < AHCI_STOP_TIMEOUT; Count += 1) {
        if ((PORT_READ(Extension, Port, PORT_CMD) & CMD_FIS_RUNNING) == 0) {
            break;
        }

        ScsiPortStallExecution(100);
    }
}


static VOID
AhciStartPort(
    IN PHW_DEVICE_EXTENSION Extension,
    IN ULONG Index
    )

/*++

Routine Description:

    Gives a port its memory and starts it: frames received, commands
    taken, its interrupts on.

--*/

{
    PAHCI_PORT_STATE State = &Extension->Port[Index];
    ULONG Port = State->Number;
    ULONG Base = Extension->MemoryLow + Index * AHCI_PAGE;
    ULONG Command;

    PORT_WRITE(Extension, Port, PORT_CLB, Base + PORT_MEMORY_LIST);
    PORT_WRITE(Extension, Port, PORT_CLBU, Extension->MemoryHigh);
    PORT_WRITE(Extension, Port, PORT_FB, Base + PORT_MEMORY_FRAMES);
    PORT_WRITE(Extension, Port, PORT_FBU, Extension->MemoryHigh);
    PORT_WRITE(Extension, Port, PORT_SERR, 0xFFFFFFFF);
    PORT_WRITE(Extension, Port, PORT_IS, 0xFFFFFFFF);

    Command = PORT_READ(Extension, Port, PORT_CMD) | CMD_FIS_RECEIVE | CMD_POWER_ON | CMD_SPIN_UP;
    if (State->Atapi) {
        Command |= CMD_ATAPI;
    }

    PORT_WRITE(Extension, Port, PORT_CMD, Command);
    PORT_WRITE(Extension, Port, PORT_CMD, Command | CMD_START);
    PORT_WRITE(Extension, Port, PORT_IE, IE_WANTED);
}


static BOOLEAN
AhciStart(
    IN PHW_DEVICE_EXTENSION Extension
    )

/*++

Routine Description:

    Starts the controller: AHCI mode on, every implemented port stopped,
    looked at for a device and, if one answers, given its memory and
    started.

Return Value:

    TRUE.

--*/

{
    ULONG Implemented;
    ULONG Port;
    ULONG Index;
    ULONG Count;
    ULONG Status;

    REG_WRITE(Extension, AHCI_GHC, REG_READ(Extension, AHCI_GHC) | GHC_AHCI);
    REG_WRITE(Extension, AHCI_GHC, REG_READ(Extension, AHCI_GHC) & ~GHC_INTERRUPTS);
    Implemented = REG_READ(Extension, AHCI_PI);
    AhciZero(Extension->Memory, MEMORY_SIZE);
    Extension->Ports = 0;
    Extension->Outstanding = 0;
    for (Port = 0; (Port < 32) && (Extension->Ports < AHCI_PORTS); Port += 1) {
        if ((Implemented & (1 << Port)) == 0) {
            continue;
        }

        Index = Extension->Ports;
        Extension->Ports += 1;
        Extension->Port[Index].Number = Port;
        Extension->Port[Index].Present = FALSE;
        Extension->Port[Index].Atapi = FALSE;
        Extension->Port[Index].Srb = NULL;
        AhciStopPort(Extension, Port);
        PORT_WRITE(Extension, Port, PORT_IE, 0);

        //
        // A device is there if the link is up (detection 3). A link that
        // is not gets a moment: the firmware may just have reset it.
        //

        for (Count = 0; Count < 100; Count += 1) {
            Status = PORT_READ(Extension, Port, PORT_SSTS);
            if ((Status & 0xF) == 3) {
                break;
            }

            if ((Status & 0xF) == 0) {
                break;
            }

            ScsiPortStallExecution(1000);
        }

        if ((Status & 0xF) != 3) {
            continue;
        }

        Extension->Port[Index].Present = TRUE;
        AhciStartPort(Extension, Index);

        //
        // What the device is, by the signature of its first frame; the
        // port is started over as one with an ATAPI device if it is.
        //

        for (Count = 0; Count < 1000; Count += 1) {
            if ((PORT_READ(Extension, Port, PORT_TFD) & (TFD_BUSY | TFD_REQUEST)) == 0) {
                break;
            }

            ScsiPortStallExecution(1000);
        }

        if (PORT_READ(Extension, Port, PORT_SIG) == SIGNATURE_ATAPI) {
            Extension->Port[Index].Atapi = TRUE;
            AhciStopPort(Extension, Port);
            AhciStartPort(Extension, Index);
        }
    }

    REG_WRITE(Extension, AHCI_IS, 0xFFFFFFFF);
    REG_WRITE(Extension, AHCI_GHC, REG_READ(Extension, AHCI_GHC) | GHC_INTERRUPTS);
    return TRUE;
}


static VOID
AhciEnd(
    IN PHW_DEVICE_EXTENSION Extension,
    IN ULONG Index,
    IN BOOLEAN Failed
    )

/*++

Routine Description:

    Ends the request a port has out.

Arguments:

    Extension - Supplies the device extension.

    Index - Supplies the port, as the driver counts them.

    Failed - Supplies whether the device ended the command with an error.

--*/

{
    PAHCI_PORT_STATE State = &Extension->Port[Index];
    PSCSI_REQUEST_BLOCK Srb = State->Srb;
    PULONG Header = (PULONG)(Extension->Memory + Index * AHCI_PAGE + PORT_MEMORY_LIST);
    ULONG Done;

    if (Srb == NULL) {
        return;
    }

    State->Srb = NULL;
    Extension->Outstanding -= 1;
    if (Failed) {

        //
        // The port stands still after an error until it is started again.
        //

        AhciStopPort(Extension, State->Number);
        AhciStartPort(Extension, Index);
        Srb->ScsiStatus = SCSISTAT_CHECK_CONDITION;
        Srb->SrbStatus = SRB_STATUS_ERROR;
        Srb->DataTransferLength = 0;

    } else {
        Done = Header[1];
        Srb->ScsiStatus = SCSISTAT_GOOD;
        if (Done < Srb->DataTransferLength) {
            Srb->DataTransferLength = Done;
            Srb->SrbStatus = SRB_STATUS_DATA_OVERRUN;
        } else {
            Srb->SrbStatus = SRB_STATUS_SUCCESS;
        }
    }

    ScsiPortNotification(RequestComplete, Extension, Srb);
    ScsiPortNotification(NextLuRequest, Extension, Srb->PathId, Srb->TargetId, Srb->Lun);
}


static BOOLEAN
AhciService(
    IN PHW_DEVICE_EXTENSION Extension
    )

/*++

Routine Description:

    Looks at every port: takes its interrupts, and ends the request it has
    out if the controller is done with the command or the device failed it.

Return Value:

    TRUE if a port had an interrupt.

--*/

{
    BOOLEAN Ours = FALSE;
    ULONG Index;
    ULONG Port;
    ULONG Status;

    for (Index = 0; Index < Extension->Ports; Index += 1) {
        if (!Extension->Port[Index].Present) {
            continue;
        }

        Port = Extension->Port[Index].Number;
        Status = PORT_READ(Extension, Port, PORT_IS);
        if (Status != 0) {
            PORT_WRITE(Extension, Port, PORT_IS, Status);
            Ours = TRUE;
        }

        if (Extension->Port[Index].Srb == NULL) {
            continue;
        }

        if (((Status & IS_TASK_FILE_ERROR) != 0) ||
            ((PORT_READ(Extension, Port, PORT_TFD) & TFD_ERROR) != 0 && (PORT_READ(Extension, Port, PORT_CI) & 1) == 0)) {

            AhciEnd(Extension, Index, TRUE);

        } else if ((PORT_READ(Extension, Port, PORT_CI) & 1) == 0) {
            AhciEnd(Extension, Index, FALSE);
        }
    }

    Status = REG_READ(Extension, AHCI_IS);
    if (Status != 0) {
        REG_WRITE(Extension, AHCI_IS, Status);
    }

    return Ours;
}


static BOOLEAN
AhciInterrupt(
    IN PVOID Context
    )
{
    return AhciService((PHW_DEVICE_EXTENSION)Context);
}


static VOID
AhciTimer(
    IN PVOID Context
    )

/*++

Routine Description:

    The timer of the port driver: looks at the ports as the interrupt
    would, and comes again while commands are out.

--*/

{
    PHW_DEVICE_EXTENSION Extension = Context;

    AhciService(Extension);
    if (Extension->Outstanding != 0) {
        ScsiPortNotification(RequestTimerCall, Extension, AhciTimer, AHCI_POLL_INTERVAL);
    } else {
        Extension->TimerRunning = FALSE;
    }
}


static BOOLEAN
AhciSubmit(
    IN PHW_DEVICE_EXTENSION Extension,
    IN ULONG Index,
    IN PSCSI_REQUEST_BLOCK Srb
    )

/*++

Routine Description:

    Gives a request's command to the ATAPI device of a port as a packet.

Return Value:

    FALSE if the request cannot be given (its status says why).

--*/

{
    PUCHAR Base = Extension->Memory + Index * AHCI_PAGE;
    PULONG Header = (PULONG)(Base + PORT_MEMORY_LIST);
    PUCHAR Table = Base + PORT_MEMORY_TABLE;
    PULONG Region = (PULONG)(Table + TABLE_REGIONS);
    SCSI_PHYSICAL_ADDRESS Physical;
    PUCHAR Buffer;
    ULONG Length;
    ULONG Contiguous;
    ULONG Regions = 0;
    ULONG Port = Extension->Port[Index].Number;
    ULONG TableAddress = Extension->MemoryLow + Index * AHCI_PAGE + PORT_MEMORY_TABLE;
    BOOLEAN Out = (BOOLEAN)((Srb->SrbFlags & SRB_FLAGS_DATA_OUT) != 0);
    BOOLEAN Data = (BOOLEAN)(((Srb->SrbFlags & (SRB_FLAGS_DATA_IN | SRB_FLAGS_DATA_OUT)) != 0) &&
                             (Srb->DataTransferLength != 0));
    ULONG Count;

    if ((Srb->CdbLength == 0) || (Srb->CdbLength > 12) || (Srb->DataTransferLength > AHCI_MAXIMUM_TRANSFER)) {
        Srb->SrbStatus = SRB_STATUS_INVALID_REQUEST;
        return FALSE;
    }

    AhciZero(Table, TABLE_REGIONS);

    //
    // The memory of the data, piece by piece as it lies.
    //

    if (Data) {
        Buffer = Srb->DataBuffer;
        Length = Srb->DataTransferLength;
        while (Length != 0) {
            Physical = ScsiPortGetPhysicalAddress(Extension, Srb, Buffer, &Contiguous);
            if ((Contiguous == 0) || (Regions == AHCI_REGIONS)) {
                Srb->SrbStatus = SRB_STATUS_INVALID_REQUEST;
                return FALSE;
            }

            if (Contiguous > Length) {
                Contiguous = Length;
            }

            Region[Regions * 4 + 0] = Physical.LowPart;
            Region[Regions * 4 + 1] = (ULONG)Physical.HighPart;
            Region[Regions * 4 + 2] = 0;
            Region[Regions * 4 + 3] = Contiguous - 1;
            Regions += 1;
            Buffer += Contiguous;
            Length -= Contiguous;
        }
    }

    //
    // The frame to the device: the PACKET command, its data by DMA; then
    // the packet, the command block of the request.
    //

    Table[0] = 0x27;                    // a register frame from the host
    Table[1] = 0x80;                    // a command
    Table[2] = 0xA0;                    // PACKET
    Table[3] = Data ? 0x01 : 0x00;      // features: the data by DMA
    Table[5] = 0xFE;                    // the byte count limit, for a device that transfers by PIO all the same
    Table[6] = 0xFF;
    for (Count = 0; Count < Srb->CdbLength; Count += 1) {
        Table[TABLE_PACKET + Count] = Srb->Cdb[Count];
    }

    //
    // The header: five words of frame, an ATAPI command, the direction, how
    // many pieces of memory; the count of bytes done, which the controller
    // keeps; where the table is.
    //

    Header[0] = 5 | 0x20 | (Out ? 0x40 : 0) | (Regions << 16);
    Header[1] = 0;
    Header[2] = TableAddress;
    Header[3] = Extension->MemoryHigh;

    Extension->Port[Index].Srb = Srb;
    Extension->Outstanding += 1;
    PORT_WRITE(Extension, Port, PORT_CI, 1);
    if (!Extension->TimerRunning) {
        Extension->TimerRunning = TRUE;
        ScsiPortNotification(RequestTimerCall, Extension, AhciTimer, AHCI_POLL_INTERVAL);
    }

    return TRUE;
}


static BOOLEAN
AhciStartIo(
    IN PVOID Context,
    IN PSCSI_REQUEST_BLOCK Srb
    )

/*++

Routine Description:

    Takes a request of the port driver.

Return Value:

    TRUE.

--*/

{
    PHW_DEVICE_EXTENSION Extension = Context;
    ULONG Index = Srb->TargetId;

    switch (Srb->Function) {
    case SRB_FUNCTION_EXECUTE_SCSI:
        if ((Srb->PathId != 0) || (Srb->Lun != 0) || (Index >= Extension->Ports) ||
            !Extension->Port[Index].Present || !Extension->Port[Index].Atapi) {

            Srb->SrbStatus = SRB_STATUS_SELECTION_TIMEOUT;
            break;
        }

        if (Extension->Port[Index].Srb != NULL) {
            Srb->SrbStatus = SRB_STATUS_BUSY;
            break;
        }

        if (AhciSubmit(Extension, Index, Srb)) {

            //
            // (The other devices of the controller may have theirs.)
            //

            ScsiPortNotification(NextRequest, Extension, NULL);
            return TRUE;
        }

        break;

    case SRB_FUNCTION_FLUSH:
    case SRB_FUNCTION_SHUTDOWN:
        Srb->SrbStatus = SRB_STATUS_SUCCESS;
        break;

    default:
        Srb->SrbStatus = SRB_STATUS_INVALID_REQUEST;
        break;
    }

    ScsiPortNotification(RequestComplete, Extension, Srb);
    ScsiPortNotification(NextLuRequest, Extension, Srb->PathId, Srb->TargetId, Srb->Lun);
    return TRUE;
}


static BOOLEAN
AhciResetBus(
    IN PVOID Context,
    IN ULONG PathId
    )

/*++

Routine Description:

    A request timed out: the controller is started anew and what was out
    is ended as reset, for the class driver to send again.

--*/

{
    PHW_DEVICE_EXTENSION Extension = Context;

    ScsiPortCompleteRequest(Extension, (UCHAR)PathId, SP_UNTAGGED, SP_UNTAGGED, SRB_STATUS_BUS_RESET);
    AhciStart(Extension);
    ScsiPortNotification(NextRequest, Extension, NULL);
    return TRUE;
}


static BOOLEAN
AhciInitialize(
    IN PVOID Context
    )
{
    return AhciStart((PHW_DEVICE_EXTENSION)Context);
}


static SCSI_ADAPTER_CONTROL_STATUS
AhciAdapterControl(
    IN PVOID Context,
    IN SCSI_ADAPTER_CONTROL_TYPE ControlType,
    IN PVOID Parameters
    )

/*++

Routine Description:

    Plug and Play of the adapter: stopped, its ports are stopped and its
    interrupts turned off.

--*/

{
    PHW_DEVICE_EXTENSION Extension = Context;
    PSCSI_SUPPORTED_CONTROL_TYPE_LIST List = Parameters;
    ULONG Index;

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
        REG_WRITE(Extension, AHCI_GHC, REG_READ(Extension, AHCI_GHC) & ~GHC_INTERRUPTS);
        for (Index = 0; Index < Extension->Ports; Index += 1) {
            if (Extension->Port[Index].Present) {
                PORT_WRITE(Extension, Extension->Port[Index].Number, PORT_IE, 0);
                AhciStopPort(Extension, Extension->Port[Index].Number);
            }
        }

        return ScsiAdapterControlSuccess;

    default:
        return ScsiAdapterControlUnsuccessful;
    }
}


static ULONG
AhciFindAdapter(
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
    registers (the highest memory range it has: the AHCI base address is
    the last of a function's six), tells the port driver what the adapter
    is, and gets the memory the controller and the driver share.

Return Value:

    SP_RETURN_FOUND, or SP_RETURN_NOT_FOUND where there is no controller
    the driver can use.

--*/

{
    PHW_DEVICE_EXTENSION Extension = Context;
    PACCESS_RANGE Range = NULL;
    SCSI_PHYSICAL_ADDRESS Physical;
    ULONG Length;
    ULONG Index;

    *Again = FALSE;
    for (Index = 0; Index < ConfigInfo->NumberOfAccessRanges; Index += 1) {
        PACCESS_RANGE This = &(*ConfigInfo->AccessRanges)[Index];

        if ((This->RangeLength != 0) && This->RangeInMemory) {
            Range = This;
        }
    }

    if (Range == NULL) {
        return SP_RETURN_NOT_FOUND;
    }

    Extension->Registers = ScsiPortGetDeviceBase(Extension,
                                                 ConfigInfo->AdapterInterfaceType,
                                                 ConfigInfo->SystemIoBusNumber,
                                                 Range->RangeStart,
                                                 (Range->RangeLength < AHCI_REGISTER_LENGTH) ?
                                                     Range->RangeLength : AHCI_REGISTER_LENGTH,
                                                 FALSE);

    if (Extension->Registers == NULL) {
        return SP_RETURN_ERROR;
    }

    ConfigInfo->MaximumTransferLength = AHCI_MAXIMUM_TRANSFER;
    ConfigInfo->NumberOfPhysicalBreaks = AHCI_REGIONS - 1;
    ConfigInfo->NumberOfBuses = 1;
    ConfigInfo->MaximumNumberOfTargets = AHCI_PORTS;
    ConfigInfo->MaximumNumberOfLogicalUnits = 1;
    ConfigInfo->InitiatorBusId[0] = AHCI_PORTS;
    ConfigInfo->ScatterGather = TRUE;
    ConfigInfo->Master = TRUE;
    ConfigInfo->Dma32BitAddresses = TRUE;
    ConfigInfo->AlignmentMask = 0x1;
    if (ConfigInfo->Dma64BitAddresses == SCSI_DMA64_SYSTEM_SUPPORTED) {
        ConfigInfo->Dma64BitAddresses = SCSI_DMA64_MINIPORT_SUPPORTED;
    }

    Extension->Memory = ScsiPortGetUncachedExtension(Extension, ConfigInfo, MEMORY_SIZE);
    if (Extension->Memory == NULL) {
        return SP_RETURN_ERROR;
    }

    Physical = ScsiPortGetPhysicalAddress(Extension, NULL, Extension->Memory, &Length);
    if ((Length < MEMORY_SIZE) || ((Physical.LowPart & (AHCI_PAGE - 1)) != 0)) {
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

    AhciZero(&HwInitializationData, sizeof(HW_INITIALIZATION_DATA));
    HwInitializationData.HwInitializationDataSize = sizeof(HW_INITIALIZATION_DATA);
    HwInitializationData.AdapterInterfaceType = PCIBus;
    HwInitializationData.HwInitialize = AhciInitialize;
    HwInitializationData.HwStartIo = AhciStartIo;
    HwInitializationData.HwInterrupt = AhciInterrupt;
    HwInitializationData.HwFindAdapter = AhciFindAdapter;
    HwInitializationData.HwResetBus = AhciResetBus;
    HwInitializationData.HwAdapterControl = AhciAdapterControl;
    HwInitializationData.DeviceExtensionSize = sizeof(HW_DEVICE_EXTENSION);
    HwInitializationData.NumberOfAccessRanges = 6;
    HwInitializationData.NeedPhysicalAddresses = TRUE;
    HwInitializationData.MultipleRequestPerLu = FALSE;
    return ScsiPortInitialize(DriverObject, Argument2, &HwInitializationData, NULL);
}
