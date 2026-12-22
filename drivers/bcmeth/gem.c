/*++

Module Name:

    gem.c

Abstract:

    The Ethernet controller of the Raspberry Pi 5: the Cadence GEM of the RP1
    (at 0x100000 of its peripherals, behind the second PCI Express link of
    the BCM2712) with a BCM54213PE PHY on its MDIO bus, joined through RGMII
    (the PHY delays both clocks, "rgmii-id" in the board's device tree; the
    controller changes its transmit clock with the speed by itself).

    The frames move on the rings of queue 0, whose descriptors (four words,
    as the buffers are addressed with 64 bits) and buffers are in shared
    memory that is not cached: the RP1 reaches memory through the inbound
    window of the link, at 0x10_0000_0000 of its bus, and sees nothing of the
    processor's caches. A frame received is copied out of its buffer and
    indicated from the copy; a transmit is copied into the next buffer and
    completes at once, and its descriptor is reclaimed when the controller
    has marked it used. The descriptors of the other queues the controller
    has point at one that says "used", so nothing moves there.

    The RP1 signals the controller's interrupt as an MSI-X message, which
    the firmware routed through the MIP of the BCM2712 to an interrupt of the
    GIC, an edge. The RP1 sends one message and no other until the vector is
    acknowledged (MSIX_CFG, IACK), and one more then if the controller's line
    is still high: so the handler runs with the controller's sources off,
    and they are turned on again, then the vector acknowledged, when it is
    done. A timer of the miniport looks at the rings each clock tick as well,
    as the USB host driver polls the RP1's USB hosts: it is all there is
    where the firmware gives no interrupt or it cannot be connected, and with
    the interrupt it costs a few register reads and keeps a lost message
    from stopping the adapter.

    The PHY, which the firmware took out of reset (GPIO 32 of the RP1), is
    reset through its registers and autonegotiates; the thread of the
    miniport looks at its link each second and sets the speed and duplex of
    the MAC. The configuration register and the MDIO bus are shared with that
    thread under the lock of the adapter; the rings belong to the miniport.

    Register names and the order of the start follow the GEM's public
    register description; what is the RP1's own (the pipelining of its AXI
    port, the clock of the MDIO bus for a bus clock of 200 MHz) is as Linux
    (drivers/net/ethernet/cadence, "raspberrypi,rp1-gem") and Circle
    (lib/macb.cpp) set it.

Environment:

    kernel mode only

--*/

#include "bcmeth.h"
#include "..\bcmsound\piarm64.h"

//
// A store of a descriptor word in memory before what follows it.
//

#if defined(_ARM_) || defined(_ARM64_)
#define KeMemoryBarrier() __dsb(_ARM_BARRIER_SY)
#else
#define KeMemoryBarrier() KeFlushWriteBuffer()
#endif

//
// The registers.
//

#define GEM_NCR                     0x0000
#define GEM_NCFGR                   0x0004
#define GEM_NSR                     0x0008
#define GEM_USRIO                   0x000C
#define GEM_DMACFG                  0x0010
#define GEM_TSR                     0x0014
#define GEM_RBQP                    0x0018
#define GEM_TBQP                    0x001C
#define GEM_RSR                     0x0020
#define GEM_ISR                     0x0024
#define GEM_IDR                     0x002C
#define GEM_MAN                     0x0034
#define GEM_AMP                     0x0054
#define GEM_HRB                     0x0080
#define GEM_HRT                     0x0084
#define GEM_SA1B                    0x0088
#define GEM_SA1T                    0x008C
#define GEM_MID                     0x00FC
#define GEM_DCFG1                   0x0280
#define GEM_DCFG6                   0x0294
#define GEM_QUEUE_TBQP              0x0440
#define GEM_QUEUE_RBQP              0x0480
#define GEM_TBQPH                   0x04C8
#define GEM_RBQPH                   0x04D4
#define GEM_QUEUE_IDR               0x0620
#define GEM_IER                     0x0028

//
// The sources of the interrupt: a frame received, no receive buffer, a
// transmit done or failed, an overrun, a bus error.
//

#define INT_RCOMP                   0x00000002
#define INT_RXUBR                   0x00000004
#define INT_RLEX                    0x00000020
#define INT_TFC                     0x00000040
#define INT_TCOMP                   0x00000080
#define INT_ROVR                    0x00000400
#define INT_HRESP                   0x00000800
#define GEM_INTERRUPTS              (INT_RCOMP | INT_RXUBR | INT_RLEX | INT_TFC | INT_TCOMP | INT_ROVR | INT_HRESP)

//
// The RP1's configuration of its MSI-X vectors, 0x8000 after the registers
// of the controller: a register a vector from 8, written through its "set"
// and "clear" places. The controller's vector is 6.
//

#define RP1_MSIX_OFFSET             0x8000
#define RP1_MSIX_SIZE               0x1000
#define RP1_MSIX_CFG(Vector)        (0x008 + 4 * (Vector))
#define RP1_MSIX_SET                0x800
#define RP1_MSIX_CLEAR              0xC00
#define RP1_MSIX_ENABLE             0x00000001
#define RP1_MSIX_IACK               0x00000004
#define RP1_MSIX_IACK_EN            0x00000008
#define RP1_INT_ETH                 6

#define NCR_RE                      0x00000004
#define NCR_TE                      0x00000008
#define NCR_MPE                     0x00000010
#define NCR_CLRSTAT                 0x00000020
#define NCR_TSTART                  0x00000200
#define NCR_THALT                   0x00000400

#define NCFGR_SPD                   0x00000001
#define NCFGR_FD                    0x00000002
#define NCFGR_CAF                   0x00000010
#define NCFGR_MTI                   0x00000040
#define NCFGR_GBE                   0x00000400
#define NCFGR_PAE                   0x00002000
#define NCFGR_DRFCS                 0x00020000
#define NCFGR_CLK_DIV96             (5 << 18)
#define NCFGR_DBW_SHIFT             21
#define NCFGR_LINK_MASK             (NCFGR_SPD | NCFGR_FD | NCFGR_GBE | NCFGR_PAE)

#define NSR_IDLE                    0x00000004
#define TSR_TGO                     0x00000008
#define USRIO_RGMII                 0x00000001

#define DMACFG_FBLDO_MASK           0x0000001F
#define DMACFG_FBLDO_INCR16         0x00000010
#define DMACFG_ENDIA_DESC           0x00000040
#define DMACFG_ENDIA_PKT            0x00000080
#define DMACFG_RXBMS_FULL           0x00000300
#define DMACFG_TXPBMS               0x00000400
#define DMACFG_RXBS_SHIFT           16
#define DMACFG_RXBS_MASK            0x00FF0000
#define DMACFG_ADDR64               0x40000000

