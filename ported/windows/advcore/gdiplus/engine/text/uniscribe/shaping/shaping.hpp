////    SHAPING.HPP - The shaping cache of a font face, and the word breaking functions
//
//      GDI+'s interface to its copy of Uniscribe: entry\fontface.hpp declares class ShapingCache
//      "implemented in ..\text\uniscribe\shaping" and the text imager calls the methods below
//      (fulltextimager.cpp, lineservicescallbacks.cpp, glyphplacement.cpp). Missing from the XP
//      and 2003 trees; reconstructed from those call sites and from the SP1 gdiplus.dll.


#ifndef _SHAPING_HPP_
#define _SHAPING_HPP_


class GpTextItem;
class GpFaceRealization;
class GpMatrix;




/////   ScriptAnalysis
//
//      The SCRIPT_ANALYSIS Uniscribe's engines take, made from a GDI+ text item: eScript is the
//      ItemScript, fRTL the bidi level's parity, fLinkBefore the item's LeadingJoin state, and
//      logical order always. The state carries the digit substitution, Arabic form shaping and
//      symmetric swapping of the item, the formatting flag that displays format controls, and
//      the two bits the engines keep between runs (fEngineReserved).


class ScriptAnalysis
{
public:
    ScriptAnalysis(
        const GpTextItem   *item,
        INT                 formatFlags,
        USHORT              engineState
    );

    SCRIPT_ANALYSIS Sa;
};




/////   ShapingCache
//
//      Created for each GpFontFace by ShapingCacheFactory::Create (entry\font.cpp). Owns the
//      face cache of Uniscribe; each call builds a size cache for its metrics.


class ShapingCache
{
public:
    ShapingCache(const GpFontFace *face);
    ~ShapingCache();

    GpStatus GetStatus() const { return Status; }


    //  Characters to glyphs. The buffers are allocated here (GpMalloc) and released by the
    //  caller (lsrun's delete []).

    GpStatus GetGlyphs(
        const GpTextItem   *item,
        const WCHAR        *string,
        INT                 length,
        INT                 formatFlags,
        BOOL                hotkey,         // String may contain WCH_IGNORABLE hotkey markers
        WORD              **glyphMap,       // Out: length entries
        WORD              **glyphs,         // Out
        SCRIPT_VISATTR    **glyphProperties,// Out
        INT                *glyphCount,     // Out
        USHORT             *engineState     // Out
    );


    //  Advances and offsets of a glyph string, in ideal units (no realization) or as realized

    GpStatus GetGlyphPositions(
        const GpTextItem        *item,
        const WORD              *glyphs,
        const SCRIPT_VISATTR    *glyphProperties,
        INT                      glyphCount,
        INT                      formatFlags,
        const GpFaceRealization *faceRealization,   // NULL: nominal design advances
        INT                      style,
        INT                      emX,               // Pixels per em
        INT                      emY,
        double                   designToIdeal,
        REAL                     tracking,
        INT                     *advances,          // Out
        GOFFSET                 *offsets,           // Out, optional
        INT                     *totalAdvance,      // Out, optional
        USHORT                  *engineState        // In/out, optional
    );


    //  Character widths for Line Services' fetch, stopping once maxWidth is reached

    GpStatus GetRunCharWidths(
        const GpTextItem   *item,
        INT                 style,
        const WCHAR        *string,
        INT                 length,
        INT                 formatFlags,
        double              designToIdeal,
        INT                 maxWidth,
        INT                *advances,       // Out
        INT                *width,          // Out
        INT                *countAdvances   // Out
    );


    //  Hinted placement of a glyph string on a device

    GpStatus GetRealizedGlyphPlacement(
        const GpTextItem        *item,
        const WORD              *glyphs,
        const SCRIPT_VISATTR    *glyphProperties,
        INT                      glyphCount,
        INT                      formatFlags,
        const GpMatrix          *worldToDevice,
        REAL                     worldToIdeal,
        REAL                     emSize,
        const GpFaceRealization *faceRealization,
        INT                     *advances,          // Out
        GOFFSET                 *offsets,           // Out, optional
        INT                     *totalAdvance       // Out, optional
    );


private:
    HRESULT LoadEngine(INT script);

    HRESULT ShapeWithBuffers(
        FN_SHAPE           *shape,
        FN_OTLMAPGLYPHS    *otlMapGlyphs,
        const WCHAR        *string,
        INT                 length,
        SCRIPT_ANALYSIS    *analysis,
        const GpTextItem   *item,
        INT                 formatFlags,
        BOOL                hotkey,
        REAL                glyphBufferFactor,
        WORD              **glyphs,
        WORD              **glyphMap,
        SCRIPT_VISATTR    **glyphProperties,
        INT                *glyphCount
    );

    HRESULT Shape(
        FN_SHAPE           *shape,
        FN_OTLMAPGLYPHS    *otlMapGlyphs,
        const WCHAR        *string,
        INT                 length,
        SCRIPT_ANALYSIS    *analysis,
        const GpTextItem   *item,
        INT                 formatFlags,
        BOOL                hotkey,
        WORD               *glyphs,
        WORD               *glyphMap,
        SCRIPT_VISATTR     *glyphProperties,
        INT                 maxGlyphs,
        INT                *glyphCount
    );

    HRESULT Place(
        FN_PLACE               *place,
        SIZE_CACHE             *sizeCache,
        SCRIPT_ANALYSIS        *analysis,
        const WORD             *glyphs,
        const SCRIPT_VISATTR   *glyphProperties,
        INT                     glyphCount,
        INT                    *advances,
        GOFFSET                *offsets,
        INT                    *totalAdvance,
        USHORT                 *engineState
    );

    GpStatus        Status;
    FACE_CACHE     *FaceCache;
};




/////   Word breaking (break.cpp)
//
//      ScriptBreak's semantics: one SCRIPT_LOGATTR per character.


HRESULT WINAPI SimpleBreak(
    const WCHAR             *string,
    INT                      length,
    const SCRIPT_ANALYSIS   *analysis,
    SCRIPT_LOGATTR          *breaks
);

HRESULT WINAPI ThaiBreak(           // The SIAM dictionaries (resources SIAMMAIN, SIAMSPL)
    const WCHAR             *string,
    INT                      length,
    const SCRIPT_ANALYSIS   *analysis,
    SCRIPT_LOGATTR          *breaks
);


#endif  // _SHAPING_HPP_
