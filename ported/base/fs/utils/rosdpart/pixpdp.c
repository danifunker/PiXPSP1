/* PiXP: what ReactOS DiskPart needs that XP does not give as the program expects it (build/make-diskpart.sh):
   the memory of the heap aligned for transfers from and to a disk (PIXPDP_ALIGN), and the formatting of a
   volume through XP's fmifs.dll. pixpdp.h says why for each. */
#undef RegOpenKeyExW
#undef RegQueryValueExW
#undef RegCloseKey
#undef LoadLibraryW
#undef GetProcAddress
#undef FreeLibrary
#include <winioctl.h>
#include "fmifs/fmifs.h"
#undef RtlAllocateHeap
#undef RtlReAllocateHeap
#undef RtlFreeHeap

/* In front of each block: where the heap's own block starts, and the size asked for. */
typedef struct _PIXPDP_BLOCK { PVOID Raw; SIZE_T Size; } PIXPDP_BLOCK;

PVOID NTAPI PixpDpAllocateHeap(PVOID Heap, ULONG Flags, SIZE_T Size)
{
    PUCHAR raw; ULONG_PTR p; PIXPDP_BLOCK *b;

    raw = RtlAllocateHeap(Heap, Flags, Size + sizeof(PIXPDP_BLOCK) + PIXPDP_ALIGN);
    if (raw == NULL) return NULL;
    p = ((ULONG_PTR)raw + sizeof(PIXPDP_BLOCK) + PIXPDP_ALIGN - 1) & ~(ULONG_PTR)(PIXPDP_ALIGN - 1);
    b = (PIXPDP_BLOCK *)p - 1;
    b->Raw = raw; b->Size = Size;
    return (PVOID)p;
}

BOOLEAN NTAPI PixpDpFreeHeap(PVOID Heap, ULONG Flags, PVOID Block)
{
    if (Block == NULL) return TRUE;
    return RtlFreeHeap(Heap, Flags, ((PIXPDP_BLOCK *)Block - 1)->Raw);
}

PVOID NTAPI PixpDpReAllocateHeap(PVOID Heap, ULONG Flags, PVOID Block, SIZE_T Size)
{
    PVOID n; SIZE_T old;

    if (Block == NULL) return PixpDpAllocateHeap(Heap, Flags, Size);
    n = PixpDpAllocateHeap(Heap, Flags, Size);       /* (zeroed whole when the flags ask for it) */
    if (n == NULL) return NULL;
    old = ((PIXPDP_BLOCK *)Block - 1)->Size;
    RtlCopyMemory(n, Block, old < Size ? old : Size);
    PixpDpFreeHeap(Heap, 0, Block);
    return n;
}

/* The file systems key of ReactOS, as the program opens it; the handle given for it; the name given as the
   library of a file system, and the handle given for that. */
#define PIXPDP_IFS_KEY L"SOFTWARE\\ReactOS\\ReactOS\\CurrentVersion\\IFS"
#define PIXPDP_IFS_HANDLE ((HKEY)(ULONG_PTR)&PixpDpFileSystem)
#define PIXPDP_FS_LIBRARY L"pixpdp:format"
#define PIXPDP_FS_MODULE ((HMODULE)(ULONG_PTR)&PixpDpFormatDone)

static WCHAR PixpDpFileSystem[32];      /* the file system last asked for: what Format is to make */
static BOOLEAN PixpDpFormatDone;        /* what fmifs said at the end */
static PFMIFSCALLBACK PixpDpFormatCallback;

LONG WINAPI PixpDpRegOpenKeyExW(HKEY Key, LPCWSTR SubKey, DWORD Options, REGSAM Access, PHKEY Result)
{
    if (Key == HKEY_LOCAL_MACHINE && SubKey != NULL && _wcsicmp(SubKey, PIXPDP_IFS_KEY) == 0) {
        *Result = PIXPDP_IFS_HANDLE;
        return ERROR_SUCCESS;
    }
    return RegOpenKeyExW(Key, SubKey, Options, Access, Result);
}

