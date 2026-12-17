/* grow.exe [DRIVE]: test for PiXPSP1: grow the partition of a volume to the end of its disk and extend the NTFS on it,
   with the calls XP itself has (IOCTL_DISK_GROW_PARTITION of the disk driver, FSCTL_EXTEND_VOLUME of NTFS). Log: C:\grow.txt */
typedef void *HANDLE; typedef unsigned long DWORD; typedef long long LL; typedef int BOOL;
__declspec(dllimport) HANDLE __stdcall CreateFileA(const char *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE);
__declspec(dllimport) BOOL __stdcall DeviceIoControl(HANDLE, DWORD, void *, DWORD, void *, DWORD, DWORD *, void *);
__declspec(dllimport) BOOL __stdcall WriteFile(HANDLE, const void *, DWORD, DWORD *, void *);
__declspec(dllimport) BOOL __stdcall CloseHandle(HANDLE);
__declspec(dllimport) DWORD __stdcall GetLastError(void);
__declspec(dllimport) char *__stdcall GetCommandLineA(void);
__declspec(dllimport) void __stdcall ExitProcess(unsigned);
static HANDLE out;
static void put(const char *s) { DWORD n = 0, w; while (s[n]) n++; WriteFile(out, s, n, &w, 0); }
static void num(const char *s, LL v) { char b[40]; int i = 38; b[39] = 0; b[38] = '\n'; if (v == 0) b[--i] = '0'; while (v > 0) { b[--i] = (char)('0' + v % 10); v /= 10; } put(s); put(" "); put(b + i); }
struct PART { LL Start, Length; DWORD Hidden, Number; unsigned char Type, Boot, Recognized, Rewrite; };
struct GROW { DWORD Number; DWORD pad; LL Bytes; };
void start(void)
{
    char vol[] = "\\\\.\\D:"; char *c = GetCommandLineA(); HANDLE d, v; struct PART p; struct GROW g; LL disk = 0, sectors; DWORD n; char geo[64];
    while (*c && *c != ' ') c++; while (*c == ' ') c++; if (*c) vol[4] = *c;
    out = CreateFileA("C:\\grow.txt", 0x40000000, 1, 0, 2, 0x80, 0);
    put("volume "); put(vol + 4); put("\n");
    v = CreateFileA(vol, 0xC0000000, 3, 0, 3, 0, 0);
    if (v == (HANDLE)-1) { num("open volume: error", GetLastError()); ExitProcess(1); }
    if (!DeviceIoControl(v, 0x74004, 0, 0, &p, sizeof(p), &n, 0)) { num("partition info: error", GetLastError()); ExitProcess(1); }
    num("partition number", p.Number); num("start", p.Start); num("length", p.Length);
    d = CreateFileA("\\\\.\\PhysicalDrive0", 0xC0000000, 3, 0, 3, 0, 0);
    if (d == (HANDLE)-1) { num("open disk: error", GetLastError()); ExitProcess(1); }
    if (!DeviceIoControl(d, 0x7C0C8, 0, 0, geo, sizeof(geo), &n, 0)) num("update drive size: error (not fatal)", GetLastError());
    if (!DeviceIoControl(d, 0x7405C, 0, 0, &disk, sizeof(disk), &n, 0)) { num("disk length: error", GetLastError()); ExitProcess(1); }
    num("disk length", disk);
    g.Number = p.Number; g.pad = 0; g.Bytes = disk - (p.Start + p.Length);
    num("free after the partition", g.Bytes);
    if (g.Bytes < 16 * 1024 * 1024) { put("nothing worth growing\n"); ExitProcess(0); }
    if (!DeviceIoControl(d, 0x7C0D0, &g, sizeof(g), 0, 0, &n, 0)) { num("IOCTL_DISK_GROW_PARTITION: error", GetLastError()); ExitProcess(2); }
    put("IOCTL_DISK_GROW_PARTITION: done\n");
    if (!DeviceIoControl(v, 0x74004, 0, 0, &p, sizeof(p), &n, 0)) { num("partition info again: error", GetLastError()); ExitProcess(2); }
    num("length now", p.Length);
    sectors = p.Length / 512;   /* of the partition: NTFS keeps the last for the copy of the boot sector */
    if (!DeviceIoControl(v, 0x900F0, &sectors, sizeof(sectors), 0, 0, &n, 0)) { num("FSCTL_EXTEND_VOLUME: error", GetLastError()); ExitProcess(3); }
    num("FSCTL_EXTEND_VOLUME: done, sectors", sectors);
    CloseHandle(v); CloseHandle(d); CloseHandle(out); ExitProcess(0);
}
