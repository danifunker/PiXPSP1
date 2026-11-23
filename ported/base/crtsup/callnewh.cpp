/*++

Module Name:

    callnewh.cpp

Abstract:

    _callnewh, which the C run-time DLL of XP exports and that of NT 4.0 lacks
    (the operator new of the C++ library, USE_STL, calls it when an allocation
    fails: IAS): XP's heap\handler.cpp, its path without the ANSI new handler,
    which the run-time DLL is built without. The handler of NT 4.0's run-time is
    read by setting it and putting it back, as nothrow.cpp does: it exports no
    _pnhHeap.

--*/

#include <stdlib.h>
#include <new.h>

extern "C" int __cdecl _callnewh(size_t size)
{
    _PNH pnh = _set_new_handler(0);

    _set_new_handler(pnh);
    if (pnh == NULL || (*pnh)(size) == 0) {
        return 0;
    }

    return 1;
}
