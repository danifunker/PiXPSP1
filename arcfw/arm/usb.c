/*++

Module Name:

    usb.c

Abstract:

    This module is the USB host of the firmware (usbhost.c, shared with the
    keyboard and pointer port driver): the DesignWare OTG core of the BCM2835
    peripherals (0x980000 into them), powered through the mailbox, or on a
    Raspberry Pi 4 Model B or 400 the VL805 USB 3 host of the USB-A ports,
    an xHCI (xhci.c) on the PCI Express link (pcie.c); and the keyboards
    behind its root ports, which the keyboard driver (jxkbd.c) reads as one
    keyboard of the boot protocol. The hubs are looked at now and then, so
    that a keyboard can be plugged in at the boot menu, which lists the
    devices. On a Raspberry Pi 4 the core drives the USB-C port, and on a
    Compute Module 4 its USB 2.0 port.

    The core masters the bus, so its buffer is given to it at its uncached
    VideoCore bus address, as the mailbox does; the PCI Express bus reaches
    memory at its physical addresses on Pi 4 and at a 64 GiB offset on
    Pi 5. Each of the two RP1 hosts has its own rings and report state.

--*/

#include "fwp.h"
#include <stdio.h>
#include <string.h>
#include "../../drivers/bcmusb/usbhost.h"
#include "../../drivers/bcmusb/xhci.h"
#include "bcmethhw.h"

#define USB_BASE                (PERIPHERAL_BASE + 0x980000)
#define POWER_DEVICE_USB        3
#define SCAN_INTERVAL_MS        250
#define KEYBOARD_WAIT_MS        2000
#define XHCI_PORTSC(Port)       (0x400 + ((Port) - 1) * 0x10)

static USB_HOST UsbHost;
static __declspec(align(64)) UCHAR UsbBuffer[USB_BUFFER_SIZE];
static __declspec(align(4096)) UCHAR UsbXhciMemory[XHCI_MEMORY_SIZE];
#ifdef _ARM64_
#define HOST_COUNT 2
static USB_HOST UsbSecond;
static __declspec(align(64)) UCHAR UsbSecondBuffer[USB_BUFFER_SIZE];
static __declspec(align(4096)) UCHAR UsbSecondMemory[XHCI_MEMORY_SIZE];
#else
#define HOST_COUNT 1
#endif

#define INPUT_COUNT (HOST_COUNT * USB_MAXIMUM_HIDS)
static PUSB_HOST UsbHosts[HOST_COUNT];
static UCHAR UsbKeys[INPUT_COUNT][USB_KEY_BYTES];
static UCHAR UsbGeneration[INPUT_COUNT];
static ULONG UsbButtons[INPUT_COUNT];
static LONG UsbMotion[INPUT_COUNT];
static UCHAR UsbMenuKey;
static ULONG UsbScanTime;
static BOOLEAN UsbReady;

VOID
UsbStall(
    IN ULONG Microseconds
    )
{
    FwStallExecution(Microseconds);
}

VOID
UsbSleep(
    IN ULONG Milliseconds
    )
{
    FwStallExecution(Milliseconds * 1000);
}

ULONG
UsbClock(
    VOID
    )
{
    return FwGetMicroseconds();
}

//
// The Ethernet controller among the devices: the board's (the function of
// its LAN9514 or LAN7515), or a CDC Ethernet device, described in the
// configuration tree for the network driver, once it is ready (that of
// the LAN7515 comes up after the keyboards).
//

static VOID
UsbFindNetworkController (
    VOID
    )
{
    PUSB_DEVICE Device;
    ULONG Index;

    if (FwBcm2712) {
        return;
    }

    for (Index = 0; Index < USB_MAXIMUM_DEVICES; Index += 1) {
        Device = &UsbHost.Devices[Index];
        if (!Device->Present || Device->Stage != USB_STAGE_READY) {
            continue;
        }

        if (Device->Vendor == USB_VENDOR_SMSC && Device->Product == USB_PRODUCT_LAN9500) {
            FwAddNetworkController(BCMETH_ID_LAN9500);
            return;
        }

        if (Device->Vendor == USB_VENDOR_SMSC && Device->Product == USB_PRODUCT_LAN7800) {
            FwAddNetworkController(BCMETH_ID_LAN7800);
            return;
        }

        if (Device->Class == USB_CLASS_COMMUNICATION) {
            FwAddNetworkController(BCMETH_ID_CDC);
            return;
        }
    }
}

