//
// A test of C++ against the run-time of the system: classes with virtual functions, new and
// delete in their forms, constructors of statics, exceptions, run-time type information. The
// result goes to the file named on the command line (cpptest.txt by default).
//
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <exception>
#include <new>
#include <typeinfo>

static FILE *out;
static int failed;

static void check(const char *what, bool ok)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (out) fprintf(out, "%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) failed++;
}

static int live;

struct Shape {
    Shape() { live++; }
    virtual ~Shape() { live--; }
    virtual int sides() const = 0;
};

struct Square : Shape { int sides() const { return 4; } };
struct Triangle : Shape { int sides() const { return 3; } char pad[40]; };

struct Counter { int value; Counter() : value(41) { value++; } };
static Counter global_counter;

struct Failure : std::exception {
    const char *what() const noexcept { return "failure"; }
};

static int thrower(int x)
{
    Square guard;                       // (destroyed as the exception passes)
    if (x > 2) throw Failure();
    return x;
}

template<class T> static T biggest(const T *v, int n)
{
    T m = v[0];
    for (int i = 1; i < n; i++) if (v[i] > m) m = v[i];
    return m;
}

int main(int argc, char **argv)
{
    out = fopen(argc > 1 ? argv[1] : "cpptest.txt", "w");

    check("constructor of a static object", global_counter.value == 42);

    Shape *s = new Square, *t = new Triangle;
    check("virtual calls", s->sides() == 4 && t->sides() == 3 && live == 2);
    check("dynamic_cast", dynamic_cast<Triangle *>(t) != NULL && dynamic_cast<Triangle *>(s) == NULL);
    check("typeid", typeid(*s) == typeid(Square) && typeid(*s) != typeid(*t) && strstr(typeid(*t).name(), "Triangle") != NULL);
    delete s;
    delete t;
    check("virtual destructors", live == 0);

    Triangle *many = new Triangle[5];
    check("new[]", live == 5);
    delete[] many;
    check("delete[]", live == 0);

    int *p = new (std::nothrow) int[100];
    check("new (nothrow)", p != NULL);
    delete[] p;

    bool caught = false;
    try { thrower(1); thrower(5); }
    catch (const std::exception &e) { caught = strcmp(e.what(), "failure") == 0; }
    check("exception caught by its base, the frame unwound", caught && live == 0);

    caught = false;
    try { try { throw 7; } catch (int v) { if (v == 7) throw; } }
    catch (...) { caught = true; }
    check("rethrow, catch (...)", caught);

    double v[] = { 1.5, 9.25, -3.0 };
    check("a template", biggest(v, 3) == 9.25);

    static Counter local;               // (a static of a function, made at its first call)
    check("a local static", local.value == 42);

    fprintf(stderr, "%d failed\n", failed);
    if (out) { fprintf(out, "%d failed\n", failed); fclose(out); }
    return failed;
}
