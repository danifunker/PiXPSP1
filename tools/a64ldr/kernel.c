/*++

Module Name:

    kernel.c

Abstract:

    A stand-in for the kernel in the test of the ARM64 loader (run.sh): an
    image named ntoskrnl.exe that the loader loads, binds to hal.dll and
    enters as it will the kernel. It looks at what it was handed, the state
    of the processor (ARM64.md, "The loader and what it hands the kernel")
    and the loader parameter block, and reports through the serial port of
    QEMU's virt machine, which it maps in the HAL's range of addresses by
    the page tables' self map.

    It is not part of the system and never grows into the kernel.

--*/

#include "ntrtlp.h"
#include "arc.h"

#define REG_TTBR0_EL1   ARM64_SYSREG(3, 0, 2, 0, 0)
#define REG_TTBR1_EL1   ARM64_SYSREG(3, 0, 2, 0, 1)
#define REG_TCR_EL1     ARM64_SYSREG(3, 0, 2, 0, 2)
#define REG_MAIR_EL1    ARM64_SYSREG(3, 0, 10, 2, 0)
#define REG_CURRENTEL   ARM64_SYSREG(3, 0, 4, 2, 2)
#define REG_SPSEL       ARM64_SYSREG(3, 0, 4, 2, 0)
#define REG_DAIF        ARM64_SYSREG(3, 3, 4, 2, 1)

#define UART_PHYSICAL   0x09000000UI64          // the PL011 of QEMU's virt machine
#define UART_VIRTUAL    HAL_VA_START

__declspec(dllimport) ULONG HalTestValue(ULONG Seed);

static ULONG Failures;

static VOID
Put (
    CHAR c
    )
{
    volatile ULONG *Uart = (volatile ULONG *)UART_VIRTUAL;

    while (Uart[0x18 / 4] & 0x20) {
    }
    Uart[0] = (UCHAR)c;
}

static VOID
Puts (
    const CHAR *s
    )
{
    while (*s) {
        if (*s == '\n') {
            Put('\r');
        }
        Put(*s++);
    }
}

static VOID
PutHex (
    ULONGLONG v
    )
{
    LONG i;
    BOOLEAN Any = FALSE;

    for (i = 60; i >= 0; i -= 4) {
        ULONG d = (ULONG)((v >> i) & 0xf);
        if (d || Any || (i == 0)) {
            Put("0123456789abcdef"[d]);
            Any = TRUE;
        }
    }
}

static VOID
Line (
    const CHAR *Name,
    ULONGLONG Value
    )
{
    Puts("  ");
    Puts(Name);
    Puts(" ");
    PutHex(Value);
    Puts("\n");
}

static VOID
Check (
    const CHAR *What,
    BOOLEAN Ok
    )
{
    if (!Ok) {
        Failures += 1;
        Puts("  FAILED: ");
        Puts(What);
        Puts("\n");
    }
}

static const CHAR *TypeNames[] = {
    "ExceptionBlock", "SystemBlock", "Free", "Bad", "LoadedProgram", "FirmwareTemporary",
    "FirmwarePermanent", "OsloaderHeap", "OsloaderStack", "SystemCode", "HalCode", "BootDriver",
    "ConsoleInDriver", "ConsoleOutDriver", "StartupDpcStack", "StartupKernelStack",
    "StartupPanicStack", "StartupPcrPage", "StartupPdrPage", "RegistryData", "MemoryData",
    "NlsData", "SpecialMemory", "BBTMemory", "Reserve", "XIPRom", "HALCachedMemory"
};

