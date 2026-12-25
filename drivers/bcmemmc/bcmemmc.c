/*++

Module Name:

    bcmemmc.c

Abstract:

    This is the miniport driver for the SD card of the Raspberry Pi, on the
    controller the ARC firmware found it on and describes as the ScsiAdapter
    of the system: the SD host controller (SDHOST, "BCM2835-SDHOST") of the
    BCM2837 in the Raspberry Pi 3 and Zero 2 W, from which the VideoCore
    boots and which leaves the EMMC to the wireless chip; the EMMC (an Arasan
    SD host controller, SDHCI 3.0, "BCM2835-EMMC"), to which the firmware
    connects the slot on a board without the wireless chip (Pi 2) or when no
    card answers on the SDHOST, and the card controller of QEMU's raspi4b; or the
    EMMC2 of the BCM2711 in the Raspberry Pi 4 (SDHCI 3.0 too,
    "BCM2711-EMMC2"), which holds the card slot of every BCM2711 board. The
    controllers are told apart by the offset of their registers into the
    BCM2835 peripherals: 0x202000, 0x300000 and 0x340000. The card is
    presented to the SCSI class drivers as a direct access device at target 0,
    as the ATAPI miniport presents IDE disks.

    The firmware describes the controller with its registers and the VideoCore
    mailbox as its two memory ranges. Blocks move by programmed I/O through
    the controller's data port on its interrupts, or, the blocks of a read on
    the SDHOST, through a channel of the DMA controller (below). The controller's base clock
    is asked of the VideoCore through the mailbox property channel: the clock
    of the EMMC or the EMMC2, or for the SDHOST the core clock, whose maximum
    rate is taken, as the VideoCore may raise the core clock with load.

    SDHCI: a block moves on each buffer ready interrupt, and the transfer
    complete interrupt, after the automatic CMD12 of a multiple block
    transfer, ends the request.

    SDHOST: a command goes to SDCMD with the NEW flag, which clears when the
    response is in SDRSP0-3 (a long response keeps its CRC byte, which the
    SDHCI drops), and its FAIL flag and SDHSTS report errors. Data moves
    through a 16-word FIFO whose level SDEDM shows: a block of a read on each
    data interrupt; the first block of a write on the data interrupt (the FIFO
    has room), the next ones on the block interrupts that end each block, as
    Linux does. There is no automatic CMD12: every transfer is a multiple
    block command (CMD18, CMD25) and ends with a CMD12, whose busy interrupt,
    when the card is done, ends the request.

    SDHOST, a read by DMA: a channel of the BCM2835 DMA controller the
    VideoCore leaves to the ARM (not the one the sound driver takes) moves the
    data from SDDATA to the pages of the buffer, paced by the DREQ of the
    SDHOST (13), as the Linux driver has it (drivers/mmc/host/bcm2835.c). The
    miniport has the interrupt of the SDHOST only, not that of the channel, so
    the end of the chain is signalled through the SDHOST: its last control
    blocks write SDHCFG with the data interrupt enabled and then move one more
    word, after which the data interrupt (words in the FIFO) is requested. The
    interrupt routine then moves the last words of the transfer
    (SDHOST_DMA_TAIL) by programmed I/O, as every block moves without DMA
    (Linux leaves the last words of a multiple block read to programmed I/O
    too: the controller does not raise its DREQ for them), and CMD12 ends the
    transfer as before. Writes, a buffer that is not word aligned and the
    copy of the driver that writes a crash dump move their blocks by
    programmed I/O. DMA is used in QEMU, where it was tried (the firmware
    marks the audio device it describes as emulated); on a board it is used
    with the load option SDDMA only (never with SDPIO), not having run there.

Environment:

    kernel mode only

--*/

#include "miniport.h"
#include "scsi.h"

//
// A command as the card code gives it: the index of the command, its response
// and its data. Each controller translates it to its own registers. A short
// response has 48 bits (R1, R3, R6, R7), then busy on DAT0 for R1b; a long
// one 136 bits (R2). R3 is a response without a CRC. An application command
// has CMD55 first.
//

#define SD_INDEX_MASK       0x0000003F
#define SD_RESP_NONE        0x00000000
#define SD_RESP_SHORT       0x00000100
#define SD_RESP_SHORT_BUSY  0x00000200
#define SD_RESP_LONG        0x00000300
#define SD_RESP_MASK        0x00000300
#define SD_RESP_NO_CRC      0x00000400
#define SD_DATA_READ        0x00001000
#define SD_DATA_WRITE       0x00002000
#define SD_DATA_MULTIPLE    0x00004000
#define SD_APP              0x00008000
#define SD_DATA_DMA         0x00010000

#define CMD(n)              (n)
#define APP                 SD_APP
#define R1                  SD_RESP_SHORT
#define R1B                 SD_RESP_SHORT_BUSY
#define R2                  SD_RESP_LONG
#define R3                  (SD_RESP_SHORT | SD_RESP_NO_CRC)
#define R6                  SD_RESP_SHORT
#define R7                  SD_RESP_SHORT

//
// SDHCI (EMMC, EMMC2) registers and their fields.
//

#define BLKSIZECNT          0x04
#define ARG1                0x08
#define CMDTM               0x0C
#define RESP0               0x10
#define RESP1               0x14
#define RESP2               0x18
#define RESP3               0x1C
#define DATA                0x20
#define STATUS              0x24
#define CONTROL0            0x28
#define CONTROL1            0x2C
#define INTERRUPT           0x30
#define IRPT_MASK           0x34
#define IRPT_EN             0x38
#define HOST_CONTROL2       0x3C            // (bits 31:16 of the word: Host Control 2; 15:0 Auto CMD error)
#define CAPABILITIES        0x40
#define CAPABILITIES2       0x44
#define ADMA_ERROR          0x54
#define ADMA_ADDRESS        0x58
#define ADMA_ADDRESS_HIGH   0x5C

#define STATUS_CMD_INHIBIT  0x00000001
#define STATUS_DAT_INHIBIT  0x00000002

#define C0_HCTL_DWIDTH      0x00000002
#define C0_HCTL_HS_EN       0x00000004
#define C0_DMA_ADMA2_32     0x00000010
#define C0_DMA_MASK         0x00000018

#define CAP_ADMA2           0x00080000
#define CAP_HIGH_SPEED      0x00200000
#define CAP_VOLTAGE_18      0x04000000
#define CAP2_SDR50          0x00000001
#define CAP2_SDR104         0x00000002
#define CAP2_DDR50          0x00000004

#define HC2_UHS_MASK        0x00070000
#define HC2_UHS_SDR25       0x00010000
#define HC2_UHS_SDR50       0x00020000
#define HC2_UHS_SDR104      0x00030000
#define HC2_UHS_DDR50       0x00040000
#define HC2_SIGNAL_18       0x00080000
#define HC2_EXECUTE_TUNING  0x00400000
#define HC2_SAMPLING_CLOCK  0x00800000

#define STATUS_DAT_LEVEL    0x00F00000
#define C0_POWER_330        0x00000F00

#define C1_CLK_INTLEN       0x00000001
#define C1_CLK_STABLE       0x00000002
#define C1_CLK_EN           0x00000004
#define C1_TOUNIT_MAX       0x000E0000
#define C1_SRST_HC          0x01000000
#define C1_SRST_CMD         0x02000000
#define C1_SRST_DATA        0x04000000

#define INT_CMD_DONE        0x00000001
#define INT_DATA_DONE       0x00000002
#define INT_WRITE_RDY       0x00000010
#define INT_READ_RDY        0x00000020
#define INT_ERR             0x00008000
#define INT_ERRORS          0x037F0000      // and the ADMA error (bit 25), reserved on the EMMC
#define INT_ADMA_ERROR      0x02000000

#define TM_DMA_EN           0x00000001
#define TM_BLKCNT_EN        0x00000002
#define TM_AUTO_CMD12       0x00000004
#define TM_DAT_DIR_READ     0x00000010
#define TM_MULTI_BLOCK      0x00000020

#define RSP_NONE            0x00000000
#define RSP_136             0x00010000
#define RSP_48              0x00020000
#define RSP_48_BUSY         0x00030000
#define CMD_CRCCHK          0x00080000
#define CMD_IXCHK           0x00100000
#define CMD_ISDATA          0x00200000

//
// SDHOST registers and their fields.
//

#define SDCMD                       0x00
#define SDARG                       0x04
#define SDTOUT                      0x08
#define SDCDIV                      0x0C
#define SDRSP0                      0x10
#define SDRSP1                      0x14
#define SDRSP2                      0x18
#define SDRSP3                      0x1C
#define SDHSTS                      0x20
#define SDVDD                       0x30
#define SDEDM                       0x34
#define SDHCFG                      0x38
#define SDHBCT                      0x3C
#define SDDATA                      0x40
#define SDHBLC                      0x50

#define SDCMD_NEW                   0x00008000
#define SDCMD_FAIL                  0x00004000
#define SDCMD_BUSYWAIT              0x00000800
#define SDCMD_NO_RESPONSE           0x00000400
#define SDCMD_LONG_RESPONSE         0x00000200
#define SDCMD_WRITE                 0x00000080
#define SDCMD_READ                  0x00000040

#define SDCDIV_MAX                  0x7FF

#define SDHSTS_BUSY_IRPT            0x00000400
#define SDHSTS_BLOCK_IRPT           0x00000200
#define SDHSTS_SDIO_IRPT            0x00000100
#define SDHSTS_REW_TIME_OUT         0x00000080
#define SDHSTS_CMD_TIME_OUT         0x00000040
#define SDHSTS_CRC16_ERROR          0x00000020
#define SDHSTS_CRC7_ERROR           0x00000010
#define SDHSTS_FIFO_ERROR           0x00000008
#define SDHSTS_DATA_FLAG            0x00000001
#define SDHSTS_ERRORS               (SDHSTS_REW_TIME_OUT | SDHSTS_CMD_TIME_OUT | SDHSTS_CRC16_ERROR | \
                                     SDHSTS_CRC7_ERROR | SDHSTS_FIFO_ERROR)
#define SDHSTS_INTERRUPTS           (SDHSTS_BUSY_IRPT | SDHSTS_BLOCK_IRPT | SDHSTS_SDIO_IRPT)
#define SDHSTS_CLEAR                (SDHSTS_INTERRUPTS | SDHSTS_ERRORS)

#define SDHCFG_BUSY_IRPT_EN         0x00000400
#define SDHCFG_BLOCK_IRPT_EN        0x00000100
#define SDHCFG_SDIO_IRPT_EN         0x00000020
#define SDHCFG_DATA_IRPT_EN         0x00000010
#define SDHCFG_SLOW_CARD            0x00000008
#define SDHCFG_WIDE_EXT_BUS         0x00000004
#define SDHCFG_WIDE_INT_BUS         0x00000002

#define SDEDM_FSM_MASK              0x0000000F
#define SDEDM_FSM_READWAIT          0x4
#define SDEDM_FSM_WRITESTART1       0xA
#define SDEDM_FIFO_LEVEL(e)         (((e) >> 4) & 0x1F)
#define SDEDM_WRITE_THRESHOLD_SHIFT 9
#define SDEDM_READ_THRESHOLD_SHIFT  14
#define SDEDM_THRESHOLD_MASK        0x1F
#define SDEDM_FORCE_DATA_MODE       0x00080000

#define SDVDD_POWER_ON              1
#define SDHOST_FIFO_WORDS           16
#define SDHOST_FIFO_THRESHOLD       4
#define SDHOST_PIO_BURST            8
#define SDHOST_RESET_TIMEOUT        0xF00000

//
// The BCM2835 DMA controller: the registers of a channel, its control blocks
// and the DREQ of the SDHOST. The controller sees the peripherals at
// BUS_PERIPHERAL_BASE and memory at BUS_MEMORY_BASE.
//

#define DMA_OFFSET                  0x7000
#define DMA_SIZE                    0x1000
#define DMA_CHANNEL_SIZE            0x100
#define DMA_ENABLE                  0xFF0
#define DMA_CS                      0x00
#define DMA_CONBLK_AD               0x04
#define DMA_DEBUG                   0x20

#define DMA_CS_ACTIVE               0x00000001
#define DMA_CS_END                  0x00000002
#define DMA_CS_INT                  0x00000004
#define DMA_CS_ERROR                0x00000100
#define DMA_CS_WAITING_WRITES       0x00000040
#define DMA_CS_RESET                0x80000000

#define DMA_TI_WAIT_RESP            0x00000008
#define DMA_TI_DEST_INC             0x00000010
#define DMA_TI_SRC_DREQ             0x00000400
#define DMA_TI_PERMAP(Peripheral)   ((Peripheral) << 16)
#define DMA_DREQ_SDHOST             13
#define DMA_DEBUG_ERRORS            0x00000007

#define BUS_PERIPHERAL_BASE         0x7E000000
#define BUS_MEMORY_BASE             0xC0000000
#define DMA_TIMEOUT                 10000

typedef struct _DMA_CONTROL_BLOCK {
    ULONG TransferInformation;
    ULONG SourceAddress;
    ULONG DestinationAddress;
    ULONG TransferLength;
    ULONG Stride;
    ULONG NextControlBlock;
    ULONG Reserved[2];
} DMA_CONTROL_BLOCK, *PDMA_CONTROL_BLOCK;

//
// The last bytes of a read by DMA, which move by programmed I/O: more than
// the FIFO holds (16 words), so that data is still to come when the chain
// enables the data interrupt.
//

#define SDHOST_DMA_TAIL             128

//
// VideoCore mailbox registers and the property channel.
//

#define MBOX_READ           0x00
#define MBOX_STATUS         0x18
#define MBOX_WRITE          0x20
#define MBOX_WR_FULL        0x80000000
#define MBOX_RD_EMPTY       0x40000000
#define MBOX_PROPERTY       8
#define MBOX_SUCCESS        0x80000000
#define TAG_GET_CLOCK_RATE  0x00030002
#define TAG_GET_MAX_CLOCK_RATE 0x00030004
#define TAG_GET_DMA_CHANNELS 0x00060001
#define TAG_GET_BOARD_REVISION 0x00010002
#define TAG_SET_GPIO_STATE  0x00038041

//
// The GPIO expander of a Pi 4B, through the firmware (its lines from 128): VDD_SD_IO_SEL, the card's signal
// voltage (1: 1.8 V, 0: 3.3 V), and SD_PWR_ON, the card's power (Linux: bcm2711-rpi-4-b.dts, expgpio 4, 6).
//

#define EXPGPIO_SD_IO_SEL   (128 + 4)
#define EXPGPIO_SD_PWR_ON   (128 + 6)
#define DMA_CHANNELS_DEFAULT 0x7F35
#define DMA_CHANNEL_SOUND   5
#define CLOCK_EMMC          1
#define CLOCK_CORE          4
#define CLOCK_EMMC2         12
#define SDHOST_OFFSET       0x202000
#define EMMC2_OFFSET        0x340000
#define PROPERTY_LENGTH     8

#define SECTOR_SIZE         512
#define SECTOR_ULONGS       (SECTOR_SIZE / sizeof(ULONG))
#define IDENT_CLOCK         400000
#define TRANSFER_CLOCK      25000000
#define MAXIMUM_TRANSFER    0x10000
#define TRANSFER_PAGES      (MAXIMUM_TRANSFER / 0x1000)
#define TIMEOUT_US          1000000

//
// ARM64, the EMMC2 of a BCM2711 (PiXPSP1, 2026-12-20; the user's card read
// 2-3 MB/s): High Speed (50 MHz, CMD6), the blocks moved by the controller's
// own DMA (ADMA2) and transfers of 256 KB, with ACMD23 before a write of
// several blocks. Not in the copy of the driver that writes a crash dump,
// nor with the load option SDPIO (DMA) or SDNOHS (High Speed).
//

#if defined(_ARM64_)
#define BCMEMMC_FAST        1
#endif

#define HIGH_SPEED_CLOCK    50000000
#define FAST_TRANSFER       0x40000
#define FAST_PAGES          (FAST_TRANSFER / 0x1000)
#define ADMA_DESCRIPTORS    (FAST_PAGES + 2)
#define ADMA_VALID          0x00000001
#define ADMA_END            0x00000002
#define ADMA_TRAN           0x00000020
#define ADMA_MAX_LENGTH     0x8000
#define ADMA_MEMORY_LIMIT   0x40000000
#define CACHE_LINE          64
#define BLOCK_TIMEOUT_US    100000

