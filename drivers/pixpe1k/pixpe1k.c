/*++

Module Name:

    pixpe1k.c

Abstract:

    An NDIS miniport for Intel's PCI Express gigabit Ethernet controllers of
    the 82574 kind (PCI 8086:10D3), which is what the "e1000e" network
    adapter of a virtual machine is (VMware Fusion on Apple silicon, QEMU,
    UTM): XP has no driver for one in its source, and Intel's own was never
    built for this processor.

    It is written for the adapter of a virtual machine: the receive and the
    transmit ring of the legacy descriptors, a buffer of its own for each
    descriptor (frames are copied in and out), one interrupt (the pin), no
    offloads, no wake-up, no flow control, and the link as the controller
    reports it. The physical layer is left as the reset leaves it, which on
    hardware means auto-negotiation by the controller's defaults.

Environment:

    Kernel mode, NDIS.

--*/

#include <ndis.h>

#define E1K_NDIS_MAJOR_VERSION      3
#define E1K_NDIS_MINOR_VERSION      0

#define ETH_HEADER_SIZE             14
#define ETH_MAXIMUM_FRAME           1514

//
// The registers.
//

#define E1K_CTRL                    0x0000
#define E1K_STATUS                  0x0008
#define E1K_EERD                    0x0014
#define E1K_FCAL                    0x0028
#define E1K_FCAH                    0x002C
#define E1K_FCT                     0x0030
#define E1K_ICR                     0x00C0
#define E1K_IMS                     0x00D0
#define E1K_IMC                     0x00D8
#define E1K_RCTL                    0x0100
#define E1K_FCTTV                   0x0170
#define E1K_TCTL                    0x0400
#define E1K_TIPG                    0x0410
#define E1K_RDBAL                   0x2800
#define E1K_RDBAH                   0x2804
#define E1K_RDLEN                   0x2808
#define E1K_RDH                     0x2810
#define E1K_RDT                     0x2818
#define E1K_TDBAL                   0x3800
#define E1K_TDBAH                   0x3804
#define E1K_TDLEN                   0x3808
#define E1K_TDH                     0x3810
#define E1K_TDT                     0x3818
#define E1K_MTA                     0x5200
#define E1K_RAL0                    0x5400
#define E1K_RAH0                    0x5404

#define E1K_CTRL_LRST               0x00000008
#define E1K_CTRL_ASDE               0x00000020
#define E1K_CTRL_SLU                0x00000040
#define E1K_CTRL_ILOS               0x00000080
#define E1K_CTRL_FRCSPD             0x00000800
#define E1K_CTRL_FRCDPX             0x00001000
#define E1K_CTRL_RST                0x04000000
#define E1K_CTRL_PHY_RST            0x80000000

#define E1K_STATUS_LU               0x00000002
#define E1K_STATUS_SPEED_MASK       0x000000C0
#define E1K_STATUS_SPEED_100        0x00000040
#define E1K_STATUS_SPEED_1000       0x00000080

#define E1K_INT_TXDW                0x00000001
#define E1K_INT_LSC                 0x00000004
#define E1K_INT_RXDMT0              0x00000010
#define E1K_INT_RXO                 0x00000040
#define E1K_INT_RXT0                0x00000080
#define E1K_INT_ALL                 (E1K_INT_TXDW | E1K_INT_LSC | E1K_INT_RXDMT0 | E1K_INT_RXO | E1K_INT_RXT0)

#define E1K_RCTL_EN                 0x00000002
#define E1K_RCTL_UPE                0x00000008
#define E1K_RCTL_MPE                0x00000010
#define E1K_RCTL_BAM                0x00008000
#define E1K_RCTL_SECRC              0x04000000

#define E1K_TCTL_EN                 0x00000002
#define E1K_TCTL_PSP                0x00000008
#define E1K_TCTL_CT                 0x000000F0
#define E1K_TCTL_COLD               0x00040000

#define E1K_RAH_AV                  0x80000000

//
// The descriptors (the legacy ones), 16 bytes each.
//

typedef struct _E1K_RECEIVE_DESCRIPTOR {
    ULONG AddressLow;
    ULONG AddressHigh;
    USHORT Length;
    USHORT Checksum;
    UCHAR Status;
    UCHAR Errors;
    USHORT Special;
} E1K_RECEIVE_DESCRIPTOR, *PE1K_RECEIVE_DESCRIPTOR;

typedef struct _E1K_TRANSMIT_DESCRIPTOR {
    ULONG AddressLow;
    ULONG AddressHigh;
    USHORT Length;
    UCHAR ChecksumOffset;
    UCHAR Command;
    UCHAR Status;
    UCHAR ChecksumStart;
    USHORT Special;
} E1K_TRANSMIT_DESCRIPTOR, *PE1K_TRANSMIT_DESCRIPTOR;

#define E1K_RX_STATUS_DD            0x01
#define E1K_RX_STATUS_EOP           0x02

#define E1K_TX_COMMAND_EOP          0x01
#define E1K_TX_COMMAND_IFCS         0x02
#define E1K_TX_COMMAND_RS           0x08
#define E1K_TX_STATUS_DD            0x01

//
// The rings: their lengths in bytes are multiples of 128, and each
// descriptor has a buffer of 2048 bytes.
//

#define E1K_RECEIVE_COUNT           64
#define E1K_TRANSMIT_COUNT          32
#define E1K_BUFFER_SIZE             2048
#define E1K_RING_SIZE               ((E1K_RECEIVE_COUNT + E1K_TRANSMIT_COUNT) * 16)
#define E1K_AREA_SIZE               ((E1K_RECEIVE_COUNT + E1K_TRANSMIT_COUNT) * E1K_BUFFER_SIZE)

#define E1K_MULTICAST_LIST          32

