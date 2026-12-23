/*++

Module Name:

    fwtree.c

Abstract:

    The firmware's ARC configuration tree in the tree the loader gives the
    kernel.

    The Raspberry Pi's firmware of ARM64 is an ARC firmware with an EFI
    face (arcfw\arm64\fwefi.c). It describes the devices of the board in
    its configuration tree, as on the 32-bit port, and hands the tree over
    as a configuration table of EFI (boot\inc\arctable.h). Here its
    components are added to the loader's own tree (arctree.c), under the
    root and before what the loader put there: the kernel writes them to
    the hardware description of the registry, and the HAL enumerates the
    board's devices from them (hals\halarm64\halpnp.c). First, because
    the drivers of the board read the description of their devices on the
    first bus of the description (MultifunctionAdapter\0), which the
    firmware's bus is on the 32-bit port.

    Not added: the disk controllers and the disks, which the loader's tree
    has under the names the loader opens them by, and the processors and
    their caches, which the kernel describes itself. The root of the tree
    takes the identifier of the firmware's root: the name of the board.

    Firmware of another kind has no such table, and nothing is done.

--*/

#include "bldr.h"
#include "bootarm64.h"
#include "efi.h"
#include "efip.h"
#include "arctable.h"
#include "extern.h"

EFI_STATUS
GetSystemConfigurationTable (
    IN EFI_GUID *TableGuid,
    IN OUT VOID **Table
    );

//
// How deep a tree may be.
//

#define FWTREE_DEPTH 8


static
PCONFIGURATION_COMPONENT_DATA
BlArm64AddComponent (
    IN PCONFIGURATION_COMPONENT_DATA Parent,
    IN CONFIGURATION_CLASS Class,
    IN CONFIGURATION_TYPE Type,
    IN PCHAR Identifier
    )

/*++

Routine Description:

    Adds a component with an identifier and no configuration data as the
    last child of a component of the loader's tree.

Return Value:

    The component, or NULL.

--*/

{
    PCONFIGURATION_COMPONENT_DATA Entry;
    PCONFIGURATION_COMPONENT_DATA *Link;
    ULONG Length = (ULONG)strlen(Identifier) + 1;
    PCHAR String;

    Entry = (PCONFIGURATION_COMPONENT_DATA)BlAllocateHeap(sizeof(CONFIGURATION_COMPONENT_DATA));
    String = (PCHAR)BlAllocateHeap(Length);
    if ((Entry == NULL) || (String == NULL)) {
        return NULL;
    }

    RtlZeroMemory(Entry, sizeof(CONFIGURATION_COMPONENT_DATA));
    RtlCopyMemory(String, Identifier, Length);
    Entry->ComponentEntry.Class = Class;
    Entry->ComponentEntry.Type = Type;
    Entry->ComponentEntry.Identifier = String;
    Entry->ComponentEntry.IdentifierLength = Length;
    Entry->ComponentEntry.AffinityMask = 0xFFFFFFFF;
    Entry->Parent = Parent;
    Link = &Parent->Child;
    while (*Link != NULL) {
        Link = &(*Link)->Sibling;
    }

    *Link = Entry;
    return Entry;
}

VOID
BlArm64FirmwareTree (
    IN PCONFIGURATION_COMPONENT_DATA Root
    )

/*++

Routine Description:

    Adds the components of the firmware's configuration tree to the
    loader's.

Arguments:

    Root - the root of the loader's tree.

--*/

