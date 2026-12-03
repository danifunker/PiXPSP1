/*++

Module Name:

    win.c

Abstract:

    arm!32 (arm32p.h): the window manager and the two user32.dll.

    win32k keeps the addresses of the client side's window procedures and dispatch routines once
    for the whole system (SERVERINFO: apfnClientA, apfnClientW, apfnClientWorker), from the first
    user32.dll that names them, that of csrss; it counts on user32.dll being at one address in
    every process. It hands those addresses out again: in the callbacks to user mode (the routine
    to call), as the window procedure of the system's classes, in the shared information that
    user32.dll reads. In a process of the x86 side they are addresses of this machine's
    user32.dll, which is not there, and the x86 user32.dll calls them.

    WoW64 converts each callback's message for this (wow64win, thousands of lines made from the
    headers). Here the addresses themselves are taught to the x86 processor: a transfer of x86 code to an entry of the
    kernel's goes to the same entry of the x86 user32's (Arm32CpuAddAlternate).

    Only the user32.dll of csrss names its tables to the kernel, so the tables of both are found
    in their images by what they hold: DefWindowProc at the second, fifth, sixth and seventh place
    and DefDlgProc at the eleventh (clinit.c: pfnClientA, pfnClientW), both exported; the worker
    table follows the second. The x86 user32.dll is in the process; this machine's is mapped for
    the look, and its addresses taken as for the address it is linked for, where every process of
    this machine has it. This is done at the first service of win32k the process asks for.

--*/

#include "arm32p.h"


#define A32_PFNCLIENT_ENTRIES 22            // PFNCLIENT of ntuser\inc\user.h
#define A32_PFNWORKER_MAXIMUM 16


