// test.cpp: C++ as Visual C++ before 2005 took it, which clang does for -fms-compatibility-version=13.10 with the
// patch of build/toolchains/clang: int where a declaration has no type, and a function a class names as its friend
// known outside the class from there on. Compiled only (run.sh).
const TableSize = 240;
class C { public: static const Inner = 3; friend void Routine(C *); operator==(const C &); int A[Inner]; };
void (*Pointer)(C *) = Routine;
int F(C &c) { return TableSize + (c == c) + sizeof(c.A); }