//
// The control blocks of a read by DMA: one for each run of the buffer that is
// contiguous (a page at worst, and one more for a buffer that does not begin
// on a page), the one that writes SDHCFG and the one of the last word.
//

#define DMA_CONTROL_BLOCKS  (TRANSFER_PAGES + 4)

//
// The uncached extension: the property buffer of the mailbox, the word the
// DMA channel writes to SDHCFG, and the control blocks, each aligned to 32
// bytes.
//

#define UNCACHED_PROPERTY   0
#define UNCACHED_CONFIG     32
#define UNCACHED_BLOCKS     64
#define UNCACHED_ADMA       ((UNCACHED_BLOCKS + DMA_CONTROL_BLOCKS * sizeof(DMA_CONTROL_BLOCK) + 31) & ~31)
#define UNCACHED_SCRATCH    ((UNCACHED_ADMA + ADMA_DESCRIPTORS * 8 + 63) & ~63)
#define UNCACHED_SIZE       (UNCACHED_SCRATCH + SECTOR_SIZE)

typedef struct _HW_DEVICE_EXTENSION {
    PULONG Registers;
    PULONG Mailbox;
    PULONG Property;
    ULONG PropertyAddress;
    BOOLEAN Sdhost;
    BOOLEAN Bcm2712;
    ULONG ClockId;
    ULONG BaseClock;
    ULONG WriteDelay;
    ULONG Config;
    ULONG ResponseType;
    ULONG Rca;
    ULONG Sectors;
    BOOLEAN HighCapacity;
    BOOLEAN CardPresent;
    BOOLEAN Read;
    BOOLEAN Stopping;
    BOOLEAN DataActive;
    PSCSI_REQUEST_BLOCK CurrentSrb;
    PUCHAR DataBuffer;
    ULONG BlocksLeft;
    PULONG Dma;
    PULONG DmaChannel;
    PULONG ControlBlocks;
    PULONG ConfigWord;
    ULONG UncachedAddress;
    ULONG DmaTail;
    ULONG DmaLastBlock;
    BOOLEAN DmaEnabled;
    BOOLEAN DmaActive;
    BOOLEAN Emmc2;
    BOOLEAN HighSpeed;
    BOOLEAN Adma;
    BOOLEAN AdmaActive;
    ULONG AdmaBusBase;
    ULONG UncachedPhysical;
    PULONG AdmaTable;
    PULONG Scratch;
    PUCHAR AdmaBuffer;
    ULONG AdmaBytes;
    ULONG AdmaState;
    ULONG BoardRevision;
    BOOLEAN UhsBoard;
    BOOLEAN UhsOff;
    BOOLEAN Signal18;
    BOOLEAN Recover;
    ULONG UhsMode;
    ULONG UhsState;
    ULONG ClockHz;
    ULONG Bounce[SECTOR_ULONGS];
} HW_DEVICE_EXTENSION, *PHW_DEVICE_EXTENSION;

BOOLEAN
BcmEmmcResetBus(
    IN PVOID HwDeviceExtension,
    IN ULONG PathId
    );

BOOLEAN
BcmEmmcInitialize(
    IN PVOID HwDeviceExtension
    );

//
// Whether the blocks of a read on the SDHOST move by DMA: in QEMU or with the
// load option SDDMA, and never with SDPIO (DriverEntry); not in the copy of
// the driver that writes a crash dump, which is polled and whose buffers the
// crash dump driver describes.
//

static BOOLEAN BcmEmmcDma = FALSE;
static BOOLEAN BcmEmmcNoAdma = FALSE;
static BOOLEAN BcmEmmcNoHighSpeed = FALSE;
static BOOLEAN BcmEmmcNoUhs = FALSE;

#if defined(BCMEMMC_FAST)

//
// The kernel's physical address of a page, and the HAL's flush of a range
// from the data caches (DC CIVAC and a barrier): a buffer the controller
// moves by DMA is written back before the transfer and, for a read, taken
// out of the caches again after it, since the processor may have brought
// lines of it back in meanwhile (the HAL's IoFlushAdapterBuffers does
// nothing).
//

__declspec(dllimport) PHYSICAL_ADDRESS MmGetPhysicalAddress(IN PVOID BaseAddress);
__declspec(dllimport) VOID HalFlushDcacheRange(IN PVOID BaseAddress, IN ULONG Length);

#endif

//
// The trace of the steps (crashdmp.c: load option SDTRACE).
//

extern BOOLEAN BcmEmmcTracing;
VOID BcmEmmcTraceStart(VOID);
VOID BcmEmmcReport(ULONG ClockMHz, ULONG DmaState, ULONG BoardRevision, ULONG BusBase, ULONG Uhs, ULONG BaseMHz);

//
// What a start that failed stops the system with (crashdmp.c, BcmEmmcFail):
// where the card's initialization gave up, and the last command the
// controller did not complete, with its interrupt and status registers.
//

VOID BcmEmmcFail(ULONG Stage, ULONG Command, ULONG Interrupt, ULONG Status);
BOOLEAN BcmEmmcSystemCopy;
static ULONG BcmEmmcStage;

//
// What went wrong with the mailbox, for the stop: 1 the mailbox stayed full,
// 2 no answer came, 4 a message that was not the answer was read (the last
// of them kept), 8 the answer did not say success, 0x10 the clock rate is
// the driver's own (the VideoCore gave none).
//

//
// The number of this state of the diagnosis, the third byte of the stop's
// first number: it says which build of the driver stopped (a card that was
// not written anew shows the old one).
//

#define BCMEMMC_DIAGNOSTIC 12

static ULONG BcmEmmcMailboxFault;
static ULONG BcmEmmcMailboxStray;
static ULONG BcmEmmcFailCommand = 0xFFFFFFFF;
static ULONG BcmEmmcFailInterrupt;
static ULONG BcmEmmcFailStatus;
#define FAIL_STAGE(n) (BcmEmmcStage = (n), FALSE)
VOID BcmEmmcTraceUart(ULONG PeripheralBase, BOOLEAN Bcm2712);
VOID BcmEmmcTrace(PCHAR Format, ...);
#define TRACE(x) do { if (BcmEmmcTracing) { BcmEmmcTrace x; } } while (0)
static ULONG BcmEmmcTraceCount = 0;

static ULONG
HostRead(
    IN PHW_DEVICE_EXTENSION DeviceExtension,
    IN ULONG Register
    )
{
    return ScsiPortReadRegisterUlong(DeviceExtension->Registers + Register / sizeof(ULONG));
}

static VOID
HostWrite(
    IN PHW_DEVICE_EXTENSION DeviceExtension,
    IN ULONG Register,
    IN ULONG Value
    )
{
    ScsiPortWriteRegisterUlong(DeviceExtension->Registers + Register / sizeof(ULONG), Value);
}

//
// The SDHCI loses a register write that follows another within two SD clocks,
// so every write but the data port's is followed by a delay.
//

static VOID
EmmcWrite(
    IN PHW_DEVICE_EXTENSION DeviceExtension,
    IN ULONG Register,
    IN ULONG Value
    )
{
    HostWrite(DeviceExtension, Register, Value);
    ScsiPortStallExecution(DeviceExtension->WriteDelay);
}

static BOOLEAN
HostWait(
    IN PHW_DEVICE_EXTENSION DeviceExtension,
    IN ULONG Register,
    IN ULONG Mask,
    IN ULONG Value
    )
{
    ULONG Time;

    for (Time = 0; Time < TIMEOUT_US; Time += 1) {
        if ((HostRead(DeviceExtension, Register) & Mask) == Value) {
            return TRUE;
        }

        ScsiPortStallExecution(1);
    }

    return FALSE;
}

static BOOLEAN
MailboxWait(
    IN PHW_DEVICE_EXTENSION DeviceExtension,
    IN ULONG Mask
    )
{
    ULONG Time;

    for (Time = 0; Time < TIMEOUT_US; Time += 1) {
        if ((ScsiPortReadRegisterUlong(DeviceExtension->Mailbox + MBOX_STATUS / sizeof(ULONG)) & Mask) == 0) {
            return TRUE;
        }

        ScsiPortStallExecution(1);
    }

    return FALSE;
}

//
// Ask the VideoCore for a property (Tag) with one word of input: the word
// Word of its answer, 0 if it does not answer. The property buffer is
// uncached memory the VideoCore reads and writes; it is filled with register
// writes so it is in memory before the mailbox write that hands it over.
//

static ULONG
HostPropertyEx(
    IN PHW_DEVICE_EXTENSION DeviceExtension,
    IN ULONG Tag,
    IN ULONG Input,
    IN ULONG Input2,
    IN ULONG InputWords,
    IN ULONG Word
    )
{
    PULONG Buffer = DeviceExtension->Property;
    ULONG Request[PROPERTY_LENGTH];
    ULONG Index;
    ULONG Message;

    Request[0] = PROPERTY_LENGTH * sizeof(ULONG);
    Request[1] = 0;
    Request[2] = Tag;
    Request[3] = 2 * sizeof(ULONG);
    Request[4] = InputWords * sizeof(ULONG);
    Request[5] = Input;
    Request[6] = Input2;
    Request[7] = 0;
    //
    // What the mailbox still holds for the processor is not the answer to
    // this request: an answer nobody read (to whoever asked before this
    // driver ran, or to a request of this driver that was given up) would
    // be taken for it, before the VideoCore has looked at the buffer, and
    // every answer after it would be one request late.
    //

    for (Index = 0; Index < 16; Index += 1) {
        if ((ScsiPortReadRegisterUlong(DeviceExtension->Mailbox + MBOX_STATUS / sizeof(ULONG)) &
             MBOX_RD_EMPTY) != 0) {
            break;
        }

        ScsiPortReadRegisterUlong(DeviceExtension->Mailbox + MBOX_READ / sizeof(ULONG));
    }

    for (Index = 0; Index < PROPERTY_LENGTH; Index += 1) {
        ScsiPortWriteRegisterUlong(&Buffer[Index], Request[Index]);
    }

    if (!MailboxWait(DeviceExtension, MBOX_WR_FULL)) {
        BcmEmmcMailboxFault |= 1;
        return 0;
    }

    ScsiPortWriteRegisterUlong(DeviceExtension->Mailbox + MBOX_WRITE / sizeof(ULONG),
                               DeviceExtension->PropertyAddress | MBOX_PROPERTY);

    //
    // The answer to this request: the message that names this buffer.
    //

    Index = 0;
    do {
        if (!MailboxWait(DeviceExtension, MBOX_RD_EMPTY)) {
            BcmEmmcMailboxFault |= 2;
            return 0;
        }

        Message = ScsiPortReadRegisterUlong(DeviceExtension->Mailbox + MBOX_READ / sizeof(ULONG));
        if (Message != (DeviceExtension->PropertyAddress | MBOX_PROPERTY)) {
            BcmEmmcMailboxFault |= 4;
            BcmEmmcMailboxStray = Message;
        }

        Index += 1;
    } while (Message != (DeviceExtension->PropertyAddress | MBOX_PROPERTY) && Index < 16);

    ScsiPortWriteRegisterUlong(&Buffer[7], 0);
    if (ScsiPortReadRegisterUlong(&Buffer[1]) != MBOX_SUCCESS) {
        BcmEmmcMailboxFault |= 8;
        return 0;
    }

    return ScsiPortReadRegisterUlong(&Buffer[5 + Word]);
}

static ULONG
HostProperty(
    IN PHW_DEVICE_EXTENSION DeviceExtension,
    IN ULONG Tag,
    IN ULONG Input,
    IN ULONG Word
    )
{
    return HostPropertyEx(DeviceExtension, Tag, Input, 0, 1, Word);
}

//
// Ask the VideoCore for a rate of the controller's clock: its rate, or its
// maximum rate (Tag).
//

static ULONG
HostGetClock(
    IN PHW_DEVICE_EXTENSION DeviceExtension,
    IN ULONG Tag
    )
{
    return HostProperty(DeviceExtension, Tag, DeviceExtension->ClockId, 1);
}

//
// The SDHCI.
//

//
// Program the SD clock: the 10-bit divided clock is base / (2 * divisor).
//

static BOOLEAN
EmmcSetClock(
    IN PHW_DEVICE_EXTENSION DeviceExtension,
    IN ULONG Hz
    )
{
    ULONG Divisor = (DeviceExtension->BaseClock + 2 * Hz - 1) / (2 * Hz);
    ULONG Control;
    ULONG Rate;

    //
    // (the base clock itself, divisor 0, for a rate at or above it: UHS-I)
    //

    if (Hz >= DeviceExtension->BaseClock) {
        Divisor = 0;
    }

    if (Divisor > 0x3FF) {
        Divisor = 0x3FF;
    }

    Rate = Divisor == 0 ? DeviceExtension->BaseClock : DeviceExtension->BaseClock / (2 * Divisor);

    Control = HostRead(DeviceExtension, CONTROL1) & ~(C1_CLK_EN | 0xFFE0);
    EmmcWrite(DeviceExtension, CONTROL1, Control);
    if (DeviceExtension->Bcm2712) {
        // SDIO_CFG_SD_PIN_SEL, cfg + 0x44, with the card clock gated.
        HostWrite(DeviceExtension, 0x444, (HostRead(DeviceExtension, 0x444) & ~3u) | 2);
    }
    Control |= ((Divisor & 0xFF) << 8) | ((Divisor >> 8) << 6) | C1_CLK_INTLEN | C1_TOUNIT_MAX;
    EmmcWrite(DeviceExtension, CONTROL1, Control);
    if (!HostWait(DeviceExtension, CONTROL1, C1_CLK_STABLE, C1_CLK_STABLE)) {
        return FALSE;
    }

    EmmcWrite(DeviceExtension, CONTROL1, Control | C1_CLK_EN);
    DeviceExtension->WriteDelay = 2 * 1000000 / Rate + 1;
    DeviceExtension->ClockHz = Rate;
    return TRUE;
}

static VOID
EmmcResetLines(
    IN PHW_DEVICE_EXTENSION DeviceExtension,
    IN ULONG Lines
    )
{
    EmmcWrite(DeviceExtension, CONTROL1, HostRead(DeviceExtension, CONTROL1) | Lines);
    HostWait(DeviceExtension, CONTROL1, Lines, 0);
}

//
// Reset the controller, power the card and start the identification clock,
// with the interrupts off.
//

static BOOLEAN
EmmcReset(
    IN PHW_DEVICE_EXTENSION DeviceExtension
    )
{
    EmmcWrite(DeviceExtension, CONTROL0, 0);
    EmmcWrite(DeviceExtension, CONTROL1, C1_SRST_HC);
    if (!HostWait(DeviceExtension, CONTROL1, C1_SRST_HC, 0)) {
        return FALSE;
    }

    EmmcWrite(DeviceExtension, CONTROL0, C0_POWER_330);
    if (DeviceExtension->Bcm2712) {
        ScsiPortStallExecution(2000);
    }
    if (!EmmcSetClock(DeviceExtension, IDENT_CLOCK)) {
        return FALSE;
    }

    EmmcWrite(DeviceExtension, IRPT_EN, 0);
    EmmcWrite(DeviceExtension, IRPT_MASK, 0xFFFFFFFF);
    EmmcWrite(DeviceExtension, INTERRUPT, 0xFFFFFFFF);
    return TRUE;
}

//
// Issue a command and wait for its response. A data command's blocks move
// afterwards; a multiple block transfer ends with the controller's automatic
// CMD12.
//