typedef struct _E1K_ADAPTER {
    NDIS_HANDLE MiniportAdapterHandle;
    NDIS_MINIPORT_INTERRUPT Interrupt;
    BOOLEAN InterruptRegistered;
    BOOLEAN MapRegisters;
    PUCHAR Registers;
    ULONG RegistersLength;

    //
    // The rings and the buffers, in shared memory.
    //

    PUCHAR Rings;
    NDIS_PHYSICAL_ADDRESS RingsPhysical;
    PUCHAR Area;
    NDIS_PHYSICAL_ADDRESS AreaPhysical;
    PE1K_RECEIVE_DESCRIPTOR Receive;
    PE1K_TRANSMIT_DESCRIPTOR Transmit;
    ULONG ReceiveNext;
    ULONG TransmitNext;
    ULONG TransmitDone;
    ULONG TransmitBusy;
    BOOLEAN TransmitFull;

    //
    // The frame being indicated (MiniportTransferData copies from it).
    //

    PUCHAR Frame;
    ULONG FrameLength;

    ULONG Cause;
    BOOLEAN LinkUp;
    ULONG LinkSpeed;
    ULONG PacketFilter;
    UCHAR PermanentAddress[ETH_LENGTH_OF_ADDRESS];
    UCHAR CurrentAddress[ETH_LENGTH_OF_ADDRESS];
    UCHAR Multicast[E1K_MULTICAST_LIST][ETH_LENGTH_OF_ADDRESS];
    ULONG MulticastCount;

    ULONG TransmitOk;
    ULONG TransmitError;
    ULONG ReceiveOk;
    ULONG ReceiveError;
    ULONG ReceiveNoBuffer;
} E1K_ADAPTER, *PE1K_ADAPTER;

#define E1K_READ(Adapter, Offset)           READ_REGISTER_ULONG((PULONG)((Adapter)->Registers + (Offset)))
#define E1K_WRITE(Adapter, Offset, Value)   WRITE_REGISTER_ULONG((PULONG)((Adapter)->Registers + (Offset)), (Value))

static const NDIS_OID E1kSupportedOids[] = {
    OID_GEN_SUPPORTED_LIST,
    OID_GEN_HARDWARE_STATUS,
    OID_GEN_MEDIA_SUPPORTED,
    OID_GEN_MEDIA_IN_USE,
    OID_GEN_MAXIMUM_LOOKAHEAD,
    OID_GEN_MAXIMUM_FRAME_SIZE,
    OID_GEN_LINK_SPEED,
    OID_GEN_TRANSMIT_BUFFER_SPACE,
    OID_GEN_RECEIVE_BUFFER_SPACE,
    OID_GEN_TRANSMIT_BLOCK_SIZE,
    OID_GEN_RECEIVE_BLOCK_SIZE,
    OID_GEN_VENDOR_ID,
    OID_GEN_VENDOR_DESCRIPTION,
    OID_GEN_CURRENT_PACKET_FILTER,
    OID_GEN_CURRENT_LOOKAHEAD,
    OID_GEN_DRIVER_VERSION,
    OID_GEN_MAXIMUM_TOTAL_SIZE,
    OID_GEN_PROTOCOL_OPTIONS,
    OID_GEN_MAC_OPTIONS,
    OID_GEN_MEDIA_CONNECT_STATUS,
    OID_GEN_XMIT_OK,
    OID_GEN_RCV_OK,
    OID_GEN_XMIT_ERROR,
    OID_GEN_RCV_ERROR,
    OID_GEN_RCV_NO_BUFFER,
    OID_802_3_PERMANENT_ADDRESS,
    OID_802_3_CURRENT_ADDRESS,
    OID_802_3_MULTICAST_LIST,
    OID_802_3_MAXIMUM_LIST_SIZE,
    OID_802_3_RCV_ERROR_ALIGNMENT,
    OID_802_3_XMIT_ONE_COLLISION,
    OID_802_3_XMIT_MORE_COLLISIONS
};

static const CHAR E1kDescription[] = "Intel 82574 Gigabit Ethernet (PiXP)";

static NDIS_PHYSICAL_ADDRESS HighestAcceptableMax = NDIS_PHYSICAL_ADDRESS_CONST(-1, -1);

NTSTATUS
DriverEntry(
    IN PDRIVER_OBJECT DriverObject,
    IN PUNICODE_STRING RegistryPath
    );

static VOID
E1kSetFilter(
    IN PE1K_ADAPTER Adapter
    )

/*++

Routine Description:

    This routine sets the receive control register by the packet filter:
    its own address and broadcasts always; every multicast frame when any
    is wanted (the wrapper filters them by its list); everything when
    promiscuous.

--*/

{
    ULONG Control = E1K_RCTL_EN | E1K_RCTL_BAM | E1K_RCTL_SECRC;

    if (Adapter->PacketFilter & NDIS_PACKET_TYPE_PROMISCUOUS) {
        Control |= E1K_RCTL_UPE | E1K_RCTL_MPE;
    }

    if ((Adapter->PacketFilter & NDIS_PACKET_TYPE_ALL_MULTICAST) ||
        ((Adapter->PacketFilter & NDIS_PACKET_TYPE_MULTICAST) && Adapter->MulticastCount != 0)) {

        Control |= E1K_RCTL_MPE;
    }

    E1K_WRITE(Adapter, E1K_RCTL, Control);
}

