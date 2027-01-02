// vararg.cpp: an object with a copy constructor and a destructor handed to a function with "...": its bytes, as
// Microsoft's compiler passes printf("%s", String), and no copy made. Run (run.sh). 0: passed.
static int live, copies;
class Text { const char *p; public: Text(const char *s) : p(s) { live++; } Text(const Text &t) : p(t.p) { copies++; live++; } ~Text() { live--; } };
class Only { const char *p; Only(const Only &); public: Only(const char *s) : p(s) { live++; } ~Only() { live--; } };
static __attribute__((noinline)) int pick(int n, ...)
{
    __builtin_va_list ap; __builtin_va_start(ap, n); int r = 0;
    while (n--) { const char *s = __builtin_va_arg(ap, const char *); r = r * 10 + (s[0] - '0'); }
    __builtin_va_end(ap); return r;
}
extern "C" int main()
{
    Text a("1"); Only b("2");
    if (pick(4, a, b, Text("3"), "4") != 1234) return 1;
    if (copies) return 2;
    return live == 2 ? 0 : 3;
}
