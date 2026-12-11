/*++

Module Name:

    mailbox.c

Abstract:

    The mailbox of the VideoCore, for the display miniport (bcmvideo.c): one property message
    sent and its answer taken, by polling. It is a file of its own because it needs the kernel's
    and the HAL's services (a buffer the VideoCore can read and write, whose bus address the
    mailbox takes; the mapping of the mailbox's registers), which a video miniport, written
    against videoprt alone, does not include.

    The mailbox is shared with the other drivers of the board that use it (sound, the SD host,
    wireless): each sends its message and waits for the answer to its own channel. They do so
    when they start; the display driver does when the mode is changed. Two at the same moment
    are not excluded by anything here.

--*/

#include <ntddk.h>
#include "..\bcmsound\piarm64.h"

#define MAILBOX_READ        0x00
#define MAILBOX_STATUS      0x18
#define MAILBOX_WRITE       0x20
#define MAILBOX_FULL        0x80000000
#define MAILBOX_EMPTY       0x40000000
#define MAILBOX_PROPERTY    8
#define MAILBOX_SUCCESS     0x80000000

#define MAILBOX_MAXIMUM_WORDS   64

typedef struct _BCM_MAILBOX {
    PUCHAR Registers;
    PULONG Buffer;
    ULONG BufferBus;
} BCM_MAILBOX, *PBCM_MAILBOX;

PVOID
BcmMailboxOpen (
    IN ULONG RegistersBase,
    IN ULONG RegistersLength
    )

/*++

Routine Description:

    Maps the registers of the mailbox and allocates the buffer of its messages.
    PASSIVE_LEVEL.

Return Value:

    The mailbox, for BcmMailboxProperty; NULL if it could not be had.

--*/

{
    PBCM_MAILBOX Mailbox;
    DEVICE_DESCRIPTION Description;
    PADAPTER_OBJECT Adapter;
    PHYSICAL_ADDRESS Address;
    PHYSICAL_ADDRESS Logical;
    ULONG MapRegisterCount;

    Mailbox = ExAllocatePoolWithTag(NonPagedPool, sizeof(BCM_MAILBOX), 'bmcB');
    if (Mailbox == NULL) {
        return NULL;
    }

    RtlZeroMemory(Mailbox, sizeof(BCM_MAILBOX));
    Address.QuadPart = RegistersBase;
    Mailbox->Registers = MmMapIoSpace(Address, RegistersLength, MmNonCached);

    //
    // The buffer: common buffer memory of the HAL, as the sound driver takes its own (its
    // logical address is the address the VideoCore knows the memory by).
    //

    RtlZeroMemory(&Description, sizeof(Description));
    Description.Version = DEVICE_DESCRIPTION_VERSION;
    Description.Master = TRUE;
    Description.Dma32BitAddresses = TRUE;
    Description.InterfaceType = Internal;
    Description.MaximumLength = PAGE_SIZE;
    Adapter = HalGetAdapter(&Description, &MapRegisterCount);
    if (Adapter != NULL) {
        Mailbox->Buffer = HalAllocateCommonBuffer(Adapter, PAGE_SIZE, &Logical, FALSE);
        Mailbox->BufferBus = Logical.LowPart;
    }

    if (Mailbox->Registers == NULL || Mailbox->Buffer == NULL) {
        if (Mailbox->Registers != NULL) {
            MmUnmapIoSpace(Mailbox->Registers, RegistersLength);
        }

        ExFreePool(Mailbox);
        return NULL;
    }

    return Mailbox;
}

BOOLEAN
BcmMailboxProperty (
    IN PVOID Context,
    IN OUT PULONG Message,
    IN ULONG Words
    )

/*++

Routine Description:

    Sends a property message (its first word its length in bytes, the tags, a zero word) and
    waits for the answer, which replaces the message. Any IRQL: it polls.

Return Value:

    TRUE if the VideoCore answered the message with success.

--*/

{
    PBCM_MAILBOX Mailbox = Context;
    ULONG Count;
    ULONG Index;

    if (Mailbox == NULL || Words > MAILBOX_MAXIMUM_WORDS) {
        return FALSE;
    }

    for (Index = 0; Index < Words; Index += 1) {
        Mailbox->Buffer[Index] = Message[Index];
    }

    __dsb(_ARM_BARRIER_SY);
    for (Count = 0; (READ_REGISTER_ULONG((PULONG)(Mailbox->Registers + MAILBOX_STATUS)) & MAILBOX_FULL) != 0; Count += 1) {
        if (Count > 100000) {
            return FALSE;
        }

        KeStallExecutionProcessor(1);
    }

    WRITE_REGISTER_ULONG((PULONG)(Mailbox->Registers + MAILBOX_WRITE), Mailbox->BufferBus | MAILBOX_PROPERTY);
    for (Count = 0; ; ) {
        while ((READ_REGISTER_ULONG((PULONG)(Mailbox->Registers + MAILBOX_STATUS)) & MAILBOX_EMPTY) != 0) {
            if (++Count > 2000000) {
                return FALSE;
            }

            KeStallExecutionProcessor(1);
        }

        if ((READ_REGISTER_ULONG((PULONG)(Mailbox->Registers + MAILBOX_READ)) & 0xF) == MAILBOX_PROPERTY) {
            break;
        }
    }

    __dsb(_ARM_BARRIER_SY);
    for (Index = 0; Index < Words; Index += 1) {
        Message[Index] = Mailbox->Buffer[Index];
    }

    return (BOOLEAN)(Message[1] == MAILBOX_SUCCESS);
}

