/* old.c: C as Microsoft's compiler takes it (llvm-msvc-old-cxx.patch). Compiled only (run.sh). */
struct S { typedef struct { int A; int B; }; long C; };
void __cdecl main(int argc, char *argv[], char *envp[], unsigned long Debug) { struct S s; s.A = argc; s.C = s.A + s.B; }
#define SUM(a, b) ((a) + (b))
#define NONE() 4
int Extra(int x) { return SUM(x, 1, ) + SUM(x, 2, 3) + NONE(5); }

/* Pointers to signed and unsigned characters subtracted: kernel32 (dllini.c, process.c). */
long long Distance(unsigned char *a, char *b) { return a - b; }