#ifdef _ARM64_
static VOID
UsbStartRp1(ULONG Index, PUSB_HOST Host, PUCHAR Memory, PUCHAR Buffer)
{
    Host->Registers = (PUCHAR)(Index ? RP1_USB1 : RP1_USB0);
    Host->Xhci = TRUE;
    Host->DmaHigh = RP1_DMA_HIGH;
    Host->Memory = Memory;
    Host->MemoryAddress = (ULONG)(ULONG_PTR)Memory;
    Host->Buffer = Buffer;
    Host->BufferAddress = (ULONG)(ULONG_PTR)Buffer;
    Host->ClockRate = 1000;
    if (UsbHostInitialize(Host)) {
        UsbHosts[Index] = Host;
        UsbReady = TRUE;
        FwPrint("RP1: USB%lu ready (%u ports)\r\n", Index, Host->Xhc.Ports);
    } else {
        if (Host->Interrupt == 5) {
            // A late transition to Run must not outlive the firmware.
            XhciHalt(Host);
        }
        FwPrint("RP1: USB%lu failed at step %lu\r\n", Index, Host->Interrupt);
    }
}

BOOLEAN
UsbHaltRp1(VOID)
{
    ULONG Index;

    for (Index = 0; Index < HOST_COUNT; Index++) {
        if (UsbHosts[Index] && !XhciHalt(UsbHosts[Index])) {
            FwPrint("RP1: USB%lu halt timeout\r\n", Index);
            return FALSE;
        }
        UsbHosts[Index] = NULL;
    }
    UsbReady = FALSE;
    return TRUE;
}
#endif

static VOID
UsbScanHosts(VOID)
{
    ULONG Index;

    for (Index = 0; Index < HOST_COUNT; Index++) {
        if (UsbHosts[Index]) {
            UsbHostScan(UsbHosts[Index]);
        }
    }
}

BOOLEAN
UsbInitialize (
    VOID
    )

/*++

Routine Description:

    This routine brings up the USB host, which finds the devices behind its
    root ports: on a Raspberry Pi 4 the USB 3 host on the PCI Express link if
    there is one (the VL805 of the USB-A ports), else the OTG core, powered
    through the mailbox. If no keyboard is among the devices, it looks for one
    coming up for a while, as the console is chosen by it.

Return Value:

    TRUE if the host works, else FALSE.

--*/

{
    ULONG_PTR Registers;
    ULONG Start;

#ifdef _ARM64_
    if (FwBcm2712) {
        if (!FwRp1Ready) {
            return FALSE;
        }
        UsbStartRp1(0, &UsbHost, UsbXhciMemory, UsbBuffer);
        UsbStartRp1(1, &UsbSecond, UsbSecondMemory, UsbSecondBuffer);
    } else
#endif
    {
        if (FwBcm2711 && PcieInitialize(&Registers)) {
            UsbHost.Xhci = TRUE;
            UsbHost.Registers = (PUCHAR)Registers;
            UsbHost.Memory = UsbXhciMemory;
            UsbHost.MemoryAddress = (ULONG)UsbXhciMemory;
            UsbHost.BufferAddress = (ULONG)UsbBuffer;
        } else {
            if (MailboxSetPowerState(POWER_DEVICE_USB, TRUE) != 0) {
                FwPrint("USB: power on failed\r\n");
            }

            FwStallExecution(40 * 1000);
            UsbHost.Registers = (PUCHAR)USB_BASE;
            UsbHost.BufferAddress = MailboxPhysicalToBus((ULONG)UsbBuffer);
        }

        UsbHost.Buffer = UsbBuffer;
        UsbHost.ClockRate = 1000;
        UsbReady = UsbHostInitialize(&UsbHost);
        if (!UsbReady && UsbHost.Xhci) {
            FwPrint("USB: the xHCI failed at step %lu\r\n", UsbHost.Interrupt);
        } else if (!UsbReady) {
            FwPrint("USB: no host\r\n");
        }
        if (UsbReady) {
            UsbHosts[0] = &UsbHost;
        }
    }

    Start = FwGetMicroseconds();
    while (UsbReady && !UsbKeyboardPresent() && FwGetMicroseconds() - Start < KEYBOARD_WAIT_MS * 1000) {
        FwStallExecution(SCAN_INTERVAL_MS * 1000);
        UsbScanHosts();
    }

    UsbFindNetworkController();
    UsbScanTime = FwGetMicroseconds();
    return UsbReady;
}

BOOLEAN
UsbKeyboardPresent (
    VOID
    )
{
    ULONG Index;

    if (FwBcm2712) {
        // Keep polling for hotplug even when both port pairs start empty.
        return UsbReady;
    }

    for (Index = 0; Index < USB_MAXIMUM_HIDS; Index += 1) {
        if (UsbHost.Hids[Index].Present && (UsbHost.Hids[Index].Kinds & HID_KEYBOARD)) {
            return TRUE;
        }
    }

    return FALSE;
}

