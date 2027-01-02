// test.cpp: C++ as Visual C++ before 2005 took it, which clang does for -fms-compatibility-version=13.10 with the
// patch of build/toolchains/clang: int where a declaration has no type, and a function a class names as its friend
// known outside the class from there on. Compiled only (run.sh).
const TableSize = 240;
class C { public: static const Inner = 3; friend void Routine(C *); operator==(const C &); int A[Inner]; };
void (*Pointer)(C *) = Routine;
int F(C &c) { return TableSize + (c == c) + sizeof(c.A); }

// An assertion of the C run-time: void on one side of a condition.
void Failed(); void Assert(int e) { e ? 0 : Failed(); e ? Failed() : (void)0; }

// The table of type_info, which a type descriptor names before the class is defined (typinfo.cpp of the run-time).
void Throw() { throw 1; }
class type_info { public: virtual ~type_info(); private: void *_m_data; char _m_d_name[1]; };
type_info::~type_info() { _m_data = 0; }

// A default argument of a template said again where the class is defined (the C++ library of Visual C++ 6).
template<class T, class U = int> class Twice; template<class T, class U = int> class Twice { T t; U u; }; Twice<long> t2;

// A struct whose only name is that of a pointer to it (NDR_SCONTEXT), in a function of another source.
typedef struct { int a; } *OnlyPointer; void Elsewhere(OnlyPointer p); void Here(OnlyPointer p) { Elsewhere(p); }

// A constructor and destructor written with the template's arguments (afxcom_.h of MFC), and a literal in ?:.
template <class T> class Cip { T *p; public: Cip(); ~Cip(); };
template <class T> Cip<T>::Cip<T>() : p(0) { }
template <class T> Cip<T>::~Cip<T>() { }
char *NameOrEmpty(char *name) { static Cip<int> c; char *p = (name) ? name : ""; return p; }

// The variable of a for statement after it, one name linked as C and C++, and a private copy constructor.
extern "C" { extern int linked; } extern int linked;
int g(int); void h(int*);
class B { B(const B&); int *_p; public: B(int *p = 0) : _p(p) { h(_p); } ~B() { h(0); } operator int*() { return _p; } };
int find(int n) { for (int i = 0; i < n; i++) if (g(i)) break; if (i == n) return -1; for (i++; i < n; i++) g(i); return i + linked; }
int two(int n) { for (int i = 0; i < n; i++) g(i); for (int i = 9; i < n; i++) h(&i); int r = i; int i = 3; return r + i; }
int outer(int n) { int k = 5; for (int k = 0; k < n; k++) g(k); return k; }
template <class T> T tf(T n) { for (T i = 0; i < n; i++) if (g(i)) break; return i; }
int ut(int n) { return tf<int>(n); }
int *cp(int *q) { B b = q; return b; }

// What the census of all components found: &Member inside its class, a function cast to another type as a template
// argument, and "T x = e" where no copy can be made (two conversions; a base class that cannot be copied).
typedef void (*Cleanup)(void *); void *FreeString(void *);
template <class P, Cleanup pfn> class AutoP { P p; public: AutoP(P q) : p(q) {} ~AutoP() { pfn(p); } };
typedef AutoP<char *, (Cleanup) FreeString> AutoString; void useAuto(char *q) { AutoString a(q); }
class Map { public: void f(int); typedef void (Map::*Entry)(int); static Entry Table[]; }; Map::Entry Map::Table[] = { (Entry)&f };
class NoCopy { NoCopy(const NoCopy &); public: NoCopy() {} }; class Key : public NoCopy { void *h; public: Key(void *k) : h(k) { } ~Key(); };
class Text { public: operator const char *() const; }; class Bstr { char *p; public: Bstr(const char *); Bstr(const Bstr &); ~Bstr(); };
void conversions(Text t, void *k) { Bstr b = t; Key y = k; Bstr c = "x"; Bstr d = b; }

// The second census. The name of a type after sizeof without parentheses, a cast to a type of two words, NULL for a
// pointer parameter of a template, an array with its count in the delete, a conditional whose sides convert to each
// other (the third takes the type of the second), a case beyond the values of an enum, a literal for a void *.
typedef short Small; int sizes[sizeof Small * 2 == 4 ? 1 : -1]; typedef char CheckOf[sizeof Small == 2 ? 1 : -1];
struct Id { int a; }; template <class T, const Id *p = 0> class Control { public: const Id *id() { return p; } }; Control<int, 0> control;
unsigned char cut(int a) { return unsigned char(a * 2) + unsigned long(a); }
void dropAll(Id *p, int n) { delete[n] p; }
struct Time { long long t; Time(long long); operator long long() const; }; char which(Time); int which(long long);
int cond1[sizeof(which(linked ? Time(1) : 2LL)) == 1 ? 1 : -1]; typedef char cond2[sizeof(which(linked ? 2LL : Time(1))) == 4 ? 1 : -1];
enum Few { One = 1, Two }; int among(Few f) { switch (f) { case (Few)0x40000000: return 1; case One: return 2; } return 0; }
void *literal(int k) { void *p = "abc"; p = k ? "; " : ","; return p; }
// An array and a constant without a value, a typedef with an exception specification, a default argument of a friend,
// an access declaration, a member of an anonymous structure that hides none of the outer one.
int others[]; static const int nothing; int useThem() { return others[1] + nothing; } typedef int Quiet() throw();
class Shop { friend int visit(Shop *, int = 3); int m; public: int n; }; class Inner : private Shop { public: Shop::n; }; int inner(Inner *i) { return i->n; }
struct Event { int kind; union { Id id; struct { Id id; int conn; }; }; }; int connOf(Event *e) { return e->id.a + e->conn; }
// Objects with destructors in a function with __try: destroyed on the ordinary way out.
int tries(char *q) { Bstr b(q); __try { Bstr c(q); g(1); } __except (1) { return 1; } return 0; }
// A wide string in code page 1252, a space behind a backslash at the end of a comment, a file name with a space.
#include <old.h >
// E:\ 
extern unsigned short Dash[]; unsigned short Dash[] = L"–"; typedef char dash1[sizeof Dash == 4 ? 1 : -1]; int spliced() { return Included + L'—'; }
// The name of a member function for a pointer to it, without & and with overloads (the tear-off tables of MSHTML).
class CVoid { }; typedef long (CVoid::*Tear)(); class Torn { public: long One(int); long Two(int); long Two(char); static Tear Fns[]; void Set(Tear *t) { *t = (Tear)One; } };
Tear Torn::Fns[] = { (Tear)(long (CVoid::*)(int))One, (Tear)(long (Torn::*)(char))Two };
// The address of an object as one of a class derived from its own, in a table with an open end (the .hdl files of
// MSHTML): a constant. And and, or as names (public\sdk\inc\query.h).
struct Other { int o; }; struct Row { int r; }; struct Wide : Other, Row { }; struct Rows { int n; Wide *w[]; };
extern const Row OneRow; const Row OneRow = { 1 }; const Rows AllRows = { 1, { (Wide *)&OneRow, 0 } };
struct Words { int and; int or; void not(); };
