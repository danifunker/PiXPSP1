//
// stackwalk.cpp: StackWalker, the call stack of a context (shared\util\stackwalk.cpp of the COM+
// tree, which no tree has). Written after the x86 XP SP1 binaries (the copy in colbact.dll) and the
// symbols and types of the published util.lib. imagehlp.dll is loaded by each walker; its entry
// points are found once.
//
// Deviation from the binary: the walk starts from the registers of the processor of the build
// (the binary's are the x86 Eip, Esp and Ebp, machine IMAGE_FILE_MACHINE_I386).
//

#include <windows.h>
#include <imagehlp.h>
#include <stdlib.h>
#include <malloc.h>
#include "svcmem.h"
#include "stackwalk.h"

BOOL (__stdcall *StackWalker::_SymGetModuleInfo)(HANDLE, SWADDR, PIMAGEHLP_MODULE);
BOOL (__stdcall *StackWalker::_SymGetSymFromAddr)(HANDLE, SWADDR, SWADDR *, PIMAGEHLP_SYMBOL);
SWADDR (__stdcall *StackWalker::_SymLoadModule)(HANDLE, HANDLE, PSTR, PSTR, SWADDR, DWORD);
BOOL (__stdcall *StackWalker::_StackWalk)(DWORD, HANDLE, HANDLE, LPSTACKFRAME, PVOID, PREAD_PROCESS_MEMORY_ROUTINE,
                                          PFUNCTION_TABLE_ACCESS_ROUTINE, PGET_MODULE_BASE_ROUTINE, PTRANSLATE_ADDRESS_ROUTINE);
DWORD (__stdcall *StackWalker::_UndecorateSymbolName)(PCSTR, PSTR, DWORD, DWORD);
PVOID (__stdcall *StackWalker::_SymFunctionTableAccess)(HANDLE, SWADDR);

static char *mystrdup(const char *sz)
{
    char *p = (char *)malloc(lstrlenA(sz) + 1);
    if (p != NULL) {
        lstrcpyA(p, sz);
    }

    return p;
}

Symbol::Symbol(const char *moduleName, const char *symbolName, SWADDR displacement)
{
    _moduleName = NULL;
    _symbolName = NULL;
    _displacement = displacement;
    _next = NULL;
    if (moduleName != NULL) {
        _moduleName = mystrdup(moduleName);
    }

    if (symbolName != NULL) {
        _symbolName = mystrdup(symbolName);
    }
}

Symbol::~Symbol()
{
    free(_moduleName);
    free(_symbolName);
}

void Symbol::Append(Symbol *sym)
{
    _next = sym;
}

void Symbol::AppendDisplacement(char *sz)
{
    char szDisp[16];

    wsprintfA(szDisp, " + 0x%X", (DWORD)_displacement);
    lstrcatA(sz, szDisp);
}

StackWalker::StackWalker(HANDLE hProcess)
{
    _imageHlpDLL = NULL;
    _hProcess = hProcess;
    _imageHlpDLL = LoadLibraryW(L"imagehlp.dll");
    if (_imageHlpDLL == NULL) {
        return;
    }

    if (_StackWalk == NULL) {
        if ((_StackWalk = (BOOL (__stdcall *)(DWORD, HANDLE, HANDLE, LPSTACKFRAME, PVOID, PREAD_PROCESS_MEMORY_ROUTINE,
                                              PFUNCTION_TABLE_ACCESS_ROUTINE, PGET_MODULE_BASE_ROUTINE,
                                              PTRANSLATE_ADDRESS_ROUTINE))GetProcAddress(_imageHlpDLL, SWENTRY("StackWalk"))) == NULL ||
            (_SymGetModuleInfo = (BOOL (__stdcall *)(HANDLE, SWADDR, PIMAGEHLP_MODULE))GetProcAddress(_imageHlpDLL, SWENTRY("SymGetModuleInfo"))) == NULL ||
            (_SymGetSymFromAddr = (BOOL (__stdcall *)(HANDLE, SWADDR, SWADDR *, PIMAGEHLP_SYMBOL))GetProcAddress(_imageHlpDLL, SWENTRY("SymGetSymFromAddr"))) == NULL ||
            (_SymLoadModule = (SWADDR (__stdcall *)(HANDLE, HANDLE, PSTR, PSTR, SWADDR, DWORD))GetProcAddress(_imageHlpDLL, SWENTRY("SymLoadModule"))) == NULL ||
            (_UndecorateSymbolName = (DWORD (__stdcall *)(PCSTR, PSTR, DWORD, DWORD))GetProcAddress(_imageHlpDLL, "UnDecorateSymbolName")) == NULL ||
            (_SymFunctionTableAccess = (PVOID (__stdcall *)(HANDLE, SWADDR))GetProcAddress(_imageHlpDLL, SWENTRY("SymFunctionTableAccess"))) == NULL) {

            return;
        }
    }

    BOOL (__stdcall *pfnSymInitialize)(HANDLE, PSTR, BOOL) =
        (BOOL (__stdcall *)(HANDLE, PSTR, BOOL))GetProcAddress(_imageHlpDLL, "SymInitialize");
    if (pfnSymInitialize == NULL) {
        return;
    }

    DWORD (__stdcall *pfnSymSetOptions)(DWORD) = (DWORD (__stdcall *)(DWORD))GetProcAddress(_imageHlpDLL, "SymSetOptions");
    if (pfnSymSetOptions == NULL) {
        return;
    }

    if (pfnSymInitialize(hProcess, NULL, FALSE)) {
        pfnSymSetOptions(0);
    }
}

