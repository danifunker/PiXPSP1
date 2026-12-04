/*++

Module Name:

    hal.c

Abstract:

    A stand-in for hal.dll (and, built a second time, for kdcom.dll) in the
    test of the ARM64 loader: one export for the test's kernel to import,
    so that the loader's binding of imports is exercised.

--*/

unsigned long
HalTestValue (
    unsigned long Seed
    )
{
    return Seed * 3 + 1;
}

long
TestDllEntry (
    void *Handle,
    unsigned long Reason,
    void *Context
    )
{
    return 0;
}
