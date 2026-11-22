////    OTL_SCRP.HXX - OpenType script tags of the GDI+ scripts
//
//      The tag OTLS is given for each ItemScript (item.hpp), as the table of the SP1 gdiplus.dll
//      has them (66 entries followed by the IOTLClient vtable). Scripts without an OpenType tag,
//      and the number and mirror scripts that the item analysis adds, use 'dflt'. Missing from
//      the XP and 2003 trees.


#ifndef _OTL_SCRP_HXX_
#define _OTL_SCRP_HXX_

#ifndef OTL_DEFAULT_TAG
#include "otllib.h"     // (it has no include guard)
#endif


//  An OpenType tag as it is stored in the font (the bytes in order), which is how OTLS
//  compares tags: OTL_DEFAULT_TAG is OTLTAG('d','f','l','t')

#define OTLTAG(a,b,c,d)  ((otlTag)((BYTE)(a) | ((BYTE)(b) << 8) | ((BYTE)(c) << 16) | ((ULONG)(BYTE)(d) << 24)))


extern const otlTag OtlScriptTags[SCRIPT_ENGINE_COUNT];   // [ItemScript]


#endif  // _OTL_SCRP_HXX_