static VOID
E1kReadLink(
    IN PE1K_ADAPTER Adapter,
    IN BOOLEAN Indicate
    )
{
    ULONG Status = E1K_READ(Adapter, E1K_STATUS);
    BOOLEAN Up = (BOOLEAN)((Status & E1K_STATUS_LU) != 0);

    Adapter->LinkSpeed = (Status & E1K_STATUS_SPEED_MASK) >= E1K_STATUS_SPEED_1000 ? 10000000 :
                         (Status & E1K_STATUS_SPEED_MASK) == E1K_STATUS_SPEED_100 ? 1000000 : 100000;

    if (Up != Adapter->LinkUp) {
        Adapter->LinkUp = Up;
        if (Indicate) {
            NdisMIndicateStatus(Adapter->MiniportAdapterHandle,
                                Up ? NDIS_STATUS_MEDIA_CONNECT : NDIS_STATUS_MEDIA_DISCONNECT, NULL, 0);

            NdisMIndicateStatusComplete(Adapter->MiniportAdapterHandle);
        }
    }
}

static BOOLEAN
E1kAddressValid(
    IN PUCHAR Address
    )
{
    return (BOOLEAN)(((Address[0] & 1) == 0) &&
                     ((Address[0] | Address[1] | Address[2] | Address[3] | Address[4] | Address[5]) != 0));
}

static VOID
E1kReadAddress(
    IN PE1K_ADAPTER Adapter,
    OUT PUCHAR Address
    )

/*++

Routine Description:

    This routine reads the address of the adapter: the first receive
    address register, which the controller loads from its non-volatile
    memory at a reset; if that is not an address, the three words of that
    memory, read by the register of an 82574.

--*/

{
    ULONG Low = E1K_READ(Adapter, E1K_RAL0);
    ULONG High = E1K_READ(Adapter, E1K_RAH0);
    ULONG Word;
    ULONG Wait;
    ULONG Value;

    Address[0] = (UCHAR)Low;
    Address[1] = (UCHAR)(Low >> 8);
    Address[2] = (UCHAR)(Low >> 16);
    Address[3] = (UCHAR)(Low >> 24);
    Address[4] = (UCHAR)High;
    Address[5] = (UCHAR)(High >> 8);
    if (E1kAddressValid(Address)) {
        return;
    }

    for (Word = 0; Word < 3; Word += 1) {
        E1K_WRITE(Adapter, E1K_EERD, (Word << 2) | 1);
        Value = 0;
        for (Wait = 0; Wait < 1000; Wait += 1) {
            Value = E1K_READ(Adapter, E1K_EERD);
            if (Value & 2) {
                break;
            }

            NdisStallExecution(10);
        }

        Address[Word * 2] = (UCHAR)(Value >> 16);
        Address[Word * 2 + 1] = (UCHAR)(Value >> 24);
    }
}

static VOID
E1kStart(
    IN PE1K_ADAPTER Adapter
    )

/*++

Routine Description:

    This routine resets the controller and brings it up: the address, the
    rings, the receiver and the transmitter, the interrupts.

--*/

{
    ULONG Index;
    ULONG Control;
    ULONG64 Physical;

    E1K_WRITE(Adapter, E1K_IMC, 0xFFFFFFFF);
    E1K_WRITE(Adapter, E1K_RCTL, 0);
    E1K_WRITE(Adapter, E1K_TCTL, E1K_TCTL_PSP);
    E1K_WRITE(Adapter, E1K_CTRL, E1K_READ(Adapter, E1K_CTRL) | E1K_CTRL_RST);
    for (Index = 0; Index < 100; Index += 1) {
        NdisStallExecution(1000);
        if ((E1K_READ(Adapter, E1K_CTRL) & E1K_CTRL_RST) == 0) {
            break;
        }
    }

    E1K_WRITE(Adapter, E1K_IMC, 0xFFFFFFFF);
    E1K_READ(Adapter, E1K_ICR);

    Control = E1K_READ(Adapter, E1K_CTRL);
    Control &= ~(E1K_CTRL_LRST | E1K_CTRL_PHY_RST | E1K_CTRL_ILOS | E1K_CTRL_FRCSPD | E1K_CTRL_FRCDPX);
    Control |= E1K_CTRL_SLU | E1K_CTRL_ASDE;
    E1K_WRITE(Adapter, E1K_CTRL, Control);
    E1K_WRITE(Adapter, E1K_FCAL, 0);
    E1K_WRITE(Adapter, E1K_FCAH, 0);
    E1K_WRITE(Adapter, E1K_FCT, 0);
    E1K_WRITE(Adapter, E1K_FCTTV, 0);

    E1K_WRITE(Adapter, E1K_RAL0, Adapter->CurrentAddress[0] | (Adapter->CurrentAddress[1] << 8) |
                                 (Adapter->CurrentAddress[2] << 16) | ((ULONG)Adapter->CurrentAddress[3] << 24));

    E1K_WRITE(Adapter, E1K_RAH0, Adapter->CurrentAddress[4] | (Adapter->CurrentAddress[5] << 8) | E1K_RAH_AV);
    for (Index = 0; Index < 128; Index += 1) {
        E1K_WRITE(Adapter, E1K_MTA + Index * 4, 0);
    }

    //
    // The receive ring: every descriptor with its buffer, the tail one
    // behind the head (all but one of them the controller's).
    //

    NdisZeroMemory(Adapter->Rings, E1K_RING_SIZE);
    Physical = (ULONG64)NdisGetPhysicalAddressLow(Adapter->AreaPhysical) |
               ((ULONG64)NdisGetPhysicalAddressHigh(Adapter->AreaPhysical) << 32);

    for (Index = 0; Index < E1K_RECEIVE_COUNT; Index += 1) {
        Adapter->Receive[Index].AddressLow = (ULONG)(Physical + Index * E1K_BUFFER_SIZE);
        Adapter->Receive[Index].AddressHigh = (ULONG)((Physical + Index * E1K_BUFFER_SIZE) >> 32);
    }

    for (Index = 0; Index < E1K_TRANSMIT_COUNT; Index += 1) {
        Adapter->Transmit[Index].AddressLow = (ULONG)(Physical + (E1K_RECEIVE_COUNT + Index) * E1K_BUFFER_SIZE);
        Adapter->Transmit[Index].AddressHigh =
            (ULONG)((Physical + (E1K_RECEIVE_COUNT + Index) * E1K_BUFFER_SIZE) >> 32);

        Adapter->Transmit[Index].Status = E1K_TX_STATUS_DD;
    }

    Adapter->ReceiveNext = 0;
    Adapter->TransmitNext = 0;
    Adapter->TransmitDone = 0;
    Adapter->TransmitBusy = 0;
    Adapter->TransmitFull = FALSE;

    Physical = (ULONG64)NdisGetPhysicalAddressLow(Adapter->RingsPhysical) |
               ((ULONG64)NdisGetPhysicalAddressHigh(Adapter->RingsPhysical) << 32);

    E1K_WRITE(Adapter, E1K_RDBAL, (ULONG)Physical);
    E1K_WRITE(Adapter, E1K_RDBAH, (ULONG)(Physical >> 32));
    E1K_WRITE(Adapter, E1K_RDLEN, E1K_RECEIVE_COUNT * 16);
    E1K_WRITE(Adapter, E1K_RDH, 0);
    E1K_WRITE(Adapter, E1K_RDT, E1K_RECEIVE_COUNT - 1);

    Physical += E1K_RECEIVE_COUNT * 16;
    E1K_WRITE(Adapter, E1K_TDBAL, (ULONG)Physical);
    E1K_WRITE(Adapter, E1K_TDBAH, (ULONG)(Physical >> 32));
    E1K_WRITE(Adapter, E1K_TDLEN, E1K_TRANSMIT_COUNT * 16);
    E1K_WRITE(Adapter, E1K_TDH, 0);
    E1K_WRITE(Adapter, E1K_TDT, 0);
    E1K_WRITE(Adapter, E1K_TIPG, 0x00602006);
    E1K_WRITE(Adapter, E1K_TCTL, E1K_TCTL_EN | E1K_TCTL_PSP | E1K_TCTL_CT | E1K_TCTL_COLD);
    E1kSetFilter(Adapter);
    E1K_WRITE(Adapter, E1K_IMS, E1K_INT_ALL);
}

