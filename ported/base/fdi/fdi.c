/*++

Module Name:

    fdi.c

Abstract:

    The cabinet decompressor's interface (public\sdk\inc\fdi.h) for the setup
    loader and text setup on ARM. The tree has fdi.lib only as binaries of
    x86, IA64 and AMD64; the setup card holds every file expanded (its files
    are copied as they are), so this one decompresses nothing: it makes a
    context of the caller's routines, tells a cabinet from another file by its
    header (FDIIsCabinet, so that a file that is no cabinet is read as it is),
    and fails to extract from a cabinet (FDIERROR_BAD_COMPR_TYPE).

--*/

#include <windows.h>
#include <fdi.h>

typedef struct _FDI_CONTEXT {
    PFNALLOC Alloc;
    PFNFREE Free;
    PFNOPEN Open;
    PFNREAD Read;
    PFNWRITE Write;
    PFNCLOSE Close;
    PFNSEEK Seek;
    PERF Erf;
} FDI_CONTEXT, *PFDI_CONTEXT;

//
// The fixed part of a cabinet's header (CFHEADER).
//

#include <pshpack1.h>
typedef struct _CAB_HEADER {
    UCHAR Signature[4];
    ULONG Reserved1;
    ULONG CabinetSize;
    ULONG Reserved2;
    ULONG FilesOffset;
    ULONG Reserved3;
    UCHAR VersionMinor;
    UCHAR VersionMajor;
    USHORT Folders;
    USHORT Files;
    USHORT Flags;
    USHORT SetId;
    USHORT Cabinet;
} CAB_HEADER;
#include <poppack.h>

#define CAB_FLAG_HAS_PREV       0x0001
#define CAB_FLAG_HAS_NEXT       0x0002
#define CAB_FLAG_RESERVE        0x0004

static VOID
FdipSetError (
    PERF Erf,
    int Error
    )
{
    if (Erf != NULL) {
        Erf->erfOper = Error;
        Erf->erfType = 0;
        Erf->fError = (Error != FDIERROR_NONE);
    }
}

HFDI
FAR DIAMONDAPI
FDICreate (
    PFNALLOC pfnalloc,
    PFNFREE pfnfree,
    PFNOPEN pfnopen,
    PFNREAD pfnread,
    PFNWRITE pfnwrite,
    PFNCLOSE pfnclose,
    PFNSEEK pfnseek,
    int cpuType,
    PERF perf
    )
{
    PFDI_CONTEXT Context;

    UNREFERENCED_PARAMETER(cpuType);

    Context = (PFDI_CONTEXT)pfnalloc(sizeof(FDI_CONTEXT));
    if (Context == NULL) {
        FdipSetError(perf, FDIERROR_ALLOC_FAIL);
        return NULL;
    }

    Context->Alloc = pfnalloc;
    Context->Free = pfnfree;
    Context->Open = pfnopen;
    Context->Read = pfnread;
    Context->Write = pfnwrite;
    Context->Close = pfnclose;
    Context->Seek = pfnseek;
    Context->Erf = perf;
    FdipSetError(perf, FDIERROR_NONE);
    return (HFDI)Context;
}

BOOL
FAR DIAMONDAPI
FDIIsCabinet (
    HFDI hfdi,
    INT_PTR hf,
    PFDICABINETINFO pfdici
    )

/*++

Routine Description:

    This function reads the header at the start of a file, and returns TRUE
    and the cabinet's description if it is a cabinet's.

--*/

{
    PFDI_CONTEXT Context = (PFDI_CONTEXT)hfdi;
    CAB_HEADER Header;

    if (Context->Read(hf, &Header, sizeof(Header)) != sizeof(Header) ||
        Header.Signature[0] != 'M' || Header.Signature[1] != 'S' ||
        Header.Signature[2] != 'C' || Header.Signature[3] != 'F') {

        FdipSetError(Context->Erf, FDIERROR_NOT_A_CABINET);
        return FALSE;
    }

    if (pfdici != NULL) {
        pfdici->cbCabinet = (long)Header.CabinetSize;
        pfdici->cFolders = Header.Folders;
        pfdici->cFiles = Header.Files;
        pfdici->setID = Header.SetId;
        pfdici->iCabinet = Header.Cabinet;
        pfdici->fReserve = (Header.Flags & CAB_FLAG_RESERVE) != 0;
        pfdici->hasprev = (Header.Flags & CAB_FLAG_HAS_PREV) != 0;
        pfdici->hasnext = (Header.Flags & CAB_FLAG_HAS_NEXT) != 0;
    }

    return TRUE;
}

BOOL
FAR DIAMONDAPI
FDICopy (
    HFDI hfdi,
    char FAR *pszCabinet,
    char FAR *pszCabPath,
    int flags,
    PFNFDINOTIFY pfnfdin,
    PFNFDIDECRYPT pfnfdid,
    void FAR *pvUser
    )

/*++

Routine Description:

    This function would extract the files of a cabinet: there is no
    decompressor (the setup card's files are expanded).

--*/

{
    PFDI_CONTEXT Context = (PFDI_CONTEXT)hfdi;

    UNREFERENCED_PARAMETER(pszCabinet);
    UNREFERENCED_PARAMETER(pszCabPath);
    UNREFERENCED_PARAMETER(flags);
    UNREFERENCED_PARAMETER(pfnfdin);
    UNREFERENCED_PARAMETER(pfnfdid);
    UNREFERENCED_PARAMETER(pvUser);

    FdipSetError(Context->Erf, FDIERROR_BAD_COMPR_TYPE);
    return FALSE;
}

BOOL
FAR DIAMONDAPI
FDIDestroy (
    HFDI hfdi
    )
{
    PFDI_CONTEXT Context = (PFDI_CONTEXT)hfdi;

    Context->Free(Context);
    return TRUE;
}

BOOL
FAR DIAMONDAPI
FDITruncateCabinet (
    HFDI hfdi,
    char *pszCabinetName,
    USHORT iFolderToDelete
    )
{
    PFDI_CONTEXT Context = (PFDI_CONTEXT)hfdi;

    UNREFERENCED_PARAMETER(pszCabinetName);
    UNREFERENCED_PARAMETER(iFolderToDelete);

    FdipSetError(Context->Erf, FDIERROR_BAD_COMPR_TYPE);
    return FALSE;
}
