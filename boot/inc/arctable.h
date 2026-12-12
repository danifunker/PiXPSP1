/*++

Module Name:

    arctable.h

Abstract:

    The ARC configuration tree as a configuration table of EFI.

    The Raspberry Pi's firmware of ARM64 (arcfw\arm64) is an ARC firmware
    that starts the EFI loader (fwefi.c). What it knows of the board, the
    ARC configuration tree with the devices and their resources, it gives
    to the loader as a configuration table of the EFI system table: the
    tree written out flat, one record for each component, parents before
    their children, each record with how deep in the tree it is (the root
    is 0), the component, its identifier and its configuration data. The
    loader adds the components to the tree it gives the kernel
    (boot\efi\arm64\fwtree.c), where the HAL finds them as the 32-bit HAL
    does.

--*/

#ifndef _ARCTABLE_
#define _ARCTABLE_

#define ARC_TREE_TABLE_GUID \
    { 0x8c2f1f5b, 0x3b6e, 0x4d0c, 0x9a, 0x51, 0x50, 0x69, 0x58, 0x50, 0x43, 0x54 }

#define ARC_TREE_TABLE_SIGNATURE 0x54435241         // "ARCT"

typedef struct _ARC_TREE_TABLE {
    ULONG Signature;
    ULONG Length;                       // of the table with its records, in bytes
    ULONG Count;                        // the number of records
    ULONG Reserved;
} ARC_TREE_TABLE, *PARC_TREE_TABLE;

//
// A record. The identifier (IdentifierLength bytes, with its zero) and the
// configuration data (ConfigurationDataLength bytes) follow it, each filled
// up to a multiple of eight bytes.
//

typedef struct _ARC_TREE_RECORD {
    ULONG Depth;
    ULONG Class;
    ULONG Type;
    ULONG Flags;
    USHORT Version;
    USHORT Revision;
    ULONG Key;
    ULONG AffinityMask;
    ULONG ConfigurationDataLength;
    ULONG IdentifierLength;
    ULONG Reserved;
} ARC_TREE_RECORD, *PARC_TREE_RECORD;

#define ARC_TREE_ROUND(Length) (((Length) + 7) & ~7)

#endif // _ARCTABLE_