VOID
BcmWriteDefaultMode (
    IN ULONG Width,
    IN ULONG Height,
    IN ULONG BitsPerPixel
    )

/*++

Routine Description:

    Writes a mode as the default of the display into the key of the current hardware
    profile, which is where the window manager looks first (the miniport's own key, which
    VideoPortSetRegistryParameters writes, is read only when the profile has no settings),
    unless the settings there are whole. Setup and the first logon leave a size alone there
    (800 by 600, no depth: run 56), which the window manager cannot match and answers
    with 640 by 480; Display Properties writes the depth with the size, and such a
    choice is kept. The key is that of \Device\Video0, as the
    port driver recorded it under HARDWARE\DEVICEMAP\VIDEO, below the profile; if it is
    not there, nothing is written. PASSIVE_LEVEL.

--*/

{
    static const WCHAR Machine[] = L"\\Registry\\Machine\\";
    static const WCHAR Profile[] = L"\\Registry\\Machine\\System\\CurrentControlSet\\Hardware Profiles\\Current\\";
    WCHAR DeviceBuffer[256];
    WCHAR ProfileBuffer[384];
    UNICODE_STRING DevicePath;
    UNICODE_STRING Prefix;
    RTL_QUERY_REGISTRY_TABLE Table[2];
    ULONG Tail;
    ULONG Value;

    DevicePath.Buffer = DeviceBuffer;
    DevicePath.Length = 0;
    DevicePath.MaximumLength = sizeof(DeviceBuffer) - sizeof(WCHAR);
    RtlZeroMemory(Table, sizeof(Table));
    Table[0].Flags = RTL_QUERY_REGISTRY_DIRECT | RTL_QUERY_REGISTRY_REQUIRED;
    Table[0].Name = L"\\Device\\Video0";
    Table[0].EntryContext = &DevicePath;
    if (!NT_SUCCESS(RtlQueryRegistryValues(RTL_REGISTRY_DEVICEMAP, L"VIDEO", Table, NULL, NULL))) {
        return;
    }

    RtlInitUnicodeString(&Prefix, Machine);
    if (!RtlPrefixUnicodeString(&Prefix, &DevicePath, TRUE)) {
        return;
    }

    Tail = DevicePath.Length - Prefix.Length;
    if (sizeof(Profile) + Tail > sizeof(ProfileBuffer)) {
        return;
    }

    RtlCopyMemory(ProfileBuffer, Profile, sizeof(Profile) - sizeof(WCHAR));
    RtlCopyMemory((PUCHAR)ProfileBuffer + sizeof(Profile) - sizeof(WCHAR),
                  (PUCHAR)DevicePath.Buffer + Prefix.Length,
                  Tail);
    ProfileBuffer[(sizeof(Profile) - sizeof(WCHAR) + Tail) / sizeof(WCHAR)] = 0;
    if (!NT_SUCCESS(RtlCheckRegistryKey(RTL_REGISTRY_ABSOLUTE, ProfileBuffer))) {
        return;
    }

    RtlZeroMemory(Table, sizeof(Table));
    Table[0].Flags = RTL_QUERY_REGISTRY_DIRECT | RTL_QUERY_REGISTRY_REQUIRED;
    Table[0].Name = L"DefaultSettings.BitsPerPel";
    Table[0].EntryContext = &Value;
    Value = 0;
    if (NT_SUCCESS(RtlQueryRegistryValues(RTL_REGISTRY_ABSOLUTE, ProfileBuffer, Table, NULL, NULL)) && Value != 0) {
        return;
    }

    Value = Width;
    RtlWriteRegistryValue(RTL_REGISTRY_ABSOLUTE, ProfileBuffer, L"DefaultSettings.XResolution", REG_DWORD, &Value, sizeof(ULONG));
    Value = Height;
    RtlWriteRegistryValue(RTL_REGISTRY_ABSOLUTE, ProfileBuffer, L"DefaultSettings.YResolution", REG_DWORD, &Value, sizeof(ULONG));
    Value = BitsPerPixel;
    RtlWriteRegistryValue(RTL_REGISTRY_ABSOLUTE, ProfileBuffer, L"DefaultSettings.BitsPerPel", REG_DWORD, &Value, sizeof(ULONG));
    Value = 1;
    RtlWriteRegistryValue(RTL_REGISTRY_ABSOLUTE, ProfileBuffer, L"DefaultSettings.VRefresh", REG_DWORD, &Value, sizeof(ULONG));
}
