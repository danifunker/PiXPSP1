/*
 * arm!32: the first x86 test program, with no C library: it writes a line to its standard output and ends
 * with 7. Built for the x86 with clang and lld (build/make-arm32test.sh), to be run on the port.
 */
__declspec(dllimport) void *__stdcall GetStdHandle(unsigned n);
__declspec(dllimport) int __stdcall WriteFile(void *h, const void *b, unsigned n, unsigned *w, void *o);
__declspec(dllimport) void __stdcall ExitProcess(unsigned c);

void __stdcall start(void)
{
    static const char text[] = "hello from x86\r\n";
    unsigned n;

    WriteFile(GetStdHandle((unsigned)-11), text, sizeof(text) - 1, &n, 0);
    ExitProcess(7);
}