#define AMP_AR2R_SHIFT              0
#define AMP_AW2W_SHIFT              8
#define AMP_AW2B_FILL               0x00010000
#define AMP_MASK                    0x0001FFFF
#define RP1_AXI_PIPE                8

#define MID_IDNUM_SHIFT             16
#define MID_IDNUM_MASK              0x0FFF
#define DCFG1_DBWDEF_SHIFT          25
#define DCFG1_DBWDEF_MASK           0x7
#define DCFG6_QUEUES                0x000000FE
#define DCFG6_DAW64                 0x00800000
#define GEM_QUEUES                  8

#define MAN_WRITE                   0x50020000
#define MAN_READ                    0x60020000
#define MAN_PHY_SHIFT               23
#define MAN_REGISTER_SHIFT          18
#define MDIO_TIMEOUT_US             2000

//
// The descriptors.
//

#define DESCRIPTOR_SIZE             16
#define DESCRIPTOR_ADDRESS          0
#define DESCRIPTOR_CONTROL          4
#define DESCRIPTOR_ADDRESS_HIGH     8

#define RX_USED                     0x00000001
#define RX_WRAP                     0x00000002
#define RX_SOF                      0x00004000
#define RX_EOF                      0x00008000
#define RX_LENGTH_MASK              0x00001FFF
#define TX_LENGTH_MASK              0x000007FF
#define TX_LAST                     0x00008000
#define TX_ERRORS                   0x38000000
#define TX_WRAP                     0x40000000
#define TX_USED                     0x80000000

//
// The RP1 sees memory at this address of its bus (the high part).
//

#define RP1_DMA_HIGH                0x10
#define RP1_REGISTERS_HIGH          0x1F

#define GEM_RING_SIZE               ((GENET_RECEIVE_BUFFERS + GENET_TRANSMIT_BUFFERS + 1) * DESCRIPTOR_SIZE)
#define GEM_AREA_SIZE               (GENET_AREA_BUFFERS * GENET_BUFFER_SIZE)
#define GEM_POLL_MS                 1

#define MII_BMCR                    0
#define MII_BMSR                    1
#define MII_PHYSID1                 2
#define MII_PHYSID2                 3
#define MII_ADVERTISE               4
#define MII_LPA                     5
#define MII_CTRL1000                9
#define MII_STAT1000                10
#define BMCR_RESET                  0x8000
#define BMCR_ANENABLE               0x1000
#define BMCR_ANRESTART              0x0200
#define BMSR_LINK                   0x0004
#define ADVERTISE_CSMA              0x0001
#define ADVERTISE_10HALF            0x0020
#define ADVERTISE_10FULL            0x0040
#define ADVERTISE_100HALF           0x0080
#define ADVERTISE_100FULL           0x0100
#define ADVERTISE_PAUSE             0x0400
#define ADVERTISE_1000HALF          0x0100
#define ADVERTISE_1000FULL          0x0200
#define LPA_1000HALF                0x0400
#define LPA_1000FULL                0x0800
#define PHY_RESET_TIMEOUT_MS        500
#define PHY_ID_BCM54210E            0x600D84A0
#define PHY_ID_MODEL_MASK           0xFFFFFFF0
#define BCM_AUXCTL                  0x18
#define BCM_AUXCTL_MISC             0x0007
#define BCM_AUXCTL_READ_MISC        0x7007
#define BCM_AUXCTL_MISC_RGMII_SKEW  0x0100
#define BCM_AUXCTL_MISC_WREN        0x8000
#define BCM_SHADOW                  0x1C
#define BCM_SHADOW_WRITE            0x8000
#define BCM_SHADOW_SHIFT            10
#define BCM_SHADOW_DATA             0x03FF
#define BCM_SHADOW_CLOCK            0x03
#define BCM_SHADOW_CLOCK_GTXCLK     0x0200
#define BCM_SHADOW_LEDS1            0x0D
#define BCM_LEDS1_ACTIVITY_SPEED    0x0013

static ULONG
GemRead(
    IN PBCMETH_ADAPTER Adapter,
    IN ULONG Offset
    )
{
    ULONG Value;

    NdisReadRegisterUlong((PULONG)(Adapter->Registers + Offset), &Value);
    return Value;
}

static VOID
GemWrite(
    IN PBCMETH_ADAPTER Adapter,
    IN ULONG Offset,
    IN ULONG Value
    )
{
    NdisWriteRegisterUlong((PULONG)(Adapter->Registers + Offset), Value);
}

static VOID
GemSleep(
    IN ULONG Milliseconds
    )
{
    LARGE_INTEGER Interval;

    Interval.QuadPart = -10000 * (LONGLONG)Milliseconds;
    KeDelayExecutionThread(KernelMode, FALSE, &Interval);
}

//
// A descriptor word of a ring. The rings are not cached; the barrier puts a
// store in memory before the register write that makes the controller look.
//

#define GemDescriptor(Ring, Index, Word) \
    ((volatile ULONG *)((Ring) + (Index) * DESCRIPTOR_SIZE + (Word)))

static PUCHAR
GemBuffer(
    IN PUCHAR *Areas,
    IN NDIS_PHYSICAL_ADDRESS *AreaPhysical,
    IN ULONG Index,
    OUT PULONG Physical
    )
{
    ULONG Area = Index / GENET_AREA_BUFFERS;
    ULONG Offset = (Index % GENET_AREA_BUFFERS) * GENET_BUFFER_SIZE;

    *Physical = NdisGetPhysicalAddressLow(AreaPhysical[Area]) + Offset;
    return Areas[Area] + Offset;
}

//
// The MDIO bus, through the PHY maintenance register.
//

static BOOLEAN
GemMdio(
    IN PBCMETH_ADAPTER Adapter,
    IN ULONG Frame,
    OUT PULONG Result
    )
{
    ULONG Waited;
    BOOLEAN Done = FALSE;

    NdisAcquireSpinLock(&Adapter->Lock);
    GemWrite(Adapter, GEM_MAN, Frame);
    for (Waited = 0; Waited < MDIO_TIMEOUT_US; Waited += 1) {
        if (GemRead(Adapter, GEM_NSR) & NSR_IDLE) {
            Done = TRUE;
            break;
        }

        NdisStallExecution(1);
    }

    *Result = GemRead(Adapter, GEM_MAN);
    NdisReleaseSpinLock(&Adapter->Lock);
    Adapter->LastRegister = GEM_MAN;
    Adapter->LastValue = *Result;
    return Done;
}

