/*
 * arm!32: the second x86 test program: memory, a second thread, a wait, the tick count, arithmetic of
 * 64 bits and of floating point, and an exception that the filter of the process sees. One line for each
 * step on the standard output; ends with 0 when every step did what it should.
 */
__declspec(dllimport) void *__stdcall GetStdHandle(unsigned n);
__declspec(dllimport) int __stdcall WriteFile(void *h, const void *b, unsigned n, unsigned *w, void *o);
__declspec(dllimport) void __stdcall ExitProcess(unsigned c);
__declspec(dllimport) void *__stdcall CreateThread(void *sa, unsigned stack, unsigned (__stdcall *f)(void *), void *p, unsigned flags, unsigned *id);
__declspec(dllimport) unsigned __stdcall WaitForSingleObject(void *h, unsigned ms);
__declspec(dllimport) int __stdcall CloseHandle(void *h);
__declspec(dllimport) unsigned __stdcall GetTickCount(void);
__declspec(dllimport) unsigned __stdcall GetCurrentThreadId(void);
__declspec(dllimport) void __stdcall Sleep(unsigned ms);
__declspec(dllimport) void *__stdcall SetUnhandledExceptionFilter(void *f);
__declspec(dllimport) void *__stdcall VirtualAlloc(void *a, unsigned n, unsigned type, unsigned prot);
__declspec(dllimport) int __stdcall VirtualFree(void *a, unsigned n, unsigned type);

int _fltused = 1;

static void *out;
static int failures;
static volatile unsigned shared;

static void put(const char *s)
{
    unsigned n = 0, w;
    while (s[n]) n++;
    WriteFile(out, s, n, &w, 0);
}

static void num(const char *what, unsigned v)
{
    char b[12];
    int i;
    put(what);
    for (i = 0; i < 8; i++) { unsigned d = (v >> (28 - 4 * i)) & 15; b[i] = (char)(d < 10 ? '0' + d : 'a' + d - 10); }
    b[8] = '\r'; b[9] = '\n'; b[10] = 0;
    put(b);
}

static void check(const char *what, int ok)
{
    put(what);
    put(ok ? ": ok\r\n" : ": FAILED\r\n");
    if (!ok) failures++;
}

static unsigned __stdcall worker(void *p)
{
    unsigned i;
    for (i = 0; i < 100000; i++) __sync_fetch_and_add(&shared, 1);
    return (unsigned)(unsigned long)p + 1;
}

static int __stdcall filter(void **info)
{
    unsigned *record = info[0];
    num("exception code ", record[0]);
    check("the filter saw the division by zero", record[0] == 0xC0000094);
    put(failures ? "FAILED\r\n" : "all steps ok\r\n");
    ExitProcess(failures);
    return 1;
}

void __stdcall start(void)
{
    volatile unsigned long long big = 0x123456789abcdefull;
    volatile double d = 1.5;
    volatile int zero = 0;
    unsigned char *m;
    void *t[2];
    unsigned i, t0, id;

    out = GetStdHandle((unsigned)-11);
    num("thread ", GetCurrentThreadId());

    m = VirtualAlloc(0, 0x20000, 0x3000, 4);
    check("VirtualAlloc", m != 0);
    for (i = 0; i < 0x20000; i++) m[i] = (unsigned char)(i * 7);
    for (i = 0; i < 0x20000 && m[i] == (unsigned char)(i * 7); i++) ;
    check("memory keeps its bytes", i == 0x20000);
    check("VirtualFree", VirtualFree(m, 0, 0x8000));

    check("64-bit multiply and divide", big * 3 / 7 == 0x7cd49a166e33afull);
    check("floating point", d * d + 0.25 == 2.5 && (int)(d * 100.0) == 150);

    t0 = GetTickCount();
    Sleep(300);
    i = GetTickCount() - t0;
    num("Sleep(300) took ms ", i);
    check("Sleep and the tick count", i >= 250 && i < 3000);

    t[0] = CreateThread(0, 0, worker, (void *)1, 0, &id);
    t[1] = CreateThread(0, 0, worker, (void *)2, 0, &id);
    check("CreateThread", t[0] != 0 && t[1] != 0);
    check("the threads end", WaitForSingleObject(t[0], 60000) == 0 && WaitForSingleObject(t[1], 60000) == 0);
    num("the counter of two threads ", shared);
    check("interlocked additions of two threads", shared == 200000);
    CloseHandle(t[0]);
    CloseHandle(t[1]);

    SetUnhandledExceptionFilter(filter);
    put("dividing by zero\r\n");
    i = 100 / zero;
    num("the division returned ", i);
    put("FAILED: no exception\r\n");
    ExitProcess(99);
}