static BOOLEAN
EmmcCommand(
    IN PHW_DEVICE_EXTENSION DeviceExtension,
    IN ULONG Command,
    IN ULONG Argument,
    IN ULONG Blocks
    )
{
    ULONG Cmdtm = (Command & SD_INDEX_MASK) << 24;
    ULONG Busy = STATUS_CMD_INHIBIT;

    switch (Command & SD_RESP_MASK) {
    case SD_RESP_SHORT:
        Cmdtm |= (Command & SD_RESP_NO_CRC) != 0 ? RSP_48 : (RSP_48 | CMD_CRCCHK | CMD_IXCHK);
        break;

    case SD_RESP_SHORT_BUSY:
        Cmdtm |= RSP_48_BUSY | CMD_CRCCHK | CMD_IXCHK;
        break;

    case SD_RESP_LONG:
        Cmdtm |= RSP_136 | CMD_CRCCHK;
        break;
    }

    if ((Command & (SD_DATA_READ | SD_DATA_WRITE)) != 0) {
        Cmdtm |= CMD_ISDATA;
        if ((Command & SD_DATA_READ) != 0) {
            Cmdtm |= TM_DAT_DIR_READ;
        }

        if ((Command & SD_DATA_MULTIPLE) != 0) {
            Cmdtm |= TM_MULTI_BLOCK | TM_BLKCNT_EN | TM_AUTO_CMD12;
        }

        if ((Command & SD_DATA_DMA) != 0) {
            Cmdtm |= TM_DMA_EN;
        }
    }

    if ((Cmdtm & (CMD_ISDATA | RSP_48_BUSY)) != 0) {
        Busy |= STATUS_DAT_INHIBIT;
    }

    if (!HostWait(DeviceExtension, STATUS, Busy, 0)) {
        return FALSE;
    }

    EmmcWrite(DeviceExtension, INTERRUPT, 0xFFFFFFFF);
    if (Blocks != 0) {
        EmmcWrite(DeviceExtension, BLKSIZECNT, (Blocks << 16) | SECTOR_SIZE);
    }

    EmmcWrite(DeviceExtension, ARG1, Argument);
    EmmcWrite(DeviceExtension, CMDTM, Cmdtm);
    if (!HostWait(DeviceExtension, INTERRUPT, INT_CMD_DONE | INT_ERR, INT_CMD_DONE) ||
        (HostRead(DeviceExtension, INTERRUPT) & INT_ERR) != 0) {
        BcmEmmcFailCommand = Command & SD_INDEX_MASK;
        BcmEmmcFailInterrupt = HostRead(DeviceExtension, INTERRUPT);
        BcmEmmcFailStatus = HostRead(DeviceExtension, STATUS);
        TRACE(("CMD%lu (%08lx) failed: interrupt %08lx status %08lx", Command & SD_INDEX_MASK, Argument,
               HostRead(DeviceExtension, INTERRUPT), HostRead(DeviceExtension, STATUS)));
        EmmcWrite(DeviceExtension, INTERRUPT, 0xFFFFFFFF);
        EmmcResetLines(DeviceExtension, C1_SRST_CMD | C1_SRST_DATA);
        return FALSE;
    }

    EmmcWrite(DeviceExtension, INTERRUPT, INT_CMD_DONE);
    if ((Cmdtm & RSP_48_BUSY) == RSP_48_BUSY && (Cmdtm & CMD_ISDATA) == 0) {
        HostWait(DeviceExtension, INTERRUPT, INT_DATA_DONE, INT_DATA_DONE);
        EmmcWrite(DeviceExtension, INTERRUPT, INT_DATA_DONE);
    }

    return TRUE;
}

static VOID
EmmcSetBusWidth(
    IN PHW_DEVICE_EXTENSION DeviceExtension,
    IN ULONG Bits
    )
{
    ULONG Control = HostRead(DeviceExtension, CONTROL0);

    EmmcWrite(DeviceExtension, CONTROL0,
              Bits == 4 ? Control | C0_HCTL_DWIDTH : Control & ~C0_HCTL_DWIDTH);
}

#if defined(BCMEMMC_FAST)

//
// End a read that stopped half way: the controller stops the card's clock
// while its buffer holds a block nobody read, and the card stays in the
// middle of sending it, refusing every command after (a failed check by DMA
// in QEMU left every later read failing: STOP 0x7B). The blocks waiting are
// read out and thrown away, then the lines are reset.
//

static VOID
EmmcDrain(
    IN PHW_DEVICE_EXTENSION DeviceExtension
    )
{
    ULONG Block;
    ULONG Word;

    for (Block = 0; Block < 4; Block += 1) {
        if ((HostRead(DeviceExtension, INTERRUPT) & INT_READ_RDY) == 0) {
            ScsiPortStallExecution(100);
            if ((HostRead(DeviceExtension, INTERRUPT) & INT_READ_RDY) == 0) {
                break;
            }
        }

        EmmcWrite(DeviceExtension, INTERRUPT, INT_READ_RDY);
        for (Word = 0; Word < SECTOR_ULONGS; Word += 1) {
            HostRead(DeviceExtension, DATA);
        }
    }

    EmmcWrite(DeviceExtension, INTERRUPT, 0xFFFFFFFF);
    EmmcResetLines(DeviceExtension, C1_SRST_CMD | C1_SRST_DATA);
}

//
// A command that reads one short block (Bytes, a multiple of four) by
// programmed I/O, polled: CMD6's status, and the block the DMA check
// compares with. The interrupts are off then (FindAdapter).
//

static BOOLEAN
EmmcReadPolled(
    IN PHW_DEVICE_EXTENSION DeviceExtension,
    IN ULONG Index,
    IN ULONG Argument,
    IN ULONG Bytes,
    OUT PULONG Buffer
    )
{
    ULONG Word;

    if (!HostWait(DeviceExtension, STATUS, STATUS_CMD_INHIBIT | STATUS_DAT_INHIBIT, 0)) {
        return FALSE;
    }

    EmmcWrite(DeviceExtension, INTERRUPT, 0xFFFFFFFF);
    EmmcWrite(DeviceExtension, BLKSIZECNT, (1 << 16) | Bytes);
    EmmcWrite(DeviceExtension, ARG1, Argument);
    EmmcWrite(DeviceExtension, CMDTM, (Index << 24) | RSP_48 | CMD_CRCCHK | CMD_IXCHK | CMD_ISDATA | TM_DAT_DIR_READ);
    if (!HostWait(DeviceExtension, INTERRUPT, INT_CMD_DONE | INT_ERR, INT_CMD_DONE) ||
        !HostWait(DeviceExtension, INTERRUPT, INT_READ_RDY | INT_ERR, INT_READ_RDY)) {
        goto Failed;
    }

    for (Word = 0; Word < Bytes / sizeof(ULONG); Word += 1) {
        Buffer[Word] = HostRead(DeviceExtension, DATA);
    }

    if (!HostWait(DeviceExtension, INTERRUPT, INT_DATA_DONE | INT_ERR, INT_DATA_DONE)) {
        goto Failed;
    }

    EmmcWrite(DeviceExtension, INTERRUPT, 0xFFFFFFFF);
    return TRUE;

Failed:
    TRACE(("polled CMD%lu (%08lx) failed: interrupt %08lx status %08lx", Index, Argument,
           HostRead(DeviceExtension, INTERRUPT), HostRead(DeviceExtension, STATUS)));
    EmmcDrain(DeviceExtension);
    return FALSE;
}

//
// High Speed (SD physical layer 1.10, CMD6): ask whether the card has
// function 1 of group 1, switch to it, and run the bus at 50 MHz with the
// controller's high speed timing. The 512-bit status comes most significant
// byte first: bits 415:400 (bytes 12 and 13) the functions group 1 has,
// bits 379:376 (the low half of byte 16) the function it is now in. On any
// failure the card stays at the default speed, 25 MHz.
//

static VOID
EmmcSetHighSpeed(
    IN PHW_DEVICE_EXTENSION DeviceExtension
    )
{
    ULONG Status[16];
    PUCHAR Bytes = (PUCHAR)Status;

    if (!DeviceExtension->Emmc2 || BcmEmmcNoHighSpeed ||
        (HostRead(DeviceExtension, CAPABILITIES) & CAP_HIGH_SPEED) == 0) {
        return;
    }

    if (!EmmcReadPolled(DeviceExtension, 6, 0x00FFFFF1, sizeof(Status), Status) || (Bytes[13] & 0x02) == 0) {
        TRACE(("high speed: not offered (%02x)", Bytes[13]));
        return;
    }

    if (!EmmcReadPolled(DeviceExtension, 6, 0x80FFFFF1, sizeof(Status), Status) || (Bytes[16] & 0x0F) != 1) {
        TRACE(("high speed: switch failed (%02x)", Bytes[16]));
        return;
    }

    ScsiPortStallExecution(10);
    EmmcWrite(DeviceExtension, CONTROL0, HostRead(DeviceExtension, CONTROL0) | C0_HCTL_HS_EN);
    if (!EmmcSetClock(DeviceExtension, HIGH_SPEED_CLOCK)) {
        EmmcWrite(DeviceExtension, CONTROL0, HostRead(DeviceExtension, CONTROL0) & ~C0_HCTL_HS_EN);
        EmmcSetClock(DeviceExtension, TRANSFER_CLOCK);
        return;
    }

    DeviceExtension->HighSpeed = TRUE;
}

//
// UHS-I (SD physical layer 3.01; the user's Pi 4B, 2026-12-20). The card's signals go from 3.3 V to 1.8 V
// (ACMD41 asks with S18R, the card agrees with S18A, CMD11 and the switch of the board's regulator and of the
// controller), then DDR50 (CMD6), the controller's UHS mode and its clock. A card
// only returns to 3.3 V when its power goes, which the Pi 4B's expander has (SD_PWR_ON): the card is
// powered down and up at every start of the driver, both copies, so that a card left at 1.8 V answers again,
// and before a restart (SRB_FUNCTION_SHUTDOWN), so that the boot ROM finds it at 3.3 V. UhsState (the
// registry's SdUhsState): 0 in use, 1 not this board, 2 the controller has no 1.8 V or no SDR50, 3 the card
// asked for none, 4 the switch to 1.8 V failed (the card powered down and set up at 3.3 V), 5 no DDR50 (SDR25
// at 1.8 V), 6 the load option SDNOUHS, 7 transfers failed at 1.8 V (the card set up again at 3.3 V).
//

static BOOLEAN
HostCommand(
    IN PHW_DEVICE_EXTENSION DeviceExtension,
    IN ULONG Command,
    IN ULONG Argument,
    IN ULONG Blocks
    );

static BOOLEAN
EmmcSetGpio(
    IN PHW_DEVICE_EXTENSION DeviceExtension,
    IN ULONG Gpio,
    IN ULONG State
    )
{
    ULONG Saved = BcmEmmcMailboxFault;
    ULONG Answer;
    BOOLEAN Done;

    BcmEmmcMailboxFault = 0;
    Answer = HostPropertyEx(DeviceExtension, TAG_SET_GPIO_STATE, Gpio, State, 2, 0);
    Done = (BOOLEAN)(BcmEmmcMailboxFault == 0 && Answer == 0);
    BcmEmmcMailboxFault |= Saved;
    return Done;
}

static VOID
EmmcStall(
    IN ULONG Milliseconds
    )
{
    while (Milliseconds-- != 0) {
        ScsiPortStallExecution(1000);
    }
}

//
// The card's power down and up again, its signals at 3.3 V: the card then is as after power on. The
// controller's 1.8 V and UHS mode are cleared too, and its clock stopped meanwhile.
//

static BOOLEAN
EmmcPowerCycle(
    IN PHW_DEVICE_EXTENSION DeviceExtension
    )
{
    ULONG Control1 = HostRead(DeviceExtension, CONTROL1);

    if (!DeviceExtension->UhsBoard) {
        return FALSE;
    }

    EmmcWrite(DeviceExtension, CONTROL1, Control1 & ~C1_CLK_EN);
    if (!EmmcSetGpio(DeviceExtension, EXPGPIO_SD_PWR_ON, 0)) {
        EmmcWrite(DeviceExtension, CONTROL1, Control1);
        return FALSE;
    }

    EmmcSetGpio(DeviceExtension, EXPGPIO_SD_IO_SEL, 0);
    EmmcWrite(DeviceExtension, HOST_CONTROL2,
              HostRead(DeviceExtension, HOST_CONTROL2) & ~(HC2_SIGNAL_18 | HC2_UHS_MASK | HC2_EXECUTE_TUNING | HC2_SAMPLING_CLOCK) & 0xFFFF0000);
    EmmcStall(50);
    EmmcSetGpio(DeviceExtension, EXPGPIO_SD_PWR_ON, 1);
    EmmcStall(50);
    EmmcWrite(DeviceExtension, CONTROL1, Control1);
    DeviceExtension->Signal18 = FALSE;
    DeviceExtension->UhsMode = 0;
    return TRUE;
}

//
// Whether ACMD41 asks the card for 1.8 V.
//

static BOOLEAN
EmmcAskUhs(
    IN PHW_DEVICE_EXTENSION DeviceExtension
    )
{
    if (!DeviceExtension->Emmc2 || DeviceExtension->UhsOff) {
        return FALSE;
    }

    if (!DeviceExtension->UhsBoard) {
        DeviceExtension->UhsState = 1;
        return FALSE;
    }

    if (BcmEmmcNoUhs) {
        DeviceExtension->UhsState = 6;
        return FALSE;
    }

    if ((HostRead(DeviceExtension, CAPABILITIES) & CAP_VOLTAGE_18) == 0 ||
        (HostRead(DeviceExtension, CAPABILITIES2) & (CAP2_SDR50 | CAP2_SDR104 | CAP2_DDR50)) == 0) {
        DeviceExtension->UhsState = 2;
        return FALSE;
    }

    return TRUE;
}

//
// The signal voltage switch, after ACMD41 has said S18A: CMD11, the clock stopped, DAT0-3 low, the
// regulator and the controller at 1.8 V, 5 ms, the clock again, DAT0-3 high.
//

static BOOLEAN
EmmcSwitch18(
    IN PHW_DEVICE_EXTENSION DeviceExtension
    )
{
    ULONG Control1;

    if (!HostCommand(DeviceExtension, CMD(11) | R1, 0, 0)) {
        return FALSE;
    }

    Control1 = HostRead(DeviceExtension, CONTROL1);
    EmmcWrite(DeviceExtension, CONTROL1, Control1 & ~C1_CLK_EN);
    ScsiPortStallExecution(100);
    if ((HostRead(DeviceExtension, STATUS) & STATUS_DAT_LEVEL) != 0) {
        TRACE(("UHS: DAT0-3 not low after CMD11 (status %08lx)", HostRead(DeviceExtension, STATUS)));
        return FALSE;
    }

    if (!EmmcSetGpio(DeviceExtension, EXPGPIO_SD_IO_SEL, 1)) {
        return FALSE;
    }

    EmmcWrite(DeviceExtension, HOST_CONTROL2, (HostRead(DeviceExtension, HOST_CONTROL2) & 0xFFFF0000) | HC2_SIGNAL_18);
    EmmcStall(5);
    if ((HostRead(DeviceExtension, HOST_CONTROL2) & HC2_SIGNAL_18) == 0) {
        return FALSE;
    }

    EmmcWrite(DeviceExtension, CONTROL1, Control1 | C1_CLK_EN);
    EmmcStall(1);
    if ((HostRead(DeviceExtension, STATUS) & STATUS_DAT_LEVEL) != STATUS_DAT_LEVEL) {
        TRACE(("UHS: DAT0-3 not high at 1.8 V (status %08lx)", HostRead(DeviceExtension, STATUS)));
        return FALSE;
    }

    DeviceExtension->Signal18 = TRUE;
    return TRUE;
}

//
// At 1.8 V: DDR50 (50 MHz, data on both edges of the clock), as the Pi 4's own setup has it (Linux,
// bcm2711-rpi-4-b: sd-uhs-ddr50; its cards come up "ultra high speed DDR50"), which needs no tuning;
// SDR25 (50 MHz) when the card or the controller has no DDR50. CMD6 asks (bits 407:400, byte 13: 2 SDR25,
// 0x10 DDR50) and switches function group 1 (bits 379:376, the low half of byte 16).
//   (Tried first, card 34, 2026-12-20: SDR50 with tuning on the user's board, base clock 500 MHz. The tuning
// stopped after two CMD19 with Execute Tuning still set, and SDR25 ran on with the tuning bits left in Host
// Control 2: data CRC errors after a few reads, then none read at all. SDR50 and SDR104 are for the Pi 5.)
//