static VOID
E1kStop(
    IN PE1K_ADAPTER Adapter
    )
{
    E1K_WRITE(Adapter, E1K_IMC, 0xFFFFFFFF);
    E1K_WRITE(Adapter, E1K_RCTL, 0);
    E1K_WRITE(Adapter, E1K_TCTL, E1K_TCTL_PSP);
    E1K_READ(Adapter, E1K_ICR);
}

static VOID
E1kReceive(
    IN PE1K_ADAPTER Adapter
    )

/*++

Routine Description:

    This routine indicates the frames the controller has put into the
    receive ring, and gives their descriptors back to it.

--*/

{
    PE1K_RECEIVE_DESCRIPTOR Descriptor;
    BOOLEAN Indicated = FALSE;
    ULONG Count;
    ULONG Length;

    for (Count = 0; Count < E1K_RECEIVE_COUNT; Count += 1) {
        Descriptor = &Adapter->Receive[Adapter->ReceiveNext];
        if ((Descriptor->Status & E1K_RX_STATUS_DD) == 0) {
            break;
        }

        Length = Descriptor->Length;
        if ((Descriptor->Status & E1K_RX_STATUS_EOP) == 0 || Descriptor->Errors != 0 ||
            Length < ETH_HEADER_SIZE || Length > ETH_MAXIMUM_FRAME) {

            Adapter->ReceiveError += 1;

        } else {
            Adapter->Frame = Adapter->Area + Adapter->ReceiveNext * E1K_BUFFER_SIZE;
            Adapter->FrameLength = Length;
            Adapter->ReceiveOk += 1;
            NdisMEthIndicateReceive(Adapter->MiniportAdapterHandle, (NDIS_HANDLE)Adapter, Adapter->Frame,
                                    ETH_HEADER_SIZE, Adapter->Frame + ETH_HEADER_SIZE, Length - ETH_HEADER_SIZE,
                                    Length - ETH_HEADER_SIZE);

            Indicated = TRUE;
        }

        Descriptor->Status = 0;
        Descriptor->Errors = 0;
        E1K_WRITE(Adapter, E1K_RDT, Adapter->ReceiveNext);
        Adapter->ReceiveNext = (Adapter->ReceiveNext + 1) % E1K_RECEIVE_COUNT;
    }

    Adapter->Frame = NULL;
    if (Indicated) {
        NdisMEthIndicateReceiveComplete(Adapter->MiniportAdapterHandle);
    }
}

static VOID
E1kTransmitDone(
    IN PE1K_ADAPTER Adapter
    )
{
    while (Adapter->TransmitBusy != 0 &&
           (Adapter->Transmit[Adapter->TransmitDone].Status & E1K_TX_STATUS_DD) != 0) {

        Adapter->TransmitDone = (Adapter->TransmitDone + 1) % E1K_TRANSMIT_COUNT;
        Adapter->TransmitBusy -= 1;
        Adapter->TransmitOk += 1;
    }

    if (Adapter->TransmitFull && Adapter->TransmitBusy < E1K_TRANSMIT_COUNT - 1) {
        Adapter->TransmitFull = FALSE;
        NdisMSendResourcesAvailable(Adapter->MiniportAdapterHandle);
    }
}

static VOID
E1kIsr(
    OUT PBOOLEAN InterruptRecognized,
    OUT PBOOLEAN QueueMiniportHandleInterrupt,
    IN NDIS_HANDLE MiniportAdapterContext
    )
{
    PE1K_ADAPTER Adapter = MiniportAdapterContext;
    ULONG Cause;

    //
    // Reading the cause clears it, and with it the interrupt.
    //

    Cause = E1K_READ(Adapter, E1K_ICR);
    if (Cause == 0) {
        *InterruptRecognized = FALSE;
        *QueueMiniportHandleInterrupt = FALSE;
        return;
    }

    Adapter->Cause |= Cause;
    *InterruptRecognized = TRUE;
    *QueueMiniportHandleInterrupt = TRUE;
}