VOID
KiSystemStartup (
    IN PLOADER_PARAMETER_BLOCK LoaderBlock
    )
{
    PHARDWARE_PTE Pte;
    HARDWARE_PTE Entry;
    PLIST_ENTRY Next;
    PMEMORY_ALLOCATION_DESCRIPTOR Md;
    PLDR_DATA_TABLE_ENTRY Module;
    ULONGLONG Pages[LoaderMaximum + 1];
    ULONGLONG Ttbr0, Ttbr1, Tcr, Mair, Root;
    ULONG_PTR Stack;
    ULONG i, Count, Modules;
    volatile ULONG *Shared;

    //
    // The serial port: one page of the HAL's range, whose page tables the
    // loader has made, through the self map.
    //

    Pte = (PHARDWARE_PTE)(PTE_BASE + ((UART_VIRTUAL >> PTI_SHIFT) & 0xfffffffffUI64) * sizeof(HARDWARE_PTE));
    *(PULONGLONG)&Entry = 0;
    Entry.Valid = 1;
    Entry.Table = 1;
    Entry.CachePolicy = UNCACHED_POLICY;
    Entry.Accessed = 1;
    Entry.PageFrameNumber = UART_PHYSICAL >> PAGE_SHIFT;
    Entry.UserNoExecute = 1;
    Entry.PrivilegedNoExecute = 1;
    Entry.Dirty = 1;
    Entry.Write = 1;
    *Pte = Entry;
    __dsb(_ARM64_BARRIER_SY);
    __isb(_ARM64_BARRIER_SY);

    Puts("\nA64LDR: start\n");

    //
    // The processor.
    //

    Ttbr0 = _ReadStatusReg(REG_TTBR0_EL1);
    Ttbr1 = _ReadStatusReg(REG_TTBR1_EL1);
    Tcr = _ReadStatusReg(REG_TCR_EL1);
    Mair = _ReadStatusReg(REG_MAIR_EL1);
    Root = (ULONGLONG)LoaderBlock->u.Arm64.PdrPage << PAGE_SHIFT;
    Stack = (ULONG_PTR)&Stack;

    Line("level", (_ReadStatusReg(REG_CURRENTEL) >> 2) & 3);
    Line("TTBR0_EL1", Ttbr0);
    Line("TTBR1_EL1", Ttbr1);
    Line("TCR_EL1", Tcr);
    Line("MAIR_EL1", Mair);
    Line("stack", Stack);
    Check("exception level 1", ((_ReadStatusReg(REG_CURRENTEL) >> 2) & 3) == 1);
    Check("SP_EL1 selected", (_ReadStatusReg(REG_SPSEL) & 1) == 1);
    Check("interrupts masked", (_ReadStatusReg(REG_DAIF) & 0x3c0) == 0x3c0);
    Check("TTBR0 is the top level table", (Ttbr0 & 0xfffffffff000UI64) == Root);
    Check("TTBR1 is its second half", (Ttbr1 & 0xffffffffffffUI64) == Root + 0x800);
    Check("47 bits and 4 KB pages each half",
          ((Tcr & 0x3f) == 17) && (((Tcr >> 16) & 0x3f) == 17) &&
          (((Tcr >> 14) & 3) == 0) && (((Tcr >> 30) & 3) == 2));
    Check("memory attributes", Mair == ARM64_MAIR_VALUE);
    Check("on the kernel stack",
          (Stack < LoaderBlock->KernelStack) && (Stack >= LoaderBlock->KernelStack - KERNEL_STACK_SIZE));
    Check("self map", ((PHARDWARE_PTE)PXE_SELFMAP)->PageFrameNumber == LoaderBlock->u.Arm64.PdrPage);

    //
    // The page of the shared data, at its address and in KSEG0.
    //

    Shared = (volatile ULONG *)KI_USER_SHARED_DATA;
    Shared[16] = 0x5aa51234;
    Check("shared data page",
          *(volatile ULONG *)(KSEG0_BASE + ((ULONGLONG)LoaderBlock->u.Arm64.PcrPage2 << PAGE_SHIFT) + 64) == 0x5aa51234);
    Shared[16] = 0;

    //
    // The import from hal.dll, bound by the loader.
    //

    Check("import of hal.dll", HalTestValue(0x1234) == 0x1234 * 3 + 1);

    //
    // The loader block.
    //

    Puts("loader block:\n");
    Line("firmware level", LoaderBlock->u.Arm64.EntryExceptionLevel);
    Line("kernel stack", LoaderBlock->KernelStack);
    Line("Prcb", LoaderBlock->Prcb);
    Line("Process", LoaderBlock->Process);
    Line("Thread", LoaderBlock->Thread);
    Line("registry base", (ULONG_PTR)LoaderBlock->RegistryBase);
    Line("registry length", LoaderBlock->RegistryLength);
    Line("PcrPage", LoaderBlock->u.Arm64.PcrPage);
    Line("PdrPage", LoaderBlock->u.Arm64.PdrPage);
    Line("EFI system table", LoaderBlock->u.Arm64.EfiSystemTable);
    Line("ACPI root", LoaderBlock->u.Arm64.AcpiRsdp);
    Line("EFI memory map", LoaderBlock->u.Arm64.EfiMemoryMap);
    Line("EFI memory map size", LoaderBlock->u.Arm64.EfiMemoryMapSize);
    Line("frame buffer", LoaderBlock->u.Arm64.FrameBufferBase);
    Line("frame buffer width", LoaderBlock->u.Arm64.FrameBufferWidth);
    Line("frame buffer height", LoaderBlock->u.Arm64.FrameBufferHeight);
    Puts("  ArcBootDeviceName "); Puts(LoaderBlock->ArcBootDeviceName ? LoaderBlock->ArcBootDeviceName : "(null)"); Puts("\n");
    Puts("  ArcHalDeviceName "); Puts(LoaderBlock->ArcHalDeviceName ? LoaderBlock->ArcHalDeviceName : "(null)"); Puts("\n");
    Puts("  NtBootPathName "); Puts(LoaderBlock->NtBootPathName ? LoaderBlock->NtBootPathName : "(null)"); Puts("\n");
    Puts("  NtHalPathName "); Puts(LoaderBlock->NtHalPathName ? LoaderBlock->NtHalPathName : "(null)"); Puts("\n");
    Puts("  LoadOptions "); Puts(LoaderBlock->LoadOptions ? LoaderBlock->LoadOptions : "(null)"); Puts("\n");

    Check("registry", (LoaderBlock->RegistryBase != NULL) && (LoaderBlock->RegistryLength != 0) &&
                      (*(PULONG)LoaderBlock->RegistryBase == 0x66676572));
    Check("ACPI root pointer", LoaderBlock->u.Arm64.AcpiRsdp != 0);
    Check("configuration tree", LoaderBlock->ConfigurationRoot != NULL);
    Check("NLS data", (LoaderBlock->NlsData != NULL) && (LoaderBlock->NlsData->AnsiCodePageData != NULL));
    Check("boot device name", LoaderBlock->ArcBootDeviceName != NULL);

    //
    // Memory.
    //

    for (i = 0; i <= LoaderMaximum; i += 1) {
        Pages[i] = 0;
    }
    Count = 0;
    for (Next = LoaderBlock->MemoryDescriptorListHead.Flink;
         Next != &LoaderBlock->MemoryDescriptorListHead;
         Next = Next->Flink) {
        Md = CONTAINING_RECORD(Next, MEMORY_ALLOCATION_DESCRIPTOR, ListEntry);
        Pages[Md->MemoryType < LoaderMaximum ? Md->MemoryType : LoaderMaximum] += Md->PageCount;
        Count += 1;
    }
    Puts("memory, in pages (");
    PutHex(Count);
    Puts(" descriptors):\n");
    for (i = 0; i < LoaderMaximum; i += 1) {
        if (Pages[i] != 0) {
            Line(i < sizeof(TypeNames) / sizeof(TypeNames[0]) ? TypeNames[i] : "?", Pages[i]);
        }
    }
    Check("free memory", Pages[LoaderFree] + Pages[LoaderFirmwareTemporary] != 0);
    Check("the kernel's own pages", Pages[LoaderSystemCode] != 0);
    Check("the HAL's pages", Pages[LoaderHalCode] != 0);

    //
    // The images.
    //

    Puts("images:\n");
    Modules = 0;
    for (Next = LoaderBlock->LoadOrderListHead.Flink;
         Next != &LoaderBlock->LoadOrderListHead;
         Next = Next->Flink) {
        Module = CONTAINING_RECORD(Next, LDR_DATA_TABLE_ENTRY, InLoadOrderLinks);
        Puts("  ");
        for (i = 0; i < Module->BaseDllName.Length / sizeof(WCHAR); i += 1) {
            Put((CHAR)Module->BaseDllName.Buffer[i]);
        }
        Puts(" at ");
        PutHex((ULONG_PTR)Module->DllBase);
        Puts(" size ");
        PutHex(Module->SizeOfImage);
        Puts("\n");
        Modules += 1;
    }
    Check("at least the kernel and the HAL", Modules >= 2);
    Module = CONTAINING_RECORD(LoaderBlock->LoadOrderListHead.Flink, LDR_DATA_TABLE_ENTRY, InLoadOrderLinks);
    Check("the first image is this one",
          ((ULONG_PTR)KiSystemStartup >= (ULONG_PTR)Module->DllBase) &&
          ((ULONG_PTR)KiSystemStartup < (ULONG_PTR)Module->DllBase + Module->SizeOfImage));

    if (Failures == 0) {
        Puts("A64LDR: PASSED\n");
    } else {
        Puts("A64LDR: FAILED\n");
    }

    for (;;) {
    }
}
