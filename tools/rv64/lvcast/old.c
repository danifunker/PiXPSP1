/* old.c: C as Microsoft's compiler takes it (llvm-msvc-old-cxx.patch). Compiled only (run.sh). */
struct S { typedef struct { int A; int B; }; long C; };
void __cdecl main(int argc, char *argv[], char *envp[], unsigned long Debug) { struct S s; s.A = argc; s.C = s.A + s.B; }
#define SUM(a, b) ((a) + (b))
#define NONE() 4
int Extra(int x) { return SUM(x, 1, ) + SUM(x, 2, 3) + NONE(5); }

/* Pointers to signed and unsigned characters subtracted: kernel32 (dllini.c, process.c). */
long long Distance(unsigned char *a, char *b) { return a - b; }
long long Distance2(signed char **a, char **b) { return a - b; }

/* A definition with TCHAR (signed char in the C run-time) where the prototype says char (ctime.c, getcwd.c). */
char *Name(char *s, int n);
signed char *Name(signed char *s, int n) { return s + n; }

/* Two enumerations of one name, as msi.h and winbom.h have them: one type, int. */
typedef enum tagKIND { KindA, KindB } KIND; typedef enum _KIND { KindUndefined, KindStage = 5 } KIND;
int TwoKinds(void) { KIND k = KindStage; return k + KindB; }
int listed(hWnd); int listed(int a) { return a; }