static VOID
E1kHandleInterrupt(
    IN NDIS_HANDLE MiniportAdapterContext
    )
{
    PE1K_ADAPTER Adapter = MiniportAdapterContext;
    ULONG Cause = Adapter->Cause;

    Adapter->Cause = 0;
    if (Cause & E1K_INT_RXO) {
        Adapter->ReceiveNoBuffer += 1;
    }

    E1kReceive(Adapter);
    E1kTransmitDone(Adapter);
    if (Cause & E1K_INT_LSC) {
        E1kReadLink(Adapter, TRUE);
    }
}

static VOID
E1kDisableInterrupt(
    IN NDIS_HANDLE MiniportAdapterContext
    )
{
    PE1K_ADAPTER Adapter = MiniportAdapterContext;

    E1K_WRITE(Adapter, E1K_IMC, 0xFFFFFFFF);
}

static VOID
E1kEnableInterrupt(
    IN NDIS_HANDLE MiniportAdapterContext
    )
{
    PE1K_ADAPTER Adapter = MiniportAdapterContext;

    E1K_WRITE(Adapter, E1K_IMS, E1K_INT_ALL);
}

static VOID
E1kFree(
    IN PE1K_ADAPTER Adapter
    )
{
    if (Adapter->InterruptRegistered) {
        NdisMDeregisterInterrupt(&Adapter->Interrupt);
    }

    if (Adapter->Rings != NULL) {
        NdisMFreeSharedMemory(Adapter->MiniportAdapterHandle, E1K_RING_SIZE, FALSE, Adapter->Rings,
                              Adapter->RingsPhysical);
    }

    if (Adapter->Area != NULL) {
        NdisMFreeSharedMemory(Adapter->MiniportAdapterHandle, E1K_AREA_SIZE, FALSE, Adapter->Area,
                              Adapter->AreaPhysical);
    }

    if (Adapter->MapRegisters) {
        NdisMFreeMapRegisters(Adapter->MiniportAdapterHandle);
    }

    if (Adapter->Registers != NULL) {
        NdisMUnmapIoSpace(Adapter->MiniportAdapterHandle, Adapter->Registers, Adapter->RegistersLength);
    }

    NdisFreeMemory(Adapter, sizeof(E1K_ADAPTER), 0);
}

static NDIS_STATUS
E1kInitialize(
    OUT PNDIS_STATUS OpenErrorStatus,
    OUT PUINT SelectedMediumIndex,
    IN PNDIS_MEDIUM MediumArray,
    IN UINT MediumArraySize,
    IN NDIS_HANDLE MiniportAdapterHandle,
    IN NDIS_HANDLE WrapperConfigurationContext
    )
{
    PE1K_ADAPTER Adapter;
    UCHAR ResourceBuffer[sizeof(NDIS_RESOURCE_LIST) + 16 * sizeof(CM_PARTIAL_RESOURCE_DESCRIPTOR)];
    PNDIS_RESOURCE_LIST Resources = (PNDIS_RESOURCE_LIST)ResourceBuffer;
    PCM_PARTIAL_RESOURCE_DESCRIPTOR Partial;
    NDIS_PHYSICAL_ADDRESS Memory;
    ULONG MemoryLength = 0;
    ULONG InterruptVector = 0;
    ULONG InterruptLevel = 0;
    BOOLEAN InterruptFound = FALSE;
    UINT Size = sizeof(ResourceBuffer);
    NDIS_STATUS Status;
    UINT Index;

    for (Index = 0; Index < MediumArraySize; Index += 1) {
        if (MediumArray[Index] == NdisMedium802_3) {
            break;
        }
    }

    if (Index == MediumArraySize) {
        return NDIS_STATUS_UNSUPPORTED_MEDIA;
    }

    *SelectedMediumIndex = Index;
    if (NdisAllocateMemory((PVOID *)&Adapter, sizeof(E1K_ADAPTER), 0, HighestAcceptableMax) != NDIS_STATUS_SUCCESS) {
        return NDIS_STATUS_RESOURCES;
    }

    NdisZeroMemory(Adapter, sizeof(E1K_ADAPTER));
    Adapter->MiniportAdapterHandle = MiniportAdapterHandle;
    NdisMSetAttributes(MiniportAdapterHandle, (NDIS_HANDLE)Adapter, TRUE, NdisInterfacePci);

    //
    // The registers (the first memory range) and the interrupt.
    //

    NdisMQueryAdapterResources(&Status, WrapperConfigurationContext, Resources, &Size);
    if (Status != NDIS_STATUS_SUCCESS) {
        E1kFree(Adapter);
        return NDIS_STATUS_RESOURCES;
    }

    NdisSetPhysicalAddressLow(Memory, 0);
    NdisSetPhysicalAddressHigh(Memory, 0);
    for (Index = 0; Index < Resources->Count; Index += 1) {
        Partial = &Resources->PartialDescriptors[Index];
        if (Partial->Type == CmResourceTypeMemory && MemoryLength == 0) {
            Memory = Partial->u.Memory.Start;
            MemoryLength = Partial->u.Memory.Length;

        } else if (Partial->Type == CmResourceTypeInterrupt && !InterruptFound) {
            InterruptVector = Partial->u.Interrupt.Vector;
            InterruptLevel = Partial->u.Interrupt.Level;
            InterruptFound = TRUE;
        }
    }

    if (MemoryLength < 0x6000 || !InterruptFound) {
        E1kFree(Adapter);
        return NDIS_STATUS_RESOURCES;
    }

    Adapter->RegistersLength = MemoryLength;
    Status = NdisMMapIoSpace((PVOID *)&Adapter->Registers, MiniportAdapterHandle, Memory, MemoryLength);
    if (Status != NDIS_STATUS_SUCCESS) {
        Adapter->Registers = NULL;
        E1kFree(Adapter);
        return Status;
    }

    Status = NdisMAllocateMapRegisters(MiniportAdapterHandle, 0, TRUE, 1, E1K_BUFFER_SIZE);
    if (Status != NDIS_STATUS_SUCCESS) {
        E1kFree(Adapter);
        return Status;
    }

    Adapter->MapRegisters = TRUE;
    NdisMAllocateSharedMemory(MiniportAdapterHandle, E1K_RING_SIZE, FALSE, (PVOID *)&Adapter->Rings,
                              &Adapter->RingsPhysical);

    NdisMAllocateSharedMemory(MiniportAdapterHandle, E1K_AREA_SIZE, FALSE, (PVOID *)&Adapter->Area,
                              &Adapter->AreaPhysical);

    if (Adapter->Rings == NULL || Adapter->Area == NULL) {
        E1kFree(Adapter);
        return NDIS_STATUS_RESOURCES;
    }

    Adapter->Receive = (PE1K_RECEIVE_DESCRIPTOR)Adapter->Rings;
    Adapter->Transmit = (PE1K_TRANSMIT_DESCRIPTOR)(Adapter->Rings + E1K_RECEIVE_COUNT * 16);

    //
    // The address the controller has before the reset, should it have none
    // after it.
    //

    E1K_WRITE(Adapter, E1K_IMC, 0xFFFFFFFF);
    E1kReadAddress(Adapter, Adapter->PermanentAddress);
    if (!E1kAddressValid(Adapter->PermanentAddress)) {
        E1kFree(Adapter);
        return NDIS_STATUS_ADAPTER_NOT_FOUND;
    }

    NdisMoveMemory(Adapter->CurrentAddress, Adapter->PermanentAddress, ETH_LENGTH_OF_ADDRESS);
    Status = NdisMRegisterInterrupt(&Adapter->Interrupt, MiniportAdapterHandle, InterruptVector, InterruptLevel,
                                    TRUE, TRUE, NdisInterruptLevelSensitive);

    if (Status != NDIS_STATUS_SUCCESS) {
        E1kFree(Adapter);
        return Status;
    }

    Adapter->InterruptRegistered = TRUE;
    E1kStart(Adapter);
    E1kReadLink(Adapter, FALSE);
    return NDIS_STATUS_SUCCESS;
}

