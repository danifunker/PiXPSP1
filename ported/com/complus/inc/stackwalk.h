//
// stackwalk.h: StackWalker, the call stack of a context as a list of symbols, through the
// imagehlp.dll of the system loaded when needed (shared\util\stackwalk.cpp of the COM+ tree, which
// no tree has; written after the x86 XP SP1 binaries and the symbols and types of the published
// util.lib).
//

#ifndef _STACKWALK_H_
#define _STACKWALK_H_

#include <windows.h>
#include <imagehlp.h>

//
// An address as the entry points of imagehlp take it. On a 64-bit machine they are those of the 64-bit
// names (StackWalk64 ...), to which imagehlp.h maps the structures and the types of the callbacks; the
// 32-bit names of a 64-bit imagehlp cannot walk a 64-bit stack.
//

#ifdef _WIN64
typedef DWORD64 SWADDR;
#define SWENTRY(name) name "64"
#else
typedef DWORD SWADDR;
#define SWENTRY(name) name
#endif

class Symbol
{
    friend class StackWalker;

public:
    ~Symbol();
    const char *moduleName() const  { return _moduleName; }
    const char *symbolName() const  { return _symbolName; }
    SWADDR displacement() const     { return _displacement; }
    void AppendDisplacement(char *sz);
    Symbol *next() const            { return _next; }

private:
    Symbol(const char *moduleName, const char *symbolName, SWADDR displacement);
    void Append(Symbol *sym);

    char *_moduleName;
    char *_symbolName;
    SWADDR _displacement;
    Symbol *_next;
};

class StackWalker
{
public:
    StackWalker(HANDLE hProcess);
    ~StackWalker();
    Symbol *ResolveAddress(SWADDR addr);
    Symbol *CreateStackTrace(const CONTEXT *context, HANDLE hThread);
    int GetCallStackSize(Symbol *symbol);
    BOOL GetCallStack(Symbol *symbol, int cch, LPWSTR wszStack);

private:
    static SWADDR __stdcall LoadModule(HANDLE hProcess, SWADDR address);
    static SWADDR __stdcall GetModuleBase(HANDLE hProcess, SWADDR address);

    HMODULE _imageHlpDLL;
    HANDLE _hProcess;

    static BOOL (__stdcall *_SymGetModuleInfo)(HANDLE, SWADDR, PIMAGEHLP_MODULE);
    static BOOL (__stdcall *_SymGetSymFromAddr)(HANDLE, SWADDR, SWADDR *, PIMAGEHLP_SYMBOL);
    static SWADDR (__stdcall *_SymLoadModule)(HANDLE, HANDLE, PSTR, PSTR, SWADDR, DWORD);
    static BOOL (__stdcall *_StackWalk)(DWORD, HANDLE, HANDLE, LPSTACKFRAME, PVOID, PREAD_PROCESS_MEMORY_ROUTINE,
                                        PFUNCTION_TABLE_ACCESS_ROUTINE, PGET_MODULE_BASE_ROUTINE, PTRANSLATE_ADDRESS_ROUTINE);
    static DWORD (__stdcall *_UndecorateSymbolName)(PCSTR, PSTR, DWORD, DWORD);
    static PVOID (__stdcall *_SymFunctionTableAccess)(HANDLE, SWADDR);
};

#endif
