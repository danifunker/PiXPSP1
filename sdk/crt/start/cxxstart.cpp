//
// What the compiler asks of the run-time library for C++, which the startup library of a system
// has beside its entry points: the loops that construct and destroy the elements of an array
// (the compiler calls them by names of its own, and knows the functions below as those), and
// the table of virtual functions of type_info, which every type description points to.
//
#include <stddef.h>
#include <vcruntime_typeinfo.h>

typedef void (__cdecl *XP_CTOR)(void *);
typedef void (__cdecl *XP_COPY)(void *, void *);

// (the elements made so far are destroyed, last one first, when a constructor throws)
void __stdcall __ehvec_ctor(void *array, size_t size, size_t count, XP_CTOR constructor, XP_CTOR destructor)
{
    size_t done = 0;

    try {
        for (; done < count; done++) {
            constructor((char *)array + done * size);
        }
    } catch (...) {
        while (done != 0) {
            destructor((char *)array + --done * size);
        }

        throw;
    }
}

// (a constructor of a class with virtual bases takes a flag: construct them, here always)
void __stdcall __ehvec_ctor_vb(void *array, size_t size, size_t count, XP_CTOR constructor, XP_CTOR destructor)
{
    size_t done = 0;

    try {
        for (; done < count; done++) {
            ((void (__cdecl *)(void *, int))constructor)((char *)array + done * size, 1);
        }
    } catch (...) {
        while (done != 0) {
            destructor((char *)array + --done * size);
        }

        throw;
    }
}

void __stdcall __ehvec_copy_ctor(void *array, void *source, size_t size, size_t count, XP_COPY constructor, XP_CTOR destructor)
{
    size_t done = 0;

    try {
        for (; done < count; done++) {
            constructor((char *)array + done * size, (char *)source + done * size);
        }
    } catch (...) {
        while (done != 0) {
            destructor((char *)array + --done * size);
        }

        throw;
    }
}

void __stdcall __ehvec_copy_ctor_vb(void *array, void *source, size_t size, size_t count, XP_COPY constructor, XP_CTOR destructor)
{
    size_t done = 0;

    try {
        for (; done < count; done++) {
            ((void (__cdecl *)(void *, void *, int))constructor)((char *)array + done * size, (char *)source + done * size, 1);
        }
    } catch (...) {
        while (done != 0) {
            destructor((char *)array + --done * size);
        }

        throw;
    }
}

// (the last element first; a destructor that throws ends the program, as the language has it for one
// that throws while another exception is on its way, and the rest are not left half destroyed in silence)
void __stdcall __ehvec_dtor(void *array, size_t size, size_t count, XP_CTOR destructor)
{
    while (count != 0) {
        destructor((char *)array + --count * size);
    }
}

type_info::~type_info() noexcept
{
}