static VOID
E1kHalt(
    IN NDIS_HANDLE MiniportAdapterContext
    )
{
    PE1K_ADAPTER Adapter = MiniportAdapterContext;

    E1kStop(Adapter);
    E1kFree(Adapter);
}

static NDIS_STATUS
E1kReset(
    OUT PBOOLEAN AddressingReset,
    IN NDIS_HANDLE MiniportAdapterContext
    )
{
    PE1K_ADAPTER Adapter = MiniportAdapterContext;

    *AddressingReset = FALSE;
    E1kStop(Adapter);
    E1kStart(Adapter);
    return NDIS_STATUS_SUCCESS;
}

static BOOLEAN
E1kCheckForHang(
    IN NDIS_HANDLE MiniportAdapterContext
    )
{
    PE1K_ADAPTER Adapter = MiniportAdapterContext;

    //
    // (Every two seconds: the link, should its interrupt have been missed.)
    //

    E1kReadLink(Adapter, TRUE);
    return FALSE;
}

static NDIS_STATUS
E1kSend(
    IN NDIS_HANDLE MiniportAdapterContext,
    IN PNDIS_PACKET Packet,
    IN UINT Flags
    )
{
    PE1K_ADAPTER Adapter = MiniportAdapterContext;
    PE1K_TRANSMIT_DESCRIPTOR Descriptor;
    PNDIS_BUFFER Buffer;
    PUCHAR Target;
    PVOID Data;
    UINT Length;
    UINT Total;
    UINT Copied = 0;

    NdisQueryPacket(Packet, NULL, NULL, &Buffer, &Total);
    if (Total < ETH_HEADER_SIZE || Total > ETH_MAXIMUM_FRAME) {
        Adapter->TransmitError += 1;
        return NDIS_STATUS_INVALID_PACKET;
    }

    E1kTransmitDone(Adapter);
    if (Adapter->TransmitBusy >= E1K_TRANSMIT_COUNT - 1) {
        Adapter->TransmitFull = TRUE;
        return NDIS_STATUS_RESOURCES;
    }

    Target = Adapter->Area + (E1K_RECEIVE_COUNT + Adapter->TransmitNext) * E1K_BUFFER_SIZE;
    while (Buffer != NULL && Copied < Total) {
        NdisQueryBuffer(Buffer, &Data, &Length);
        if (Length > Total - Copied) {
            Length = Total - Copied;
        }

        NdisMoveMemory(Target + Copied, Data, Length);
        Copied += Length;
        NdisGetNextBuffer(Buffer, &Buffer);
    }

    //
    // (A frame shorter than the least is padded by the controller.)
    //

    Descriptor = &Adapter->Transmit[Adapter->TransmitNext];
    Descriptor->Length = (USHORT)Copied;
    Descriptor->ChecksumOffset = 0;
    Descriptor->Status = 0;
    Descriptor->ChecksumStart = 0;
    Descriptor->Special = 0;
    Descriptor->Command = E1K_TX_COMMAND_EOP | E1K_TX_COMMAND_IFCS | E1K_TX_COMMAND_RS;
    Adapter->TransmitNext = (Adapter->TransmitNext + 1) % E1K_TRANSMIT_COUNT;
    Adapter->TransmitBusy += 1;
    E1K_WRITE(Adapter, E1K_TDT, Adapter->TransmitNext);
    return NDIS_STATUS_SUCCESS;
}

