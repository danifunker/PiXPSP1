/* a64wcdk.c: for the driver build (build-sys.sh), what BazisLib calls in the kernel that XP's kernel has not:
   SecLookupWellKnownSid (ksecdd.sys of Vista on), _itoa_s and _snprintf_s (the kernel run-time of Vista on), and
   _memicmp, which the 32-bit port's ntoskrnl.exe does not export and its tree has no kernel run-time library for
   (libcntpr.lib of the ARM64 one has it) */
#include <ntddk.h>
#include <stdarg.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
/* (the GUIDs of ntddstor.h made here: a64wcd.h brings ntddstor.h in before BazisLib's initguid.cpp asks for
   them, so that source no longer makes GUID_DEVINTERFACE_VOLUME) */
#include <initguid.h>
#include <ntddstor.h>

/* (a SID: revision 1, the count of its sub-authorities, the authority in 6 bytes, the sub-authorities; the
   authorities and relative IDs those of winnt.h, the numbers of SidType those of WELL_KNOWN_SID_TYPE) */
NTSTATUS __stdcall SecLookupWellKnownSid(int SidType, PSID Sid, ULONG SidBufferSize, PULONG SidSize)
{
    UCHAR auth = 5, *p = (UCHAR *)Sid;
    ULONG sub[2], n = 1, size, i;
    switch (SidType) {
    case 0:  auth = 0; sub[0] = 0; break;                 /* Null */
    case 1:  auth = 1; sub[0] = 0; break;                 /* Everyone */
    case 11: sub[0] = 4; break;                           /* Interactive */
    case 17: sub[0] = 11; break;                          /* Authenticated Users */
    case 22: sub[0] = 18; break;                          /* LocalSystem */
    case 26: sub[0] = 32; sub[1] = 544; n = 2; break;     /* Administrators */
    case 27: sub[0] = 32; sub[1] = 545; n = 2; break;     /* Users */
    default: return STATUS_NOT_SUPPORTED;
    }
    size = 8 + 4 * n;
    if (SidSize)
        *SidSize = size;
    if (!Sid || SidBufferSize < size)
        return STATUS_BUFFER_TOO_SMALL;
    p[0] = 1;
    p[1] = (UCHAR)n;
    memset(p + 2, 0, 5);
    p[7] = auth;
    for (i = 0; i < n; i++)
        memcpy(p + 8 + 4 * i, &sub[i], 4);
    return STATUS_SUCCESS;
}

int __cdecl _itoa_s(int value, char *buffer, size_t size, int radix)
{
    char t[34];
    size_t l;
    if (!buffer || !size)
        return 22;
    _itoa(value, t, radix);
    l = strlen(t);
    if (l >= size) {
        buffer[0] = 0;
        return 34;
    }
    memcpy(buffer, t, l + 1);
    return 0;
}

int __cdecl _snprintf_s(char *buffer, size_t size, size_t count, const char *format, ...)
{
    va_list a;
    size_t n;
    int r;
    if (!buffer || !size)
        return -1;
    n = count == (size_t)-1 || count >= size ? size - 1 : count;
    va_start(a, format);
    r = _vsnprintf(buffer, n, format, a);
    va_end(a);
    if (r < 0 || (size_t)r >= n) {
        buffer[n] = 0;
        return count == (size_t)-1 ? -1 : r;
    }
    return r;
}

#ifdef _M_ARM
int __cdecl _memicmp(const void *a, const void *b, size_t n)
{
    const unsigned char *p = (const unsigned char *)a, *q = (const unsigned char *)b;
    for (; n; n--, p++, q++) {
        int x = *p >= 'A' && *p <= 'Z' ? *p + 32 : *p, y = *q >= 'A' && *q <= 'Z' ? *q + 32 : *q;
        if (x != y)
            return x - y;
    }
    return 0;
}
#endif
