/*++

Module Name:

    delayhlp.cpp

Abstract:

    The helper of delay loaded imports, version 2 (public\sdk\inc\delayimp.h
    with DELAYLOAD_VERSION 0x0200): the thunk the linker makes for a delay
    loaded import calls __delayLoadHelper2 with the descriptor of the DLL and
    the address of the import's entry in the delay load import address table,
    and jumps to what it returns. The helper loads the DLL the first time,
    finds the function, stores its address in the entry (so that the thunk is
    not gone through again) and returns it.

    This is the version 1 helper of the compiler's run-time (its source is
    in the tree: admin\wmi\wbem\sdk\activex\controls\msgdlg\delayhlp.cpp)
    with what version 2 changed: the fields of a descriptor are addresses
    relative to the image (dlattrRva), the hooks are __pfnDliNotifyHook2 and
    __pfnDliFailureHook2, and unloading is __FUnloadDelayLoadedDLL2.

    The hooks, and the exceptions raised when there is no hook or the hook
    does not help, are those delayimp.h documents:
    VcppException(ERROR_SEVERITY_ERROR, ERROR_MOD_NOT_FOUND) and
    (..., ERROR_PROC_NOT_FOUND), with the address of the DelayLoadInfo as the
    one argument.

--*/

#define STRICT
#include <windows.h>
#include <delayimp.h>

extern "C" PUnloadInfo __puiHead = 0;

extern "C" PfnDliHook __pfnDliNotifyHook2;
extern "C" PfnDliHook __pfnDliFailureHook2;

//
// The record of a DLL that can be unloaded (its descriptor has a copy of the
// import address table as the linker made it, -delay:unload).
//

struct ULI : public UnloadInfo {
    ULI(PCImgDelayDescr pidd_) {
        pidd = pidd_;
        Link();
        }

    ~ULI() {
        Unlink();
        }

    void *
    operator new(size_t cb) {
        return ::LocalAlloc(LPTR, cb);
        }

    void
    operator delete(void * pv) {
        ::LocalFree(pv);
        }

    void
    Unlink() {
        PUnloadInfo *   ppui = &__puiHead;

        while (*ppui && *ppui != this) {
            ppui = &((*ppui)->puiNext);
            }
        if (*ppui == this) {
            *ppui = puiNext;
            }
        }

    void
    Link() {
        puiNext = __puiHead;
        __puiHead = this;
        }
    };

static inline
PIMAGE_NT_HEADERS
PinhFromImageBase(HMODULE hmod) {
    return PIMAGE_NT_HEADERS(PBYTE(hmod) + PIMAGE_DOS_HEADER(hmod)->e_lfanew);
    }

static inline
void
OverlayIAT(PImgThunkData pitdDst, PCImgThunkData pitdSrc) {
    memcpy(pitdDst, pitdSrc, CountOfImports(pitdDst) * sizeof(IMAGE_THUNK_DATA));
    }

static inline
DWORD
TimeStampOfImage(PIMAGE_NT_HEADERS pinh) {
    return pinh->FileHeader.TimeDateStamp;
    }

static inline
bool
FLoadedAtPreferredAddress(PIMAGE_NT_HEADERS pinh, HMODULE hmod) {
    return DWORD_PTR(hmod) == pinh->OptionalHeader.ImageBase;
    }

