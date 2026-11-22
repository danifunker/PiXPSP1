////    PRECOMP.HPP - Headers of GDI+'s copy of Uniscribe (shaping.lib)
//
//      The GDI+ engine headers (as the text imager has them), the public and private Uniscribe
//      headers, the OTLS library and the imager's text item. Written for the reconstruction of
//      text\uniscribe, which the XP and 2003 trees do not have.


#include "..\..\entry\precomp.hpp"

#define GDIPLUS 1   // The face and size caches are GDI+'s (usp_fontcache.hpp)
#include "text_rt.h"     // memmove is GDI+'s (GpMemmove)

#include "USP10.h"
#include "usp10p.h"
#include "usp_fontcache.hpp"

#include "unipart.hxx"
#include "unidir.hxx"
#include "usp_priv.hxx"
#include "usp_macro.hpp"
#include "brkclass.hxx"

#include "item.hpp"             // text\imager: GpTextItem, ItemScript

#include "otl_scrp.hxx"     // and otllib.h

#include "shaping.hpp"
#include "familyfallback.hpp"