static VOID
EmmcSetUhsMode(
    IN PHW_DEVICE_EXTENSION DeviceExtension
    )
{
    ULONG Status[16];
    PUCHAR Bytes = (PUCHAR)Status;
    ULONG Mode = 1;
    ULONG Control2;

    if (EmmcReadPolled(DeviceExtension, 6, 0x00FFFFFF, sizeof(Status), Status) && (Bytes[13] & 0x10) != 0 &&
        (HostRead(DeviceExtension, CAPABILITIES2) & CAP2_DDR50) != 0) {
        Mode = 4;
    }

    for (;;) {
        if (EmmcReadPolled(DeviceExtension, 6, 0x80FFFFF0 | Mode, sizeof(Status), Status) && (Bytes[16] & 0x0F) == Mode) {
            Control2 = HostRead(DeviceExtension, HOST_CONTROL2) &
                       ~(HC2_UHS_MASK | HC2_EXECUTE_TUNING | HC2_SAMPLING_CLOCK) & 0xFFFF0000;
            EmmcWrite(DeviceExtension, HOST_CONTROL2, Control2 | (Mode == 4 ? HC2_UHS_DDR50 : HC2_UHS_SDR25));
            EmmcWrite(DeviceExtension, CONTROL0, HostRead(DeviceExtension, CONTROL0) | C0_HCTL_HS_EN);
            if (EmmcSetClock(DeviceExtension, HIGH_SPEED_CLOCK)) {
                DeviceExtension->UhsMode = Mode;
                DeviceExtension->HighSpeed = TRUE;
                return;
            }
        }

        if (Mode == 1) {
            break;
        }

        TRACE(("UHS: DDR50 not taken, SDR25"));
        DeviceExtension->UhsState = 5;
        Mode = 1;
    }

    //
    // (not even SDR25: the default speed, 25 MHz, still at 1.8 V)
    //

    EmmcWrite(DeviceExtension, HOST_CONTROL2,
              HostRead(DeviceExtension, HOST_CONTROL2) & ~(HC2_UHS_MASK | HC2_EXECUTE_TUNING | HC2_SAMPLING_CLOCK) & 0xFFFF0000);
    EmmcSetClock(DeviceExtension, TRANSFER_CLOCK);
}

//
// The card set up again at 3.3 V, without asking for 1.8 V (powered down and up: the card only leaves 1.8 V
// so), with the controller's interrupts and DMA as they were: before a restart, and after transfers failed
// at 1.8 V. Called from StartIo.
//

static BOOLEAN HostInitializeCard(IN PHW_DEVICE_EXTENSION DeviceExtension);

static VOID
EmmcBackTo33(
    IN PHW_DEVICE_EXTENSION DeviceExtension
    )
{
    DeviceExtension->UhsOff = TRUE;
    DeviceExtension->Recover = FALSE;
    DeviceExtension->CardPresent = HostInitializeCard(DeviceExtension);
    BcmEmmcInitialize(DeviceExtension);
    if (DeviceExtension->Adma) {
        EmmcWrite(DeviceExtension, CONTROL0, (HostRead(DeviceExtension, CONTROL0) & ~C0_DMA_MASK) | C0_DMA_ADMA2_32);
    }

    TRACE(("the card again at 3.3 V: %s, %lu MHz", DeviceExtension->CardPresent ? "ready" : "NOT READY",
           DeviceExtension->ClockHz / 1000000));
}

//
// The bus address the EMMC2 has for physical memory: on a BCM2711 of the
// B0 stepping the VideoCore's view, 0xC0000000 above it (Linux: dma-ranges
// of emmc2bus); on the C0 stepping the physical address itself (the firmware
// changes those dma-ranges). The stepping by the board revision: a Pi 4B of
// revisions 1.1 and 1.2 is a B0, of 1.4 and later, a Pi 400 and a Compute
// Module 4 C0. Any other board, or no answer, and no DMA.
//

static BOOLEAN
EmmcAdmaBusBase(
    IN PHW_DEVICE_EXTENSION DeviceExtension,
    OUT PULONG Base
    )
{
    ULONG Revision = HostProperty(DeviceExtension, TAG_GET_BOARD_REVISION, 0, 0);
    ULONG Type = (Revision >> 4) & 0xFF;
    ULONG Step = Revision & 0xF;

    DeviceExtension->BoardRevision = Revision;
    if ((Revision & (1 << 23)) == 0) {
        return FALSE;
    }

    if (Type == 0x11 && Step <= 2) {
        *Base = 0xC0000000;
        return TRUE;
    }

    if ((Type == 0x11 && Step >= 4) || Type == 0x13 || Type == 0x14) {
        *Base = 0;
        return TRUE;
    }

    return FALSE;
}

//
// Describe Bytes of Buffer in the ADMA2 table: a descriptor for each run of
// physically contiguous pages, at most ADMA_MAX_LENGTH each. FALSE (the
// transfer then moves by programmed I/O) for memory the EMMC2 cannot reach.
//

static BOOLEAN
EmmcBuildAdma(
    IN PHW_DEVICE_EXTENSION DeviceExtension,
    IN PUCHAR Buffer,
    IN ULONG Bytes
    )
{
    PULONG Table = DeviceExtension->AdmaTable;
    ULONG Count = 0;
    ULONG RunStart = 0;
    ULONG RunLength = 0;
    ULONG Physical;
    ULONG Length;
    ULONGLONG Address;

    while (Bytes != 0) {
        Address = (ULONGLONG)MmGetPhysicalAddress(Buffer).QuadPart;
        Length = 0x1000 - ((ULONG)(ULONG_PTR)Buffer & 0xFFF);
        if (Length > Bytes) {
            Length = Bytes;
        }

        if (Address == 0 || Address + Length > ADMA_MEMORY_LIMIT) {
            return FALSE;
        }

        Physical = (ULONG)Address;
        if (RunLength != 0 && Physical == RunStart + RunLength && RunLength + Length <= ADMA_MAX_LENGTH) {
            RunLength += Length;
        } else {
            if (RunLength != 0) {
                if (Count + 1 >= ADMA_DESCRIPTORS) {
                    return FALSE;
                }

                ScsiPortWriteRegisterUlong(&Table[2 * Count], (RunLength << 16) | ADMA_TRAN | ADMA_VALID);
                ScsiPortWriteRegisterUlong(&Table[2 * Count + 1], DeviceExtension->AdmaBusBase + RunStart);
                Count += 1;
            }

            RunStart = Physical;
            RunLength = Length;
        }

        Buffer += Length;
        Bytes -= Length;
    }

    if (RunLength == 0 || Count >= ADMA_DESCRIPTORS) {
        return FALSE;
    }

    ScsiPortWriteRegisterUlong(&Table[2 * Count], (RunLength << 16) | ADMA_TRAN | ADMA_END | ADMA_VALID);
    ScsiPortWriteRegisterUlong(&Table[2 * Count + 1], DeviceExtension->AdmaBusBase + RunStart);
    return TRUE;
}

//
// Whether the EMMC2's DMA reaches memory as the bus address says: sector 0
// read by programmed I/O, then by ADMA2 into the uncached extension, the two
// compared. Only then are transfers moved by DMA (AdmaState says why not:
// 1 no ADMA2, 2 an unknown board, 3 the read by programmed I/O failed, 4
// the read by DMA failed, 5 they differ).
//

static VOID
EmmcCheckAdma(
    IN PHW_DEVICE_EXTENSION DeviceExtension
    )
{
    PULONG Scratch = DeviceExtension->Scratch;
    ULONG Physical = DeviceExtension->UncachedPhysical + UNCACHED_SCRATCH;
    ULONG Index;

    DeviceExtension->Adma = FALSE;
    if ((HostRead(DeviceExtension, CAPABILITIES) & CAP_ADMA2) == 0) {
        DeviceExtension->AdmaState = 1;
        return;
    }

    if (!EmmcAdmaBusBase(DeviceExtension, &DeviceExtension->AdmaBusBase) ||
        Physical + SECTOR_SIZE > ADMA_MEMORY_LIMIT) {
        DeviceExtension->AdmaState = 2;
        return;
    }

    if (!EmmcReadPolled(DeviceExtension, 17, 0, SECTOR_SIZE, DeviceExtension->Bounce)) {
        DeviceExtension->AdmaState = 3;
        return;
    }

    for (Index = 0; Index < SECTOR_ULONGS; Index += 1) {
        ScsiPortWriteRegisterUlong(&Scratch[Index], 0xA5A5A5A5 ^ DeviceExtension->Bounce[Index]);
    }

    ScsiPortWriteRegisterUlong(&DeviceExtension->AdmaTable[0], (SECTOR_SIZE << 16) | ADMA_TRAN | ADMA_END | ADMA_VALID);
    ScsiPortWriteRegisterUlong(&DeviceExtension->AdmaTable[1], DeviceExtension->AdmaBusBase + Physical);
    HalFlushDcacheRange(DeviceExtension->AdmaTable, 8);
    EmmcWrite(DeviceExtension, CONTROL0, (HostRead(DeviceExtension, CONTROL0) & ~C0_DMA_MASK) | C0_DMA_ADMA2_32);
    EmmcWrite(DeviceExtension, ADMA_ADDRESS, DeviceExtension->AdmaBusBase + DeviceExtension->UncachedPhysical + UNCACHED_ADMA);
    EmmcWrite(DeviceExtension, ADMA_ADDRESS_HIGH, 0);
    if (!EmmcCommand(DeviceExtension, CMD(17) | R1 | SD_DATA_READ | SD_DATA_DMA, 0, 1) ||
        !HostWait(DeviceExtension, INTERRUPT, INT_DATA_DONE | INT_ERR, INT_DATA_DONE)) {
        TRACE(("ADMA check: the read failed: interrupt %08lx status %08lx ADMA %08lx", HostRead(DeviceExtension, INTERRUPT),
               HostRead(DeviceExtension, STATUS), HostRead(DeviceExtension, ADMA_ERROR)));
        EmmcDrain(DeviceExtension);
        EmmcWrite(DeviceExtension, CONTROL0, HostRead(DeviceExtension, CONTROL0) & ~C0_DMA_MASK);
        DeviceExtension->AdmaState = 4;
        return;
    }

    EmmcWrite(DeviceExtension, INTERRUPT, 0xFFFFFFFF);
    for (Index = 0; Index < SECTOR_ULONGS; Index += 1) {
        if (ScsiPortReadRegisterUlong(&Scratch[Index]) != DeviceExtension->Bounce[Index]) {
            EmmcWrite(DeviceExtension, CONTROL0, HostRead(DeviceExtension, CONTROL0) & ~C0_DMA_MASK);
            DeviceExtension->AdmaState = 5;
            return;
        }
    }

    DeviceExtension->Adma = TRUE;
}

#endif

//
// The SDHOST.
//

//
// Program the SD clock: the core clock divided by SDCDIV + 2, the largest
// rate at or below Hz; and the timeout of a command or a block, half a second.
//

static BOOLEAN
SdhostSetClock(
    IN PHW_DEVICE_EXTENSION DeviceExtension,
    IN ULONG Hz
    )
{
    ULONG Divisor = DeviceExtension->BaseClock / Hz;

    if (Divisor < 2) {
        Divisor = 2;
    }

    if (DeviceExtension->BaseClock / Divisor > Hz) {
        Divisor += 1;
    }

    Divisor -= 2;
    if (Divisor > SDCDIV_MAX) {
        Divisor = SDCDIV_MAX;
    }

    HostWrite(DeviceExtension, SDCDIV, Divisor);
    HostWrite(DeviceExtension, SDTOUT, DeviceExtension->BaseClock / (Divisor + 2) / 2);
    return TRUE;
}

//
// The DMA channel of the SDHOST.
//

static ULONG
DmaRead(
    IN PHW_DEVICE_EXTENSION DeviceExtension,
    IN ULONG Register
    )
{
    return ScsiPortReadRegisterUlong(DeviceExtension->DmaChannel + Register / sizeof(ULONG));
}

static VOID
DmaWrite(
    IN PHW_DEVICE_EXTENSION DeviceExtension,
    IN ULONG Register,
    IN ULONG Value
    )
{
    ScsiPortWriteRegisterUlong(DeviceExtension->DmaChannel + Register / sizeof(ULONG), Value);
}

//
// Stop the channel, as Linux does (bcm2835_dma_abort): pause it, let the
// write it is in end, and reset it.
//

static VOID
SdhostStopDma(
    IN PHW_DEVICE_EXTENSION DeviceExtension
    )
{
    ULONG Time;

    if (!DeviceExtension->DmaEnabled) {
        return;
    }

    DeviceExtension->DmaActive = FALSE;
    DmaWrite(DeviceExtension, DMA_CS, 0);
    for (Time = 0; Time < DMA_TIMEOUT; Time += 1) {
        if ((DmaRead(DeviceExtension, DMA_CS) & DMA_CS_WAITING_WRITES) == 0) {
            break;
        }

        ScsiPortStallExecution(1);
    }

    DmaWrite(DeviceExtension, DMA_CS, DMA_CS_RESET);
    DmaWrite(DeviceExtension, DMA_CS, DMA_CS_END | DMA_CS_INT);
    DmaWrite(DeviceExtension, DMA_DEBUG, DMA_DEBUG_ERRORS);
}

//
// The address the DMA controller, on the bus of the VideoCore, has for
// memory: scsiport gives a bus address (the adapter object of the HAL), the
// crash dump driver a physical one.
//

static ULONG
SdhostBusAddress(
    IN ULONG Address
    )
{
    return Address < 0x40000000 ? Address | BUS_MEMORY_BASE : Address;
}

//
// Build the control blocks of a read of Bytes bytes into the buffer of the
// request: a block for each contiguous run of all but the last word, moved
// from SDDATA on the DREQ of the SDHOST; one that writes SDHCFG with the data
// interrupt enabled; and one that moves the last word, which leaves the FIFO
// to request the interrupt when it has the words that follow. FALSE if the
// buffer cannot be described (the blocks then move by programmed I/O).
//

static BOOLEAN
SdhostBuildDma(
    IN PHW_DEVICE_EXTENSION DeviceExtension,
    IN PSCSI_REQUEST_BLOCK Srb,
    IN ULONG Bytes
    )
{
    ULONG BlocksBus = DeviceExtension->UncachedAddress + UNCACHED_BLOCKS;
    ULONG Sdhost = BUS_PERIPHERAL_BASE + SDHOST_OFFSET;
    PULONG Block = DeviceExtension->ControlBlocks;
    PUCHAR Buffer = Srb->DataBuffer;
    ULONG Count = 0;
    ULONG Address;
    ULONG Length;
    ULONG Left;
    ULONG Pass;
    ULONG Index;

    if (Bytes < 2 * sizeof(ULONG)) {
        return FALSE;
    }

    for (Pass = 0; Pass < 2; Pass += 1) {

        //
        // All but the last word, then the last word.
        //

        Left = Pass == 0 ? Bytes - sizeof(ULONG) : sizeof(ULONG);
        while (Left != 0) {
            Length = 0;
            Address = ScsiPortConvertPhysicalAddressToUlong(
                          ScsiPortGetPhysicalAddress(DeviceExtension, Srb, Buffer, &Length));

            if (Length > Left) {
                Length = Left;
            }

            if (Length == 0 || (Length & 3) != 0 || (Address & 3) != 0 || Count + 3 > DMA_CONTROL_BLOCKS) {
                return FALSE;
            }

            Left -= Length;
            Buffer += Length;
            Count += 1;
            ScsiPortWriteRegisterUlong(&Block[0], DMA_TI_WAIT_RESP | DMA_TI_DEST_INC | DMA_TI_SRC_DREQ |
                                                  DMA_TI_PERMAP(DMA_DREQ_SDHOST));
            ScsiPortWriteRegisterUlong(&Block[1], Sdhost + SDDATA);
            ScsiPortWriteRegisterUlong(&Block[2], SdhostBusAddress(Address));
            ScsiPortWriteRegisterUlong(&Block[3], Length);
            ScsiPortWriteRegisterUlong(&Block[4], 0);
            ScsiPortWriteRegisterUlong(&Block[5], Left == 0 && Pass == 1 ? 0 :
                                                  BlocksBus + Count * sizeof(DMA_CONTROL_BLOCK));
            ScsiPortWriteRegisterUlong(&Block[6], 0);
            ScsiPortWriteRegisterUlong(&Block[7], 0);
            Block += sizeof(DMA_CONTROL_BLOCK) / sizeof(ULONG);
        }

        if (Pass == 0) {

            //
            // Between them, the data interrupt: the word of the uncached
            // extension to SDHCFG.
            //

            Count += 1;
            ScsiPortWriteRegisterUlong(&Block[0], DMA_TI_WAIT_RESP);
            ScsiPortWriteRegisterUlong(&Block[1], DeviceExtension->UncachedAddress + UNCACHED_CONFIG);
            ScsiPortWriteRegisterUlong(&Block[2], Sdhost + SDHCFG);
            ScsiPortWriteRegisterUlong(&Block[3], sizeof(ULONG));
            ScsiPortWriteRegisterUlong(&Block[4], 0);
            ScsiPortWriteRegisterUlong(&Block[5], BlocksBus + Count * sizeof(DMA_CONTROL_BLOCK));
            ScsiPortWriteRegisterUlong(&Block[6], 0);
            ScsiPortWriteRegisterUlong(&Block[7], 0);
            Block += sizeof(DMA_CONTROL_BLOCK) / sizeof(ULONG);
        }
    }

    ScsiPortWriteRegisterUlong(DeviceExtension->ConfigWord, DeviceExtension->Config | SDHCFG_DATA_IRPT_EN);
    DeviceExtension->DmaLastBlock = BlocksBus + (Count - 1) * sizeof(DMA_CONTROL_BLOCK);
    return TRUE;
}

