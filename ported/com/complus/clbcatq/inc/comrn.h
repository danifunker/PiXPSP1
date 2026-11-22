//
// comrn.h: the registry nodes of the COM+ catalog (comcat\comrn of the COM+ tree: rn.cpp, rnd.cpp,
// rn_com.cpp, which no tree has): RegNode and RegNodeDispenser, the implementation of the IRegNode and
// IRegNodeDispenser interfaces of inetsrv\iis\config\src\inc\iregnode.h (the XP tree keeps that header,
// the contract). The data tables of the registry and the registration of the classes of clbcatq.dll
// use them. Written for the port after the x86 XP SP1 clbcatq.dll.
//

#ifndef _COMRN_H_
#define _COMRN_H_

#include <windows.h>
#include <objbase.h>
#include "iregnode.h"

// 77016d1e (rn_com.cpp): the registry node dispenser (one for the process, made on the first call)
HRESULT GetRegNodeDispenser(IRegNodeDispenser** o_ppIRND);

#endif // _COMRN_H_