LONG WINAPI PixpDpRegQueryValueExW(HKEY Key, LPCWSTR Name, LPDWORD Reserved, LPDWORD Type, LPBYTE Data, LPDWORD Size)
{
    if (Key != PIXPDP_IFS_HANDLE) return RegQueryValueExW(Key, Name, Reserved, Type, Data, Size);
    if (Name == NULL || wcslen(Name) >= sizeof(PixpDpFileSystem) / sizeof(WCHAR)) return ERROR_FILE_NOT_FOUND;
    if (Data == NULL || Size == NULL || *Size < sizeof(PIXPDP_FS_LIBRARY)) return ERROR_MORE_DATA;
    wcscpy(PixpDpFileSystem, Name);
    RtlCopyMemory(Data, PIXPDP_FS_LIBRARY, sizeof(PIXPDP_FS_LIBRARY));
    *Size = sizeof(PIXPDP_FS_LIBRARY);
    if (Type != NULL) *Type = REG_SZ;
    return ERROR_SUCCESS;
}

LONG WINAPI PixpDpRegCloseKey(HKEY Key)
{
    return Key == PIXPDP_IFS_HANDLE ? ERROR_SUCCESS : RegCloseKey(Key);
}

HMODULE WINAPI PixpDpLoadLibraryW(LPCWSTR Name)
{
    return Name != NULL && wcscmp(Name, PIXPDP_FS_LIBRARY) == 0 ? PIXPDP_FS_MODULE : LoadLibraryW(Name);
}

BOOL WINAPI PixpDpFreeLibrary(HMODULE Module)
{
    return Module == PIXPDP_FS_MODULE ? TRUE : FreeLibrary(Module);
}

static BOOLEAN NTAPI PixpDpCallback(CALLBACKCOMMAND Command, ULONG SubAction, PVOID ActionInfo)
{
    if (Command == DONE && ActionInfo != NULL) PixpDpFormatDone = *(PBOOLEAN)ActionInfo;
    return PixpDpFormatCallback != NULL ? PixpDpFormatCallback(Command, SubAction, ActionInfo) : TRUE;
}

/* Format, as a file system library of ReactOS has it (PULIB_FORMAT). DriveRoot is the volume by its name for
   the kernel, \??\Volume{...}; fmifs takes the name programs use, \\?\Volume{...}. */
static BOOLEAN NTAPI PixpDpFormat(PUNICODE_STRING DriveRoot, PFMIFSCALLBACK Callback, BOOLEAN QuickFormat,
                                  BOOLEAN BackwardCompatible, ULONG MediaType, PUNICODE_STRING Label, ULONG ClusterSize)
{
    WCHAR root[MAX_PATH]; ULONG n = DriveRoot->Length / sizeof(WCHAR);

    UNREFERENCED_PARAMETER(BackwardCompatible);
    UNREFERENCED_PARAMETER(MediaType);
    if (n == 0 || n >= MAX_PATH) return FALSE;
    RtlCopyMemory(root, DriveRoot->Buffer, n * sizeof(WCHAR)); root[n] = 0;
    if (n > 4 && root[0] == L'\\' && root[1] == L'?' && root[2] == L'?' && root[3] == L'\\') root[1] = L'\\';
    PixpDpFormatDone = FALSE; PixpDpFormatCallback = Callback;
    FormatEx(root, FMIFS_HARDDISK, PixpDpFileSystem, Label != NULL && Label->Buffer != NULL ? Label->Buffer : L"",
             QuickFormat, ClusterSize, PixpDpCallback);
    return PixpDpFormatDone;
}

FARPROC WINAPI PixpDpGetProcAddress(HMODULE Module, LPCSTR Name)
{
    if (Module != PIXPDP_FS_MODULE) return GetProcAddress(Module, Name);
    return strcmp(Name, "Format") == 0 ? (FARPROC)PixpDpFormat : NULL;
}