//
// Whether the chain has enabled the data interrupt: the channel is at its
// last control block, or past it. (SDHCFG is not read back: QEMU's model of
// the SDHOST has no read of it.)
//

static BOOLEAN
SdhostDmaInterruptEnabled(
    IN PHW_DEVICE_EXTENSION DeviceExtension
    )
{
    ULONG Block = DmaRead(DeviceExtension, DMA_CONBLK_AD);

    return (BOOLEAN)(Block == 0 || Block == DeviceExtension->DmaLastBlock);
}

//
// Start the channel on the control blocks, once the card has taken the read
// command.
//

static VOID
SdhostStartDma(
    IN PHW_DEVICE_EXTENSION DeviceExtension
    )
{
    DmaWrite(DeviceExtension, DMA_CS, DMA_CS_END | DMA_CS_INT);
    DmaWrite(DeviceExtension, DMA_DEBUG, DMA_DEBUG_ERRORS);
    DmaWrite(DeviceExtension, DMA_CONBLK_AD, DeviceExtension->UncachedAddress + UNCACHED_BLOCKS);
    DeviceExtension->DmaActive = TRUE;
    DmaWrite(DeviceExtension, DMA_CS, DMA_CS_ACTIVE);
}

//
// The data interrupt the chain enabled: wait for the last word to have moved
// (it is in the FIFO, or the interrupt would not be requested) and see that
// the channel ended without an error. The data interrupt is now enabled, as
// when the blocks move by programmed I/O, and the buffer stands at the last
// words.
//

static BOOLEAN
SdhostFinishDma(
    IN PHW_DEVICE_EXTENSION DeviceExtension
    )
{
    ULONG Status = 0;
    ULONG Time;

    for (Time = 0; Time < DMA_TIMEOUT; Time += 1) {
        Status = DmaRead(DeviceExtension, DMA_CS);
        if ((Status & DMA_CS_ACTIVE) == 0 && DmaRead(DeviceExtension, DMA_CONBLK_AD) == 0) {
            break;
        }

        ScsiPortStallExecution(1);
    }

    DeviceExtension->DmaActive = FALSE;
    DeviceExtension->Config |= SDHCFG_DATA_IRPT_EN;
    if (Time == DMA_TIMEOUT || (Status & DMA_CS_ERROR) != 0) {
        return FALSE;
    }

    DmaWrite(DeviceExtension, DMA_CS, DMA_CS_END | DMA_CS_INT);
    DeviceExtension->DataBuffer += DeviceExtension->BlocksLeft * SECTOR_SIZE - DeviceExtension->DmaTail;
    return TRUE;
}

//
// Clear the errors and take the state machine out of a wait a failed transfer
// left it in; the data interrupts are turned off.
//

static VOID
SdhostRecover(
    IN PHW_DEVICE_EXTENSION DeviceExtension
    )
{
    ULONG Edm = HostRead(DeviceExtension, SDEDM);
    ULONG Fsm = Edm & SDEDM_FSM_MASK;

    SdhostStopDma(DeviceExtension);
    HostWrite(DeviceExtension, SDHSTS, SDHSTS_CLEAR | SDHSTS_DATA_FLAG);
    if (Fsm == SDEDM_FSM_READWAIT || Fsm == SDEDM_FSM_WRITESTART1) {
        HostWrite(DeviceExtension, SDEDM, Edm | SDEDM_FORCE_DATA_MODE);
    }

    DeviceExtension->Config &= ~(SDHCFG_DATA_IRPT_EN | SDHCFG_BLOCK_IRPT_EN);
    HostWrite(DeviceExtension, SDHCFG, DeviceExtension->Config);
    DeviceExtension->Stopping = FALSE;
    DeviceExtension->DataActive = FALSE;
}

//
// Reset the controller as Linux does: power off, every register cleared, the
// FIFO thresholds lowered to 4 words (a silicon bug), power on, and the busy
// interrupt enabled, which marks the end of an R1b command's busy. The slow
// card bit keeps the controller from switching to its own fast clock divisor
// in data mode.
//

static BOOLEAN
SdhostReset(
    IN PHW_DEVICE_EXTENSION DeviceExtension
    )
{
    ULONG Edm;

    HostWrite(DeviceExtension, SDVDD, 0);
    HostWrite(DeviceExtension, SDCMD, 0);
    HostWrite(DeviceExtension, SDARG, 0);
    HostWrite(DeviceExtension, SDTOUT, SDHOST_RESET_TIMEOUT);
    HostWrite(DeviceExtension, SDCDIV, 0);
    HostWrite(DeviceExtension, SDHSTS, SDHSTS_CLEAR);
    HostWrite(DeviceExtension, SDHCFG, 0);
    HostWrite(DeviceExtension, SDHBCT, 0);
    HostWrite(DeviceExtension, SDHBLC, 0);

    Edm = HostRead(DeviceExtension, SDEDM);
    Edm &= ~((SDEDM_THRESHOLD_MASK << SDEDM_READ_THRESHOLD_SHIFT) |
             (SDEDM_THRESHOLD_MASK << SDEDM_WRITE_THRESHOLD_SHIFT));
    Edm |= (SDHOST_FIFO_THRESHOLD << SDEDM_READ_THRESHOLD_SHIFT) |
           (SDHOST_FIFO_THRESHOLD << SDEDM_WRITE_THRESHOLD_SHIFT);
    HostWrite(DeviceExtension, SDEDM, Edm);
    ScsiPortStallExecution(20000);
    HostWrite(DeviceExtension, SDVDD, SDVDD_POWER_ON);
    ScsiPortStallExecution(20000);

    DeviceExtension->Config = SDHCFG_BUSY_IRPT_EN | SDHCFG_SLOW_CARD | SDHCFG_WIDE_INT_BUS;
    HostWrite(DeviceExtension, SDHCFG, DeviceExtension->Config);
    DeviceExtension->Stopping = FALSE;
    return SdhostSetClock(DeviceExtension, IDENT_CLOCK);
}

//
// Issue a command: wait for the NEW flag to clear, then look at the FAIL flag.
// The CRC check fails on a response that has no CRC (R3), which is no error.
// An R1b command is complete when the busy interrupt status is set, which is
// waited for (WaitBusy) at initialization; the interrupt routine takes it
// for the CMD12 that ends a transfer.
//

static BOOLEAN
SdhostCommand(
    IN PHW_DEVICE_EXTENSION DeviceExtension,
    IN ULONG Command,
    IN ULONG Argument,
    IN ULONG Blocks,
    IN BOOLEAN WaitBusy
    )
{
    ULONG Sdcmd = Command & SD_INDEX_MASK;
    ULONG Status;

    if (!HostWait(DeviceExtension, SDCMD, SDCMD_NEW, 0)) {
        return FALSE;
    }

    Status = HostRead(DeviceExtension, SDHSTS);
    if ((Status & SDHSTS_ERRORS) != 0) {
        HostWrite(DeviceExtension, SDHSTS, Status & SDHSTS_ERRORS);
    }

    switch (Command & SD_RESP_MASK) {
    case SD_RESP_NONE:
        Sdcmd |= SDCMD_NO_RESPONSE;
        break;

    case SD_RESP_SHORT_BUSY:
        Sdcmd |= SDCMD_BUSYWAIT;
        break;

    case SD_RESP_LONG:
        Sdcmd |= SDCMD_LONG_RESPONSE;
        break;
    }

    if ((Command & SD_DATA_READ) != 0) {
        Sdcmd |= SDCMD_READ;
    }

    if ((Command & SD_DATA_WRITE) != 0) {
        Sdcmd |= SDCMD_WRITE;
    }

    if (Blocks != 0) {
        HostWrite(DeviceExtension, SDHBCT, SECTOR_SIZE);
        HostWrite(DeviceExtension, SDHBLC, Blocks);
    }

    DeviceExtension->ResponseType = Command & SD_RESP_MASK;
    HostWrite(DeviceExtension, SDARG, Argument);
    HostWrite(DeviceExtension, SDCMD, Sdcmd | SDCMD_NEW);

    if (!HostWait(DeviceExtension, SDCMD, SDCMD_NEW, 0)) {
        SdhostRecover(DeviceExtension);
        return FALSE;
    }

    if ((HostRead(DeviceExtension, SDCMD) & SDCMD_FAIL) != 0) {
        Status = HostRead(DeviceExtension, SDHSTS) & SDHSTS_ERRORS;
        if (Status != SDHSTS_CRC7_ERROR || (Command & SD_RESP_NO_CRC) == 0) {
            SdhostRecover(DeviceExtension);
            return FALSE;
        }

        HostWrite(DeviceExtension, SDHSTS, SDHSTS_CRC7_ERROR);
    }

    if (WaitBusy && (Command & SD_RESP_MASK) == SD_RESP_SHORT_BUSY) {
        if (!HostWait(DeviceExtension, SDHSTS, SDHSTS_BUSY_IRPT, SDHSTS_BUSY_IRPT)) {
            SdhostRecover(DeviceExtension);
            return FALSE;
        }

        HostWrite(DeviceExtension, SDHSTS, SDHSTS_BUSY_IRPT);
    }

    return TRUE;
}

static VOID
SdhostSetBusWidth(
    IN PHW_DEVICE_EXTENSION DeviceExtension,
    IN ULONG Bits
    )
{
    DeviceExtension->Config &= ~SDHCFG_WIDE_EXT_BUS;
    if (Bits == 4) {
        DeviceExtension->Config |= SDHCFG_WIDE_EXT_BUS;
    }

    HostWrite(DeviceExtension, SDHCFG, DeviceExtension->Config);
}

//
// Move the next block of the current request (or the last Bytes bytes of a
// read by DMA, no more than a block) through the FIFO, in bursts of
// up to 8 words as its level allows; a misaligned buffer goes through the
// bounce block. The FIFO fills, or drains, at the SD clock: a block takes
// some 160 microseconds at 25 MHz on the 4-bit bus. A card still busy with
// the block before holds a write's next block back, for as long as it is
// busy: a card that stops within a block is given up only after
// BLOCK_TIMEOUT_US, a pause rather than a failed write. The block moves in the
// interrupt service routine: a move at a lower level (CallEnableInterrupts)
// would need the controller's interrupts off meanwhile, and the end of a
// block that comes then is not noted (so in QEMU's model of the controller).
//

static BOOLEAN
SdhostMoveWords(
    IN PHW_DEVICE_EXTENSION DeviceExtension,
    IN ULONG Bytes
    )
{
    PULONG Start = ((ULONG)DeviceExtension->DataBuffer & 3) == 0 ?
                   (PULONG)DeviceExtension->DataBuffer : DeviceExtension->Bounce;
    PULONG Buffer = Start;
    ULONG Words = Bytes / sizeof(ULONG);
    ULONG Time = 0;
    ULONG Level;
    ULONG Count;
    ULONG Burst;

    if (!DeviceExtension->Read && Start == DeviceExtension->Bounce) {
        ScsiPortMoveMemory(Start, DeviceExtension->DataBuffer, Bytes);
    }

    while (Words != 0) {
        Level = SDEDM_FIFO_LEVEL(HostRead(DeviceExtension, SDEDM));
        Count = DeviceExtension->Read ? Level : SDHOST_FIFO_WORDS - Level;
        Burst = Words < SDHOST_PIO_BURST ? Words : SDHOST_PIO_BURST;
        if (Count < Burst) {
            if ((HostRead(DeviceExtension, SDHSTS) & SDHSTS_ERRORS) != 0 || Time > BLOCK_TIMEOUT_US) {
                return FALSE;
            }

            ScsiPortStallExecution(1);
            Time += 1;
            continue;
        }

        if (Count > Words) {
            Count = Words;
        }

        Words -= Count;
        while (Count-- != 0) {
            if (DeviceExtension->Read) {
                *Buffer++ = HostRead(DeviceExtension, SDDATA);
            } else {
                HostWrite(DeviceExtension, SDDATA, *Buffer++);
            }
        }
    }

    if (DeviceExtension->Read && Start == DeviceExtension->Bounce) {
        ScsiPortMoveMemory(DeviceExtension->DataBuffer, Start, Bytes);
    }

    DeviceExtension->DataBuffer += Bytes;
    return TRUE;
}

static BOOLEAN
SdhostMoveBlock(
    IN PHW_DEVICE_EXTENSION DeviceExtension
    )
{
    return SdhostMoveWords(DeviceExtension, SECTOR_SIZE);
}

//
// The controllers behind one interface.
//

static BOOLEAN
HostReset(
    IN PHW_DEVICE_EXTENSION DeviceExtension
    )
{
    return DeviceExtension->Sdhost ? SdhostReset(DeviceExtension) : EmmcReset(DeviceExtension);
}

static BOOLEAN
HostSetClock(
    IN PHW_DEVICE_EXTENSION DeviceExtension,
    IN ULONG Hz
    )
{
    return DeviceExtension->Sdhost ? SdhostSetClock(DeviceExtension, Hz) :
                                     EmmcSetClock(DeviceExtension, Hz);
}

//
// Issue a command and wait for its response, and for the end of an R1b
// command's busy. An application command is prefixed with CMD55.
//

static BOOLEAN
HostCommand(
    IN PHW_DEVICE_EXTENSION DeviceExtension,
    IN ULONG Command,
    IN ULONG Argument,
    IN ULONG Blocks
    )
{
    if ((Command & SD_APP) != 0 &&
        !HostCommand(DeviceExtension, CMD(55) | R1, DeviceExtension->Rca << 16, 0)) {
        return FALSE;
    }

    Command &= ~SD_APP;
    return DeviceExtension->Sdhost ? SdhostCommand(DeviceExtension, Command, Argument, Blocks, TRUE) :
                                     EmmcCommand(DeviceExtension, Command, Argument, Blocks);
}

//
// Word Word of the last response; a long response (CSD, CID) in words 3 to 0
// as the SDHCI holds it, bits 127:8 with the CRC byte dropped.
//

static ULONG
HostResponse(
    IN PHW_DEVICE_EXTENSION DeviceExtension,
    IN ULONG Word
    )
{
    ULONG Low;

    if (!DeviceExtension->Sdhost) {
        return HostRead(DeviceExtension, RESP0 + Word * 4);
    }

    Low = HostRead(DeviceExtension, SDRSP0 + Word * 4);
    if (DeviceExtension->ResponseType != SD_RESP_LONG) {
        return Low;
    }

    return (Low >> 8) | (Word < 3 ? HostRead(DeviceExtension, SDRSP0 + (Word + 1) * 4) << 24 : 0);
}

static VOID
HostSetBusWidth(
    IN PHW_DEVICE_EXTENSION DeviceExtension,
    IN ULONG Bits
    )
{
    if (DeviceExtension->Sdhost) {
        SdhostSetBusWidth(DeviceExtension, Bits);
    } else {
        EmmcSetBusWidth(DeviceExtension, Bits);
    }
}

//
// The card's capacity in sectors from its CSD, whose bits 127:8 the response
// words 3 to 0 hold.
//

static ULONG
HostCapacity(
    IN PHW_DEVICE_EXTENSION DeviceExtension
    )
{
    ULONG Resp1 = HostResponse(DeviceExtension, 1);
    ULONG Resp2 = HostResponse(DeviceExtension, 2);
    ULONG Size;

    if (((HostResponse(DeviceExtension, 3) >> 22) & 3) == 1) {
        return (((Resp1 >> 8) & 0x3FFFFF) + 1) * 1024;
    }

    Size = ((Resp2 & 0x3) << 10) | (Resp1 >> 22);
    return ((Size + 1) << (((Resp1 >> 7) & 0x7) + 2 + ((Resp2 >> 8) & 0xF))) / SECTOR_SIZE;
}

