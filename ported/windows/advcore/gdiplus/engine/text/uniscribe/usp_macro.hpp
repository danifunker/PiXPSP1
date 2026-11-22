////    USP_MACRO.HPP - Small helpers of GDI+'s copy of Uniscribe
//
//      Missing from the XP and 2003 trees. What the shaping engines of the SP1 gdiplus.dll
//      repeat everywhere: the visual attributes they give glyphs and the tests of the analysis.


#ifndef _USP_MACRO_HPP_
#define _USP_MACRO_HPP_


#ifndef MAX
#define MAX(a, b)   ((a) > (b) ? (a) : (b))
#endif
#ifndef MIN
#define MIN(a, b)   ((a) < (b) ? (a) : (b))
#endif


//  SCRIPT_VISATTR words the engines write (uJustification, fClusterStart, fZeroWidth)

#define VISATTR_CHARACTER   0x0012      // SCRIPT_JUSTIFY_CHARACTER, cluster start
#define VISATTR_BLANK       0x0014      // SCRIPT_JUSTIFY_BLANK, cluster start
#define VISATTR_ZEROWIDTH   0x0050      // SCRIPT_JUSTIFY_NONE, cluster start, zero width
#define VISATTR_CONTROL     0x0014      // A control character: blank, cluster start

#define VISATTR_DIACRITIC_BIT   0x0020
#define VISATTR_ZEROWIDTH_BIT   0x0040

#define VISATTR_WORD(v)     (*(WORD *)&(v))


//  The visual attribute of a glyph mapped from a character: blank if it is the space glyph

#define VISATTR_FOR_GLYPH(glyph, blank)  ((WORD)((glyph) == (blank) ? VISATTR_BLANK : VISATTR_CHARACTER))


//  Glyphs come in visual order for RTL runs unless the analysis asks for logical order;
//  GDI+ always sets fLogicalOrder (ScriptAnalysis)

#define ANALYSIS_REVERSED(psa)  ((psa)->fRTL && !(psa)->fLogicalOrder)


//  An HRESULT to the GpStatus GDI+ returns

inline GpStatus StatusFromHResult(HRESULT hr)
{
    if (SUCCEEDED(hr))
        return Ok;
    if (hr == E_OUTOFMEMORY)
        return OutOfMemory;
    if (hr == E_INVALIDARG)
        return InvalidParameter;
    return GenericError;
}


#endif  // _USP_MACRO_HPP_
