////    USP10P.H - Private interface of GDI+'s copy of Uniscribe: its shaping engines
//
//      In Uniscribe the private header declares what the DLL's own modules share. GDI+'s copy
//      has no API of its own; what is private here is the interface of the shaping engines,
//      which ShapingCache (shaping\shaping.cpp) calls through a table indexed by script.
//      Missing from the XP and 2003 trees; reconstructed from the SP1 gdiplus.dll (the engine
//      table, 66 entries of seven functions, and its callers).


#ifndef _USP10P_H_
#define _USP10P_H_


class GpFontFace;
struct FACE_CACHE;
struct SIZE_CACHE;
class otlList;
struct otlFeatureSet;


/////   Script bitmaps
//
//      A bit per script (eScript), as the face cache keeps them for GSUB, GPOS and the engines
//      that shape through OTL.


#define MAX_SCRIPT_BITS         96
#define SCRIPT_BITMAP_DWORDS    (MAX_SCRIPT_BITS / 32)

#define SCRIPTBIT_TEST(map, script)  ((map)[((script) & 0x3FF) >> 5] &  (1 << (((script) & 0x3FF) & 31)))
#define SCRIPTBIT_SET(map, script)   ((map)[((script) & 0x3FF) >> 5] |= (1 << (((script) & 0x3FF) & 31)))




/////   Shaping engine functions
//
//      As Uniscribe's engines, with the GpFontFace in place of the DC and the size cache in place
//      of the SCRIPT_CACHE.


typedef HRESULT (WINAPI FN_SHAPE)(
    const GpFontFace       *face,
    SIZE_CACHE            **sizeCache,
    const WCHAR            *string,
    INT                     length,
    INT                     maxGlyphs,
    SCRIPT_ANALYSIS        *analysis,
    WORD                   *glyphs,         // Out
    WORD                   *logClust,       // Out, length entries
    SCRIPT_VISATTR         *visAttr,        // Out
    INT                    *glyphCount      // Out
);

typedef HRESULT (WINAPI FN_PLACE)(
    const GpFontFace       *face,
    SIZE_CACHE            **sizeCache,
    const WORD             *glyphs,
    INT                     glyphCount,
    const SCRIPT_VISATTR   *visAttr,
    SCRIPT_ANALYSIS        *analysis,
    INT                    *advances,       // Out
    GOFFSET                *offsets,        // Out, optional
    ABC                    *abc             // Out, optional
);

typedef HRESULT (WINAPI FN_LOADENGINE)(
    const GpFontFace       *face,
    FACE_CACHE             *faceCache,
    INT                     script
);

typedef HRESULT (WINAPI FN_FREEENGINE)(
    FACE_CACHE             *faceCache,
    INT                     script
);

typedef HRESULT (WINAPI FN_RUNCHARWIDTHS)(
    const GpFontFace       *face,
    INT                     style,
    const WCHAR            *string,
    INT                     length,
    INT                     formatFlags,
    double                  designToIdeal,
    INT                     maxWidth,
    INT                    *advances,       // Out
    INT                    *width,          // Out
    INT                    *countAdvances   // Out
);

typedef REAL (WINAPI FN_GLYPHBUFFERFACTOR)();   // Glyphs to allocate per character

//  After GSUB: the logical clusters and visual attributes of the substituted glyphs, from the
//  character map and glyph information OTLS returns (OtlMapGlyphs is the one all engines use)

typedef HRESULT (WINAPI FN_OTLMAPGLYPHS)(
    const GpFontFace       *face,
    SIZE_CACHE            **sizeCache,
    const SCRIPT_ANALYSIS  *analysis,
    const WCHAR            *string,
    INT                     length,
    INT                     oldGlyphCount,
    const WORD             *oldCharMap,     // Before GSUB
    const WORD             *oldGlyphs,
    const SCRIPT_VISATTR   *oldVisAttr,
    const WORD             *charMap,        // After GSUB
    otlList                *glyphInfo,      // After GSUB
    WORD                   *logClust,       // Out
    SCRIPT_VISATTR         *visAttr         // Out
);


struct SHAPING_ENGINE
{
    FN_SHAPE               *Shape;
    FN_PLACE               *Place;
    FN_LOADENGINE          *Load;
    FN_FREEENGINE          *Free;
    FN_RUNCHARWIDTHS       *GetRunCharWidths;
    FN_GLYPHBUFFERFACTOR   *GlyphBufferFactor;
    FN_OTLMAPGLYPHS        *OtlMapGlyphs;
};

extern const SHAPING_ENGINE ShapingEngines[];      // [script], 66 entries


//  The engines (shaping\simple.cpp): every script without an engine of its own uses Default

FN_SHAPE            DefaultShape, ControlShape, DigitShape, MirrorShape;
FN_PLACE            DefaultPlace, ControlPlace;
FN_LOADENGINE       DefaultLoad, DigitLoad;
FN_FREEENGINE       DefaultFree, DigitFree;
FN_RUNCHARWIDTHS    DefaultGetRunCharWidths;
FN_GLYPHBUFFERFACTOR DefaultGlyphBufferFactor;
FN_OTLMAPGLYPHS     OtlMapGlyphs;


//  Shared by the engines

HRESULT WINAPI GetGlyphAdvances(            // Ideal or realized advances of the size cache
    const GpFontFace   *face,
    SIZE_CACHE         *sizeCache,
    const WORD         *glyphs,
    INT                 glyphCount,
    INT                *advances
);

HRESULT WINAPI GetGlyphABC(                 // The A and C widths of a run (zero)
    const GpFontFace   *face,
    SIZE_CACHE         *sizeCache,
    const WORD         *glyphs,
    INT                 glyphCount,
    const INT          *advances,
    INT                 overhang,
    INT                *abcA,
    INT                *abcC
);


//  OpenType processing after an engine has shaped or placed (shaping\otlshape.cpp)

HRESULT WINAPI OtlSubstitute(
    const GpFontFace       *face,
    SIZE_CACHE            **sizeCache,
    const WCHAR            *string,
    INT                     length,
    INT                     maxGlyphs,
    SCRIPT_ANALYSIS        *analysis,
    WORD                   *glyphs,         // In/out
    WORD                   *logClust,       // In/out
    SCRIPT_VISATTR         *visAttr,        // In/out
    INT                    *glyphCount,     // In/out
    FN_OTLMAPGLYPHS        *otlMapGlyphs,
    WORD                   *charMap,        // Out, optional: the character map after GSUB
    const otlFeatureSet    *featureSet      // NULL: the required features only
);

HRESULT WINAPI OtlPosition(
    const GpFontFace       *face,
    SIZE_CACHE            **sizeCache,
    otlList                *glyphInfo,      // NULL: rebuilt from the visual attributes
    INT                     charCount,
    const WORD             *glyphs,
    INT                     glyphCount,
    const SCRIPT_VISATTR   *visAttr,
    const WORD             *charMap,
    SCRIPT_ANALYSIS        *analysis,
    INT                    *advances,       // In/out
    GOFFSET                *offsets,        // In/out
    ABC                    *abc,            // Out, optional
    const otlFeatureSet    *featureSet      // NULL: the required features only
);


#endif  // _USP10P_H_