static BOOLEAN
GemPhyRead(
    IN PBCMETH_ADAPTER Adapter,
    IN ULONG Register,
    OUT PUSHORT Value
    )
{
    ULONG Result;

    if (!GemMdio(Adapter, MAN_READ | (Adapter->PhyAddress << MAN_PHY_SHIFT) | (Register << MAN_REGISTER_SHIFT),
                 &Result)) {
        return FALSE;
    }

    *Value = (USHORT)Result;
    return TRUE;
}

static BOOLEAN
GemPhyWrite(
    IN PBCMETH_ADAPTER Adapter,
    IN ULONG Register,
    IN USHORT Value
    )
{
    ULONG Result;

    return GemMdio(Adapter, MAN_WRITE | (Adapter->PhyAddress << MAN_PHY_SHIFT) | (Register << MAN_REGISTER_SHIFT) |
                   Value, &Result);
}

static BOOLEAN
GemFindPhy(
    IN PBCMETH_ADAPTER Adapter
    )
{
    USHORT Id1;
    USHORT Id2;
    ULONG Index;

    //
    // Address 1 on the board, then the others.
    //

    for (Index = 0; Index < 32; Index += 1) {
        Adapter->PhyAddress = Index == 0 ? 1 : Index == 1 ? 0 : Index;
        if (GemPhyRead(Adapter, MII_PHYSID1, &Id1) && GemPhyRead(Adapter, MII_PHYSID2, &Id2) &&
            (Id1 | Id2) != 0 && (Id1 & Id2) != 0xFFFF) {
            Adapter->PhyId = ((ULONG)Id1 << 16) | Id2;
            return TRUE;
        }
    }

    return FALSE;
}

static BOOLEAN
GemStartPhy(
    IN PBCMETH_ADAPTER Adapter
    )
{
    USHORT Value;
    ULONG Waited;

    if (!GemPhyWrite(Adapter, MII_BMCR, BMCR_RESET)) {
        return FALSE;
    }

    for (Waited = 0; Waited < PHY_RESET_TIMEOUT_MS; Waited += 10) {
        if (GemPhyRead(Adapter, MII_BMCR, &Value) && (Value & BMCR_RESET) == 0) {
            break;
        }

        GemSleep(10);
    }

    //
    // The BCM54213PE delays the receive clock and the transmit clock here
    // (on the Pi 4 the GENET delays the transmit clock, genet.c), and shows
    // the link and its activity on its lamps as there.
    //

    if ((Adapter->PhyId & PHY_ID_MODEL_MASK) == PHY_ID_BCM54210E) {
        if (!GemPhyWrite(Adapter, BCM_AUXCTL, BCM_AUXCTL_READ_MISC) ||
            !GemPhyRead(Adapter, BCM_AUXCTL, &Value) ||
            !GemPhyWrite(Adapter, BCM_AUXCTL, (USHORT)(Value | BCM_AUXCTL_MISC_WREN | BCM_AUXCTL_MISC_RGMII_SKEW |
                                                        BCM_AUXCTL_MISC)) ||
            !GemPhyWrite(Adapter, BCM_SHADOW, BCM_SHADOW_CLOCK << BCM_SHADOW_SHIFT) ||
            !GemPhyRead(Adapter, BCM_SHADOW, &Value) ||
            !GemPhyWrite(Adapter, BCM_SHADOW, (USHORT)(BCM_SHADOW_WRITE | (BCM_SHADOW_CLOCK << BCM_SHADOW_SHIFT) |
                                                        (Value & BCM_SHADOW_DATA) | BCM_SHADOW_CLOCK_GTXCLK)) ||
            !GemPhyWrite(Adapter, BCM_SHADOW, BCM_SHADOW_WRITE | (BCM_SHADOW_LEDS1 << BCM_SHADOW_SHIFT) |
                         BCM_LEDS1_ACTIVITY_SPEED)) {
            return FALSE;
        }
    }

    return GemPhyWrite(Adapter, MII_ADVERTISE, ADVERTISE_CSMA | ADVERTISE_10HALF | ADVERTISE_10FULL |
                       ADVERTISE_100HALF | ADVERTISE_100FULL | ADVERTISE_PAUSE) &&
           GemPhyWrite(Adapter, MII_CTRL1000, ADVERTISE_1000HALF | ADVERTISE_1000FULL) &&
           GemPhyWrite(Adapter, MII_BMCR, BMCR_ANENABLE | BMCR_ANRESTART);
}

static ULONG
GemLinkConfiguration(
    IN PBCMETH_ADAPTER Adapter
    )
{
    ULONG Configuration;

    Configuration = Adapter->LinkSpeed == 10000000 ? NCFGR_GBE :
                    Adapter->LinkSpeed == 1000000 ? NCFGR_SPD : 0;
    if (Adapter->FullDuplex) {
        Configuration |= NCFGR_FD;
    }

    if (Adapter->Pause) {
        Configuration |= NCFGR_PAE;
    }

    return Configuration;
}

//
// The index of an address in the hash of the controller: bit n of it is the
// exclusive or of every sixth bit of the address from bit n.
//

static ULONG
GemHash(
    IN PUCHAR Address
    )
{
    ULONG Hash = 0;
    ULONG Bit;

    for (Bit = 0; Bit < 48; Bit += 1) {
        if (Address[Bit / 8] & (1 << (Bit % 8))) {
            Hash ^= 1 << (Bit % 6);
        }
    }

    return Hash;
}

static VOID
GemSetFilterLocked(
    IN PBCMETH_ADAPTER Adapter
    )
{
    ULONG Filter = Adapter->PacketFilter;
    ULONG Configuration = GemRead(Adapter, GEM_NCFGR) & ~(NCFGR_CAF | NCFGR_MTI);
    ULONG Hash[2] = {0, 0};
    ULONG Index;
    ULONG Bit;

    if (Filter & NDIS_PACKET_TYPE_PROMISCUOUS) {
        Configuration |= NCFGR_CAF;
    }

    if (Filter & NDIS_PACKET_TYPE_ALL_MULTICAST) {
        Hash[0] = Hash[1] = 0xFFFFFFFF;
        Configuration |= NCFGR_MTI;
    } else if ((Filter & NDIS_PACKET_TYPE_MULTICAST) && Adapter->MulticastCount != 0) {
        for (Index = 0; Index < Adapter->MulticastCount; Index += 1) {
            Bit = GemHash(Adapter->Multicast[Index]);
            Hash[Bit >> 5] |= 1 << (Bit & 31);
        }

        Configuration |= NCFGR_MTI;
    }

    GemWrite(Adapter, GEM_HRB, Hash[0]);
    GemWrite(Adapter, GEM_HRT, Hash[1]);
    GemWrite(Adapter, GEM_NCFGR, Configuration);
}

