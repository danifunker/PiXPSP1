//
// A DLL built with the SDK, for dlltest: its static object is constructed when the DLL is loaded
// (the startup code of a DLL, sdk/crt/start/dll.c) and destroyed when it is unloaded; the
// destructor leaves a mark the program can see afterwards (an environment variable).
//
#include <windows.h>

struct Mark {
    int value;
    Mark() : value(42) { }
    ~Mark() { SetEnvironmentVariableA("XPDLL_UNLOADED", "yes"); }
};

static Mark mark;

extern "C" __declspec(dllexport) int __cdecl xpdll_value(void)
{
    return mark.value;
}
