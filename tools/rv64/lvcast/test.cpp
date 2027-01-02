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