static VOID
GemStop(
    IN PBCMETH_ADAPTER Adapter
    )
{
    ULONG Waited;

    NdisAcquireSpinLock(&Adapter->Lock);
    GemWrite(Adapter, GEM_NCR, GemRead(Adapter, GEM_NCR) | NCR_THALT);
    for (Waited = 0; Waited < 5000 && (GemRead(Adapter, GEM_TSR) & TSR_TGO) != 0; Waited += 1) {
        NdisStallExecution(1);
    }

    GemWrite(Adapter, GEM_NCR, NCR_MPE | NCR_CLRSTAT);
    GemWrite(Adapter, GEM_IDR, 0xFFFFFFFF);
    GemWrite(Adapter, GEM_TSR, 0xFFFFFFFF);
    GemWrite(Adapter, GEM_RSR, 0xFFFFFFFF);
    NdisReleaseSpinLock(&Adapter->Lock);
}

static VOID
GemStart(
    IN PBCMETH_ADAPTER Adapter
    )
{
    PUCHAR Address = Adapter->CurrentAddress;
    PUCHAR Receive = Adapter->GemRing;
    PUCHAR Transmit = Receive + GENET_RECEIVE_BUFFERS * DESCRIPTOR_SIZE;
    PUCHAR Unused = Transmit + GENET_TRANSMIT_BUFFERS * DESCRIPTOR_SIZE;
    ULONG RingPhysical = NdisGetPhysicalAddressLow(Adapter->GemRingPhysical);
    ULONG Physical;
    ULONG Queues;
    ULONG Index;
    ULONG Value;

    //
    // The rings: every receive buffer the controller's, every transmit
    // descriptor used, and the descriptor of the queues that are not used.
    //

    for (Index = 0; Index < GENET_RECEIVE_BUFFERS; Index += 1) {
        GemBuffer(Adapter->ReceiveArea, Adapter->ReceiveAreaPhysical, Index, &Physical);
        *GemDescriptor(Receive, Index, DESCRIPTOR_CONTROL) = 0;
        *GemDescriptor(Receive, Index, DESCRIPTOR_ADDRESS_HIGH) = RP1_DMA_HIGH;
        *GemDescriptor(Receive, Index, DESCRIPTOR_ADDRESS) =
            Physical | (Index == GENET_RECEIVE_BUFFERS - 1 ? RX_WRAP : 0);
    }

    for (Index = 0; Index < GENET_TRANSMIT_BUFFERS; Index += 1) {
        *GemDescriptor(Transmit, Index, DESCRIPTOR_ADDRESS) = 0;
        *GemDescriptor(Transmit, Index, DESCRIPTOR_ADDRESS_HIGH) = 0;
        *GemDescriptor(Transmit, Index, DESCRIPTOR_CONTROL) =
            TX_USED | (Index == GENET_TRANSMIT_BUFFERS - 1 ? TX_WRAP : 0);
    }

    *GemDescriptor(Unused, 0, DESCRIPTOR_ADDRESS) = RX_USED | RX_WRAP;
    *GemDescriptor(Unused, 0, DESCRIPTOR_ADDRESS_HIGH) = 0;
    *GemDescriptor(Unused, 0, DESCRIPTOR_CONTROL) = TX_USED | TX_WRAP;
    KeMemoryBarrier();

    Adapter->ReceiveIndex = 0;
    Adapter->TransmitIndex = 0;
    Adapter->TransmitCount = 0;

    NdisAcquireSpinLock(&Adapter->Lock);
    GemWrite(Adapter, GEM_NCR, NCR_MPE | NCR_CLRSTAT);
    GemWrite(Adapter, GEM_IDR, 0xFFFFFFFF);
    GemRead(Adapter, GEM_ISR);
    GemWrite(Adapter, GEM_ISR, 0xFFFFFFFF);
    GemWrite(Adapter, GEM_TSR, 0xFFFFFFFF);
    GemWrite(Adapter, GEM_RSR, 0xFFFFFFFF);

    Value = (GemRead(Adapter, GEM_DCFG1) >> DCFG1_DBWDEF_SHIFT) & DCFG1_DBWDEF_MASK;
    GemWrite(Adapter, GEM_NCFGR, NCFGR_CLK_DIV96 | NCFGR_DRFCS |
             ((Value == 4 ? 2 : Value == 2 ? 1 : 0) << NCFGR_DBW_SHIFT) | GemLinkConfiguration(Adapter));
    GemWrite(Adapter, GEM_SA1B, Address[0] | (Address[1] << 8) | (Address[2] << 16) | (Address[3] << 24));
    GemWrite(Adapter, GEM_SA1T, Address[4] | (Address[5] << 8));

    GemWrite(Adapter, GEM_RBQP, RingPhysical);
    GemWrite(Adapter, GEM_RBQPH, RP1_DMA_HIGH);
    GemWrite(Adapter, GEM_TBQP, RingPhysical + GENET_RECEIVE_BUFFERS * DESCRIPTOR_SIZE);
    GemWrite(Adapter, GEM_TBQPH, RP1_DMA_HIGH);

    Value = GemRead(Adapter, GEM_DMACFG) & ~(DMACFG_RXBS_MASK | DMACFG_FBLDO_MASK | DMACFG_ENDIA_DESC |
                                              DMACFG_ENDIA_PKT);
    GemWrite(Adapter, GEM_DMACFG, Value | ((GENET_BUFFER_SIZE / 64) << DMACFG_RXBS_SHIFT) | DMACFG_FBLDO_INCR16 |
             DMACFG_TXPBMS | DMACFG_RXBMS_FULL | DMACFG_ADDR64);
    GemWrite(Adapter, GEM_AMP, (GemRead(Adapter, GEM_AMP) & ~AMP_MASK) | AMP_AW2B_FILL |
             (RP1_AXI_PIPE << AMP_AW2W_SHIFT) | (RP1_AXI_PIPE << AMP_AR2R_SHIFT));

    Queues = GemRead(Adapter, GEM_DCFG6) & DCFG6_QUEUES;
    for (Index = 1; Index < GEM_QUEUES; Index += 1) {
        if (Queues & (1 << Index)) {
            Physical = RingPhysical + (GENET_RECEIVE_BUFFERS + GENET_TRANSMIT_BUFFERS) * DESCRIPTOR_SIZE;
            GemWrite(Adapter, GEM_QUEUE_TBQP + (Index - 1) * 4, Physical);
            GemWrite(Adapter, GEM_QUEUE_RBQP + (Index - 1) * 4, Physical);
            GemWrite(Adapter, GEM_QUEUE_IDR + (Index - 1) * 4, 0xFFFFFFFF);
        }
    }

    GemWrite(Adapter, GEM_USRIO, USRIO_RGMII);
    GemSetFilterLocked(Adapter);
    GemWrite(Adapter, GEM_NCR, NCR_MPE | NCR_RE | NCR_TE);
    NdisReleaseSpinLock(&Adapter->Lock);
}

