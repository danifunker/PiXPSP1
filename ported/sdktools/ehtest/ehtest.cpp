//
// ehtest: does a C++ exception run the destructors of the frames it leaves?
// Writes what happened to standard output and to the file named on the
// command line (default C:\ehtest.txt). Each line ends in "ok" or "WRONG".
//

#include <stdio.h>
#include <string.h>
#include <io.h>

static int Destroyed;
static FILE *Out;

static void Say(const char *What, int Good)
{
    printf("  (destroyed %d) ", Destroyed);
    if (Out != NULL) {
        fprintf(Out, "(destroyed %d) ", Destroyed);
    }

    printf("%s: %s\n", What, Good ? "ok" : "WRONG");
    if (Out != NULL) {
        fprintf(Out, "%s: %s\r\n", What, Good ? "ok" : "WRONG");
        fflush(Out);
    }
}

class Guard {
public:
    Guard(int Bit) : _bit(Bit) {}
    ~Guard() { Destroyed |= _bit; }
private:
    int _bit;
};

struct Error {
    int Code;
    Error(int c) : Code(c) {}
};

static void Thrower(int Code)
{
    Guard g(4);
    throw Error(Code);
}

static void Raise(int Code)
{
    throw Error(Code);
}

static void Finally(int Code)
{
    __try {
        Raise(Code);
    } __finally {
        Destroyed |= 8;
    }
}

static void Middle(int Code)
{
    Guard g(2);
    Thrower(Code);
}

int __cdecl main(int argc, char **argv)
{
    int Caught;

    Out = fopen(argc > 1 ? argv[1] : "C:\\ehtest.txt", "w");

    // a throw and its catch in one function, an object between them
    Destroyed = 0; Caught = 0;
    try {
        Guard g(1);
        throw Error(7);
    } catch (Error &e) {
        Caught = e.Code;
    }
    Say("catch in the same function", Caught == 7);
    Say("destructor of the object of the try block", Destroyed == 1);

    // a throw two calls down, an object in each frame
    Destroyed = 0; Caught = 0;
    try {
        Guard g(1);
        Middle(9);
    } catch (Error &e) {
        Caught = e.Code;
    }
    Say("catch two calls up", Caught == 9);
    Say("destructors of the three frames", Destroyed == 7);

    // catch (...) and a throw again from the handler
    Destroyed = 0; Caught = 0;
    try {
        try {
            Guard g(1);
            Thrower(3);
        } catch (...) {
            Caught = 1;
            throw;
        }
    } catch (Error &e) {
        Caught += e.Code;
    }
    Say("catch (...), then the same exception again", Caught == 4);
    Say("destructors with a rethrow", Destroyed == 5);

    // a termination handler of C, run by the unwind of a C++ exception caught above it
    Destroyed = 0; Caught = 0;
    try {
        Finally(5);
    } catch (Error &e) {
        Caught = e.Code;
    }
    Say("catch above a function with __finally", Caught == 5);
    Say("the __finally block", Destroyed == 8);

    if (Out != NULL) {
        // (to the disk now: run as the initial command of the session manager, the system stops when this ends)
        fflush(Out);
        _commit(_fileno(Out));
        fclose(Out);
    }
    return 0;
}