{
    EFI_GUID TableGuid = ARC_TREE_TABLE_GUID;
    PCONFIGURATION_COMPONENT_DATA Last[FWTREE_DEPTH];
    PCONFIGURATION_COMPONENT_DATA Entry;
    PCONFIGURATION_COMPONENT_DATA Parent;
    PCONFIGURATION_COMPONENT_DATA *Link;
    PCONFIGURATION_COMPONENT_DATA *Front = &Root->Child;
    PCONFIGURATION_COMPONENT Component;
    PARC_TREE_TABLE Table = NULL;
    PARC_TREE_RECORD Record;
    PUCHAR Identifier;
    PUCHAR Data;
    PCHAR String;
    ULONG Offset;
    ULONG Length;
    ULONG Index;

    FlipToPhysical();
    if (EFI_ERROR(GetSystemConfigurationTable(&TableGuid, &Table))) {
        Table = NULL;
    }
    FlipToVirtual();

    if ((Table == NULL) || (Table->Signature != ARC_TREE_TABLE_SIGNATURE)) {

        //
        // No tree of the firmware's: a machine with standard firmware (a
        // virtual machine). Its keyboard and its pointer are USB devices,
        // and the port's keyboard port driver has those of an xHCI; text
        // setup takes the type of the keyboard from a keyboard peripheral
        // of the hardware description where no driver of XP's reports one,
        // and stopped for want of it ("Setup cannot continue until it
        // knows the type of your keyboard", 2026-12-23). The names are those
        // the firmware of a Raspberry Pi gives ([Map.Keyboard], [Map.Mouse]
        // of txtsetup.sif).
        //

        Parent = BlArm64AddComponent(Root, AdapterClass, MultiFunctionAdapter, "USB");
        if (Parent != NULL) {
            Entry = BlArm64AddComponent(Parent, ControllerClass, KeyboardController, "USB");
            if (Entry != NULL) {
                BlArm64AddComponent(Entry, PeripheralClass, KeyboardPeripheral, "USB KEYBOARD");
            }

            Entry = BlArm64AddComponent(Parent, ControllerClass, PointerController, "USB");
            if (Entry != NULL) {
                BlArm64AddComponent(Entry, PeripheralClass, PointerPeripheral, "USB MOUSE");
            }
        }

        return;
    }

    RtlZeroMemory(Last, sizeof(Last));
    Offset = sizeof(ARC_TREE_TABLE);
    for (Index = 0; Index < Table->Count; Index += 1) {
        if (Offset + sizeof(ARC_TREE_RECORD) > Table->Length) {
            break;
        }
        Record = (PARC_TREE_RECORD)((PUCHAR)Table + Offset);
        Length = sizeof(ARC_TREE_RECORD) +
                 ARC_TREE_ROUND(Record->IdentifierLength) +
                 ARC_TREE_ROUND(Record->ConfigurationDataLength);
        if ((Length > Table->Length - Offset) || (Record->Depth >= FWTREE_DEPTH)) {
            break;
        }
        Offset += Length;
        Identifier = (PUCHAR)(Record + 1);
        Data = Identifier + ARC_TREE_ROUND(Record->IdentifierLength);

        //
        // The root: its identifier is the root's.
        //

        if (Record->Depth == 0) {
            Last[0] = Root;
            if (Record->IdentifierLength != 0) {
                String = (PCHAR)BlAllocateHeap(Record->IdentifierLength + 1);
                if (String != NULL) {
                    RtlCopyMemory(String, Identifier, Record->IdentifierLength);
                    String[Record->IdentifierLength] = 0;
                    Root->ComponentEntry.Identifier = String;
                    Root->ComponentEntry.IdentifierLength = Record->IdentifierLength;
                }
            }
            continue;
        }

        //
        // A component whose parent was left out is left out, and so are
        // the disks and the processors.
        //

        Parent = Last[Record->Depth - 1];
        Last[Record->Depth] = NULL;
        if ((Parent == NULL) ||
            (Record->Class == ProcessorClass) ||
            (Record->Class == CacheClass) ||
            (Record->Type == DiskController) ||
            (Record->Type == DiskPeripheral) ||
            (Record->Type == FloppyDiskPeripheral)) {
            continue;
        }

        Entry = (PCONFIGURATION_COMPONENT_DATA)BlAllocateHeap(sizeof(CONFIGURATION_COMPONENT_DATA));
        if (Entry == NULL) {
            break;
        }
        RtlZeroMemory(Entry, sizeof(CONFIGURATION_COMPONENT_DATA));

        Component = &Entry->ComponentEntry;
        Component->Class = (CONFIGURATION_CLASS)Record->Class;
        Component->Type = (CONFIGURATION_TYPE)Record->Type;
        RtlCopyMemory(&Component->Flags, &Record->Flags, sizeof(ULONG));
        Component->Version = Record->Version;
        Component->Revision = Record->Revision;
        Component->Key = Record->Key;
        Component->AffinityMask = Record->AffinityMask;

        if (Record->IdentifierLength != 0) {
            String = (PCHAR)BlAllocateHeap(Record->IdentifierLength + 1);
            if (String != NULL) {
                RtlCopyMemory(String, Identifier, Record->IdentifierLength);
                String[Record->IdentifierLength] = 0;
                Component->Identifier = String;
                Component->IdentifierLength = Record->IdentifierLength;
            }
        }

        if (Record->ConfigurationDataLength != 0) {
            Entry->ConfigurationData = BlAllocateHeap(Record->ConfigurationDataLength);
            if (Entry->ConfigurationData != NULL) {
                RtlCopyMemory(Entry->ConfigurationData, Data, Record->ConfigurationDataLength);
                Component->ConfigurationDataLength = Record->ConfigurationDataLength;
            }
        }

        //
        // A child of the root goes before the loader's own, after those of
        // the firmware that are there; any other is the last of its
        // parent's children.
        //

        Entry->Parent = Parent;
        if (Record->Depth == 1) {
            Entry->Sibling = *Front;
            *Front = Entry;
            Front = &Entry->Sibling;
        } else {
            Link = &Parent->Child;
            while (*Link != NULL) {
                Link = &(*Link)->Sibling;
            }
            *Link = Entry;
        }
        Last[Record->Depth] = Entry;
    }
}