static VOID
GemRelease(
    IN PBCMETH_ADAPTER Adapter
    )
{
    ULONG Index;

    for (Index = 0; Index < GENET_RECEIVE_AREAS; Index += 1) {
        if (Adapter->ReceiveArea[Index] != NULL) {
            NdisMFreeSharedMemory(Adapter->MiniportAdapterHandle, GEM_AREA_SIZE, FALSE, Adapter->ReceiveArea[Index],
                                  Adapter->ReceiveAreaPhysical[Index]);
        }
    }

    for (Index = 0; Index < GENET_TRANSMIT_AREAS; Index += 1) {
        if (Adapter->TransmitArea[Index] != NULL) {
            NdisMFreeSharedMemory(Adapter->MiniportAdapterHandle, GEM_AREA_SIZE, FALSE,
                                  Adapter->TransmitArea[Index], Adapter->TransmitAreaPhysical[Index]);
        }
    }

    if (Adapter->GemRing != NULL) {
        NdisMFreeSharedMemory(Adapter->MiniportAdapterHandle, GEM_RING_SIZE, FALSE, Adapter->GemRing,
                              Adapter->GemRingPhysical);
    }

    if (Adapter->GemFrame != NULL) {
        NdisFreeMemory(Adapter->GemFrame, GENET_BUFFER_SIZE, 0);
    }

    Adapter->GemMsix = NULL;
    if (Adapter->Registers != NULL) {
        NdisMUnmapIoSpace(Adapter->MiniportAdapterHandle, Adapter->Registers, Adapter->RegistersLength);
    }

    if (Adapter->MapRegisters) {
        NdisMFreeMapRegisters(Adapter->MiniportAdapterHandle);
    }
}

static BOOLEAN
GemAllocateBuffers(
    IN PBCMETH_ADAPTER Adapter
    )
{
    NDIS_PHYSICAL_ADDRESS Highest = NDIS_PHYSICAL_ADDRESS_CONST(-1, -1);
    ULONG Index;

    //
    // Shared memory is below 4 GB (the HAL gives it from the first gigabyte
    // on a Raspberry Pi), which the low part of an address here holds.
    //

    NdisMAllocateSharedMemory(Adapter->MiniportAdapterHandle, GEM_RING_SIZE, FALSE, (PVOID *)&Adapter->GemRing,
                              &Adapter->GemRingPhysical);
    if (Adapter->GemRing == NULL || NdisGetPhysicalAddressHigh(Adapter->GemRingPhysical) != 0) {
        return FALSE;
    }

    for (Index = 0; Index < GENET_RECEIVE_AREAS; Index += 1) {
        NdisMAllocateSharedMemory(Adapter->MiniportAdapterHandle, GEM_AREA_SIZE, FALSE,
                                  (PVOID *)&Adapter->ReceiveArea[Index], &Adapter->ReceiveAreaPhysical[Index]);
        if (Adapter->ReceiveArea[Index] == NULL ||
            NdisGetPhysicalAddressHigh(Adapter->ReceiveAreaPhysical[Index]) != 0) {
            return FALSE;
        }
    }

    for (Index = 0; Index < GENET_TRANSMIT_AREAS; Index += 1) {
        NdisMAllocateSharedMemory(Adapter->MiniportAdapterHandle, GEM_AREA_SIZE, FALSE,
                                  (PVOID *)&Adapter->TransmitArea[Index], &Adapter->TransmitAreaPhysical[Index]);
        if (Adapter->TransmitArea[Index] == NULL ||
            NdisGetPhysicalAddressHigh(Adapter->TransmitAreaPhysical[Index]) != 0) {
            return FALSE;
        }
    }

    return NdisAllocateMemory((PVOID *)&Adapter->GemFrame, GENET_BUFFER_SIZE, 0, Highest) == NDIS_STATUS_SUCCESS;
}

static VOID
GemReclaimTransmits(
    IN PBCMETH_ADAPTER Adapter
    )
{
    PUCHAR Transmit = Adapter->GemRing + GENET_RECEIVE_BUFFERS * DESCRIPTOR_SIZE;
    ULONG Control;
    ULONG Tail;

    while (Adapter->TransmitCount != 0) {
        Tail = (Adapter->TransmitIndex + GENET_TRANSMIT_BUFFERS - Adapter->TransmitCount) % GENET_TRANSMIT_BUFFERS;
        Control = *GemDescriptor(Transmit, Tail, DESCRIPTOR_CONTROL);
        if ((Control & TX_USED) == 0) {
            break;
        }

        if (Control & TX_ERRORS) {
            Adapter->TransmitError += 1;
        } else {
            Adapter->TransmitOk += 1;
        }

        Adapter->TransmitCount -= 1;
    }
}

static VOID
GemReceive(
    IN PBCMETH_ADAPTER Adapter
    )
{
    PUCHAR Receive = Adapter->GemRing;
    BOOLEAN Indicated = FALSE;
    ULONG Address;
    ULONG Control;
    ULONG Length;
    ULONG Physical;
    ULONG Index;
    ULONG Count;
    PUCHAR Buffer;

    for (Count = 0; Count < GENET_RECEIVE_BUFFERS; Count += 1) {
        Index = Adapter->ReceiveIndex;
        Address = *GemDescriptor(Receive, Index, DESCRIPTOR_ADDRESS);
        if ((Address & RX_USED) == 0) {
            break;
        }

        Control = *GemDescriptor(Receive, Index, DESCRIPTOR_CONTROL);
        Length = Control & RX_LENGTH_MASK;
        if ((Control & (RX_SOF | RX_EOF)) != (RX_SOF | RX_EOF) || Length < ETH_HEADER_SIZE ||
            Length > ETH_MAXIMUM_FRAME) {
            Adapter->ReceiveError += 1;
        } else {

            //
            // Out of the buffer, which is not cached, in one pass; the
            // protocols read the copy.
            //

            Buffer = GemBuffer(Adapter->ReceiveArea, Adapter->ReceiveAreaPhysical, Index, &Physical);
            NdisMoveMemory(Adapter->GemFrame, Buffer, Length);
            Adapter->Frame = Adapter->GemFrame;
            Adapter->FrameLength = Length;
            Adapter->ReceiveOk += 1;
            NdisMEthIndicateReceive(Adapter->MiniportAdapterHandle, (NDIS_HANDLE)Adapter, Adapter->Frame,
                                    ETH_HEADER_SIZE, Adapter->Frame + ETH_HEADER_SIZE,
                                    Adapter->FrameLength - ETH_HEADER_SIZE, Adapter->FrameLength - ETH_HEADER_SIZE);
            Indicated = TRUE;
        }

        *GemDescriptor(Receive, Index, DESCRIPTOR_CONTROL) = 0;
        KeMemoryBarrier();
        *GemDescriptor(Receive, Index, DESCRIPTOR_ADDRESS) = Address & ~RX_USED;
        Adapter->ReceiveIndex = (Index + 1) % GENET_RECEIVE_BUFFERS;
    }

    if (Indicated) {
        NdisMEthIndicateReceiveComplete(Adapter->MiniportAdapterHandle);
    }
}

