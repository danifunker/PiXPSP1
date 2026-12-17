/*
 * winecompat-wsh.c: beside winecompat.c, in an object of its own. Routines of Windows after XP that the
 * Windows Script Host modules of Wine call: wshom.ocx (WScript.Shell: RegRead and RegWrite) and scrrun.dll
 * (the FileSystemObject: MoveFolder).
 */

#include <stddef.h>
typedef unsigned short wchar;
__declspec(dllimport) long __stdcall RegOpenKeyExW(void *key, const wchar *subkey, unsigned long options, unsigned long access, void **result);
__declspec(dllimport) long __stdcall RegCreateKeyExW(void *key, const wchar *subkey, unsigned long reserved, wchar *cls, unsigned long options,
                                                     unsigned long access, void *sa, void **result, unsigned long *disposition);
__declspec(dllimport) long __stdcall RegQueryValueExW(void *key, const wchar *value, unsigned long *reserved, unsigned long *type, unsigned char *data, unsigned long *size);
__declspec(dllimport) long __stdcall RegSetValueExW(void *key, const wchar *value, unsigned long reserved, unsigned long type, const unsigned char *data, unsigned long size);
__declspec(dllimport) long __stdcall RegCloseKey(void *key);
__declspec(dllimport) void *__stdcall LocalAlloc(unsigned int flags, size_t bytes);

/*
 * RegGetValueW: the value of a key, or of a key below it, of one of the types the flags allow (RRF_RT_*:
 * the bit of a type is 1 << type + 1, up to REG_QWORD; RRF_RT_ANY all of them). A string is returned ended
 * by a null, as the routine promises, where the buffer has the room.
 */
long __stdcall RegGetValueW(void *key, const wchar *subkey, const wchar *value, unsigned long flags, unsigned long *type,
                            void *data, unsigned long *size)
{
    void *opened = 0;
    unsigned long kind = 0, given = size ? *size : 0, got = given;
    long ret;

    if (data && !size) return 87;                                   /* ERROR_INVALID_PARAMETER */
    if (subkey && subkey[0]) {
        ret = RegOpenKeyExW(key, subkey, 0, 0x0001 /* KEY_QUERY_VALUE */, &opened);
        if (ret) return ret;
        key = opened;
    }
    ret = RegQueryValueExW(key, value, 0, &kind, (unsigned char *)data, size ? &got : 0);
    if (opened) RegCloseKey(opened);
    if (ret && ret != 234 /* ERROR_MORE_DATA */) return ret;
    if (kind <= 11 && (flags & 0xffff) && !((flags & 0xffff) & (1ul << (kind + 1))) && (flags & 0xffff) != 0xffff)
        return 1630;                                                /* ERROR_UNSUPPORTED_TYPE */
    if ((kind == 1 || kind == 2 || kind == 7) && !ret) {            /* REG_SZ, REG_EXPAND_SZ, REG_MULTI_SZ */
        wchar *text = (wchar *)data;
        unsigned long chars = got / sizeof(wchar);
        if (!chars || !text || text[chars - 1]) {
            if (text && got + sizeof(wchar) <= given) text[chars] = 0;
            else if (text) ret = 234;
            got += sizeof(wchar);
        }
    }
    if (type) *type = kind;
    if (size) *size = got;
    return ret;
}
void *__imp_RegGetValueW = (void *)RegGetValueW;

/*
 * RegSetKeyValueW: a value set in a key or in a key below it, which is made when it is not there.
 */
long __stdcall RegSetKeyValueW(void *key, const wchar *subkey, const wchar *value, unsigned long type, const void *data, unsigned long size)
{
    void *opened = 0;
    long ret;

    if (subkey && subkey[0]) {
        ret = RegCreateKeyExW(key, subkey, 0, 0, 0, 0x0002 /* KEY_SET_VALUE */, 0, &opened, 0);
        if (ret) return ret;
        key = opened;
    }
    ret = RegSetValueExW(key, value, 0, type, (const unsigned char *)data, size);
    if (opened) RegCloseKey(opened);
    return ret;
}
void *__imp_RegSetKeyValueW = (void *)RegSetKeyValueW;

