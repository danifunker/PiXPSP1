/*
 * winecompat-reg.c: beside winecompat.c, in an object of its own so that only the modules that call
 * these routines take the imports they need (build/make-winelib.sh compiles every winecompat*.c).
 */

/*
 * Routines of Windows after XP, and of Wine's own DLLs, that oleaut32 calls.
 *
 * RegDeleteKeyExW: the key deleted in the view of the registry the access mask names. A 32-bit
 * system has one view: RegDeleteKeyW.
 */

__declspec(dllimport) long __stdcall RegDeleteKeyW(void *key, const unsigned short *subkey);

long __stdcall RegDeleteKeyExW(void *key, const unsigned short *subkey, unsigned long access, unsigned long reserved)
{
    return RegDeleteKeyW(key, subkey);
}
void *__imp_RegDeleteKeyExW = (void *)RegDeleteKeyExW;