static VOID
GemService(
    IN PBCMETH_ADAPTER Adapter
    )

/*++

Routine Description:

    This routine indicates the frames received and reclaims the transmits
    sent, telling the wrapper when there is room for a transmit again, and
    starts the transmitter again where it stopped with frames in the ring.
    The interrupt handler and the timer call it, both in the miniport's
    context.

Arguments:

    Adapter - Supplies the adapter.

Return Value:

    None.

--*/

{
    ULONG Status;

    Status = GemRead(Adapter, GEM_RSR);
    if (Status != 0) {
        GemWrite(Adapter, GEM_RSR, Status);
        if (Status & 1) {
            Adapter->ReceiveNoBuffer += 1;
        }
    }

    GemReceive(Adapter);
    GemReclaimTransmits(Adapter);

    Status = GemRead(Adapter, GEM_TSR);
    if (Status != 0) {
        GemWrite(Adapter, GEM_TSR, Status);
    }

    if (Adapter->TransmitCount != 0 && (Status & TSR_TGO) == 0) {
        NdisAcquireSpinLock(&Adapter->Lock);
        GemWrite(Adapter, GEM_NCR, GemRead(Adapter, GEM_NCR) | NCR_TSTART);
        NdisReleaseSpinLock(&Adapter->Lock);
    }

    if (Adapter->ResourcesNeeded && Adapter->TransmitCount < GENET_TRANSMIT_BUFFERS) {
        Adapter->ResourcesNeeded = FALSE;
        NdisMSendResourcesAvailable(Adapter->MiniportAdapterHandle);
    }
}

VOID
GemEnableInterrupt(
    IN PBCMETH_ADAPTER Adapter
    );

static VOID
GemPoll(
    IN PVOID SystemSpecific1,
    IN PVOID FunctionContext,
    IN PVOID SystemSpecific2,
    IN PVOID SystemSpecific3
    )

/*++

Routine Description:

    This routine is the timer of the controller: it looks at the rings each
    clock tick, with the interrupt or without it.

Arguments:

    FunctionContext - Supplies the adapter.

Return Value:

    None.

--*/

{
    PBCMETH_ADAPTER Adapter = FunctionContext;

    if (Adapter->Halting || Adapter->GemStopped) {
        return;
    }

    Adapter->GemPolls += 1;
    GemService(Adapter);

    //
    // No interrupt since the last tick: the sources on and the vector
    // acknowledged once more. That is nothing when the adapter is idle, and
    // starts the interrupt again should a message have been lost (the RP1
    // sends no other until the acknowledge).
    //

    if (Adapter->GemInterrupt && Adapter->GemInterrupts == Adapter->GemPollInterrupts) {
        GemEnableInterrupt(Adapter);
    }

    Adapter->GemPollInterrupts = Adapter->GemInterrupts;
}

VOID
GemDisableInterrupt(
    IN PBCMETH_ADAPTER Adapter
    )
{
    GemWrite(Adapter, GEM_IDR, 0xFFFFFFFF);
}

VOID
GemEnableInterrupt(
    IN PBCMETH_ADAPTER Adapter
    )

/*++

Routine Description:

    This routine turns the sources of the controller on again and
    acknowledges its vector at the RP1, in that order: a source that is up
    by then is one more message.

Arguments:

    Adapter - Supplies the adapter.

Return Value:

    None.

--*/

{
    if (!Adapter->GemInterrupt || Adapter->GemStopped) {
        return;
    }

    GemWrite(Adapter, GEM_IER, GEM_INTERRUPTS);
    NdisWriteRegisterUlong((PULONG)(Adapter->GemMsix + RP1_MSIX_SET + RP1_MSIX_CFG(RP1_INT_ETH)), RP1_MSIX_IACK);
}

VOID
GemIsr(
    OUT PBOOLEAN InterruptRecognized,
    OUT PBOOLEAN QueueMiniportHandleInterrupt,
    IN PBCMETH_ADAPTER Adapter
    )

/*++

Routine Description:

    This routine is the interrupt service routine, which the wrapper calls
    only while the adapter initializes or halts (it turns the sources off
    itself otherwise). The interrupt is the controller's alone.

Arguments:

    InterruptRecognized - Receives TRUE.

    QueueMiniportHandleInterrupt - Receives TRUE: the handler runs.

    Adapter - Supplies the adapter.

Return Value:

    None.

--*/

{
    GemWrite(Adapter, GEM_IDR, 0xFFFFFFFF);
    *InterruptRecognized = TRUE;
    *QueueMiniportHandleInterrupt = TRUE;
}

VOID
GemHandleInterrupt(
    IN PBCMETH_ADAPTER Adapter
    )

/*++

Routine Description:

    This routine is the interrupt handler, which runs with the sources of
    the controller off: it clears what they said, then does what the timer
    does. The wrapper turns the sources on again after it.

Arguments:

    Adapter - Supplies the adapter.

Return Value:

    None.

--*/

{
    ULONG Status;

    if (Adapter->GemStopped) {
        return;
    }

    Status = GemRead(Adapter, GEM_ISR);
    GemWrite(Adapter, GEM_ISR, Status);
    Adapter->GemInterrupts += 1;
    GemService(Adapter);
}

NDIS_STATUS
GemInitialize(
    IN PBCMETH_ADAPTER Adapter,
    IN ULONG InterruptVector,
    IN ULONG InterruptLevel,
    OUT PULONG Step
    )

/*++

Routine Description:

    This routine maps the registers of the GEM the firmware describes,
    allocates its rings and buffers, finds and starts its PHY, starts the
    controller and the timer that looks at its rings.

Arguments:

    Adapter - Supplies the adapter, with the registers, the DMA channel and
        the current address of the controller.

    InterruptVector, InterruptLevel - Supply the interrupt of the controller;
        vector 0 if the firmware routed none.

    Step - Receives the step that failed: 2 the controller or its PHY did not
        answer, 4 the resources, 5 the start of the PHY.

Return Value:

    NDIS_STATUS_SUCCESS, or why the controller could not be started.

--*/

