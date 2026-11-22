//
// clbcatq.h: what the parts of clbcatq.dll (the COM+ catalog's query side of XP SP1: comcat\
// catalogqueries\clbcatq and the libraries it links, stdispenser, sdtfxdr, sdtclb, sdtreg, sltshp,
// sltcoms, comrn ... of the COM+ tree, which no tree has) share: the module and its globals. Written
// for the port after the x86 XP SP1 clbcatq.dll; the address of each global is in its comment.
//

#ifndef _CLBCATQ_H_
#define _CLBCATQ_H_

#include <windows.h>

extern HINSTANCE    g_hModule;              // 7703c048: the module of clbcatq.dll (DllMain)
extern LPWSTR       g_wszModuleFileName;    // 7703dcf8: the path of the module while DllRegisterServer runs
                                            //   (the registration of the classes takes it as InprocServer32)

// The registry helpers of the registration of the classes (76fe6a2e, 76fe6b48, 76fe6bcf)
HRESULT RegDeleteSubKeys(HKEY i_hKey);
HRESULT RegDeleteKeyAndSubKeys(HKEY i_hKey, LPCWSTR i_wszSubKey);
void    RegCloseKeyAndNull(HKEY* io_phKey);

// The schemas of the .clb files (schema\schemablobs.cpp, generated): the RegDB's and an export file's
struct _tagCOMPLIBSCHEMA;
struct _tagCOMPLIBSCHEMABLOB;
extern const GUID SCHEMA_COMReg;
extern const GUID SCHEMA_AppExp;
extern const struct _tagCOMPLIBSCHEMA COMRegSchema;          // 76fd9984
extern const struct _tagCOMPLIBSCHEMA AppExpSchema;          // 770297e4
extern const struct _tagCOMPLIBSCHEMABLOB COMRegSchemaBlob;  // 76fd883c
extern const struct _tagCOMPLIBSCHEMABLOB AppExpSchemaBlob;  // 77027a28

// The RegDB API (..\regdbapi: the current R<version>.clb of %windir%\Registration, shared), declared
// here as inetsrv\iis\config\src\inc\regcontrol.h has it (that header brings the Simple Tables v2)
struct IComponentRecords;
STDAPI          CoRegGetICR(IComponentRecords** ppICR);
STDAPI_(void)   CoRegReleaseICR(IComponentRecords** ppICR);

// 76fe6d87 (export): the Simple Tables dispenser (CLSID_STDispenser's object)
STDAPI GetSimpleTableDispenser(REFIID riid, LPVOID* ppv);

// The upgrade of an application export file of an older schema version (migapl.cpp, 76fee050: the
// migration code of clbcatq.dll, which the port does not have; see GAPS.md)
HRESULT MigrateAppExpClb(LPCWSTR i_wszFileName, ULONG i_ulVersion);

#endif // _CLBCATQ_H_