StackWalker::~StackWalker()
{
    if (_imageHlpDLL != NULL) {
        BOOL (__stdcall *pfnSymCleanup)(HANDLE) = (BOOL (__stdcall *)(HANDLE))GetProcAddress(_imageHlpDLL, "SymCleanup");
        if (pfnSymCleanup != NULL) {
            pfnSymCleanup(_hProcess);
        }

        FreeLibrary(_imageHlpDLL);
    }
}

SWADDR __stdcall StackWalker::LoadModule(HANDLE hProcess, SWADDR address)
{
    MEMORY_BASIC_INFORMATION mbi;
    char module[MAX_PATH];

    if (VirtualQueryEx(hProcess, (LPCVOID)(ULONG_PTR)address, &mbi, sizeof(mbi)) == 0 || !(mbi.Type & MEM_IMAGE)) {
        return 0;
    }

    DWORD cch = GetModuleFileNameA((HMODULE)mbi.AllocationBase, module, MAX_PATH);
    _SymLoadModule(hProcess, NULL, cch != 0 ? module : NULL, NULL, (SWADDR)(ULONG_PTR)mbi.AllocationBase, 0);
    return (SWADDR)(ULONG_PTR)mbi.AllocationBase;
}

SWADDR __stdcall StackWalker::GetModuleBase(HANDLE hProcess, SWADDR address)
{
    IMAGEHLP_MODULE moduleInfo;

    moduleInfo.SizeOfStruct = sizeof(moduleInfo);
    if (_SymGetModuleInfo(hProcess, address, &moduleInfo)) {
        return moduleInfo.BaseOfImage;
    }

    return LoadModule(hProcess, address);
}

int StackWalker::GetCallStackSize(Symbol *symbol)
{
    int cch = 2;

    while (symbol != NULL) {
        cch += lstrlenA(symbol->_moduleName) + lstrlenA(symbol->_symbolName) + 0x20;
        symbol = symbol->_next;
    }

    return cch;
}

Symbol *StackWalker::ResolveAddress(SWADDR addr)
{
    IMAGEHLP_MODULE moduleInfo;
    char undecoratedName[512];
    char *symbolName;
    SWADDR displacement;
    char *module = NULL;

    if (_imageHlpDLL == NULL) {
        return NULL;
    }

    memset(&moduleInfo, 0, sizeof(moduleInfo));
    moduleInfo.SizeOfStruct = sizeof(moduleInfo);
    if (_SymGetModuleInfo(_hProcess, addr, &moduleInfo)) {
        module = moduleInfo.ModuleName;

    } else {
        LoadModule(_hProcess, addr);
        if (_SymGetModuleInfo(_hProcess, addr, &moduleInfo)) {
            module = moduleInfo.ModuleName;
        }
    }

    symbolName = NULL;
    PIMAGEHLP_SYMBOL sym = (PIMAGEHLP_SYMBOL)_alloca(0x218);
    sym->SizeOfStruct = 0x218;
    sym->MaxNameLength = 0x218 - sizeof(IMAGEHLP_SYMBOL);
    displacement = 0;
    if (_SymGetSymFromAddr(_hProcess, addr, &displacement, sym)) {
        if (_UndecorateSymbolName(sym->Name, undecoratedName, 512,
                                  UNDNAME_NO_MS_KEYWORDS | UNDNAME_NO_FUNCTION_RETURNS | UNDNAME_NO_ACCESS_SPECIFIERS |
                                  UNDNAME_NO_MEMBER_TYPE)) {
            symbolName = undecoratedName;

        } else {
            symbolName = sym->Name;
        }

    } else {
        displacement = addr - moduleInfo.BaseOfImage;
    }

    return new Symbol(module != NULL ? module : "", symbolName != NULL ? symbolName : "", displacement);
}

