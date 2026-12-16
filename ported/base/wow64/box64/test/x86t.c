/* x86t.exe: the first x86 program of the ARM64 port's WOW64 test. ntdll.dll alone: writes C:\x86ok.txt and ends. */
typedef unsigned short WCHAR; typedef long NTSTATUS; typedef void *HANDLE; typedef unsigned long ULONG;
typedef struct { unsigned short Length, MaximumLength; WCHAR *Buffer; } UNICODE_STRING;
typedef struct { ULONG Length; HANDLE RootDirectory; UNICODE_STRING *ObjectName; ULONG Attributes; void *Sd; void *Qos; } OBJECT_ATTRIBUTES;
typedef struct { NTSTATUS Status; ULONG Information; } IO_STATUS_BLOCK;
__declspec(dllimport) NTSTATUS __stdcall NtCreateFile(HANDLE *, ULONG, OBJECT_ATTRIBUTES *, IO_STATUS_BLOCK *, void *, ULONG, ULONG, ULONG, ULONG, void *, ULONG);
__declspec(dllimport) NTSTATUS __stdcall NtWriteFile(HANDLE, HANDLE, void *, void *, IO_STATUS_BLOCK *, void *, ULONG, void *, void *);
__declspec(dllimport) NTSTATUS __stdcall NtClose(HANDLE);
__declspec(dllimport) NTSTATUS __stdcall NtTerminateProcess(HANDLE, NTSTATUS);
__declspec(dllimport) void __stdcall RtlInitUnicodeString(UNICODE_STRING *, const WCHAR *);
static const char text[] = "x86 code ran under WOW64 on ARM64\r\n";
void __stdcall start(void *peb)
{
    UNICODE_STRING n; OBJECT_ATTRIBUTES oa; IO_STATUS_BLOCK io; HANDLE h = 0; NTSTATUS s;
    RtlInitUnicodeString(&n, L"\\??\\C:\\x86ok.txt");
    oa.Length = sizeof(oa); oa.RootDirectory = 0; oa.ObjectName = &n; oa.Attributes = 0x40; oa.Sd = 0; oa.Qos = 0;
    s = NtCreateFile(&h, 0x40100000, &oa, &io, 0, 0x80, 0, 5, 0x60, 0, 0);
    if (s >= 0) { NtWriteFile(h, 0, 0, 0, &io, (void *)text, sizeof(text) - 1, 0, 0); NtClose(h); }
    NtTerminateProcess((HANDLE)-1, s >= 0 ? 0x86 : s);
}
