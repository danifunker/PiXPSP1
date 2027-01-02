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
// The second round (2027-01-02), each form measured with XP's own compiler, 13.00.9176.
namespace round2 {
int fail(const char *); void copy(unsigned short *);
template<class T, class D> struct Ptr { T *p; void operator=(T *q); };
template<class T, class D> inline void typename Ptr<T, D>::operator=(T *q) { p = q; }
char *list(int c, char *p) { return c < 0 ? (fail("x"), 0) : p; }          // NULL at the end of a list
void wide(int a) { copy((a, L"x")); }                                       // and a literal
class CharEncoder { virtual charEncoder() = 0; inline Reset(void) { return 3; } };   // int of its own
extern "C" static void callback(int) { } void (*callbacks[])(int) = { callback };
int apart(unsigned short **a, const unsigned short *const *b) { return (int)(a - b); }
template<class T> struct V { T t; int g(); }; template<class T> int V<T>::g() { return t; } template V<int>;
struct W { unsigned long v; }; void unaligned(const __unaligned W *p) { const_cast<unsigned long &>(p->v) = 2; }
struct L1 { struct Adj; }; struct O { struct L1::Adj; int z; }; int sizeO[sizeof(O) == 4 ? 1 : -1];
typedef class Track Track; int Track(int a, int b); int track() { return Track(1, 2); }
enum Logon { Batch, Unlock }; struct Base { void Unlock(); };
template<class B> struct Child : B { void go() { Unlock(); } }; void child(Child<Base> *c) { c->go(); }
template<class T> struct Gadget { static int s; int get() { return s; } }; int gadget(Gadget<int> *g) { return g->get(); } int Gadget<int>::s = 7;
int sid(void *p) { return p > 0; }
struct Ctx { Ctx(int); int v; }; template<class M> void dump(Ctx &c, const M &m); void dumps(int i) { dump(Ctx(i), i); }
void fill(unsigned long &); void fills() { unsigned long e; fill((unsigned long)e); }
// A shift of a constant by its width is 0, and by more; a move that is none; the operator of the class; a literal plus 1.
const unsigned wide1 = (1 << sizeof(unsigned) * 8) - 1; typedef char wide2[wide1 == 0xffffffff ? 1 : -1]; int swap(unsigned u) { switch (u) { case 0x1b3 << 24: return 1; } return 0; }
class Lint { Lint(); public: Lint(Lint &); Lint(long long); friend Lint operator-(const Lint &); long long q; }; Lint operator-(const Lint &c) { Lint r(-c.q); return r; }
struct Str { Str(const Str &); Str(unsigned short c, int n = 1); Str(const char *); int z; }; struct Ip { operator const Str() const; operator const unsigned long() const; }; void cast(Str *s, Ip ip) { *s = (Str)ip; }
void low(__unaligned unsigned short *); void lows() { low(L"abc"); } unsigned short *fmt(int c) { unsigned short *p = c ? L"%d" + 1 : L"%d"; return p; }
int ov(unsigned long); char ov(int); typedef char ov1[sizeof(ov(1L)) == 1 ? 1 : -1]; void exclude(int a, const names = 0); struct Patch { Patch(int e); }; Patch::Patch(int e = 0) { }
struct Derived : Gadget<char>, Ctx { }; struct StaticBase { static const char *const *r; }; struct StaticDerived : StaticBase { }; const char *const *StaticDerived::r;
typedef void DCVOID; class Xt { inline XT_Reset(DCVOID) { return 1; } }; bool less(int, int); void sort(bool (*)(int, int) throw()); void sorts() { sort(less); }
class Coll { Coll(const Coll &); public: virtual ~Coll(); int a[5]; }; int format(const char *, ...); int formats(Coll &c) { return format("%s", c, 5); }
extern long Create(int); extern "C" { void creates() { extern long Create(int); Create(1); } }
void prop(Str &); void prop(unsigned long &); void props() { unsigned long v; prop(static_cast<unsigned long>(v)); }
// The last group: a long for an int breaks a tie alone, a constructor for the class returned, placement new without its delete.
typedef unsigned DW; short mx(int, int); DW mx(DW, DW); float mx(float, float); typedef char mx1[sizeof(mx(1UL, 1)) == 2 ? 1 : -1];
struct Var; struct Bs { Bs(const Var &); Bs(const Bs &); char *p; }; struct Var { operator Bs() const; int k; }; Bs ret(Var &v) { return v; }
struct Al { static void *operator new(size_t, int); static void operator delete(void *, size_t); Al(); ~Al(); }; Al *al(int i) { return new (i) Al; }
struct Pure { virtual long In(long) = 0L; virtual void Out() = 0; }; struct Done : Pure { long In(long); void Out(); } done;
struct UL { UL(UL &); UL(int); int q; }; void elide() { static UL u = UL(0); }
int *comma(int c) { if (c) return fail("x"), 0; return 0; } int cases(long long h) { switch (h) { case (long long)(void *)(unsigned long long)0x80000003: return 1; } return 0; }
int condition(short *a, short *b) { if (unsigned int(a - b) + 1 > 5) return 1; return 0; }
template<class T> struct CB { CB(int); ~CB(); }; struct De : CB<int> { De() : CB<int>(3) { } }; template<> CB<int>::CB(int a) { } template<> CB<int>::~CB() { }
template<class T> struct List { typedef T *iterator; iterator begin(); }; template<class T> T first(List<T> &l) { List<T>::iterator i; i = l.begin(); return *i; } int firsts(List<int> &l) { return first(l); }
class Owner { class Adj; }; class User { class Owner::Adj; public: int q; };
// A table of a base defined through the class, with the names of the class; a copy constructor that does not compile and is not asked for.
struct Void { }; typedef int (Void::*PF)(); struct Extra { static PF const table[]; }; struct Doc : Extra { int Name(int); }; PF const Doc::table[] = { (PF)(int (Void::*)(int))Name };
template<class T> struct Auto { T *p; Auto(T *q) : p(q) { } Auto(const Auto &r) : p(r.release()) { } T *release(); }; void autos() { Auto<int> a = new int; }
// T::Type(x) without typename, and a const parameter without a type.
template<class T> struct Guards { struct Guard { Guard(T *p) { ++*p; } ~Guard() { } }; typedef T value; }; template<class T> int guarded(T *p) { typedef Guards<T> G; G::Guard(p); return G::value(3) + *p; } int guard(int n) { return guarded(&n); }
int counted(const char *s, const count) { return s[count]; } int counted2(const count, int b) { return count + b; }
// A pointer to a member in brackets, and a member called through brackets.
class Dev { int P(int); typedef int (Dev::*PF)(int); static PF s, q, r; int w(); }; Dev::PF Dev::s = &(Dev::P), Dev::q = (Dev::P), Dev::r = &(P); int Dev::P(int a) { PF x = &(Dev::P); int y = (P)(1); return (this->*x)(1) + (w)() + y; }
// A member called through two pairs of brackets (HANDLE_MSG of windowsx.h); a private base named in a friend; the name of a base in a default argument.
class Crack { int OnA(int, int); long Proc(unsigned m); }; long Crack::Proc(unsigned m) { switch (m) { case 1: return (long)(unsigned)((OnA))(1, 2); case 2: return (((OnA))(1, 2), 0L); } return 0; }
template<class T> class Single { public: static T *p; }; class Heap : private Single<Heap> { friend class Single<Heap>; }; class Cache : public Heap { friend class Single<Cache>; };
template<class T> struct Chain { enum { START = 64 }; Chain(int n = START); }; template<class T> struct Strings : Chain<T> { inline Strings(int n = START); }; template<class T> inline Strings<T>::Strings(int n) : Chain<T>(n) { } void strings() { Strings<char> s; }
}
