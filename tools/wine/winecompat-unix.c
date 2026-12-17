/*
 * winecompat-unix.c: beside winecompat.c, in an object of its own. A module of Wine that has a Unix side
 * (qcap.dll: the Video4Linux capture device) reaches it through these; here there is none, and every
 * call into it says so (STATUS_NOT_SUPPORTED), which the module takes as "no such device".
 */

typedef unsigned __int64 unixlib_handle_t;

static long __stdcall no_unix_call(unixlib_handle_t handle, unsigned int code, void *args)
{
    return (long)0xC00000BBL;   /* STATUS_NOT_SUPPORTED */
}

unixlib_handle_t __wine_unixlib_handle = 0;
long (__stdcall *__wine_unix_call_dispatcher)(unixlib_handle_t, unsigned int, void *) = no_unix_call;

long __stdcall __wine_init_unix_call(void)
{
    return (long)0xC00000BBL;
}