{
    NDIS_PHYSICAL_ADDRESS Physical;
    NDIS_STATUS Status;
    ULONG Identification;

    *Step = 4;
    NdisMSetAttributes(Adapter->MiniportAdapterHandle, (NDIS_HANDLE)Adapter, TRUE, NdisInterfaceInternal);
    Status = NdisMAllocateMapRegisters(Adapter->MiniportAdapterHandle, Adapter->DmaChannel, TRUE, 1,
                                       GENET_BUFFER_SIZE);
    if (Status != NDIS_STATUS_SUCCESS) {
        return Status;
    }

    Adapter->MapRegisters = TRUE;
    NdisSetPhysicalAddressHigh(Physical, Adapter->RegistersPhysicalHigh);
    NdisSetPhysicalAddressLow(Physical, Adapter->RegistersPhysical);
    Status = NdisMMapIoSpace((PVOID *)&Adapter->Registers, Adapter->MiniportAdapterHandle, Physical,
                             Adapter->RegistersLength);
    if (Status != NDIS_STATUS_SUCCESS) {
        Adapter->Registers = NULL;
        GemRelease(Adapter);
        return Status;
    }

    if (!GemAllocateBuffers(Adapter)) {
        GemRelease(Adapter);
        return NDIS_STATUS_RESOURCES;
    }

    //
    // A GEM (not the older MACB) that addresses 64 bits, as the RP1's does:
    // memory is beyond 4 GB of its bus.
    //

    *Step = 2;
    Identification = GemRead(Adapter, GEM_MID);
    Adapter->LastRegister = GEM_MID;
    Adapter->LastValue = Identification;
    if (((Identification >> MID_IDNUM_SHIFT) & MID_IDNUM_MASK) < 2 ||
        (GemRead(Adapter, GEM_DCFG6) & DCFG6_DAW64) == 0) {
        GemRelease(Adapter);
        return NDIS_STATUS_ADAPTER_NOT_FOUND;
    }

    Adapter->GemStopped = TRUE;
    GemStop(Adapter);
    GemWrite(Adapter, GEM_NCFGR, NCFGR_CLK_DIV96);
    GemWrite(Adapter, GEM_USRIO, USRIO_RGMII);
    if (!GemFindPhy(Adapter)) {
        GemRelease(Adapter);
        return NDIS_STATUS_ADAPTER_NOT_FOUND;
    }

    *Step = 5;
    Adapter->Device = Adapter->PhyAddress;
    if (!GemStartPhy(Adapter)) {
        GemRelease(Adapter);
        return NDIS_STATUS_HARD_ERRORS;
    }

    Adapter->LinkUp = FALSE;
    Adapter->LinkSpeed = 10000000;
    Adapter->FullDuplex = TRUE;
    Adapter->Pause = FALSE;
    GemStart(Adapter);
    Adapter->GemStopped = FALSE;

    //
    // The interrupt, where the firmware routed one: the RP1's page of vector
    // configuration, the interrupt of the GIC (an edge, the controller's
    // alone), then the vector on, with the acknowledge that makes it one
    // message an interrupt. Without any of it the timer alone does the work.
    // (The page is 0x8000 after the controller, within the registers the
    // firmware describes when it gives the interrupt: the wrapper maps
    // nothing outside a device's resources.)
    //

    if (InterruptVector != 0 && Adapter->RegistersLength >= RP1_MSIX_OFFSET + RP1_MSIX_SIZE) {
        Adapter->GemMsix = Adapter->Registers + RP1_MSIX_OFFSET;
    }

    if (Adapter->GemMsix != NULL &&
        NdisMRegisterInterrupt(&Adapter->Interrupt, Adapter->MiniportAdapterHandle, InterruptVector, InterruptLevel,
                               FALSE, FALSE, NdisInterruptLatched) == NDIS_STATUS_SUCCESS) {
        Adapter->GemInterrupt = TRUE;
        NdisWriteRegisterUlong((PULONG)(Adapter->GemMsix + RP1_MSIX_SET + RP1_MSIX_CFG(RP1_INT_ETH)),
                               RP1_MSIX_ENABLE | RP1_MSIX_IACK_EN);
        GemEnableInterrupt(Adapter);
    }

    NdisMInitializeTimer(&Adapter->GemTimer, Adapter->MiniportAdapterHandle, GemPoll, Adapter);
    NdisMSetPeriodicTimer(&Adapter->GemTimer, GEM_POLL_MS);
    return NDIS_STATUS_SUCCESS;
}

VOID
GemHalt(
    IN PBCMETH_ADAPTER Adapter
    )

/*++

Routine Description:

    This routine stops the timer and the controller and frees its resources.

Arguments:

    Adapter - Supplies the adapter.

Return Value:

    None.

--*/

{
    BOOLEAN Cancelled;

    Adapter->GemStopped = TRUE;
    NdisMCancelTimer(&Adapter->GemTimer, &Cancelled);
    GemStop(Adapter);
    if (Adapter->GemInterrupt) {
        NdisWriteRegisterUlong((PULONG)(Adapter->GemMsix + RP1_MSIX_CLEAR + RP1_MSIX_CFG(RP1_INT_ETH)),
                               RP1_MSIX_ENABLE);
        NdisMDeregisterInterrupt(&Adapter->Interrupt);
        Adapter->GemInterrupt = FALSE;
    }

    GemRelease(Adapter);
}

NDIS_STATUS
GemReset(
    IN PBCMETH_ADAPTER Adapter
    )

/*++

Routine Description:

    This routine resets the controller: it stops it and starts it again,
    with empty rings (the transmits in the ring completed when they were
    copied) and the link as it was.

Arguments:

    Adapter - Supplies the adapter.

Return Value:

    NDIS_STATUS_SUCCESS.

--*/

{
    Adapter->GemStopped = TRUE;
    GemStop(Adapter);
    GemStart(Adapter);
    Adapter->ResourcesNeeded = FALSE;
    Adapter->GemStopped = FALSE;
    GemEnableInterrupt(Adapter);
    return NDIS_STATUS_SUCCESS;
}

BOOLEAN
GemCheckForHang(
    IN PBCMETH_ADAPTER Adapter
    )

/*++

Routine Description:

    This routine looks at the transmitter: it hangs if, with the link up,
    transmits wait in the ring and none was sent over two checks (four
    seconds).

Arguments:

    Adapter - Supplies the adapter.

Return Value:

    TRUE if the controller must be reset.

--*/

