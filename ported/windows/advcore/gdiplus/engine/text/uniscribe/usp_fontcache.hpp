////    USP_FONTCACHE.HPP - GDI+'s face and size caches for its copy of Uniscribe
//
//      In Uniscribe a SCRIPT_CACHE points to a SIZE_CACHE, which points to the FACE_CACHE of the
//      font. GDI+ has no DC: the face cache belongs to a GpFontFace (ShapingCache, shaping.hpp)
//      and the size cache is built on the stack for each call from the em size, the design to
//      ideal scale and the face realization. The text imager defines GDIPLUS before including
//      this header (precomp.hpp: "Override SIZE_CACHE & FACE_CACHE").
//
//      Reconstructed from the SP1 gdiplus.dll: the face cache is the 0x1EC byte object
//      ShapingCache allocates (its constructor reads OS/2 and cmap, its destructor frees the
//      engines' data), the size cache the 0x3C byte object built before shaping and placing.


#ifndef _USP_FONTCACHE_HPP_
#define _USP_FONTCACHE_HPP_


class GpFontFace;
class GpFaceRealization;
template <class C> class IntMap;


#define SCRIPT_ENGINE_COUNT     66      // ScriptMax of item.hpp: one engine slot per script
#define KASHIDA_EXTENDER_MAX    9


//  Values of FACE_CACHE.EngineData[script] other than an engine's own data

#define ENGINE_NOT_LOADED       ((void *) -1)   // The engine's Load has not been called
#define ENGINE_NOT_SUPPORTED    ((void *)  0)   // Load failed: the font cannot do the script
#define ENGINE_LOADED           ((void *) -2)   // Loaded, no data of its own


//  OpenType tables of a face, as GpFontFace keeps them (first DWORD overwritten with the size)

struct OTL_TABLES
{
    BYTE   *Gpos;
    BYTE   *Gsub;
    BYTE   *Gdef;
};

#define OTL_TABLES_FAILED       ((OTL_TABLES *) -1)




/////   FACE_CACHE
//
//      One for each GpFontFace that has a ShapingCache.


struct FACE_CACHE
{
    FACE_CACHE(const GpFontFace *face);
    ~FACE_CACHE();

    const GpFontFace       *Face;

    //  Fonts of the Windows 3.1 Arabic and Hebrew systems, whose charset is the high byte of
    //  fsSelection in OS/2 (not supported by this reconstruction: see LoadLegacyFont)

    INT                     LegacyCharset;      // ARABIC_CHARSET... or -1
    INT                     LegacyFontType;     // 0: a Unicode font

    //  OpenType

    OTL_TABLES             *OtlTables;          // 0 until loaded, OTL_TABLES_FAILED
    DWORD                   GsubScripts[SCRIPT_BITMAP_DWORDS];  // Scripts in the GSUB script list
    DWORD                   GposScripts[SCRIPT_BITMAP_DWORDS];  // Scripts in the GPOS script list
    DWORD                   OtlEngineScripts[SCRIPT_BITMAP_DWORDS]; // Shaped through OTL by their engine

    SCRIPT_FONTPROPERTIES   FontProperties;     // wgBlank, wgDefault, wgInvalid, wgKashida
    WORD                    KashidaExtenders[KASHIDA_EXTENDER_MAX];  // JSTF extender glyphs of Arabic
    WORD                    KashidaGlyph;       // wgKashida as loaded

    IntMap<UINT16>         *Cmap[2];            // [fRTL]: the cmap of the face for both

    void                   *EngineData[SCRIPT_ENGINE_COUNT];

    GpStatus                Status;
};




/////   SIZE_CACHE
//
//      The metrics of one call: what Uniscribe took from the DC.


struct SIZE_CACHE
{
    SIZE_CACHE(
        FACE_CACHE              *faceCache,
        const GpFaceRealization *faceRealization,   // NULL: nominal (ideal) metrics
        INT                      style,
        BOOL                     vertical,
        INT                      emX,               // Pixels per em
        INT                      emY,
        double                   designToIdeal,
        REAL                     tracking
    );

    INT                      PixelsPerEmX;
    INT                      PixelsPerEmY;
    UINT16                   DesignEmHeight;    // fwdUnitsPerEm
    double                   DesignToIdeal;
    REAL                     Tracking;
    INT                      Style;
    BOOL                     Vertical;
    FACE_CACHE              *FaceCache;
    const GpFaceRealization *FaceRealization;
};


#endif  // _USP_FONTCACHE_HPP_