//
// Forget the keys of a keyboard that went (or whose slot a new one took):
// TRUE if it held any.
//

static BOOLEAN
UsbReleaseKeys(
    IN ULONG Index
    )
{
    ULONG Byte;
    BOOLEAN Held = FALSE;

    for (Byte = 0; Byte < USB_KEY_BYTES; Byte += 1) {
        Held |= UsbKeys[Index][Byte] != 0;
        UsbKeys[Index][Byte] = 0;
    }

    UsbMotion[Index] = 0;
    UsbButtons[Index] = 0;
    return Held;
}

// ARC's console accepts keys. Convert relative Y travel and button edges
// to single presses, with a release between consecutive movements.
static VOID
UsbMenuPointer(ULONG Index, PUSB_POINTER Pointer)
{
    ULONG Pressed = Pointer->Buttons & ~UsbButtons[Index];

    UsbButtons[Index] = Pointer->Buttons;
    if (Pressed & 3) {
        UsbMenuKey = (Pressed & 1) ? 0x28 : 0x29; // Enter or Escape
        UsbMotion[Index] = 0;
    } else if (!Pointer->Absolute) {
        UsbMotion[Index] += Pointer->Y;
        if (UsbMotion[Index] >= 48 || UsbMotion[Index] <= -48) {
            UsbMenuKey = UsbMotion[Index] > 0 ? 0x51 : 0x52;
            UsbMotion[Index] = 0;
        }
    }
}

BOOLEAN
UsbKeyboardReport (
    OUT UCHAR Report[8]
    )

/*++

Routine Description:

    This routine polls the keyboards, and the hubs if it is time to.

Arguments:

    Report - Receives a report of the boot protocol of the keys all the
        keyboards hold down: the modifiers in byte 0 and up to six keys from
        byte 2.

Return Value:

    TRUE if the keys down changed, else FALSE.

--*/

{
    UCHAR Data[USB_REPORT_LENGTH];
    UCHAR Keys[USB_KEY_BYTES];
    PUSB_HID Hid;
    PUSB_HOST Host;
    USB_POINTER Pointer;
    BOOLEAN Changed = FALSE;
    ULONG Index;
    ULONG Usage;
    ULONG Count = 2;
    LONG Length;

    if (!UsbReady) {
        return FALSE;
    }

    if (FwGetMicroseconds() - UsbScanTime >= SCAN_INTERVAL_MS * 1000) {
        UsbScanHosts();
        UsbFindNetworkController();
        UsbScanTime = FwGetMicroseconds();
    }

    if (UsbMenuKey) {
        UsbMenuKey = 0;
        goto Merge;
    }
    for (Index = 0; Index < INPUT_COUNT; Index += 1) {
        Host = UsbHosts[Index / USB_MAXIMUM_HIDS];
        if (!Host) {
            continue;
        }
        Hid = &Host->Hids[Index % USB_MAXIMUM_HIDS];
        if (!Hid->Present || Hid->Generation != UsbGeneration[Index]) {
            Changed |= UsbReleaseKeys(Index);
            UsbGeneration[Index] = Hid->Generation;
        }

        if (!Hid->Present || !(Hid->Kinds & (FwBcm2712 ? HID_KEYBOARD | HID_POINTER : HID_KEYBOARD))) {
            continue;
        }

        Length = UsbHidRead(Host, Hid, Data);
        if (FwBcm2712 && Length > 0 && (Hid->Kinds & HID_POINTER) && UsbHidPointer(Hid, Data, Length, &Pointer)) {
            UsbMenuPointer(Index, &Pointer);
            Changed |= UsbMenuKey != 0;
        }
        if (Length <= 0 || !(Hid->Kinds & HID_KEYBOARD) || !UsbHidKeys(Hid, Data, Length, Keys) ||
            memcmp(Keys, UsbKeys[Index], USB_KEY_BYTES) == 0) {
            continue;
        }

        memcpy(UsbKeys[Index], Keys, USB_KEY_BYTES);
        Changed = TRUE;
    }

    if (!Changed) {
        return FALSE;
    }

Merge:
    memset(Report, 0, 8);
    for (Usage = 0; Usage < USB_KEY_BYTES * 8; Usage += 1) {
        for (Index = 0; Index < INPUT_COUNT; Index += 1) {
            if (UsbKeys[Index][Usage / 8] & (1 << (Usage & 7))) {
                break;
            }
        }

        if (Index == INPUT_COUNT) {
            continue;
        }

        if (Usage >= 0xE0 && Usage <= 0xE7) {
            Report[0] |= 1 << (Usage - 0xE0);
        } else if (Count < 8) {
            Report[Count++] = (UCHAR)Usage;
        }
    }

    if (UsbMenuKey && Count < 8) {
        Report[Count] = UsbMenuKey;
    }
    return TRUE;
}

