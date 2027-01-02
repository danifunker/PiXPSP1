// windows.h, stdio.h, string.h and io.h of the test of C++ exceptions: what ehtest.cpp takes from the system (glue.cpp).
#pragma once
typedef unsigned long DWORD, ULONG;
typedef unsigned long long ULONG_PTR;
typedef struct Output FILE;
#define NULL 0
#define EXCEPTION_EXECUTE_HANDLER 1
#define EXCEPTION_CONTINUE_SEARCH 0
#define GetExceptionCode _exception_code
extern "C" {
unsigned long __cdecl _exception_code(void);
void __stdcall RaiseException(DWORD, DWORD, DWORD, const ULONG_PTR *);
int __cdecl printf(const char *, ...);
}
inline FILE *fopen(const char *, const char *) { return NULL; }
inline int fprintf(FILE *, const char *, ...) { return 0; }
inline int fflush(FILE *) { return 0; }
inline int fclose(FILE *) { return 0; }
inline int _fileno(FILE *) { return 0; }
inline int _commit(int) { return 0; }