//
// Reset the controller and bring the card to the transfer state, as the SD
// physical layer specifies: CMD0, CMD8, ACMD41, CMD2, CMD3, CMD9, CMD7 and
// ACMD6 for the 4-bit bus. A standard capacity card is byte addressed, a high
// capacity card block addressed.
//

static BOOLEAN
HostInitializeCard(
    IN PHW_DEVICE_EXTENSION DeviceExtension
    )
{
    ULONG Ocr = 0;
    ULONG Index;
    BOOLEAN Version2;

    BOOLEAN Uhs = FALSE;

Again:
    DeviceExtension->WriteDelay = 2 * 1000000 / IDENT_CLOCK + 1;
    if (!HostReset(DeviceExtension)) {
        return FAIL_STAGE(1);
    }

#if defined(BCMEMMC_FAST)
    //
    // (a Pi 4B: the card powered down and up, at 3.3 V, whatever an earlier start left it at; and whether
    // it is asked for 1.8 V)
    //

    if (!DeviceExtension->Sdhost) {
        EmmcPowerCycle(DeviceExtension);
        Uhs = EmmcAskUhs(DeviceExtension);
    }
#endif

    DeviceExtension->Rca = 0;
    HostCommand(DeviceExtension, CMD(0) | SD_RESP_NONE, 0, 0);
    Version2 = HostCommand(DeviceExtension, CMD(8) | R7, 0x1AA, 0) &&
               (HostResponse(DeviceExtension, 0) & 0xFFF) == 0x1AA;
    Uhs = (BOOLEAN)(Uhs && Version2);

    for (Index = 0; Index < 1000; Index += 1) {
        if (!HostCommand(DeviceExtension, APP | CMD(41) | R3,
                         (Version2 ? 0x40000000 : 0) | (Uhs ? 0x01000000 : 0) | 0x00FF8000, 0)) {
            return FAIL_STAGE(2);
        }

        Ocr = HostResponse(DeviceExtension, 0);
        if ((Ocr & 0x80000000) != 0) {
            break;
        }

        ScsiPortStallExecution(1000);
    }

    if ((Ocr & 0x80000000) == 0) {
        return FAIL_STAGE(3);
    }

    DeviceExtension->HighCapacity = (BOOLEAN)((Ocr & 0x40000000) != 0);

#if defined(BCMEMMC_FAST)
    //
    // (the card agreed to 1.8 V: the switch, or, failing it, the card powered down and set up again at
    // 3.3 V without asking)
    //

    if (Uhs) {
        if ((Ocr & 0x01000000) == 0) {
            DeviceExtension->UhsState = 3;
        } else if (!EmmcSwitch18(DeviceExtension)) {
            TRACE(("UHS: the switch to 1.8 V failed: again at 3.3 V"));
            DeviceExtension->UhsState = 4;
            DeviceExtension->UhsOff = TRUE;
            goto Again;
        }
    }
#endif

    if (!HostCommand(DeviceExtension, CMD(2) | R2, 0, 0) ||
        !HostCommand(DeviceExtension, CMD(3) | R6, 0, 0)) {
        return FAIL_STAGE(4);
    }

    DeviceExtension->Rca = HostResponse(DeviceExtension, 0) >> 16;
    if (!HostCommand(DeviceExtension, CMD(9) | R2, DeviceExtension->Rca << 16, 0)) {
        return FAIL_STAGE(5);
    }

    DeviceExtension->Sectors = HostCapacity(DeviceExtension);
    if (!HostCommand(DeviceExtension, CMD(7) | R1B, DeviceExtension->Rca << 16, 0) ||
        !HostSetClock(DeviceExtension, TRANSFER_CLOCK)) {
        return FAIL_STAGE(6);
    }

    if (HostCommand(DeviceExtension, APP | CMD(6) | R1, 2, 0)) {
        HostSetBusWidth(DeviceExtension, 4);
#if defined(BCMEMMC_FAST)
        if (DeviceExtension->Signal18) {
            EmmcSetUhsMode(DeviceExtension);
        } else if (!DeviceExtension->Sdhost) {
            EmmcSetHighSpeed(DeviceExtension);
        }
#endif
    }

    if (!DeviceExtension->HighCapacity &&
        !HostCommand(DeviceExtension, CMD(16) | R1, SECTOR_SIZE, 0)) {
        return FAIL_STAGE(7);
    }

    return TRUE;
}

//
// Complete the current request.
//

static VOID
HostComplete(
    IN PHW_DEVICE_EXTENSION DeviceExtension,
    IN PSCSI_REQUEST_BLOCK Srb,
    IN UCHAR Status
    )
{
    if (BcmEmmcTracing && BcmEmmcTraceCount < 60) {
        BcmEmmcTraceCount += 1;
        TRACE(("SRB %02x LBA %02x%02x%02x%02x x%u: status %02x%s", Srb->Cdb[0], Srb->Cdb[2], Srb->Cdb[3], Srb->Cdb[4],
               Srb->Cdb[5], (Srb->Cdb[7] << 8) | Srb->Cdb[8], Status,
               Srb->Cdb[0] == SCSIOP_READ && Srb->Cdb[2] == 0 && Srb->Cdb[3] == 0 && Srb->Cdb[4] == 0 && Srb->Cdb[5] == 0 &&
               ((PUCHAR)Srb->DataBuffer)[510] == 0x55 && ((PUCHAR)Srb->DataBuffer)[511] == 0xAA ? " (MBR 55AA)" : ""));
        if (Srb->Cdb[0] == SCSIOP_READ && Srb->Cdb[5] == 0 && Srb->Cdb[2] == 0 && Srb->Cdb[3] == 0 && Srb->Cdb[4] == 0) {
            TRACE(("MBR signature %08lx", *(UNALIGNED ULONG *)((PUCHAR)Srb->DataBuffer + 0x1B8)));
        }
    }

    Srb->SrbStatus = Status;
    ScsiPortNotification(RequestComplete, DeviceExtension, Srb);
    ScsiPortNotification(NextRequest, DeviceExtension, NULL);
}

//
// Start a read or write: the blocks then move on the controller's interrupts.
// On the SDHOST every transfer is a multiple block command, ended with CMD12
// by the interrupt routine; its data interrupt is enabled before the command,
// as the FIFO fills (a read) or asks for data (a write) as soon as the command
// is accepted.
//

static UCHAR
HostReadWrite(
    IN PHW_DEVICE_EXTENSION DeviceExtension,
    IN PSCSI_REQUEST_BLOCK Srb
    )
{
    PCDB Cdb = (PCDB)Srb->Cdb;
    ULONG Lba;
    ULONG Count;
    ULONG Command;
    BOOLEAN Read = (BOOLEAN)(Srb->Cdb[0] == SCSIOP_READ);
    BOOLEAN Dma = FALSE;

    Lba = ((ULONG)Cdb->CDB10.LogicalBlockByte0 << 24) | ((ULONG)Cdb->CDB10.LogicalBlockByte1 << 16) |
          ((ULONG)Cdb->CDB10.LogicalBlockByte2 << 8) | Cdb->CDB10.LogicalBlockByte3;
    Count = ((ULONG)Cdb->CDB10.TransferBlocksMsb << 8) | Cdb->CDB10.TransferBlocksLsb;
    if (Count == 0) {
        return SRB_STATUS_SUCCESS;
    }

    if (Lba + Count > DeviceExtension->Sectors || Count * SECTOR_SIZE > Srb->DataTransferLength) {
        return SRB_STATUS_ERROR;
    }

    if (Count == 1 && !DeviceExtension->Sdhost) {
        Command = Read ? (CMD(17) | R1 | SD_DATA_READ) : (CMD(24) | R1 | SD_DATA_WRITE);
    } else {
        Command = Read ? (CMD(18) | R1 | SD_DATA_READ | SD_DATA_MULTIPLE) :
                         (CMD(25) | R1 | SD_DATA_WRITE | SD_DATA_MULTIPLE);
    }

    DeviceExtension->CurrentSrb = Srb;
    DeviceExtension->DataBuffer = Srb->DataBuffer;
    DeviceExtension->BlocksLeft = Count;
    DeviceExtension->Read = Read;
    DeviceExtension->Stopping = FALSE;

#if defined(BCMEMMC_FAST)
    //
    // The EMMC2: a write of several blocks says their number first (ACMD23,
    // so the card can erase ahead); a buffer aligned to a cache line, in
    // memory the controller reaches, moves by ADMA2, written back from the
    // caches first, and the request ends on the transfer complete interrupt.
    //

    if (DeviceExtension->Emmc2 && DeviceExtension->Adma) {
        if (!Read && Count > 1) {
            HostCommand(DeviceExtension, APP | CMD(23) | R1, Count, 0);
        }

        if (((ULONG_PTR)Srb->DataBuffer & (CACHE_LINE - 1)) == 0 &&
            EmmcBuildAdma(DeviceExtension, Srb->DataBuffer, Count * SECTOR_SIZE)) {
            HalFlushDcacheRange(Srb->DataBuffer, Count * SECTOR_SIZE);
            EmmcWrite(DeviceExtension, ADMA_ADDRESS,
                      DeviceExtension->AdmaBusBase + DeviceExtension->UncachedPhysical + UNCACHED_ADMA);
            EmmcWrite(DeviceExtension, ADMA_ADDRESS_HIGH, 0);
            DeviceExtension->AdmaActive = TRUE;
            DeviceExtension->AdmaBuffer = Srb->DataBuffer;
            DeviceExtension->AdmaBytes = Count * SECTOR_SIZE;
            DeviceExtension->BlocksLeft = 0;
            Command |= SD_DATA_DMA;
        }
    }
#endif
    if (DeviceExtension->Sdhost) {

        //
        // A read into a word aligned buffer moves by DMA, all but its last
        // words, when its control blocks can be built: the data interrupt is
        // then left to the chain to enable.
        //

        Dma = (BOOLEAN)(DeviceExtension->DmaEnabled && Read && ((ULONG)Srb->DataBuffer & 3) == 0 &&
                        SdhostBuildDma(DeviceExtension, Srb, Count * SECTOR_SIZE - SDHOST_DMA_TAIL));

        HostWrite(DeviceExtension, SDHSTS, SDHSTS_DATA_FLAG);
        if (!Dma) {
            DeviceExtension->Config |= SDHCFG_DATA_IRPT_EN;
            HostWrite(DeviceExtension, SDHCFG, DeviceExtension->Config);
        }
    }

    if (!HostCommand(DeviceExtension, Command,
                     DeviceExtension->HighCapacity ? Lba : Lba * SECTOR_SIZE, Count)) {
        if (DeviceExtension->Sdhost) {
            SdhostRecover(DeviceExtension);
        }

        DeviceExtension->AdmaActive = FALSE;
        DeviceExtension->CurrentSrb = NULL;
        return SRB_STATUS_ERROR;
    }

    DeviceExtension->DataActive = DeviceExtension->Sdhost;
    if (Dma) {
        DeviceExtension->DmaTail = SDHOST_DMA_TAIL;
        SdhostStartDma(DeviceExtension);
    }

    return SRB_STATUS_PENDING;
}

//
// Emulate the SCSI commands of a direct access device.
//

static UCHAR
HostExecuteScsi(
    IN PHW_DEVICE_EXTENSION DeviceExtension,
    IN PSCSI_REQUEST_BLOCK Srb
    )
{
    INQUIRYDATA Inquiry;
    PREAD_CAPACITY_DATA Capacity;
    PMODE_PARAMETER_HEADER Header;
    ULONG Last;
    ULONG Index;

    switch (Srb->Cdb[0]) {

    case SCSIOP_INQUIRY:

        for (Index = 0; Index < sizeof(INQUIRYDATA); Index += 1) {
            ((PUCHAR)&Inquiry)[Index] = 0;
        }

        Inquiry.DeviceType = DIRECT_ACCESS_DEVICE;
        Inquiry.Versions = 2;
        Inquiry.ResponseDataFormat = 2;
        Inquiry.AdditionalLength = sizeof(INQUIRYDATA) - 5;
        ScsiPortMoveMemory(Inquiry.VendorId, "BCM2835 ", 8);
        ScsiPortMoveMemory(Inquiry.ProductId, "SD Card         ", 16);
        ScsiPortMoveMemory(Inquiry.ProductRevisionLevel, "1.0 ", 4);
        if (Srb->DataTransferLength > sizeof(INQUIRYDATA)) {
            Srb->DataTransferLength = sizeof(INQUIRYDATA);
        }

        ScsiPortMoveMemory(Srb->DataBuffer, &Inquiry, Srb->DataTransferLength);
        return SRB_STATUS_SUCCESS;

    case SCSIOP_READ_CAPACITY:

        if (Srb->DataTransferLength < sizeof(READ_CAPACITY_DATA)) {
            return SRB_STATUS_ERROR;
        }

        Capacity = Srb->DataBuffer;
        Last = DeviceExtension->Sectors - 1;
        Capacity->LogicalBlockAddress = (Last >> 24) | ((Last >> 8) & 0xFF00) |
                                        ((Last << 8) & 0xFF0000) | (Last << 24);
        Capacity->BytesPerBlock = (SECTOR_SIZE >> 8) << 16;
        return SRB_STATUS_SUCCESS;

    case SCSIOP_MODE_SENSE:

        if (Srb->DataTransferLength < sizeof(MODE_PARAMETER_HEADER)) {
            return SRB_STATUS_ERROR;
        }

        Header = Srb->DataBuffer;
        Header->ModeDataLength = sizeof(MODE_PARAMETER_HEADER) - 1;
        Header->MediumType = 0;
        Header->DeviceSpecificParameter = 0;
        Header->BlockDescriptorLength = 0;
        Srb->DataTransferLength = sizeof(MODE_PARAMETER_HEADER);
        return SRB_STATUS_SUCCESS;

    case SCSIOP_READ:
    case SCSIOP_WRITE:

        return HostReadWrite(DeviceExtension, Srb);

    case SCSIOP_TEST_UNIT_READY:
    case SCSIOP_VERIFY:
    case SCSIOP_START_STOP_UNIT:
    case SCSIOP_MEDIUM_REMOVAL:
    case SCSIOP_REZERO_UNIT:
    case SCSIOP_SEEK:
    case SCSIOP_RESERVE_UNIT:
    case SCSIOP_RELEASE_UNIT:

        return SRB_STATUS_SUCCESS;

    default:

        return SRB_STATUS_INVALID_REQUEST;
    }
}

BOOLEAN
BcmEmmcStartIo(
    IN PVOID HwDeviceExtension,
    IN PSCSI_REQUEST_BLOCK Srb
    )

/*++

Routine Description:

    This routine is called from the SCSI port driver synchronized with the
    kernel to start a request.

Arguments:

    HwDeviceExtension - Supplies the device extension.

    Srb - Supplies the request.

Return Value:

    TRUE

--*/

{
    PHW_DEVICE_EXTENSION DeviceExtension = HwDeviceExtension;
    UCHAR Status;

#if defined(BCMEMMC_FAST)
    if (DeviceExtension->Recover && DeviceExtension->Signal18) {
        DeviceExtension->UhsState = 7;
        EmmcBackTo33(DeviceExtension);
    }
#endif

    switch (Srb->Function) {

    case SRB_FUNCTION_EXECUTE_SCSI:

        if (Srb->PathId != 0 || Srb->TargetId != 0 || Srb->Lun != 0 ||
            !DeviceExtension->CardPresent) {
            Status = SRB_STATUS_SELECTION_TIMEOUT;
            break;
        }

        Status = HostExecuteScsi(DeviceExtension, Srb);
        break;

#if defined(BCMEMMC_FAST)
    //
    // (the system's last request before it restarts or stops: a card at 1.8 V is powered down and set up
    // again at 3.3 V, without asking for 1.8 V, so that the boot ROM of the next start finds it; it stays
    // usable for whatever still comes)
    //

    case SRB_FUNCTION_SHUTDOWN:

        if (DeviceExtension->Signal18) {
            EmmcBackTo33(DeviceExtension);
        }

        Status = SRB_STATUS_SUCCESS;
        break;

    case SRB_FUNCTION_FLUSH:

        Status = SRB_STATUS_SUCCESS;
        break;
#endif

    case SRB_FUNCTION_ABORT_COMMAND:
    case SRB_FUNCTION_RESET_BUS:

        BcmEmmcResetBus(DeviceExtension, Srb->PathId);
        Status = SRB_STATUS_SUCCESS;
        break;

    default:

        Status = SRB_STATUS_INVALID_REQUEST;
        break;
    }

    if (Status != SRB_STATUS_PENDING) {
        HostComplete(DeviceExtension, Srb, Status);
    }

    return TRUE;
}