{
    ULONG Transmits = Adapter->TransmitOk + Adapter->TransmitError;

    if (!Adapter->LinkUp || Adapter->TransmitCount == 0 || Transmits != Adapter->LastTransmits) {
        Adapter->LastTransmits = Transmits;
        Adapter->HangChecks = 0;
        return FALSE;
    }

    Adapter->HangChecks += 1;
    return Adapter->HangChecks >= 2;
}

NDIS_STATUS
GemSend(
    IN PBCMETH_ADAPTER Adapter,
    IN PNDIS_PACKET Packet
    )

/*++

Routine Description:

    This routine copies a frame into the buffer of the next transmit
    descriptor (padded to the minimum frame) and hands the descriptor to the
    controller, which appends the CRC.

Arguments:

    Adapter - Supplies the adapter.

    Packet - Supplies the frame.

Return Value:

    NDIS_STATUS_SUCCESS, NDIS_STATUS_RESOURCES when the ring is full, or
    NDIS_STATUS_FAILURE for a frame of a wrong length.

--*/

{
    PUCHAR Transmit = Adapter->GemRing + GENET_RECEIVE_BUFFERS * DESCRIPTOR_SIZE;
    ULONG Index;
    ULONG Physical;
    PNDIS_BUFFER Buffer;
    PUCHAR Slot;
    PVOID Data;
    UINT Length;
    UINT Total;
    UINT Copied = 0;
    UINT Frame;

    GemReclaimTransmits(Adapter);
    if (Adapter->TransmitCount == GENET_TRANSMIT_BUFFERS) {
        Adapter->ResourcesNeeded = TRUE;
        return NDIS_STATUS_RESOURCES;
    }

    NdisQueryPacket(Packet, NULL, NULL, &Buffer, &Total);
    if (Total < ETH_HEADER_SIZE || Total > ETH_MAXIMUM_FRAME) {
        Adapter->TransmitError += 1;
        return NDIS_STATUS_FAILURE;
    }

    Index = Adapter->TransmitIndex;
    Slot = GemBuffer(Adapter->TransmitArea, Adapter->TransmitAreaPhysical, Index, &Physical);
    while (Buffer != NULL) {
        NdisQueryBuffer(Buffer, &Data, &Length);
        NdisMoveMemory(Slot + Copied, Data, Length);
        Copied += Length;
        NdisGetNextBuffer(Buffer, &Buffer);
    }

    Frame = Total < ETH_MINIMUM_FRAME ? ETH_MINIMUM_FRAME : Total;
    NdisZeroMemory(Slot + Copied, Frame - Copied);

    //
    // The address first, then the word that gives the descriptor away.
    //

    *GemDescriptor(Transmit, Index, DESCRIPTOR_ADDRESS) = Physical;
    *GemDescriptor(Transmit, Index, DESCRIPTOR_ADDRESS_HIGH) = RP1_DMA_HIGH;
    KeMemoryBarrier();
    *GemDescriptor(Transmit, Index, DESCRIPTOR_CONTROL) =
        (Frame & TX_LENGTH_MASK) | TX_LAST | (Index == GENET_TRANSMIT_BUFFERS - 1 ? TX_WRAP : 0);
    KeMemoryBarrier();
    Adapter->TransmitIndex = (Index + 1) % GENET_TRANSMIT_BUFFERS;
    Adapter->TransmitCount += 1;

    NdisAcquireSpinLock(&Adapter->Lock);
    GemWrite(Adapter, GEM_NCR, GemRead(Adapter, GEM_NCR) | NCR_TSTART);
    NdisReleaseSpinLock(&Adapter->Lock);
    return NDIS_STATUS_SUCCESS;
}

VOID
GemSetFilter(
    IN PBCMETH_ADAPTER Adapter
    )

/*++

Routine Description:

    This routine sets the receive filter of the controller from the packet
    filter and the multicast list.

Arguments:

    Adapter - Supplies the adapter.

Return Value:

    None.

--*/

{
    NdisAcquireSpinLock(&Adapter->Lock);
    GemSetFilterLocked(Adapter);
    NdisReleaseSpinLock(&Adapter->Lock);
}

VOID
GemCheckLink(
    IN PBCMETH_ADAPTER Adapter
    )

/*++

Routine Description:

    This routine looks at the link of the PHY: up or down, and the speed,
    duplex and pause the autonegotiation chose, which the MAC is set to when
    they change.

Arguments:

    Adapter - Supplies the adapter.

Return Value:

    None.

--*/

{
    USHORT Status;
    USHORT Advertise;
    USHORT Partner;
    USHORT Control1000;
    USHORT Status1000;
    USHORT Common;
    ULONG Speed;
    BOOLEAN FullDuplex;
    BOOLEAN Pause;

    if (!GemPhyRead(Adapter, MII_BMSR, &Status) || !GemPhyRead(Adapter, MII_BMSR, &Status)) {
        return;
    }

    if ((Status & BMSR_LINK) == 0) {
        Adapter->LinkUp = FALSE;
        return;
    }

    if (!GemPhyRead(Adapter, MII_ADVERTISE, &Advertise) || !GemPhyRead(Adapter, MII_LPA, &Partner) ||
        !GemPhyRead(Adapter, MII_CTRL1000, &Control1000) || !GemPhyRead(Adapter, MII_STAT1000, &Status1000)) {
        return;
    }

    Common = Advertise & Partner;
    if ((Control1000 & ADVERTISE_1000FULL) && (Status1000 & LPA_1000FULL)) {
        Speed = 10000000;
        FullDuplex = TRUE;
    } else if ((Control1000 & ADVERTISE_1000HALF) && (Status1000 & LPA_1000HALF)) {
        Speed = 10000000;
        FullDuplex = FALSE;
    } else if (Common & (ADVERTISE_100FULL | ADVERTISE_100HALF)) {
        Speed = 1000000;
        FullDuplex = (Common & ADVERTISE_100FULL) != 0;
    } else {
        Speed = 100000;
        FullDuplex = (Common & ADVERTISE_10FULL) != 0;
    }

    Pause = FullDuplex && (Common & ADVERTISE_PAUSE) != 0;
    if (Adapter->LinkUp && Speed == Adapter->LinkSpeed && FullDuplex == Adapter->FullDuplex &&
        Pause == Adapter->Pause) {
        return;
    }

    NdisAcquireSpinLock(&Adapter->Lock);
    Adapter->LinkSpeed = Speed;
    Adapter->FullDuplex = FullDuplex;
    Adapter->Pause = Pause;
    Adapter->LinkUp = TRUE;
    GemWrite(Adapter, GEM_NCFGR, (GemRead(Adapter, GEM_NCFGR) & ~NCFGR_LINK_MASK) | GemLinkConfiguration(Adapter));
    NdisReleaseSpinLock(&Adapter->Lock);
}
