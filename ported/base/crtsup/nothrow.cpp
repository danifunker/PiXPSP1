/*++

Module Name:

    nothrow.cpp

Abstract:

    operator new that does not throw, which the C run-time DLL of XP
    exports and that of NT 4.0 lacks (new(std::nothrow) of the console of
    MMC): the memory of malloc, the new handler called while there is none,
    as the run-time's own.

--*/

#include <stdlib.h>
#include <new.h>
#include <new>

void * __cdecl operator new (size_t cb, const std::nothrow_t&) throw()
{
    void *p;

    while ((p = malloc(cb)) == NULL) {

        //
        // (the new handler by setting it and putting it back: the run-time DLL of
        // NT 4.0 exports no _callnewh)
        //

        _PNH pnh = _set_new_handler(0);

        _set_new_handler(pnh);
        if (pnh == NULL || (*pnh)(cb) == 0) {
            break;
        }
    }

    return p;
}