//
// The interrupt service routine of the SDHCI: move a block through the data
// port on a buffer ready interrupt, and complete the request when the transfer
// is done or has failed. Every status bit taken is acknowledged first: the
// interrupt is level sensitive, and the controller can signal buffer ready
// when no block is left to move; with no request, the data line is reset.
//

static BOOLEAN
EmmcInterrupt(
    IN PHW_DEVICE_EXTENSION DeviceExtension
    )
{
    PSCSI_REQUEST_BLOCK Srb = DeviceExtension->CurrentSrb;
    PULONG Data = DeviceExtension->Registers + DATA / sizeof(ULONG);
    PULONG Buffer;
    ULONG Status;
    ULONG Index;

    Status = HostRead(DeviceExtension, INTERRUPT) &
             (INT_DATA_DONE | INT_WRITE_RDY | INT_READ_RDY | INT_ERR | INT_ERRORS);
    if (BcmEmmcTracing && BcmEmmcTraceCount < 60) {
        BcmEmmcTraceCount += 1;
        TRACE(("interrupt %08lx (ours %08lx), a request %s", HostRead(DeviceExtension, INTERRUPT), Status,
               Srb != NULL ? "outstanding" : "not outstanding"));
    }

    if (Status == 0) {
        return FALSE;
    }

    EmmcWrite(DeviceExtension, INTERRUPT, Status);
    if (Srb == NULL) {
        if ((Status & (INT_READ_RDY | INT_WRITE_RDY)) != 0) {
            EmmcResetLines(DeviceExtension, C1_SRST_DATA);
        }

        return TRUE;
    }

    if ((Status & (INT_ERR | INT_ERRORS)) != 0) {
        EmmcWrite(DeviceExtension, INTERRUPT, 0xFFFFFFFF);
        EmmcResetLines(DeviceExtension, C1_SRST_CMD | C1_SRST_DATA);

        //
        // A transfer by DMA that failed: the rest of this boot moves blocks
        // by programmed I/O (the class driver tries the request again).
        //

        if (DeviceExtension->AdmaActive) {
            TRACE(("ADMA transfer failed (%08lx, ADMA %08lx): programmed I/O from now on", Status,
                   HostRead(DeviceExtension, ADMA_ERROR)));
            DeviceExtension->AdmaActive = FALSE;
            DeviceExtension->Adma = FALSE;
            DeviceExtension->AdmaState = 6;
        }

#if defined(BCMEMMC_FAST)
        //
        // A transfer at 50 MHz that failed: the rest of this boot runs the
        // bus at 25 MHz (the card stays in high speed mode, which allows any
        // clock up to 50 MHz).
        //

        //
        // (and above 50 MHz, UHS-I: 50 MHz first, the mode the card is in allowing any clock below its own)
        //

        if (DeviceExtension->ClockHz > HIGH_SPEED_CLOCK) {
            TRACE(("transfer failed at %lu Hz (%08lx): 50 MHz from now on", DeviceExtension->ClockHz, Status));
            EmmcSetClock(DeviceExtension, HIGH_SPEED_CLOCK);
        } else if (DeviceExtension->HighSpeed) {
            TRACE(("transfer failed at 50 MHz (%08lx): 25 MHz from now on", Status));
            DeviceExtension->HighSpeed = FALSE;
            EmmcSetClock(DeviceExtension, TRANSFER_CLOCK);
        } else if (DeviceExtension->Signal18) {

            //
            // (and at 25 MHz, at 1.8 V: the next request sets the card up again at 3.3 V, as without UHS)
            //

            TRACE(("transfer failed at 25 MHz, 1.8 V (%08lx): the card again at 3.3 V", Status));
            DeviceExtension->Recover = TRUE;
        }
#endif

        DeviceExtension->CurrentSrb = NULL;
        HostComplete(DeviceExtension, Srb, SRB_STATUS_ERROR);
        return TRUE;
    }

    if ((Status & (INT_READ_RDY | INT_WRITE_RDY)) != 0 && DeviceExtension->BlocksLeft != 0) {
        Buffer = ((ULONG)DeviceExtension->DataBuffer & 3) == 0 ?
                 (PULONG)DeviceExtension->DataBuffer : DeviceExtension->Bounce;
        if (DeviceExtension->Read) {
            for (Index = 0; Index < SECTOR_ULONGS; Index += 1) {
                Buffer[Index] = ScsiPortReadRegisterUlong(Data);
            }

            if (Buffer == DeviceExtension->Bounce) {
                ScsiPortMoveMemory(DeviceExtension->DataBuffer, Buffer, SECTOR_SIZE);
            }

        } else {
            if (Buffer == DeviceExtension->Bounce) {
                ScsiPortMoveMemory(Buffer, DeviceExtension->DataBuffer, SECTOR_SIZE);
            }

            for (Index = 0; Index < SECTOR_ULONGS; Index += 1) {
                ScsiPortWriteRegisterUlong(Data, Buffer[Index]);
            }
        }

        DeviceExtension->DataBuffer += SECTOR_SIZE;
        DeviceExtension->BlocksLeft -= 1;
    }

    if ((Status & INT_DATA_DONE) != 0) {
#if defined(BCMEMMC_FAST)
        if (DeviceExtension->AdmaActive) {
            if (DeviceExtension->Read) {
                HalFlushDcacheRange(DeviceExtension->AdmaBuffer, DeviceExtension->AdmaBytes);
            }

            DeviceExtension->AdmaActive = FALSE;
        }
#endif

        DeviceExtension->CurrentSrb = NULL;
        HostComplete(DeviceExtension, Srb,
                     DeviceExtension->BlocksLeft == 0 ? SRB_STATUS_SUCCESS : SRB_STATUS_ERROR);
    }

    return TRUE;
}

//
// End a multiple block transfer cut short: the card is left sending or
// receiving data until a CMD12, which every later data command would fail
// without.
//

static VOID
SdhostStopTransfer(
    IN PHW_DEVICE_EXTENSION DeviceExtension
    )
{
    BOOLEAN Active = DeviceExtension->DataActive;

    SdhostRecover(DeviceExtension);
    if (Active) {
        SdhostCommand(DeviceExtension, CMD(12) | R1B, 0, 0, TRUE);
    }
}

//
// Fail the current request on the SDHOST.
//

static VOID
SdhostAbort(
    IN PHW_DEVICE_EXTENSION DeviceExtension,
    IN PSCSI_REQUEST_BLOCK Srb
    )
{
    SdhostStopTransfer(DeviceExtension);
    DeviceExtension->CurrentSrb = NULL;
    HostComplete(DeviceExtension, Srb, SRB_STATUS_ERROR);
}

//
// The interrupt service routine of the SDHOST. The data flag is the state of
// the FIFO, not an interrupt of its own: it counts while the data interrupt is
// enabled. A block of a read moves on each data interrupt; the first block of
// a write on the data interrupt, the next ones on the block interrupts that
// end each block. When every block has moved, CMD12 ends the transfer, and
// its busy interrupt, when the card is done, completes the request. A read by
// DMA has one data interrupt, which its chain enables when all but the last
// words have moved.
//

static BOOLEAN
SdhostInterrupt(
    IN PHW_DEVICE_EXTENSION DeviceExtension
    )
{
    PSCSI_REQUEST_BLOCK Srb = DeviceExtension->CurrentSrb;
    ULONG Status = HostRead(DeviceExtension, SDHSTS);
    ULONG Pending;

    Pending = Status & (SDHSTS_INTERRUPTS | SDHSTS_ERRORS);
    if ((Status & SDHSTS_DATA_FLAG) != 0 &&
        ((DeviceExtension->Config & SDHCFG_DATA_IRPT_EN) != 0 ||
         (DeviceExtension->DmaActive && SdhostDmaInterruptEnabled(DeviceExtension)))) {
        Pending |= SDHSTS_DATA_FLAG;
    }

    if (Pending == 0) {
        return FALSE;
    }

    HostWrite(DeviceExtension, SDHSTS, Pending | SDHSTS_DATA_FLAG);
    if (Srb == NULL) {
        return TRUE;
    }

    if ((Status & SDHSTS_ERRORS) != 0) {
        SdhostAbort(DeviceExtension, Srb);
        return TRUE;
    }

    if (DeviceExtension->Stopping) {
        if ((Status & SDHSTS_BUSY_IRPT) != 0) {
            DeviceExtension->Stopping = FALSE;
            DeviceExtension->CurrentSrb = NULL;
            HostComplete(DeviceExtension, Srb,
                         (HostRead(DeviceExtension, SDCMD) & SDCMD_FAIL) != 0 ?
                         SRB_STATUS_ERROR : SRB_STATUS_SUCCESS);
        }

        return TRUE;
    }

    if (DeviceExtension->DmaActive) {
        if ((Pending & SDHSTS_DATA_FLAG) == 0) {
            return TRUE;
        }

        //
        // The chain of the DMA channel has enabled the data interrupt: the
        // last words of the read move here.
        //

        if (!SdhostFinishDma(DeviceExtension) ||
            !SdhostMoveWords(DeviceExtension, DeviceExtension->DmaTail)) {
            SdhostAbort(DeviceExtension, Srb);
            return TRUE;
        }

        DeviceExtension->BlocksLeft = 0;

    } else if (DeviceExtension->Read) {
        if ((Pending & SDHSTS_DATA_FLAG) != 0 && DeviceExtension->BlocksLeft != 0) {
            if (!SdhostMoveBlock(DeviceExtension)) {
                SdhostAbort(DeviceExtension, Srb);
                return TRUE;
            }

            DeviceExtension->BlocksLeft -= 1;
        }

    } else if ((Pending & SDHSTS_DATA_FLAG) != 0) {

        //
        // The FIFO has room for the first block; from here the block
        // interrupts end each block, and the next one follows.
        //

        DeviceExtension->Config = (DeviceExtension->Config & ~SDHCFG_DATA_IRPT_EN) | SDHCFG_BLOCK_IRPT_EN;
        HostWrite(DeviceExtension, SDHCFG, DeviceExtension->Config);
        if (!SdhostMoveBlock(DeviceExtension)) {
            SdhostAbort(DeviceExtension, Srb);
            return TRUE;
        }

    } else if ((Pending & SDHSTS_BLOCK_IRPT) != 0 && DeviceExtension->BlocksLeft != 0) {
        DeviceExtension->BlocksLeft -= 1;
        if (DeviceExtension->BlocksLeft != 0 && !SdhostMoveBlock(DeviceExtension)) {
            SdhostAbort(DeviceExtension, Srb);
            return TRUE;
        }
    }

    if (DeviceExtension->BlocksLeft == 0) {

        //
        // An error on the last burst of a read: the CMD12 below would clear
        // it unseen.
        //

        if ((HostRead(DeviceExtension, SDHSTS) & SDHSTS_ERRORS) != 0) {
            SdhostAbort(DeviceExtension, Srb);
            return TRUE;
        }

        DeviceExtension->Config &= ~(SDHCFG_DATA_IRPT_EN | SDHCFG_BLOCK_IRPT_EN);
        HostWrite(DeviceExtension, SDHCFG, DeviceExtension->Config);
        DeviceExtension->Stopping = TRUE;
        DeviceExtension->DataActive = FALSE;
        if (!SdhostCommand(DeviceExtension, CMD(12) | R1B, 0, 0, FALSE)) {
            SdhostAbort(DeviceExtension, Srb);
        }
    }

    return TRUE;
}

BOOLEAN
BcmEmmcInterrupt(
    IN PVOID HwDeviceExtension
    )

/*++

Routine Description:

    This is the interrupt service routine: that of the controller.

Arguments:

    HwDeviceExtension - Supplies the device extension.

Return Value:

    TRUE if the controller was interrupting.

--*/

{
    PHW_DEVICE_EXTENSION DeviceExtension = HwDeviceExtension;

    return DeviceExtension->Sdhost ? SdhostInterrupt(DeviceExtension) : EmmcInterrupt(DeviceExtension);
}

BOOLEAN
BcmEmmcResetBus(
    IN PVOID HwDeviceExtension,
    IN ULONG PathId
    )

/*++

Routine Description:

    This routine resets the command and data lines of the controller and
    completes the outstanding request.

Arguments:

    HwDeviceExtension - Supplies the device extension.

    PathId - Supplies the bus to reset.

Return Value:

    TRUE

--*/

{
    PHW_DEVICE_EXTENSION DeviceExtension = HwDeviceExtension;

    TRACE(("bus reset: interrupt %08lx status %08lx, a request %s", HostRead(DeviceExtension, INTERRUPT),
           HostRead(DeviceExtension, STATUS), DeviceExtension->CurrentSrb != NULL ? "outstanding" : "not outstanding"));
    if (DeviceExtension->Sdhost) {
        SdhostStopTransfer(DeviceExtension);
    } else {
        EmmcResetLines(DeviceExtension, C1_SRST_CMD | C1_SRST_DATA);
        EmmcWrite(DeviceExtension, INTERRUPT, 0xFFFFFFFF);
        DeviceExtension->AdmaActive = FALSE;
    }

    DeviceExtension->CurrentSrb = NULL;
    ScsiPortCompleteRequest(DeviceExtension, (UCHAR)PathId, (UCHAR)-1, (UCHAR)-1,
                            SRB_STATUS_BUS_RESET);
    ScsiPortNotification(NextRequest, DeviceExtension, NULL);
    return TRUE;
}

BOOLEAN
BcmEmmcInitialize(
    IN PVOID HwDeviceExtension
    )

/*++

Routine Description:

    This routine enables the interrupts of the controller: on the SDHCI the
    end of a transfer, buffer ready and the errors; on the SDHOST the busy
    interrupt, the data and block interrupts being enabled by each transfer.

Arguments:

    HwDeviceExtension - Supplies the device extension.

Return Value:

    TRUE

--*/

{
    PHW_DEVICE_EXTENSION DeviceExtension = HwDeviceExtension;

    if (DeviceExtension->Sdhost) {
        HostWrite(DeviceExtension, SDHSTS, SDHSTS_CLEAR | SDHSTS_DATA_FLAG);
        DeviceExtension->Config &= ~(SDHCFG_DATA_IRPT_EN | SDHCFG_BLOCK_IRPT_EN);
        HostWrite(DeviceExtension, SDHCFG, DeviceExtension->Config);
    } else {
        EmmcWrite(DeviceExtension, INTERRUPT, 0xFFFFFFFF);
        EmmcWrite(DeviceExtension, IRPT_EN, INT_DATA_DONE | INT_WRITE_RDY | INT_READ_RDY | INT_ERRORS);
    }

    return TRUE;
}

ULONG
BcmEmmcFindAdapter(
    IN PVOID HwDeviceExtension,
    IN PVOID Context,
    IN PVOID BusInformation,
    IN PCHAR ArgumentString,
    IN OUT PPORT_CONFIGURATION_INFORMATION ConfigInfo,
    OUT PBOOLEAN Again
    )

/*++

Routine Description:

    This routine maps the controller and the mailbox the firmware described,
    tells the controller from its registers' offset into the peripherals, asks
    the VideoCore for its base clock and brings the card to the transfer state.

Arguments:

    HwDeviceExtension - Supplies the device extension.

    Context - Not used.

    BusInformation - Not used.

    ArgumentString - Not used.

    ConfigInfo - Supplies the configuration information.

    Again - Returns FALSE: there is one controller.

Return Value:

    SP_RETURN_FOUND, SP_RETURN_NOT_FOUND or SP_RETURN_ERROR.

--*/