extern "C"
FARPROC WINAPI
__delayLoadHelper2(
    PCImgDelayDescr pidd,
    FARPROC *       ppfnIATEntry
    ) {

    //
    // The parts of the descriptor, as addresses. A descriptor of version 1
    // (addresses, not RVAs) is of another helper: the linker that makes the
    // thunks for this one sets dlattrRva.
    //

    if ((pidd->grAttrs & dlattrRva) == 0) {
        PDelayLoadInfo  rgpdli[1] = { NULL };

        RaiseException(
            VcppException(ERROR_SEVERITY_ERROR, ERROR_INVALID_PARAMETER),
            0,
            1,
            (ULONG_PTR *)rgpdli
            );
        return 0;
        }

    LPCSTR          szDll = PFromRva(pidd->rvaDLLName, (LPCSTR)NULL);
    HMODULE *       phmod = PFromRva(pidd->rvaHmod, (HMODULE *)NULL);
    PImgThunkData   pIAT = PFromRva(pidd->rvaIAT, (PImgThunkData)NULL);
    PCImgThunkData  pINT = PFromRva(pidd->rvaINT, (PCImgThunkData)NULL);
    PCImgThunkData  pBoundIAT = PFromRva(pidd->rvaBoundIAT, (PCImgThunkData)NULL);
    PCImgThunkData  pUnloadIAT = PFromRva(pidd->rvaUnloadIAT, (PCImgThunkData)NULL);

    // Set up some data we use for the hook procs but also useful for
    // our own use
    //
    DelayLoadInfo   dli = {
        sizeof(DelayLoadInfo),
        pidd,
        ppfnIATEntry,
        szDll,
        { 0 },
        0,
        0,
        0
        };

    HMODULE hmod = *phmod;

    // Calculate the index for the name in the import name table.
    // N.B. it is ordered the same as the IAT entries so the calculation
    // comes from the IAT side.
    //
    unsigned        iINT;
    iINT = IndexFromPImgThunkData(PCImgThunkData(ppfnIATEntry), pIAT);

    PCImgThunkData  pitd = &(pINT[iINT]);

    dli.dlp.fImportByName = !IMAGE_SNAP_BY_ORDINAL(pitd->u1.Ordinal);
    if (dli.dlp.fImportByName) {
        dli.dlp.szProcName =
            LPCSTR(PFromRva(RVA(UINT_PTR(pitd->u1.AddressOfData)), (PIMAGE_IMPORT_BY_NAME)NULL)->Name);
        }
    else {
        dli.dlp.dwOrdinal = DWORD(IMAGE_ORDINAL(pitd->u1.Ordinal));
        }

    // Call the initial hook.  If it exists and returns a function pointer,
    // abort the rest of the processing and just return it for the call.
    //
    FARPROC pfnRet = NULL;

    if (__pfnDliNotifyHook2) {
        pfnRet = ((*__pfnDliNotifyHook2)(dliStartProcessing, &dli));
        if (pfnRet != NULL) {
            goto HookBypass;
            }
        }

    if (hmod == 0) {
        if (__pfnDliNotifyHook2) {
            hmod = HMODULE(((*__pfnDliNotifyHook2)(dliNotePreLoadLibrary, &dli)));
            }
        if (hmod == 0) {
            hmod = ::LoadLibraryA(dli.szDll);
            }
        if (hmod == 0) {
            dli.dwLastError = ::GetLastError();
            if (__pfnDliFailureHook2) {
                // when the hook is called on LoadLibrary failure, it will
                // return 0 for failure and an hmod for the lib if it fixed
                // the problem.
                //
                hmod = HMODULE((*__pfnDliFailureHook2)(dliFailLoadLib, &dli));
                }

            if (hmod == 0) {
                PDelayLoadInfo  rgpdli[1] = { &dli };

                RaiseException(
                    VcppException(ERROR_SEVERITY_ERROR, ERROR_MOD_NOT_FOUND),
                    0,
                    1,
                    (ULONG_PTR *)rgpdli
                    );

                // If we get to here, we blindly assume that the handler of the exception
                // has magically fixed everything up and left the function pointer in
                // dli.pfnCur.
                //
                return dli.pfnCur;
                }
            }

        // Store the library handle.  If it is already there, we infer
        // that another thread got there first, and we need to do a
        // FreeLibrary() to reduce the refcount
        //
        HMODULE hmodT = HMODULE(InterlockedExchangePointer((PVOID *)phmod, PVOID(hmod)));
        if (hmodT != hmod) {
            // add lib to unload list if we have unload data
            if (pidd->rvaUnloadIAT) {
                ULI *   puli = new ULI(pidd);
                (void)puli;
                }
            }
        else {
            ::FreeLibrary(hmod);
            }
        }

    // Go for the procedure now.
    //
    dli.hmodCur = hmod;
    if (__pfnDliNotifyHook2) {
        pfnRet = (*__pfnDliNotifyHook2)(dliNotePreGetProcAddress, &dli);
        }
    if (pfnRet == 0) {
        if (pidd->rvaBoundIAT && pidd->dwTimeStamp) {
            // bound imports exist...check the timestamp from the target image
            //
            PIMAGE_NT_HEADERS   pinh(PinhFromImageBase(hmod));

            if (pinh->Signature == IMAGE_NT_SIGNATURE &&
                TimeStampOfImage(pinh) == pidd->dwTimeStamp &&
                FLoadedAtPreferredAddress(pinh, hmod)) {

                // Everything is good to go, if we have a decent address
                // in the bound IAT!
                //
                pfnRet = FARPROC(UINT_PTR(pBoundIAT[iINT].u1.Function));
                if (pfnRet != 0) {
                    goto SetEntryHookBypass;
                    }
                }
            }

        pfnRet = ::GetProcAddress(hmod, dli.dlp.szProcName);
        }

    if (pfnRet == 0) {
        dli.dwLastError = ::GetLastError();
        if (__pfnDliFailureHook2) {
            // when the hook is called on GetProcAddress failure, it will
            // return 0 on failure and a valid proc address on success
            //
            pfnRet = (*__pfnDliFailureHook2)(dliFailGetProc, &dli);
            }
        if (pfnRet == 0) {
            PDelayLoadInfo  rgpdli[1] = { &dli };

            RaiseException(
                VcppException(ERROR_SEVERITY_ERROR, ERROR_PROC_NOT_FOUND),
                0,
                1,
                (ULONG_PTR *)rgpdli
                );

            // If we get to here, we blindly assume that the handler of the exception
            // has magically fixed everything up and left the function pointer in
            // dli.pfnCur.
            //
            pfnRet = dli.pfnCur;
            }
        }

SetEntryHookBypass:
    *ppfnIATEntry = pfnRet;

HookBypass:
    if (__pfnDliNotifyHook2) {
        dli.dwLastError = 0;
        dli.hmodCur = hmod;
        dli.pfnCur = pfnRet;
        (*__pfnDliNotifyHook2)(dliNoteEndProcessing, &dli);
        }
    return pfnRet;
    }

extern "C"
BOOL WINAPI
__FUnloadDelayLoadedDLL2(LPCSTR szDll) {
    BOOL        fRet = FALSE;
    PUnloadInfo pui;

    for (pui = __puiHead; pui; pui = pui->puiNext) {
        LPCSTR  szName = PFromRva(pui->pidd->rvaDLLName, (LPCSTR)NULL);
        size_t  cchName = strlen(szName);

        // (the name as the image names the DLL, in its whole)
        if (cchName == strlen(szDll) && memcmp(szDll, szName, cchName) == 0) {
            break;
            }
        }

    if (pui && pui->pidd->rvaUnloadIAT) {
        PCImgDelayDescr pidd = pui->pidd;
        HMODULE *       phmod = PFromRva(pidd->rvaHmod, (HMODULE *)NULL);
        HMODULE         hmod = *phmod;

        OverlayIAT(
            PFromRva(pidd->rvaIAT, (PImgThunkData)NULL),
            PFromRva(pidd->rvaUnloadIAT, (PCImgThunkData)NULL)
            );
        ::FreeLibrary(hmod);
        *phmod = NULL;

        delete reinterpret_cast<ULI*> (pui);

        fRet = TRUE;
        }

    return fRet;
    }
