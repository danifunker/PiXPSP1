//
// catqcs_i.c: the IIDs of the private catalog interfaces of COM+ that the XP tree does not declare
// (inc\catqcs.h; their values are those of the x86 prvidl.lib/mtxidl.lib the tree publishes).
//

#include <objbase.h>

#define DEFINE_COMPLUS_IID(name, l, w1, w2, b1, b2, b3, b4, b5, b6, b7, b8) \
    EXTERN_C const IID name = { l, w1, w2, { b1, b2, b3, b4, b5, b6, b7, b8 } }

DEFINE_COMPLUS_IID(IID_IComApplInfo,  0x000001ec, 0, 0, 0xc0, 0, 0, 0, 0, 0, 0, 0x46);
DEFINE_COMPLUS_IID(IID_IComApplInfo2, 0x000001e3, 0, 0, 0xc0, 0, 0, 0, 0, 0, 0, 0x46);