{
    PHW_DEVICE_EXTENSION DeviceExtension = HwDeviceExtension;
    PACCESS_RANGE Range = &(*ConfigInfo->AccessRanges)[0];
    ULONG Offset;
    ULONG Length;
    ULONG Mask;
    ULONG Sound;
    ULONG Channel;

    *Again = FALSE;
    if (Range[0].RangeLength == 0 || Range[1].RangeLength == 0) {
        return SP_RETURN_NOT_FOUND;
    }

#if defined(_ARM64_)
    DeviceExtension->Bcm2712 = (BOOLEAN)(Range[0].RangeStart.QuadPart == 0x1000FFF000UI64);
    if (DeviceExtension->Bcm2712 && BcmEmmcSystemCopy) {
        BcmEmmcTraceUart(0, TRUE);
        BcmEmmcTrace("Pi 5 SD resources, interrupt %lu/%lu", ConfigInfo->BusInterruptLevel,
                     ConfigInfo->BusInterruptVector);
    }
    if (DeviceExtension->Bcm2712 && Range[0].RangeLength < 0x448) {
        return SP_RETURN_ERROR;
    }
#endif
    DeviceExtension->Registers = ScsiPortGetDeviceBase(DeviceExtension,
                                                       ConfigInfo->AdapterInterfaceType,
                                                       ConfigInfo->SystemIoBusNumber,
                                                       Range[0].RangeStart,
                                                       Range[0].RangeLength,
                                                       (BOOLEAN)!Range[0].RangeInMemory);
    DeviceExtension->Mailbox = ScsiPortGetDeviceBase(DeviceExtension,
                                                     ConfigInfo->AdapterInterfaceType,
                                                     ConfigInfo->SystemIoBusNumber,
                                                     Range[1].RangeStart,
                                                     Range[1].RangeLength,
                                                     (BOOLEAN)!Range[1].RangeInMemory);
    if (DeviceExtension->Registers == NULL || DeviceExtension->Mailbox == NULL) {
        return SP_RETURN_ERROR;
    }

    //
    // The VideoCore masters the property buffer.
    //

    ConfigInfo->Master = TRUE;
    ConfigInfo->ScatterGather = TRUE;
    ConfigInfo->NumberOfBuses = 1;
    ConfigInfo->MaximumTransferLength = MAXIMUM_TRANSFER;
    ConfigInfo->NumberOfPhysicalBreaks = TRANSFER_PAGES;
    ConfigInfo->InterruptMode = LevelSensitive;
    if (ConfigInfo->InitiatorBusId[0] == (CCHAR)SP_UNINITIALIZED_VALUE) {
        ConfigInfo->InitiatorBusId[0] = 7;
    }

    //
    // The mailbox takes the buffer's address with the channel in its low four
    // bits: the buffer is aligned to 16 bytes (scsiport's uncached extension
    // is, diskdump's need not be).
    //

    DeviceExtension->Property = ScsiPortGetUncachedExtension(DeviceExtension, ConfigInfo,
                                                             UNCACHED_SIZE + 32);
    if (DeviceExtension->Property == NULL) {
        return SP_RETURN_ERROR;
    }

    //
    // (and the control blocks of the DMA channel to 32 bytes)
    //

    DeviceExtension->Property = (PULONG)(((ULONG_PTR)DeviceExtension->Property + 31) & ~(ULONG_PTR)31);
    DeviceExtension->ConfigWord = DeviceExtension->Property + UNCACHED_CONFIG / sizeof(ULONG);
    DeviceExtension->ControlBlocks = DeviceExtension->Property + UNCACHED_BLOCKS / sizeof(ULONG);

    DeviceExtension->PropertyAddress = ScsiPortConvertPhysicalAddressToUlong(
        ScsiPortGetPhysicalAddress(DeviceExtension, NULL, DeviceExtension->Property, &Length));
    DeviceExtension->UncachedPhysical = DeviceExtension->PropertyAddress;
    DeviceExtension->AdmaTable = DeviceExtension->Property + UNCACHED_ADMA / sizeof(ULONG);
    DeviceExtension->Scratch = DeviceExtension->Property + UNCACHED_SCRATCH / sizeof(ULONG);

    //
    // The VideoCore reads it through its bus, which sees memory at 0xC0000000
    // (uncached); scsiport gives that address, but the crash dump driver
    // (diskdump), which runs a copy of this driver after a crash, gives the
    // physical one.
    //

    if (DeviceExtension->PropertyAddress < 0x40000000) {
        DeviceExtension->PropertyAddress |= 0xC0000000;
    }

    Offset = ScsiPortConvertPhysicalAddressToUlong(Range[0].RangeStart) & 0xFFFFFF;
    DeviceExtension->Sdhost = (BOOLEAN)(Offset == SDHOST_OFFSET);
    DeviceExtension->ClockId = DeviceExtension->Sdhost ? CLOCK_CORE :
                               Offset == EMMC2_OFFSET ? CLOCK_EMMC2 : CLOCK_EMMC;
#if defined(BCMEMMC_FAST)
    DeviceExtension->Emmc2 = (BOOLEAN)(Offset == EMMC2_OFFSET && BcmEmmcSystemCopy);
#endif

    //
    // The SDHOST runs from the core clock, which the VideoCore may raise with
    // load: its maximum rate is taken, so that the card's clock stays in range.
    //

    if (DeviceExtension->Bcm2712) {
        // Stay on the SDHCI PIO path. No Pi 4 GPIO voltage switch,
        // DMA bus aliases or clock property requests on BCM2712.
        DeviceExtension->BaseClock = ((HostRead(DeviceExtension, 0x40) >> 8) & 255) * 1000000;
        if (DeviceExtension->BaseClock == 0) {
            DeviceExtension->BaseClock = 200000000;
        }
    } else if (DeviceExtension->Sdhost) {
        DeviceExtension->BaseClock = HostGetClock(DeviceExtension, TAG_GET_MAX_CLOCK_RATE);
        if (DeviceExtension->BaseClock == 0) {
            DeviceExtension->BaseClock = HostGetClock(DeviceExtension, TAG_GET_CLOCK_RATE);
        }

    } else {
        DeviceExtension->BaseClock = HostGetClock(DeviceExtension, TAG_GET_CLOCK_RATE);
        if (DeviceExtension->BaseClock == 0) {
            DeviceExtension->BaseClock = HostGetClock(DeviceExtension, TAG_GET_MAX_CLOCK_RATE);
        }
    }

    if (!DeviceExtension->Bcm2712) {
        BcmEmmcTraceUart(ScsiPortConvertPhysicalAddressToUlong(Range[0].RangeStart) & 0xFF000000, FALSE);
    }
    TRACE(("controller %08lx (%lu bytes), mailbox %08lx, interrupt %lu/%lu, clock %lu: %lu Hz",
           ScsiPortConvertPhysicalAddressToUlong(Range[0].RangeStart), Range[0].RangeLength,
           ScsiPortConvertPhysicalAddressToUlong(Range[1].RangeStart), ConfigInfo->BusInterruptLevel,
           ConfigInfo->BusInterruptVector, DeviceExtension->ClockId, DeviceExtension->BaseClock));
    //
    // No rate from the VideoCore (a Pi 4 board under the ARM64 system, the
    // user's, 2026-12-14: the request is not answered, why is not known
    // yet): the EMMC2 of a BCM2711 runs from 100 MHz, which the firmware of
    // the GPU sets and nothing of this system changes, and the driver goes
    // on with that, so that a card which starts tells more than a stop
    // here. Another controller has no such rate to assume.
    //

    if (DeviceExtension->BaseClock == 0 && Offset == EMMC2_OFFSET) {
        DeviceExtension->BaseClock = 100000000;
        BcmEmmcMailboxFault |= 0x10;
    }

    if (DeviceExtension->BaseClock == 0) {
        BcmEmmcFail(0x10 | (BcmEmmcMailboxFault << 8) | (BCMEMMC_DIAGNOSTIC << 16), DeviceExtension->PropertyAddress,
                    BcmEmmcMailboxStray, DeviceExtension->Property[1]);
        return SP_RETURN_ERROR;
    }

    //
    // The DMA channel of the SDHOST: the first one the VideoCore leaves to
    // the ARM that is not the one the firmware gives the sound driver
    // (channel 5, or else the highest of 6 to 1: arcfw, FwAddAudio). The
    // controller's registers are not among the ranges the firmware describes:
    // they are in the peripherals 0x7000 above their base.
    //

    DeviceExtension->DmaEnabled = FALSE;
    DeviceExtension->DmaActive = FALSE;
    DeviceExtension->UncachedAddress = DeviceExtension->PropertyAddress;
    if (DeviceExtension->Sdhost && BcmEmmcDma) {
        Mask = HostProperty(DeviceExtension, TAG_GET_DMA_CHANNELS, 0, 0) & 0x7FFF;
        if (Mask == 0) {
            Mask = DMA_CHANNELS_DEFAULT;
        }

        Sound = DMA_CHANNEL_SOUND;
        if ((Mask & (1 << Sound)) == 0) {
            for (Sound = 6; Sound > 0 && (Mask & (1 << Sound)) == 0; Sound -= 1) {
            }
        }

        for (Channel = 0; Channel < 15; Channel += 1) {
            if ((Mask & (1 << Channel)) != 0 && Channel != Sound) {
                break;
            }
        }

        if (Channel < 15) {
            DeviceExtension->Dma = ScsiPortGetDeviceBase(
                                       DeviceExtension,
                                       ConfigInfo->AdapterInterfaceType,
                                       ConfigInfo->SystemIoBusNumber,
                                       ScsiPortConvertUlongToPhysicalAddress(
                                           ScsiPortConvertPhysicalAddressToUlong(Range[0].RangeStart) -
                                           SDHOST_OFFSET + DMA_OFFSET),
                                       DMA_SIZE,
                                       FALSE);

            if (DeviceExtension->Dma != NULL) {
                DeviceExtension->DmaChannel = DeviceExtension->Dma + Channel * DMA_CHANNEL_SIZE / sizeof(ULONG);
                ScsiPortWriteRegisterUlong(
                    DeviceExtension->Dma + DMA_ENABLE / sizeof(ULONG),
                    ScsiPortReadRegisterUlong(DeviceExtension->Dma + DMA_ENABLE / sizeof(ULONG)) | (1 << Channel));

                DeviceExtension->DmaEnabled = TRUE;
                SdhostStopDma(DeviceExtension);
            }
        }
    }

#if defined(BCMEMMC_FAST)
    //
    // (a Pi 4B, whose expander switches the card's power and signal voltage: both copies of the driver)
    //

    if (!DeviceExtension->Sdhost && Offset == EMMC2_OFFSET) {
        DeviceExtension->BoardRevision = HostProperty(DeviceExtension, TAG_GET_BOARD_REVISION, 0, 0);
        DeviceExtension->UhsBoard = (BOOLEAN)((DeviceExtension->BoardRevision & (1 << 23)) != 0 &&
                                              ((DeviceExtension->BoardRevision >> 4) & 0xFF) == 0x11);
    }
#endif

    DeviceExtension->CardPresent = HostInitializeCard(DeviceExtension);
    if (DeviceExtension->Bcm2712 && BcmEmmcSystemCopy) {
        BcmEmmcTrace("Pi 5 SD %s, stage %lu, sectors %lu",
                     DeviceExtension->CardPresent ? "ready" : "failed", BcmEmmcStage, DeviceExtension->Sectors);
    }

    //
    // (not when a Raspberry Pi 5 has no card in its slot at all, which is stage 2, no answer to the first
    // ACMD41: that board starts from an NVMe drive too, the firmware's disk when no card answers
    // (arcfw\arm\sdcard.c, FwNvmeAlone), and the system then has its disk without this driver. Until
    // 2026-12-25 it stopped here with 0xBC2711EC. A Pi 5 whose card answered the firmware and no longer
    // answers here now ends in INACCESSIBLE_BOOT_DEVICE instead.)
    //

    if (!DeviceExtension->CardPresent && !(DeviceExtension->Bcm2712 && BcmEmmcStage == 2)) {
        BcmEmmcFail(BcmEmmcStage | (BcmEmmcMailboxFault << 8) | (BCMEMMC_DIAGNOSTIC << 16),
                    BcmEmmcFailCommand, BcmEmmcFailInterrupt, BcmEmmcFailStatus);
    }

#if defined(BCMEMMC_FAST)
    if (DeviceExtension->CardPresent && DeviceExtension->Emmc2) {
        if (BcmEmmcNoAdma) {
            DeviceExtension->AdmaState = 7;
        } else {
            EmmcCheckAdma(DeviceExtension);
        }

        ConfigInfo->MaximumTransferLength = FAST_TRANSFER;
        ConfigInfo->NumberOfPhysicalBreaks = FAST_PAGES;
        BcmEmmcReport(DeviceExtension->ClockHz / 1000000, DeviceExtension->Adma ? 0 : DeviceExtension->AdmaState,
                      DeviceExtension->BoardRevision, DeviceExtension->AdmaBusBase,
                      DeviceExtension->Signal18 ? DeviceExtension->UhsMode : 0x10 + DeviceExtension->UhsState,
                      DeviceExtension->BaseClock / 1000000);
        TRACE(("EMMC2: %lu MHz of %lu, %s, UHS mode %lu state %lu, %s (state %lu, board %08lx, bus base %08lx), transfers of %lu KB",
               DeviceExtension->ClockHz / 1000000, DeviceExtension->BaseClock / 1000000,
               DeviceExtension->Signal18 ? "1.8 V" : "3.3 V", DeviceExtension->UhsMode, DeviceExtension->UhsState,
               DeviceExtension->Adma ? "ADMA2" : "programmed I/O", DeviceExtension->AdmaState,
               DeviceExtension->BoardRevision, DeviceExtension->AdmaBusBase, FAST_TRANSFER / 1024));
    }
#endif

    TRACE(("card %s: %s, %lu sectors, RCA %lx, control0 %08lx control1 %08lx",
           DeviceExtension->CardPresent ? "ready" : "NOT READY", DeviceExtension->HighCapacity ? "SDHC" : "SD",
           DeviceExtension->Sectors, DeviceExtension->Rca, HostRead(DeviceExtension, CONTROL0),
           HostRead(DeviceExtension, CONTROL1)));
    return SP_RETURN_FOUND;
}

VOID
BcmEmmcSetCrashDump(
    VOID
    );

BOOLEAN
BcmEmmcLoadOption(
    IN PWCHAR Option
    );

BOOLEAN
BcmEmmcEmulated(
    VOID
    );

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
    ULONG Index;

    //
    // The system's copy (not the crash dump driver's, which passes no driver
    // object): the crash dump setting of this boot (crashdmp.c).
    //

    BcmEmmcSystemCopy = (BOOLEAN)(DriverObject != NULL);
    if (DriverObject != NULL) {
        BcmEmmcSetCrashDump();
        BcmEmmcTraceStart();

        //
        // And how the blocks of a read move on the SDHOST: by DMA with the
        // load option SDDMA, never with SDPIO; with neither, by DMA in QEMU
        // (where it was tried) and by programmed I/O on a board.
        //

        BcmEmmcDma = (BOOLEAN)(!BcmEmmcLoadOption(L"SDPIO") &&
                               (BcmEmmcLoadOption(L"SDDMA") || BcmEmmcEmulated()));

        //
        // (the EMMC2 of ARM64: SDPIO keeps its blocks to programmed I/O as
        // well, SDNOHS its card to the default speed)
        //

        BcmEmmcNoAdma = BcmEmmcLoadOption(L"SDPIO");
        BcmEmmcNoHighSpeed = BcmEmmcLoadOption(L"SDNOHS");
        BcmEmmcNoUhs = BcmEmmcLoadOption(L"SDNOUHS") || BcmEmmcNoHighSpeed;
    }

    for (Index = 0; Index < sizeof(HW_INITIALIZATION_DATA); Index += 1) {
        ((PUCHAR)&HwInitializationData)[Index] = 0;
    }

    HwInitializationData.HwInitializationDataSize = sizeof(HW_INITIALIZATION_DATA);
    HwInitializationData.AdapterInterfaceType = Internal;
    HwInitializationData.HwInitialize = BcmEmmcInitialize;
    HwInitializationData.HwStartIo = BcmEmmcStartIo;
    HwInitializationData.HwInterrupt = BcmEmmcInterrupt;
    HwInitializationData.HwFindAdapter = BcmEmmcFindAdapter;
    HwInitializationData.HwResetBus = BcmEmmcResetBus;
    HwInitializationData.DeviceExtensionSize = sizeof(HW_DEVICE_EXTENSION);
    HwInitializationData.NumberOfAccessRanges = 2;
    HwInitializationData.MapBuffers = TRUE;

    //
    // (and the bus addresses of a buffer, for the DMA channel of the SDHOST)
    //

    HwInitializationData.NeedPhysicalAddresses = BcmEmmcDma;

    return ScsiPortInitialize(DriverObject, Argument2, &HwInitializationData, NULL);
}