Symbol *StackWalker::CreateStackTrace(const CONTEXT *context, HANDLE hThread)
{
    STACKFRAME stackFrame;
    CONTEXT ctx;
    Symbol *head = NULL;
    Symbol *tail = NULL;
    SWADDR lastPC = 0;
    DWORD lastMode = 0;
    int nSame = 0;
    DWORD machine;

    if (_imageHlpDLL == NULL) {
        return NULL;
    }

    if (hThread == NULL) {
        hThread = GetCurrentThread();
    }

    ctx = *context;
    memset(&stackFrame, 0, sizeof(stackFrame));

#if defined(_X86_)
    machine = IMAGE_FILE_MACHINE_I386;
    stackFrame.AddrPC.Offset = ctx.Eip;
    stackFrame.AddrStack.Offset = ctx.Esp;
    stackFrame.AddrFrame.Offset = ctx.Ebp;
#elif defined(_ARM_)
    machine = IMAGE_FILE_MACHINE_ARM;
    stackFrame.AddrPC.Offset = ctx.Pc;
    stackFrame.AddrStack.Offset = ctx.Sp;
    stackFrame.AddrFrame.Offset = ctx.R11;
#elif defined(_ARM64_)
    machine = IMAGE_FILE_MACHINE_ARM64;
    stackFrame.AddrPC.Offset = ctx.Pc;
    stackFrame.AddrStack.Offset = ctx.Sp;
    stackFrame.AddrFrame.Offset = ctx.Fp;
#elif defined(_RISCV64_)
    machine = IMAGE_FILE_MACHINE_RISCV64;
    stackFrame.AddrPC.Offset = ctx.Pc;
    stackFrame.AddrStack.Offset = ctx.Sp;
    stackFrame.AddrFrame.Offset = ctx.Fp;
#else
#error the registers the walk starts from
#endif

    //
    // (As the binary sets them: the program counter and the stack flat, the frame not.)
    //

    stackFrame.AddrPC.Mode = AddrModeFlat;
    stackFrame.AddrStack.Mode = AddrModeFlat;

    while (_StackWalk(machine, _hProcess, hThread, &stackFrame, &ctx, NULL, _SymFunctionTableAccess,
                      GetModuleBase, NULL)) {

        if (stackFrame.AddrPC.Offset == 0) {
            break;
        }

        //
        // The same frame 40 times: the walk does not go on.
        //

        if (stackFrame.AddrPC.Offset == lastPC && stackFrame.AddrPC.Mode == lastMode) {
            if (++nSame == 40) {
                break;
            }

        } else {
            nSame = 0;
            lastPC = stackFrame.AddrPC.Offset;
            lastMode = stackFrame.AddrPC.Mode;
        }

        if (stackFrame.AddrPC.Offset != 0xffffffff) {
            Symbol *sym = ResolveAddress(stackFrame.AddrPC.Offset);
            if (sym == NULL) {
                break;
            }

            if (tail != NULL) {
                tail->Append(sym);

            } else {
                head = sym;
            }

            tail = sym;
        }
    }

    return head;
}

//
// The stack as "module!symbol + 0xdisp" lines, in the ANSI code page; the symbols are freed.
//

BOOL StackWalker::GetCallStack(Symbol *symbol, int cch, LPWSTR wszStack)
{
    if (symbol == NULL || cch == 0) {
        return FALSE;
    }

    char *sz = (char *)UnsafeMalloc(cch);
    memset(sz, 0, cch);
    lstrcpyA(sz, "\r\n");
    while (symbol != NULL) {
        const char *module = symbol->_moduleName;
        const char *name = symbol->_symbolName;

        if (module != NULL) {
            lstrcatA(sz, module);
            if (name != NULL) {
                lstrcatA(sz, "!");
            }
        }

        if (name != NULL) {
            lstrcatA(sz, name);
        }

        symbol->AppendDisplacement(sz);
        lstrcatA(sz, "\r\n");

        Symbol *next = symbol->_next;
        delete symbol;
        symbol = next;
    }

    int cb = lstrlenA(sz) + 1;
    MultiByteToWideChar(CP_ACP, 0, sz, cb, wszStack, cb);
    UnsafeFree(sz);
    return TRUE;
}