static
PULONG
A32FindClientTable (
    PVOID User32,
    ULONG DefWindowProc,
    ULONG DefDlgProc
    )
{
    PIMAGE_NT_HEADERS Nt = RtlImageNtHeader(User32);
    PULONG Words = (PULONG)User32;
    ULONG Count = Nt->OptionalHeader.SizeOfImage / sizeof(ULONG);
    MEMORY_BASIC_INFORMATION Info;
    ULONG i, End = 0;

    for (i = 0x400; i + A32_PFNCLIENT_ENTRIES < Count; i += 1) {
        if (i >= End) {

            //
            // (a part of the image that cannot be read is stepped over)
            //

            if (!NT_SUCCESS(NtQueryVirtualMemory(NtCurrentProcess(), &Words[i], MemoryBasicInformation, &Info, sizeof(Info), NULL))) {
                return NULL;
            }
            End = (ULONG)(((ULONG_PTR)Info.BaseAddress + Info.RegionSize - (ULONG_PTR)User32) / sizeof(ULONG));
            if (Info.State != MEM_COMMIT || (Info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0) {
                i = End - 1;
                continue;
            }
            if (End > A32_PFNCLIENT_ENTRIES) {
                End -= A32_PFNCLIENT_ENTRIES;
            }
        }

        if (Words[i + 1] == DefWindowProc && Words[i + 4] == DefWindowProc && Words[i + 5] == DefWindowProc &&
            Words[i + 6] == DefWindowProc && Words[i + 10] == DefDlgProc) {
            return &Words[i];
        }
    }

    return NULL;
}

BOOLEAN A32WindowsMapped;

VOID
A32MapClientRoutines (
    VOID
    )
{
    static UNICODE_STRING User32Name = RTL_CONSTANT_STRING(L"user32.dll");
    static UNICODE_STRING NativeName = RTL_CONSTANT_STRING(L"\\SystemRoot\\system32\\user32.dll");
    PPEB_LDR_DATA Ldr = NtCurrentPeb()->Ldr;
    PLIST_ENTRY Next;
    PLDR_DATA_TABLE_ENTRY Entry;
    OBJECT_ATTRIBUTES Obja;
    IO_STATUS_BLOCK Iosb;
    HANDLE File, Section;
    PVOID User32 = NULL;
    PVOID Native = NULL;
    SIZE_T ViewSize = 0;
    PULONG X86A, X86W, ArmA, ArmW;
    ULONG Low, High, Delta;
    ULONG j = 0;
    NTSTATUS Status;

    A32WindowsMapped = TRUE;

    for (Next = Ldr->InLoadOrderModuleList.Flink; Next != &Ldr->InLoadOrderModuleList; Next = Next->Flink) {
        Entry = CONTAINING_RECORD(Next, LDR_DATA_TABLE_ENTRY, InLoadOrderLinks);
        if (RtlEqualUnicodeString(&Entry->BaseDllName, &User32Name, TRUE)) {
            User32 = Entry->DllBase;
            break;
        }
    }

    if (User32 == NULL) {
        return;
    }

    InitializeObjectAttributes(&Obja, &NativeName, OBJ_CASE_INSENSITIVE, NULL, NULL);
    Status = NtOpenFile(&File, FILE_EXECUTE | FILE_READ_DATA | SYNCHRONIZE, &Obja, &Iosb, FILE_SHARE_READ | FILE_SHARE_DELETE,
                        FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE);
    if (NT_SUCCESS(Status)) {
        Status = NtCreateSection(&Section, SECTION_ALL_ACCESS, NULL, NULL, PAGE_EXECUTE, SEC_IMAGE, File);
        NtClose(File);
        if (NT_SUCCESS(Status)) {
            Status = NtMapViewOfSection(Section, NtCurrentProcess(), &Native, 0, 0, NULL, &ViewSize, ViewShare, 0,
                                        PAGE_READWRITE);
            NtClose(Section);
        }
    }

    if (!NT_SUCCESS(Status) || Native == NULL) {
        A32Log(1, "arm32: user32.dll of this machine cannot be mapped (%08x)\n", Status);
        return;
    }

    //
    // What an address of the mapped image is when the image is where it is linked for.
    //

    Delta = RtlImageNtHeader(Native)->OptionalHeader.ImageBase - (ULONG)(ULONG_PTR)Native;

    X86A = A32FindClientTable(User32, (ULONG)(ULONG_PTR)A32GetExport(User32, "DefWindowProcA"),
                              (ULONG)(ULONG_PTR)A32GetExport(User32, "DefDlgProcA"));
    X86W = A32FindClientTable(User32, (ULONG)(ULONG_PTR)A32GetExport(User32, "DefWindowProcW"),
                              (ULONG)(ULONG_PTR)A32GetExport(User32, "DefDlgProcW"));
    ArmA = A32FindClientTable(Native, (ULONG)(ULONG_PTR)A32GetExport(Native, "DefWindowProcA") + Delta,
                              (ULONG)(ULONG_PTR)A32GetExport(Native, "DefDlgProcA") + Delta);
    ArmW = A32FindClientTable(Native, (ULONG)(ULONG_PTR)A32GetExport(Native, "DefWindowProcW") + Delta,
                              (ULONG)(ULONG_PTR)A32GetExport(Native, "DefDlgProcW") + Delta);

    if (X86A == NULL || X86W == NULL || ArmA == NULL || ArmW == NULL) {
        A32Log(1, "arm32: the client routines were not found (x86 user32 %p: %p %p; this machine's %p: %p %p)\n", User32,
               X86A, X86W, Native, ArmA, ArmW);
    } else {
        for (j = 0; j < A32_PFNCLIENT_ENTRIES; j += 1) {
            Arm32CpuAddAlternate(ArmA[j], X86A[j]);
            Arm32CpuAddAlternate(ArmW[j], X86W[j]);
        }

        Low = (ULONG)(ULONG_PTR)User32;
        High = Low + RtlImageNtHeader(User32)->OptionalHeader.SizeOfImage;
        ArmW += A32_PFNCLIENT_ENTRIES;
        X86W += A32_PFNCLIENT_ENTRIES;
        for (j = 0; j < A32_PFNWORKER_MAXIMUM; j += 1) {
            if (!(ArmW[j] & 1) || ((ArmW[j] ^ ArmW[-1]) & 0xFF000000) != 0 || X86W[j] < Low || X86W[j] >= High) {
                break;
            }
            Arm32CpuAddAlternate(ArmW[j], X86W[j]);
        }

        A32Log(1, "arm32: the client routines of user32.dll: x86 at %p, this machine's linked for %08x; %u worker routines\n",
               User32, RtlImageNtHeader(Native)->OptionalHeader.ImageBase, j);
    }

    NtUnmapViewOfSection(NtCurrentProcess(), Native);
}

VOID
A32InitWindows (
    VOID
    )
{
}

//
// The user API hook: themes.
//
// The theme service registers uxtheme.dll with win32k as the "user API hook": every process loads
// the DLL when it first makes a window, and user32.dll calls an initialization routine in it, by
// which uxtheme takes over the drawing of frames, scroll bars and the standard controls. The
// routine is registered as an offset in the DLL, the one of this machine's uxtheme.dll; the x86
// uxtheme.dll of an x86 process has its routine elsewhere, and does not export it.
//
// For a process of the x86 side win32k sends the offset 1 (ntuser\kernel\libmgmt.c): the x86
// user32.dll then calls the address after the first byte of the DLL's header, which is no code,
// and that address is made to stand for the routine. The routine is found in the x86 image when
// it is mapped: it is the one argument the image gives to RegisterUserApiHook of user32.dll
// besides its own handle ("push offset routine; push handle; call [RegisterUserApiHook]").
//

VOID
A32ImageMapped (
    PVOID Base
    )

/*++

    An x86 image was mapped as an image (thunk.c: NtMapViewOfSection); it is not relocated yet,
    its addresses are those for the base it is linked for.

--*/

{
    PIMAGE_NT_HEADERS Nt = RtlImageNtHeader(Base);
    PIMAGE_IMPORT_DESCRIPTOR Import;
    PIMAGE_SECTION_HEADER Section;
    PIMAGE_THUNK_DATA Names;
    PIMAGE_IMPORT_BY_NAME ByName;
    ULONG Rva, Size, Preferred, Slot = 0;
    ULONG i, j, k;
    PUCHAR Code;

    if (Nt == NULL || Nt->FileHeader.Machine != IMAGE_FILE_MACHINE_I386) {
        return;
    }

    Preferred = Nt->OptionalHeader.ImageBase;
    Rva = Nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    Size = Nt->OptionalHeader.SizeOfImage;
    if (Rva == 0 || Rva >= Size) {
        return;
    }

    for (Import = (PIMAGE_IMPORT_DESCRIPTOR)((PUCHAR)Base + Rva); Import->Name != 0 && Slot == 0; Import += 1) {
        if (Import->Name >= Size || _stricmp((PCHAR)Base + Import->Name, "user32.dll") != 0 ||
            Import->OriginalFirstThunk == 0 || Import->OriginalFirstThunk >= Size) {
            continue;
        }

        Names = (PIMAGE_THUNK_DATA)((PUCHAR)Base + Import->OriginalFirstThunk);
        for (i = 0; Names[i].u1.AddressOfData != 0; i += 1) {
            if (IMAGE_SNAP_BY_ORDINAL(Names[i].u1.Ordinal) || (ULONG)Names[i].u1.AddressOfData >= Size) {
                continue;
            }
            ByName = (PIMAGE_IMPORT_BY_NAME)((PUCHAR)Base + (ULONG)Names[i].u1.AddressOfData);
            if (strcmp((PCHAR)ByName->Name, "RegisterUserApiHook") == 0) {
                Slot = Preferred + Import->FirstThunk + i * sizeof(ULONG);
                break;
            }
        }
    }

    if (Slot == 0) {
        return;
    }

    Section = IMAGE_FIRST_SECTION(Nt);
    for (i = 0; i < Nt->FileHeader.NumberOfSections; i += 1) {
        if (!(Section[i].Characteristics & IMAGE_SCN_MEM_EXECUTE)) {
            continue;
        }

        Code = (PUCHAR)Base + Section[i].VirtualAddress;
        for (j = 16; j + 6 <= Section[i].Misc.VirtualSize; j += 1) {
            if (Code[j] != 0xFF || Code[j + 1] != 0x15 || *(ULONG UNALIGNED *)(Code + j + 2) != Slot) {
                continue;
            }

            //
            // The call; the routine is pushed a few instructions before it.
            //

            for (k = 5; k <= 16; k += 1) {
                ULONG Routine = *(ULONG UNALIGNED *)(Code + j - k + 1);

                if (Code[j - k] == 0x68 && Routine > Preferred && Routine < Preferred + Size) {
                    Routine = Routine - Preferred + (ULONG)(ULONG_PTR)Base;
                    Arm32CpuAddAlternate((ULONG)(ULONG_PTR)Base + 1, Routine);
                    A32Log(1, "arm32: the user API hook of the image at %p: its routine is at %08x\n", Base, Routine);
                    return;
                }
            }
        }
    }
}
