/* x86w.exe: an x86 program on kernel32.dll and user32.dll for the ARM64 port's WOW64 test: writes C:\x86k.txt
   through kernel32, shows a message box, and appends what the box returned. */
typedef void *HANDLE; typedef unsigned long DWORD; typedef int BOOL;
__declspec(dllimport) HANDLE __stdcall CreateFileA(const char *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE);
__declspec(dllimport) BOOL __stdcall WriteFile(HANDLE, const void *, DWORD, DWORD *, void *);
__declspec(dllimport) BOOL __stdcall CloseHandle(HANDLE);
__declspec(dllimport) BOOL __stdcall FlushFileBuffers(HANDLE);
__declspec(dllimport) DWORD __stdcall GetLastError(void);
__declspec(dllimport) void __stdcall ExitProcess(unsigned);
__declspec(dllimport) int __stdcall MessageBoxA(HANDLE, const char *, const char *, unsigned);
static void put(HANDLE h, const char *s) { DWORD n = 0, w; while (s[n]) n++; WriteFile(h, s, n, &w, 0); FlushFileBuffers(h); }
static void num(HANDLE h, DWORD v) { char b[12]; int i = 10; b[11] = 0; b[10] = '\n'; do { b[--i] = (char)('0' + v % 10); v /= 10; } while (v); put(h, b + i); }
void __stdcall start(void)
{
    HANDLE h = CreateFileA("C:\\x86k.txt", 0x40000000, 1, 0, 2, 0x80, 0);
    int r;
    put(h, "kernel32: CreateFile and WriteFile work\r\n");
    r = MessageBoxA(0, "An x86 program, on Windows XP for ARM64.", "x86w.exe", 0x40);
    put(h, "user32: MessageBox returned "); num(h, (DWORD)r);
    if (!r) { put(h, "last error "); num(h, GetLastError()); }
    CloseHandle(h);
    ExitProcess(0);
}
