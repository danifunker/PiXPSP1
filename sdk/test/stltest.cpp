//
// A test of the C++ standard library (the compiler's own, linked statically: libcpmt.lib) on the
// run-time of the system: strings, containers, algorithms, smart pointers, streams. The result
// goes to the file named on the command line (stltest.txt by default).
//
#include <windows.h>
#include <string>
#include <vector>
#include <map>
#include <unordered_map>
#include <set>
#include <algorithm>
#include <numeric>
#include <memory>
#include <functional>
#include <sstream>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <stdexcept>

static std::ofstream out;
static int failed;

static void check(const char *what, bool ok)
{
    std::cout << (ok ? "ok   " : "FAIL ") << what << std::endl;
    if (out.is_open()) out << (ok ? "ok   " : "FAIL ") << what << "\n";
    if (!ok) failed++;
}

struct Node { int v; static int live; Node(int x) : v(x) { live++; } ~Node() { live--; } };
int Node::live;

int main(int argc, char **argv)
{
    std::string name = argc > 1 ? argv[1] : "stltest.txt";
    out.open(name.c_str());
    check("ofstream opened", out.is_open());

    std::string s = "hello";
    s += ", world";
    check("string", s.size() == 12 && s.substr(7) == "world" && s.find("lo") == 3);
    std::wstring w = L"wide";
    w.append(3, L'!');
    check("wstring", w == L"wide!!!");
    check("to_string, stoi, stod", std::to_string(42) == "42" && std::stoi("123") == 123 && std::stod("2.5") == 2.5);

    std::vector<int> v;
    for (int i = 10; i > 0; i--) v.push_back(i);
    std::sort(v.begin(), v.end());
    check("vector, sort, accumulate", v.front() == 1 && v.back() == 10 && std::accumulate(v.begin(), v.end(), 0) == 55);

    std::map<std::string, int> m;
    m["one"] = 1; m["two"] = 2; m["three"] = 3;
    check("map", m.size() == 3 && m.find("two")->second == 2 && m.begin()->first == "one");
    std::unordered_map<int, std::string> u;
    for (int i = 0; i < 100; i++) u[i] = std::to_string(i * i);
    check("unordered_map", u.size() == 100 && u[9] == "81");
    std::set<int> st(v.begin(), v.end());
    check("set", st.count(5) == 1 && st.count(50) == 0);

    {
        std::shared_ptr<Node> a = std::make_shared<Node>(7);
        std::shared_ptr<Node> b = a;
        std::unique_ptr<Node> c(new Node(9));
        check("shared_ptr, unique_ptr", a.use_count() == 2 && b->v == 7 && c->v == 9 && Node::live == 2);
    }
    check("smart pointers released", Node::live == 0);

    std::function<int(int)> twice = [](int x) { return x * 2; };
    check("function, lambda", twice(21) == 42);

    bool caught = false;
    try { v.at(100) = 1; } catch (const std::out_of_range &) { caught = true; }
    check("vector::at throws out_of_range", caught);
    caught = false;
    try { std::stoi("not a number"); } catch (const std::invalid_argument &) { caught = true; }
    check("stoi throws invalid_argument", caught);

    std::ostringstream os;
    os << "n=" << 5 << " x=" << std::hex << 255 << " f=" << std::fixed << std::setprecision(2) << 3.14159;
    check("ostringstream", os.str() == "n=5 x=ff f=3.14");
    std::istringstream is("17 word 2.5");
    int n = 0; std::string word; double d = 0;
    is >> n >> word >> d;
    check("istringstream", n == 17 && word == "word" && d == 2.5);

    {
        std::string other = name + ".tmp";
        std::ofstream f(other.c_str());
        f << "line one\nline two\n";
        f.close();
        std::ifstream g(other.c_str());
        std::string line, last; int lines = 0;
        while (std::getline(g, line)) { lines++; last = line; }
        check("ofstream, ifstream, getline", lines == 2 && last == "line two");
        g.close();
        DeleteFileA(other.c_str());
    }

    std::cerr << failed << " failed" << std::endl;
    if (out.is_open()) { out << failed << " failed\n"; out.close(); }
    return failed;
}