/*
 * PathAllocCombine: two paths joined into a string of LocalAlloc. The second alone when it is a whole path
 * (a drive or two backslashes at its start), else the first, a backslash where it does not end in one, and
 * the second. The segments are not normalized: scrrun.dll asks for that (PATHCCH_DO_NOT_NORMALIZE_SEGMENTS).
 */
long __stdcall PathAllocCombine(const wchar *first, const wchar *second, unsigned long flags, wchar **out)
{
    unsigned long a = 0, b = 0, n = 0, i;
    int whole;
    wchar *p;

    if (!out) return 0x80070057;                                    /* E_INVALIDARG */
    *out = 0;
    if (!first && !second) return 0x80070057;
    if (second) while (second[b]) b++;
    whole = second && ((b >= 2 && second[1] == ':') || (b >= 2 && second[0] == '\\' && second[1] == '\\'));
    if (first && !whole) while (first[a]) a++;
    p = (wchar *)LocalAlloc(0x40 /* LPTR */, (a + b + 2) * sizeof(wchar));
    if (!p) return 0x8007000e;                                      /* E_OUTOFMEMORY */
    for (i = 0; i < a; i++) p[n++] = first[i];
    if (a && b && p[n - 1] != '\\' && second[0] != '\\') p[n++] = '\\';
    for (i = (a && b && p[n - 1] == '\\' && second[0] == '\\') ? 1 : 0; i < b; i++) p[n++] = second[i];
    p[n] = 0;
    *out = p;
    return 0;
}
void *__imp_PathAllocCombine = (void *)PathAllocCombine;

/*
 * RegDeleteTreeW (scrobj.dll, when a script component is unregistered): the keys below a key, or below a
 * key under it, and its values. The key itself stays when no subkey is named, as the routine has it.
 */
__declspec(dllimport) long __stdcall RegEnumKeyExW(void *key, unsigned long index, wchar *name, unsigned long *len, unsigned long *reserved,
                                                   wchar *cls, unsigned long *clslen, void *time);
__declspec(dllimport) long __stdcall RegEnumValueW(void *key, unsigned long index, wchar *name, unsigned long *len, unsigned long *reserved,
                                                   unsigned long *type, unsigned char *data, unsigned long *size);
__declspec(dllimport) long __stdcall RegDeleteKeyW(void *key, const wchar *subkey);
__declspec(dllimport) long __stdcall RegDeleteValueW(void *key, const wchar *value);

long __stdcall RegDeleteTreeW(void *key, const wchar *subkey)
{
    void *opened = 0, *parent = key;
    wchar name[256];
    unsigned long len;
    long ret = 0;

    if (subkey && subkey[0]) {
        ret = RegOpenKeyExW(key, subkey, 0, 0x0001 | 0x0002 | 0x0008 | 0x00010000 /* query, set, enumerate, DELETE */, &opened);
        if (ret) return ret;
        key = opened;
    }
    for (;;) {
        len = 256;
        ret = RegEnumKeyExW(key, 0, name, &len, 0, 0, 0, 0);
        if (ret) { if (ret == 259 /* ERROR_NO_MORE_ITEMS */) ret = 0; break; }
        ret = RegDeleteTreeW(key, name);
        if (!ret) ret = RegDeleteKeyW(key, name);
        if (ret) break;
    }
    while (!ret) {
        len = 256;
        ret = RegEnumValueW(key, 0, name, &len, 0, 0, 0, 0);
        if (ret) { if (ret == 259) ret = 0; break; }
        ret = RegDeleteValueW(key, name);
    }
    if (opened) {
        RegCloseKey(opened);
        if (!ret) ret = RegDeleteKeyW(parent, subkey);
    }
    return ret;
}
void *__imp_RegDeleteTreeW = (void *)RegDeleteTreeW;
