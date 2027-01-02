// after.h: included by every C and C++ source clang compiles, after warning.h (wrap.sh). warning.h makes C4312, a
// cast of an integer to a pointer that is wider, an error. Microsoft's compiler means a 32-bit integer by it; clang
// takes the number for its own warning, which is about 8 and 16 bits as well (acledit.c and sertl.c of rtl test the
// alignment of such a value as a pointer). The true ones are found by the build for ARM64.
#pragma clang diagnostic ignored "-Wint-to-pointer-cast"
#pragma clang diagnostic ignored "-Wint-to-void-pointer-cast"
// (abs: known to Microsoft's compiler without a declaration, which ntfs counts on)
#ifdef __cplusplus
extern "C"
#endif
int __cdecl abs(int);
// (atexit: declared by Microsoft's compiler itself, for the destructors of static objects)
#ifdef __cplusplus
extern "C" int __cdecl atexit(void (__cdecl *)(void));
#endif
