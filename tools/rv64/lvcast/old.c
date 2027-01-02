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
/* A constant pointer for a case (RT_ICON in the resource code of USER). */
int resource(unsigned long long rt) { switch (rt) { case (unsigned short *)(unsigned long long)3: return 1; case (unsigned short *)(unsigned long long)14: return 2; } return 0; }
/* A static variable said again without the word (the work queue of LSA); a macro whose arguments are in another (the GUIDs of Fusion). */
static int Queue; int length(void) { return Queue; } int Queue; int *queue(void) { return &Queue; }
#define SUM(a, b) ((a) + (b))
#define PAIR (2, 3)
typedef char sum[SUM PAIR == 5 ? 1 : -1];
/* Commas of an argument do not part the arguments of the next macro, and missing ones are empty (the traces of rdr2). */
int trace(int n, ...);
#define PAIRS(a, b) (a),(b),
#define SEND(n, x) trace(n, x)
#define LOGIT(x) SEND(1, x 0)
#define EMPTY(a, b) sizeof(#b)
int traced(void) { return LOGIT(PAIRS(4, 5) PAIRS(6, 7)); } typedef char empty[EMPTY(1) == 1 ? 1 : -1];
/* Enumerations of two names behind pointers, and INT32 as long and as int (the SMB redirector, the JPEG library). */
typedef enum _D1 { D1a } DIA, *PDIA; typedef enum _D2 { D2a } DIA, *PDIA; typedef int I32; typedef long I32;
void Finish(int a, DIA b); typedef enum _D3 { D3a } OTHER; void Finish(int a, OTHER b) { }
/* Brackets without anything in them, then with a BOOLEAN; names of types nobody has declared; a variable called index. */
int Reset(); int Reset(unsigned char b) { return b; } typedef void (*HANDLER)(); typedef void (*HANDLER)(int, unsigned char);
struct Call { void (*callback)(dWord, dWord, dStatus); }; int index[4]; int *where(void) { return &index[1]; }
