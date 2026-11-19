/*
 * winecompat-path.c: beside winecompat.c, in an object of its own so that only the modules that call
 * these routines take the imports they need (build/make-winelib.sh compiles every winecompat*.c).
 */

/*
 * GetFinalPathNameByHandleW (Windows Vista): the path of an open file with its links followed.
 * Not available: no path is returned (0, ERROR_CALL_NOT_IMPLEMENTED) and the buffer is left as it
 * is. LoadTypeLibEx, its one caller, has the path it opened the file by in that buffer and goes on
 * with it: a type library reached through a link is then known by the name of the link.
 */

__declspec(dllimport) void __stdcall SetLastError(unsigned long error);

unsigned long __stdcall GetFinalPathNameByHandleW(void *file, unsigned short *path, unsigned long size, unsigned long flags)
{
    SetLastError(120 /* ERROR_CALL_NOT_IMPLEMENTED */);
    return 0;
}
void *__imp_GetFinalPathNameByHandleW = (void *)GetFinalPathNameByHandleW;
