//
// What C++ compiled today asks of the run-time beside what msvcrt.dll of the system gives (operator
// new and delete of one object, exceptions, run-time type information): the array and sized forms
// of new and delete, those that do not throw, and what the exception classes of the headers
// (std::exception) keep their text with.
//
#include "xpcrt.h"

namespace std { struct nothrow_t { }; extern const nothrow_t nothrow; const nothrow_t nothrow; }

void * __cdecl operator new(size_t size);
void __cdecl operator delete(void *block);

void * __cdecl operator new[](size_t size) { return operator new(size); }
void __cdecl operator delete[](void *block) { operator delete(block); }
void __cdecl operator delete(void *block, size_t) { operator delete(block); }
void __cdecl operator delete[](void *block, size_t) { operator delete(block); }
void * __cdecl operator new(size_t size, const std::nothrow_t &) throw() { return malloc(size ? size : 1); }
void * __cdecl operator new[](size_t size, const std::nothrow_t &) throw() { return malloc(size ? size : 1); }
void __cdecl operator delete(void *block, const std::nothrow_t &) throw() { free(block); }
void __cdecl operator delete[](void *block, const std::nothrow_t &) throw() { free(block); }

extern "C" {

struct __std_exception_data { const char *what; bool do_free; };

void __cdecl __std_exception_copy(const __std_exception_data *from, __std_exception_data *to)
{
    size_t n;
    char *text;

    if (!from->do_free || from->what == NULL) {
        to->what = from->what;
        to->do_free = false;
        return;
    }

    for (n = 0; from->what[n]; n++) ;
    text = (char *)malloc(n + 1);
    if (text == NULL) {
        return;
    }

    for (n = 0; (text[n] = from->what[n]) != 0; n++) ;
    to->what = text;
    to->do_free = true;
}

void __cdecl __std_exception_destroy(__std_exception_data *data)
{
    if (data->do_free) {
        free((void *)data->what);
    }

    data->do_free = false;
    data->what = NULL;
}

// (what a function that must not throw calls when an exception leaves it)
void __cdecl __std_terminate(void)
{
    abort();
}

}

//
// Run-time type information: the type_info of the headers of today keeps its data as that of
// msvcrt.dll does (the undecorated name, made when first asked for, then the decorated one), and
// asks these functions for what its members did. The name is made by msvcrt.dll (type_info::name).
//
// (the list of names the newer run-time frees at exit: not used, msvcrt.dll keeps its own)
struct __type_info_node { void *a, *b; };
__type_info_node __type_info_root_node;

extern "C" {

// (type_info::name of msvcrt.dll, imported under a name of its own: the object in r0, as a first argument)
__declspec(dllimport) const char * __cdecl xpi_type_info_name(const void *object);

struct __std_type_info_data { const char *undecorated; const char decorated[1]; };

int __cdecl __std_type_info_compare(const __std_type_info_data *left, const __std_type_info_data *right)
{
    const char *a, *b;

    if (left == right) {
        return 0;
    }

    for (a = left->decorated + 1, b = right->decorated + 1; *a && *a == *b; a++, b++) ;
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

size_t __cdecl __std_type_info_hash(const __std_type_info_data *data)
{
    size_t hash = 2166136261u;                      // (FNV-1a over the decorated name)
    const char *p;

    for (p = data->decorated + 1; *p; p++) {
        hash = (hash ^ (unsigned char)*p) * 16777619u;
    }

    return hash;
}

const char * __cdecl __std_type_info_name(__std_type_info_data *data, void *list)
{
    // (the object the data is in: its table of virtual functions comes first)
    return xpi_type_info_name((char *)data - sizeof(void *));
}

void __cdecl __std_type_info_destroy_list(void *list)
{
}

}