VOID
UsbPrintDevices (
    VOID
    )

/*++

Routine Description:

    This routine lists the USB devices for the boot menu, which redraws it
    every second: the frame interval of the core (or the version of the xHCI
    and the status registers of its root ports), then for each device the
    path of hub ports to it (0 is the hub on the root port of the core; on an
    xHCI the path starts at its root port), its vendor and product, speed and
    use, or the step of its enumeration it failed at, with the interrupts of
    the host channel (on an xHCI the type and completion code of the command
    or transfer that failed), and the counts of the reads of each of its
    keyboards and pointers. The lines of devices that went are cleared.

--*/

{
    static PCHAR Speeds[] = {"high", "full", "low", "super"};
    static ULONG LastLines;
    PUSB_DEVICE Device;
    PUSB_HID Hid;
    CHAR Path[3 * USB_MAXIMUM_DEPTH + 8];
    UCHAR Ports[USB_MAXIMUM_DEPTH + 2];
    ULONG Index;
    ULONG Parent;
    ULONG Depth;
    ULONG Length;
    ULONG Lines = 0;
    ULONG Bus;
    PUSB_HOST Host;

    if (!UsbReady) {
        return;
    }

    for (Bus = 0; Bus < HOST_COUNT; Bus++) {
        Host = UsbHosts[Bus];
        if (!Host) {
            continue;
        }
        Lines++;
        if (FwBcm2712) {
            FwPrint(" RP1 USB%lu", Bus);
        }
        if (Host->Xhci) {
            FwPrint(" USB xHCI %lx.%02lx, ports", Host->Xhc.Version >> 8, Host->Xhc.Version & 0xFF);
            for (Index = 1; Index <= Host->Xhc.Ports; Index += 1) {
                FwPrint(" %08lx", *(volatile ULONG *)(Host->Registers + Host->Xhc.Operational + XHCI_PORTSC(Index)));
            }

            FwPrint("\x9bK\r\n");
        } else {
            FwPrint(" USB frame interval %lu, %u frames in 1 ms (at reset %lu, %u)\x9bK\r\n",
                    Host->FrameInterval - 1, Host->Frames, Host->ResetFrameInterval,
                    Host->ResetFrames);
        }

        for (Index = 0; Index < USB_MAXIMUM_DEVICES; Index += 1) {
            Device = &Host->Devices[Index];
            if (!Device->Present) {
                continue;
            }

            Depth = 0;
            for (Parent = Index; Host->Devices[Parent].Parent != USB_ROOT && Depth <= USB_MAXIMUM_DEPTH;
                 Parent = Host->Devices[Parent].Parent) {
                Ports[Depth++] = Host->Devices[Parent].Port;
            }

            if (Host->Xhci) {
                Ports[Depth++] = Host->Devices[Parent].Port;
            }

            Length = sprintf(Path, "%s", Depth == 0 ? "0" : "");
            while (Depth != 0) {
                Depth -= 1;
                Length += sprintf(Path + Length, Depth != 0 ? "%u." : "%u", Ports[Depth]);
            }

            Lines += 1;
            if (Device->Stage != USB_STAGE_READY) {
                FwPrint(" USB %s: %s speed, failed at step %u (%08lx)\x9bK\r\n",
                        Path, Speeds[Device->Speed], Device->Stage, Device->Interrupt);
                continue;
            }

            FwPrint(" USB %s: %04x:%04x %s%s%s%s\x9bK\r\n", Path, Device->Vendor, Device->Product,
                    Speeds[Device->Speed], Device->Ports != 0 ? " hub" : "",
                    (Device->Kinds & HID_KEYBOARD) ? " keyboard" : "",
                    (Device->Kinds & HID_POINTER) ? " pointer" : "");
            for (Hid = Host->Hids; Hid < Host->Hids + USB_MAXIMUM_HIDS; Hid += 1) {
                if (!Hid->Present || Hid->Device != Index) {
                    continue;
                }

                Lines += 1;
                FwPrint("    interface %u: %u reports, %u naks, %u failed, %u late (%08lx)\x9bK\r\n",
                        Hid->Interface, Hid->Reports, Hid->Naks, Hid->Failures, Hid->Late,
                        Hid->LastInterrupt);
            }
        }
    }

    for (Index = Lines; Index < LastLines; Index += 1) {
        FwPrint("\x9bK\r\n");
    }

    LastLines = Lines;
}