static NDIS_STATUS
E1kTransferData(
    OUT PNDIS_PACKET Packet,
    OUT PUINT BytesTransferred,
    IN NDIS_HANDLE MiniportAdapterContext,
    IN NDIS_HANDLE MiniportReceiveContext,
    IN UINT ByteOffset,
    IN UINT BytesToTransfer
    )
{
    PE1K_ADAPTER Adapter = MiniportAdapterContext;
    PNDIS_BUFFER Buffer;
    PUCHAR Source;
    PVOID Data;
    UINT Length;
    UINT Left;
    UINT Moved = 0;

    if (Adapter->Frame == NULL || ETH_HEADER_SIZE + ByteOffset >= Adapter->FrameLength) {
        *BytesTransferred = 0;
        return NDIS_STATUS_SUCCESS;
    }

    Source = Adapter->Frame + ETH_HEADER_SIZE + ByteOffset;
    Left = Adapter->FrameLength - ETH_HEADER_SIZE - ByteOffset;
    if (BytesToTransfer < Left) {
        Left = BytesToTransfer;
    }

    NdisQueryPacket(Packet, NULL, NULL, &Buffer, NULL);
    while (Buffer != NULL && Left != 0) {
        NdisQueryBuffer(Buffer, &Data, &Length);
        if (Length > Left) {
            Length = Left;
        }

        NdisMoveMemory(Data, Source + Moved, Length);
        Moved += Length;
        Left -= Length;
        NdisGetNextBuffer(Buffer, &Buffer);
    }

    *BytesTransferred = Moved;
    return NDIS_STATUS_SUCCESS;
}

static NDIS_STATUS
E1kQueryInformation(
    IN NDIS_HANDLE MiniportAdapterContext,
    IN NDIS_OID Oid,
    IN PVOID InformationBuffer,
    IN ULONG InformationBufferLength,
    OUT PULONG BytesWritten,
    OUT PULONG BytesNeeded
    )
{
    PE1K_ADAPTER Adapter = MiniportAdapterContext;
    PVOID Source;
    ULONG SourceLength = sizeof(ULONG);
    ULONG Value = 0;
    USHORT Version;
    UCHAR VendorId[4];

    Source = &Value;
    switch (Oid) {
    case OID_GEN_SUPPORTED_LIST:
        Source = (PVOID)E1kSupportedOids;
        SourceLength = sizeof(E1kSupportedOids);
        break;

    case OID_GEN_HARDWARE_STATUS:
        Value = NdisHardwareStatusReady;
        break;

    case OID_GEN_MEDIA_SUPPORTED:
    case OID_GEN_MEDIA_IN_USE:
        Value = NdisMedium802_3;
        break;

    case OID_GEN_MEDIA_CONNECT_STATUS:
        Value = Adapter->LinkUp ? NdisMediaStateConnected : NdisMediaStateDisconnected;
        break;

    case OID_GEN_MAXIMUM_LOOKAHEAD:
    case OID_GEN_CURRENT_LOOKAHEAD:
    case OID_GEN_MAXIMUM_FRAME_SIZE:
        Value = ETH_MAXIMUM_FRAME - ETH_HEADER_SIZE;
        break;

    case OID_GEN_MAXIMUM_TOTAL_SIZE:
    case OID_GEN_TRANSMIT_BLOCK_SIZE:
    case OID_GEN_RECEIVE_BLOCK_SIZE:
        Value = ETH_MAXIMUM_FRAME;
        break;

    case OID_GEN_MAC_OPTIONS:
        Value = NDIS_MAC_OPTION_TRANSFERS_NOT_PEND | NDIS_MAC_OPTION_COPY_LOOKAHEAD_DATA |
                NDIS_MAC_OPTION_RECEIVE_SERIALIZED | NDIS_MAC_OPTION_NO_LOOPBACK;
        break;

    case OID_GEN_LINK_SPEED:
        Value = Adapter->LinkSpeed != 0 ? Adapter->LinkSpeed : 10000000;
        break;

    case OID_GEN_TRANSMIT_BUFFER_SPACE:
        Value = E1K_TRANSMIT_COUNT * E1K_BUFFER_SIZE;
        break;

    case OID_GEN_RECEIVE_BUFFER_SPACE:
        Value = E1K_RECEIVE_COUNT * E1K_BUFFER_SIZE;
        break;

    case OID_GEN_VENDOR_ID:
        NdisMoveMemory(VendorId, Adapter->PermanentAddress, 3);
        VendorId[3] = 0;
        Source = VendorId;
        SourceLength = sizeof(VendorId);
        break;

    case OID_GEN_VENDOR_DESCRIPTION:
        Source = (PVOID)E1kDescription;
        SourceLength = sizeof(E1kDescription);
        break;

    case OID_GEN_DRIVER_VERSION:
        Version = (E1K_NDIS_MAJOR_VERSION << 8) | E1K_NDIS_MINOR_VERSION;
        Source = &Version;
        SourceLength = sizeof(USHORT);
        break;

    case OID_GEN_CURRENT_PACKET_FILTER:
        Value = Adapter->PacketFilter;
        break;

    case OID_GEN_XMIT_OK:
        Value = Adapter->TransmitOk;
        break;

    case OID_GEN_RCV_OK:
        Value = Adapter->ReceiveOk;
        break;

    case OID_GEN_XMIT_ERROR:
        Value = Adapter->TransmitError;
        break;

    case OID_GEN_RCV_ERROR:
        Value = Adapter->ReceiveError;
        break;

    case OID_GEN_RCV_NO_BUFFER:
        Value = Adapter->ReceiveNoBuffer;
        break;

    case OID_802_3_PERMANENT_ADDRESS:
        Source = Adapter->PermanentAddress;
        SourceLength = ETH_LENGTH_OF_ADDRESS;
        break;

    case OID_802_3_CURRENT_ADDRESS:
        Source = Adapter->CurrentAddress;
        SourceLength = ETH_LENGTH_OF_ADDRESS;
        break;

    case OID_802_3_MULTICAST_LIST:
        Source = Adapter->Multicast;
        SourceLength = Adapter->MulticastCount * ETH_LENGTH_OF_ADDRESS;
        break;

    case OID_802_3_MAXIMUM_LIST_SIZE:
        Value = E1K_MULTICAST_LIST;
        break;

    case OID_802_3_RCV_ERROR_ALIGNMENT:
    case OID_802_3_XMIT_ONE_COLLISION:
    case OID_802_3_XMIT_MORE_COLLISIONS:
        Value = 0;
        break;

    default:
        *BytesWritten = 0;
        return NDIS_STATUS_INVALID_OID;
    }

    if (SourceLength > InformationBufferLength) {
        *BytesNeeded = SourceLength;
        return NDIS_STATUS_INVALID_LENGTH;
    }

    NdisMoveMemory(InformationBuffer, Source, SourceLength);
    *BytesWritten = SourceLength;
    return NDIS_STATUS_SUCCESS;
}

