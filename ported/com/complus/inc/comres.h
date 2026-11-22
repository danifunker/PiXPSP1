//
// comres.h: COMResModuleInstance, the module of COMRes.dll, the resources of COM+ (no tree has the
// header; the function is the one export of the DLL).
//

#ifndef _COMRES_H_
#define _COMRES_H_

#include <windows.h>

#ifdef __cplusplus
extern "C"
#endif
HINSTANCE WINAPI COMResModuleInstance(VOID);

#endif
