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

class Symbol
{
    friend class StackWalker;

public:
    ~Symbol();
    const char *moduleName() const  { return _moduleName; }
    const char *symbolName() const  { return _symbolName; }
    DWORD displacement() const      { return _displacement; }
    void AppendDisplacement(char *sz);
    Symbol *next() const            { return _next; }

private:
    Symbol(const char *moduleName, const char *symbolName, DWORD displacement);
    void Append(Symbol *sym);

    char *_moduleName;
    char *_symbolName;
    DWORD _displacement;
    Symbol *_next;
};

class StackWalker
{
public:
    StackWalker(HANDLE hProcess);
    ~StackWalker();
    Symbol *ResolveAddress(DWORD addr);
    Symbol *CreateStackTrace(const CONTEXT *context, HANDLE hThread);
    int GetCallStackSize(Symbol *symbol);
    BOOL GetCallStack(Symbol *symbol, int cch, LPWSTR wszStack);

private:
    static DWORD __stdcall LoadModule(HANDLE hProcess, DWORD address);
    static DWORD __stdcall GetModuleBase(HANDLE hProcess, DWORD address);

    HMODULE _imageHlpDLL;
    HANDLE _hProcess;

    static BOOL (__stdcall *_SymGetModuleInfo)(HANDLE, DWORD, PIMAGEHLP_MODULE);
    static BOOL (__stdcall *_SymGetSymFromAddr)(HANDLE, DWORD, PDWORD, PIMAGEHLP_SYMBOL);
    static DWORD (__stdcall *_SymLoadModule)(HANDLE, HANDLE, PSTR, PSTR, DWORD, DWORD);
    static BOOL (__stdcall *_StackWalk)(DWORD, HANDLE, HANDLE, LPSTACKFRAME, PVOID, PREAD_PROCESS_MEMORY_ROUTINE,
                                        PFUNCTION_TABLE_ACCESS_ROUTINE, PGET_MODULE_BASE_ROUTINE, PTRANSLATE_ADDRESS_ROUTINE);
    static DWORD (__stdcall *_UndecorateSymbolName)(PCSTR, PSTR, DWORD, DWORD);
    static PVOID (__stdcall *_SymFunctionTableAccess)(HANDLE, DWORD);
};

#endif