static NDIS_STATUS
E1kSetInformation(
    IN NDIS_HANDLE MiniportAdapterContext,
    IN NDIS_OID Oid,
    IN PVOID InformationBuffer,
    IN ULONG InformationBufferLength,
    OUT PULONG BytesRead,
    OUT PULONG BytesNeeded
    )
{
    PE1K_ADAPTER Adapter = MiniportAdapterContext;
    ULONG Filter;

    switch (Oid) {
    case OID_802_3_MULTICAST_LIST:
        if (InformationBufferLength % ETH_LENGTH_OF_ADDRESS != 0 ||
            InformationBufferLength > E1K_MULTICAST_LIST * ETH_LENGTH_OF_ADDRESS) {

            *BytesNeeded = ETH_LENGTH_OF_ADDRESS;
            return NDIS_STATUS_INVALID_LENGTH;
        }

        NdisMoveMemory(Adapter->Multicast, InformationBuffer, InformationBufferLength);
        Adapter->MulticastCount = InformationBufferLength / ETH_LENGTH_OF_ADDRESS;
        *BytesRead = InformationBufferLength;
        break;

    case OID_GEN_CURRENT_PACKET_FILTER:
        if (InformationBufferLength != sizeof(ULONG)) {
            *BytesNeeded = sizeof(ULONG);
            return NDIS_STATUS_INVALID_LENGTH;
        }

        NdisMoveMemory(&Filter, InformationBuffer, sizeof(ULONG));
        *BytesRead = sizeof(ULONG);
        if (Filter & (NDIS_PACKET_TYPE_SOURCE_ROUTING | NDIS_PACKET_TYPE_SMT | NDIS_PACKET_TYPE_MAC_FRAME |
                      NDIS_PACKET_TYPE_FUNCTIONAL | NDIS_PACKET_TYPE_ALL_FUNCTIONAL | NDIS_PACKET_TYPE_GROUP)) {

            return NDIS_STATUS_NOT_SUPPORTED;
        }

        Adapter->PacketFilter = Filter;
        break;

    case OID_GEN_CURRENT_LOOKAHEAD:
    case OID_GEN_PROTOCOL_OPTIONS:
        *BytesRead = InformationBufferLength;
        return NDIS_STATUS_SUCCESS;

    default:
        return NDIS_STATUS_INVALID_OID;
    }

    E1kSetFilter(Adapter);
    return NDIS_STATUS_SUCCESS;
}

NTSTATUS
DriverEntry(
    IN PDRIVER_OBJECT DriverObject,
    IN PUNICODE_STRING RegistryPath
    )
{
    NDIS_MINIPORT_CHARACTERISTICS Characteristics;
    NDIS_HANDLE WrapperHandle;
    NDIS_STATUS Status;

    NdisMInitializeWrapper(&WrapperHandle, DriverObject, RegistryPath, NULL);
    NdisZeroMemory(&Characteristics, sizeof(Characteristics));
    Characteristics.MajorNdisVersion = E1K_NDIS_MAJOR_VERSION;
    Characteristics.MinorNdisVersion = E1K_NDIS_MINOR_VERSION;
    Characteristics.CheckForHangHandler = E1kCheckForHang;
    Characteristics.DisableInterruptHandler = E1kDisableInterrupt;
    Characteristics.EnableInterruptHandler = E1kEnableInterrupt;
    Characteristics.HaltHandler = E1kHalt;
    Characteristics.HandleInterruptHandler = E1kHandleInterrupt;
    Characteristics.InitializeHandler = E1kInitialize;
    Characteristics.ISRHandler = E1kIsr;
    Characteristics.QueryInformationHandler = E1kQueryInformation;
    Characteristics.ReconfigureHandler = NULL;
    Characteristics.ResetHandler = E1kReset;
    Characteristics.SendHandler = E1kSend;
    Characteristics.SetInformationHandler = E1kSetInformation;
    Characteristics.TransferDataHandler = E1kTransferData;
    Status = NdisMRegisterMiniport(WrapperHandle, &Characteristics, sizeof(Characteristics));
    if (Status != NDIS_STATUS_SUCCESS) {
        NdisTerminateWrapper(WrapperHandle, NULL);
        return STATUS_UNSUCCESSFUL;
    }

    return STATUS_SUCCESS;
}
