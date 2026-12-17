/* cc.exe {CLSID}...: CoCreateInstance of each class for IUnknown, in process and as a server; the results appended to C:\cc.txt */
typedef struct { unsigned long a; unsigned short b, c; unsigned char d[8]; } GUID;
typedef long HRESULT; typedef void *HANDLE; typedef unsigned short WCHAR;
__declspec(dllimport) HRESULT __stdcall CoInitialize(void *);
__declspec(dllimport) HRESULT __stdcall CoCreateInstance(const GUID *, void *, unsigned long, const GUID *, void **);
__declspec(dllimport) HRESULT __stdcall CLSIDFromString(const WCHAR *, GUID *);
__declspec(dllimport) WCHAR *__stdcall GetCommandLineW(void);
__declspec(dllimport) HANDLE __stdcall CreateFileA(const char *, unsigned long, unsigned long, void *, unsigned long, unsigned long, HANDLE);
__declspec(dllimport) unsigned long __stdcall SetFilePointer(HANDLE, long, long *, unsigned long);
__declspec(dllimport) int __stdcall WriteFile(HANDLE, const void *, unsigned long, unsigned long *, void *);
__declspec(dllimport) void __stdcall ExitProcess(unsigned);
static const GUID IID_IUnknown_ = {0, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}};
static HANDLE out;
static void put(const char *s, int n) { unsigned long w; WriteFile(out, s, n, &w, 0); }
static void hex(unsigned long v) { char b[9]; int i; for (i = 0; i < 8; i++) b[i] = "0123456789abcdef"[(v >> (28 - 4 * i)) & 15]; put(b, 8); }
void start(void)
{
    WCHAR *c = GetCommandLineW(); void *p;
    out = CreateFileA("C:\\cc.txt", 0x40000000, 1, 0, 4, 0x80, 0); SetFilePointer(out, 0, 0, 2);
    CoInitialize(0);
    while (*c && *c != ' ') c++;
    for (;;) {
        WCHAR g[40]; GUID id; int n = 0; char a[40]; HRESULT h1, h2;
        while (*c == ' ') c++; if (!*c) break;
        while (*c && *c != ' ' && n < 39) { a[n] = (char)*c; g[n++] = *c++; } g[n] = 0;
        put(a, n); put(" ", 1);
        if (CLSIDFromString(g, &id)) { put("bad\r\n", 5); continue; }
        p = 0; h1 = CoCreateInstance(&id, 0, 1, &IID_IUnknown_, &p); p = 0; h2 = CoCreateInstance(&id, 0, 4, &IID_IUnknown_, &p);
        put("inproc ", 7); hex(h1); put(" local ", 7); hex(h2); put("\r\n", 2);
    }
    ExitProcess(0);
}
