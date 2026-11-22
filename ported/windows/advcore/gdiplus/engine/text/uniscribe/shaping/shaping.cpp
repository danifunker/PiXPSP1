////    SHAPING.CPP - ShapingCache: the face cache of Uniscribe for a GpFontFace
//
//      Reconstructed from the SP1 gdiplus.dll: ShapingCacheFactory (entry\fontface.hpp), the
//      face cache constructor (OS/2 code pages, symbol font remapping, the special glyphs), the
//      engine loading, and the four calls of the text imager with the buffer management and
//      hotkey handling around the engines.


#include "precomp.hpp"




/////   ShapingCacheFactory


GpStatus ShapingCacheFactory::Create(const GpFontFace *face)
{
    if (!face)
        return InvalidParameter;

    Cache = new ShapingCache(face);
    if (!Cache)
        return OutOfMemory;

    GpStatus status = Cache->GetStatus();
    if (status != Ok)
    {
        delete Cache;
        Cache = NULL;
    }
    return status;
}


void ShapingCacheFactory::Destroy()
{
    if (Cache)
    {
        delete Cache;
        Cache = NULL;
    }
}




/////   FACE_CACHE


static inline UINT16 BE16(const BYTE *p)
{
    return (UINT16)((p[0] << 8) | p[1]);
}


//  The extender glyphs JSTF gives Arabic (up to 9; the first becomes wgKashida). FALSE if
//  there are any.

static BOOL NoJstfKashida(FACE_CACHE *faceCache)
{
    const GpFontFace *face = faceCache->Face;
    BYTE *jstf = NULL;
    INT   size = 0;
    BOOL  none = FALSE;

    if (face->GetFontData('FTSJ', &size, &jstf) != Ok)
        return FALSE;

    UINT scriptCount = BE16(jstf + 4);
    UINT i = 0;

    while (i < scriptCount && *(UINT32 *)(jstf + 6 + 6*i) != 'bara')     // "arab" as stored
    {
        i++;
    }

    if (i >= scriptCount)
    {
        none = TRUE;
    }
    else
    {
        const BYTE *script   = jstf + BE16(jstf + 6 + 6*i + 4);
        const BYTE *extender = script + BE16(script);
        UINT        count    = BE16(extender);

        if (count == 0)
        {
            none = TRUE;
        }
        else
        {
            for (UINT j = 0; j < count && j < KASHIDA_EXTENDER_MAX; j++)
            {
                faceCache->KashidaExtenders[j] = BE16(extender + 2 + 2*j);
            }
            faceCache->FontProperties.wgKashida = faceCache->KashidaExtenders[0];
        }
    }

    face->ReleaseFontData();
    return none;
}


FACE_CACHE::FACE_CACHE(const GpFontFace *face)
:   Face            (face),
    LegacyCharset   (-1),
    LegacyFontType  (0),
    OtlTables       (NULL),
    KashidaGlyph    (0),
    Status          (Ok)
{
    GpFontFace     *mutableFace = const_cast<GpFontFace *>(face);
    IntMap<UINT16> *cmap        = const_cast<IntMap<UINT16> *>(&face->GetCmap());
    UINT16          missing     = face->GetMissingGlyph();

    INT i;
    for (i = 0; i < SCRIPT_BITMAP_DWORDS; i++)
    {
        GsubScripts[i] = GposScripts[i] = OtlEngineScripts[i] = 0;
    }

    BYTE *os2  = NULL;
    INT   size = 0;

    if (face->GetFontData('2/SO', &size, &os2) == Ok)
    {
        if (    size >= 0x4E
            &&  (BE16(os2) == 0 || size >= 0x56))
        {
            if (BE16(os2) != 0)
            {
                mutableFace->SetSupportedCodePages(*(UNALIGNED __int64 *)(os2 + 0x4E));
            }

            INT charset = -1;

            //  The high byte of fsSelection is the charset of the old Arabic and Hebrew fonts
            //  (those whose characters start at 0 or in the private area)

            if (    (os2[0x40] >= 0xF0 || os2[0x40] == 0)
                &&  os2[0x3E] != 0)
            {
                charset = os2[0x3E];
                mutableFace->SetSymbol(FALSE);
            }
            else if (face->IsSymbol())
            {
                //  A symbol font: make its characters available at both U+00xx and U+F0xx

                UINT firstChar = BE16(os2 + 0x40);
                UINT lastChar  = BE16(os2 + 0x42);

                charset = SYMBOL_CHARSET;

                if (lastChar >= 0xF020)
                {
                    for (INT c = 0x20; Status == Ok && c <= 0xFF; c++)
                    {
                        if (cmap->Lookup(c) == missing)
                            Status = cmap->Insert(c, cmap->Lookup(c + 0xF000));
                    }
                }
                else if (firstChar <= 0xFF && os2[0x20] == 5)    // bFamilyType: pictorial
                {
                    for (INT c = 0x20; Status == Ok && c <= 0xFF; c++)
                    {
                        if (cmap->Lookup(c + 0xF000) == missing)
                            Status = cmap->Insert(c + 0xF000, cmap->Lookup(c));
                    }
                }
                else
                {
                    mutableFace->SetSymbol(FALSE);
                }
            }

            if (face->IsSymbol())
            {
                //  And at the characters the bytes are in the ANSI code page

                if (    Globals::ACP == 932
                    ||  Globals::ACP == 936
                    ||  Globals::ACP == 949
                    ||  Globals::ACP == 950)
                {
                    for (INT c = 0x20; c <= 0xFF; c++)
                    {
                        CHAR  byte = (CHAR)c;
                        WCHAR wc;

                        if (    MultiByteToWideChar(Globals::ACP, 0, &byte, 1, &wc, 1) > 0
                            &&  cmap->Lookup(wc) == missing
                            &&  cmap->Lookup(c) != missing)
                        {
                            cmap->Insert(wc, cmap->Lookup(c));
                        }
                    }
                }
                else
                {
                    WCHAR *unicode = (WCHAR *)GpMalloc(0x2A0);     // 0xE0 characters, then the bytes
                    if (unicode)
                    {
                        CHAR *bytes = (CHAR *)(unicode + 0xE0);
                        for (INT c = 0x20; c <= 0xFF; c++)
                        {
                            bytes[c - 0x20] = (CHAR)c;
                        }

                        INT count = MultiByteToWideChar(Globals::ACP, 0, bytes, 0xE0, unicode, 0xE0);

                        for (INT j = 0; j < count; j++)
                        {
                            if (    cmap->Lookup(unicode[j]) == missing
                                &&  cmap->Lookup(j + 0x20) != missing)
                            {
                                cmap->Insert(unicode[j], cmap->Lookup(j + 0x20));
                            }
                        }
                        GpFree(unicode);
                    }
                }
            }

            //  The Arabic and Hebrew charsets (0xB1 - 0xB4) of the Windows 3.1 fonts were mapped
            //  through tables of each system here (LoadLegacyFont of the binary): not
            //  reconstructed. Such a font is used through its cmap as it is; what it has no glyph
            //  for falls back to another font.

            LegacyCharset  = charset;
            LegacyFontType = 0;
        }

        face->ReleaseFontData();
    }


    //  Special glyphs

    FontProperties.cBytes         = 0;
    FontProperties.wgDefault      = 0;
    FontProperties.wgBlank        = cmap->Lookup(' ');
    FontProperties.wgInvalid      = cmap->Lookup(0xF71B);
    if (!FontProperties.wgInvalid)
        FontProperties.wgInvalid  = cmap->Lookup(U_ZWSP);
    if (!FontProperties.wgInvalid)
        FontProperties.wgInvalid  = cmap->Lookup(' ');
    FontProperties.wgKashida      = 0xFFFF;
    FontProperties.iKashidaWidth  = -1;
    for (i = 0; i < KASHIDA_EXTENDER_MAX; i++)
    {
        KashidaExtenders[i] = 0xFFFF;
    }

    if (NoJstfKashida(this))
    {
        UINT16 kashida = cmap->Lookup(0x0640);
        if (kashida != FontProperties.wgDefault)
            FontProperties.wgKashida = kashida;
    }

    KashidaGlyph = FontProperties.wgKashida;

    for (i = 0; i < SCRIPT_ENGINE_COUNT; i++)
    {
        EngineData[i] = ENGINE_NOT_LOADED;
    }

    Cmap[0] = cmap;
    Cmap[1] = cmap;
}


FACE_CACHE::~FACE_CACHE()
{
    for (INT script = 0; script < SCRIPT_ENGINE_COUNT; script++)
    {
        if (    EngineData[script] != ENGINE_NOT_SUPPORTED
            &&  EngineData[script] != ENGINE_NOT_LOADED
            &&  EngineData[script] != ENGINE_LOADED)
        {
            ShapingEngines[script].Free(this, script);
        }
    }

    if (OtlTables && OtlTables != OTL_TABLES_FAILED)
    {
        GpFree(OtlTables);
    }
}




/////   ShapingCache


ShapingCache::ShapingCache(const GpFontFace *face)
:   Status      (Ok),
    FaceCache   (NULL)
{
    if (!face)
    {
        Status = GenericError;
        return;
    }

    FaceCache = new FACE_CACHE(face);
    if (!FaceCache)
    {
        Status = OutOfMemory;
        return;
    }

    if (FaceCache->Status != Ok)
    {
        Status = GenericError;
    }
}


ShapingCache::~ShapingCache()
{
    if (FaceCache)
    {
        delete FaceCache;
    }
}


//  The engine of a script, loaded on first use. USP_E_SCRIPT_NOT_IN_FONT if the font cannot do
//  the script: the default engine is used then.

HRESULT ShapingCache::LoadEngine(INT script)
{
    if (FaceCache->EngineData[script] == ENGINE_NOT_LOADED)
    {
        if (FAILED(ShapingEngines[script].Load(FaceCache->Face, FaceCache, script)))
        {
            FaceCache->EngineData[script] = ENGINE_NOT_SUPPORTED;
            return USP_E_SCRIPT_NOT_IN_FONT;
        }
    }

    return FaceCache->EngineData[script] != ENGINE_NOT_SUPPORTED ? S_OK : USP_E_SCRIPT_NOT_IN_FONT;
}




/////   GetGlyphs


GpStatus ShapingCache::GetGlyphs(
    const GpTextItem   *item,
    const WCHAR        *string,
    INT                 length,
    INT                 formatFlags,
    BOOL                hotkey,
    WORD              **glyphMap,
    WORD              **glyphs,
    SCRIPT_VISATTR    **glyphProperties,
    INT                *glyphCount,
    USHORT             *engineState
)
{
    if (length >= 0x10000)
        return InvalidParameter;

    FN_SHAPE        *shape        = DefaultShape;
    FN_OTLMAPGLYPHS *otlMapGlyphs = OtlMapGlyphs;
    REAL             factor       = 1.0f;

    //  Symbol fonts are shaped by the default engine whatever the script

    if (    !FaceCache->Face->IsSymbol()
        &&  SUCCEEDED(LoadEngine(item->Script)))
    {
        shape        = ShapingEngines[item->Script].Shape;
        otlMapGlyphs = ShapingEngines[item->Script].OtlMapGlyphs;
        factor       = ShapingEngines[item->Script].GlyphBufferFactor();
    }

    ScriptAnalysis analysis(item, formatFlags, *engineState);
    INT            count;

    HRESULT hr = ShapeWithBuffers(
        shape, otlMapGlyphs,
        string, length, &analysis.Sa, item, formatFlags, hotkey, factor,
        glyphs, glyphMap, glyphProperties, &count
    );

    if (FAILED(hr))
    {
        //  The engine could not: nominal glyphs

        hr = ShapeWithBuffers(
            DefaultShape, OtlMapGlyphs,
            string, length, &analysis.Sa, item, formatFlags, hotkey, 1.0f,
            glyphs, glyphMap, glyphProperties, &count
        );
    }

    if (FAILED(hr))
        return StatusFromHResult(hr);

    if (    (item->Flags & ItemSideways)
        &&  FaceCache->Face->GetVerticalSubstitutionOriginals())
    {
        SubstituteVerticalGlyphs(
            *glyphs,
            (UINT16)count,
            FaceCache->Face->GetVerticalSubstitutionCount(),
            FaceCache->Face->GetVerticalSubstitutionOriginals(),
            FaceCache->Face->GetVerticalSubstitutionSubstitutions()
        );
    }

    *glyphCount  = count;
    *engineState = analysis.Sa.s.fEngineReserved;
    return Ok;
}


//  Glyph buffers of length * factor glyphs, larger by half each time the engine finds them too
//  small

static HRESULT AllocateGlyphBuffers(
    INT                 length,
    REAL                factor,
    WORD              **glyphMap,
    WORD              **glyphs,
    SCRIPT_VISATTR    **glyphProperties,
    INT                *maxGlyphs
)
{
    *maxGlyphs = GpRound(length * factor);
    if (*maxGlyphs >= 0x10000)
        return E_INVALIDARG;

    *glyphMap        = (WORD *)GpMalloc(length * sizeof(WORD));
    *glyphs          = (WORD *)GpMalloc(*maxGlyphs * sizeof(WORD));
    *glyphProperties = (SCRIPT_VISATTR *)GpMalloc(*maxGlyphs * sizeof(SCRIPT_VISATTR));

    if (!*glyphMap || !*glyphs || !*glyphProperties)
        return E_OUTOFMEMORY;

    return S_OK;
}


static void FreeGlyphBuffers(
    WORD              **glyphMap,
    WORD              **glyphs,
    SCRIPT_VISATTR    **glyphProperties
)
{
    if (*glyphMap)        { GpFree(*glyphMap);        *glyphMap = NULL; }
    if (*glyphs)          { GpFree(*glyphs);          *glyphs = NULL; }
    if (*glyphProperties) { GpFree(*glyphProperties); *glyphProperties = NULL; }
}


HRESULT ShapingCache::ShapeWithBuffers(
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
)
{
    INT     maxGlyphs;
    HRESULT hr = AllocateGlyphBuffers(length, glyphBufferFactor, glyphMap, glyphs, glyphProperties, &maxGlyphs);

    while (SUCCEEDED(hr))
    {
        hr = Shape(
            shape, otlMapGlyphs, string, length, analysis, item, formatFlags, hotkey,
            *glyphs, *glyphMap, *glyphProperties, maxGlyphs, glyphCount
        );

        if (hr != E_OUTOFMEMORY)
            break;

        FreeGlyphBuffers(glyphMap, glyphs, glyphProperties);
        glyphBufferFactor = (REAL)(glyphBufferFactor * 1.5);
        hr = AllocateGlyphBuffers(length, glyphBufferFactor, glyphMap, glyphs, glyphProperties, &maxGlyphs);
    }

    if (FAILED(hr))
    {
        FreeGlyphBuffers(glyphMap, glyphs, glyphProperties);
    }
    return hr;
}


//  One shaping, then the OpenType substitution. Hotkey markers (WCH_IGNORABLE, put in place of
//  '&' by the imager) are taken out of the string for the engine and put back after: each joins
//  the cluster of the character after it, or gets a zero width blank at the end of the string.
//  The string is the imager's own buffer and is rewritten in place.

HRESULT ShapingCache::Shape(
    FN_SHAPE           *shape,
    FN_OTLMAPGLYPHS    *otlMapGlyphs,
    const WCHAR        *constString,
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
)
{
    WCHAR *string = const_cast<WCHAR *>(constString);

    SIZE_CACHE  sizeCache(
        FaceCache,
        NULL,
        0,
        (item->Flags & ItemSideways) ? TRUE : FALSE,
        FaceCache->Face->GetDesignEmHeight(),
        FaceCache->Face->GetDesignEmHeight(),
        1.0,
        1.0f
    );
    SIZE_CACHE *sizeCachePointer = &sizeCache;
    const GpFontFace *face = FaceCache->Face;

    HRESULT hr;
    INT     first = 0;

    if (hotkey && shape != ControlShape)
    {
        while (first < length && string[first] != WCH_IGNORABLE)
        {
            first++;
        }
    }

    if (!hotkey || shape == ControlShape || first >= length)
    {
        hr = shape(face, &sizeCachePointer, string, length, maxGlyphs, analysis,
                   glyphs, glyphMap, glyphProperties, glyphCount);
    }
    else
    {
        //  Take the markers out; their positions are kept at the end of the glyph buffer,
        //  the first one in the last entry

        INT removed = 0;
        INT write   = first;
        INT read    = first;

        while (read < length)
        {
            while (read < length && string[read] == WCH_IGNORABLE)
            {
                removed++;
                glyphs[maxGlyphs - removed] = (WORD)read;
                read++;
            }
            while (read < length && string[read] != WCH_IGNORABLE)
            {
                string[write++] = string[read++];
            }
        }

        if (removed == length)
        {
            return ControlShape(face, &sizeCachePointer, string, length, maxGlyphs, analysis,
                                glyphs, glyphMap, glyphProperties, glyphCount);
        }

        hr = shape(face, &sizeCachePointer, string, length - removed, maxGlyphs - removed,
                   analysis, glyphs, glyphMap, glyphProperties, glyphCount);
        if (FAILED(hr))
            return hr;

        //  Put them back, the lowest position first, a run of adjacent markers at a time

        INT remaining = removed;
        INT slot      = maxGlyphs - 1;
        INT lastSlot  = maxGlyphs - removed;

        while (remaining > 0)
        {
            INT position = glyphs[slot];
            INT run      = 1;

            while (slot - run >= lastSlot && glyphs[slot - run] == position + run)
            {
                run++;
            }

            if (position < length - remaining)
            {
                INT moved = length - remaining - position;
                GpMemmove(&string[position + run],   &string[position],   moved * sizeof(WCHAR));
                GpMemmove(&glyphMap[position + run], &glyphMap[position], moved * sizeof(WORD));
            }

            remaining -= run;
            slot      -= run;

            if (position + run >= length)
            {
                for (INT i = 0; i < run; i++)
                {
                    glyphs[*glyphCount] = FaceCache->FontProperties.wgBlank;
                    VISATTR_WORD(glyphProperties[*glyphCount]) = VISATTR_ZEROWIDTH;
                    string[position + i]   = WCH_IGNORABLE;
                    glyphMap[position + i] = (WORD)*glyphCount;
                    (*glyphCount)++;
                }
            }
            else
            {
                WORD following = glyphMap[position + run];
                for (INT i = run - 1; i >= 0; i--)
                {
                    string[position + i]   = WCH_IGNORABLE;
                    glyphMap[position + i] = following;
                }
            }
        }
    }

    if (SUCCEEDED(hr))
    {
        hr = OtlSubstitute(
            face, &sizeCachePointer, string, length, maxGlyphs, analysis,
            glyphs, glyphMap, glyphProperties, glyphCount, otlMapGlyphs, NULL, NULL
        );
    }
    return hr;
}




/////   GetGlyphPositions


GpStatus ShapingCache::GetGlyphPositions(
    const GpTextItem        *item,
    const WORD              *glyphs,
    const SCRIPT_VISATTR    *glyphProperties,
    INT                      glyphCount,
    INT                      formatFlags,
    const GpFaceRealization *faceRealization,
    INT                      style,
    INT                      emX,
    INT                      emY,
    double                   designToIdeal,
    REAL                     tracking,
    INT                     *advances,
    GOFFSET                 *offsets,
    INT                     *totalAdvance,
    USHORT                  *engineState
)
{
    FN_PLACE *place = DefaultPlace;

    if (SUCCEEDED(LoadEngine(item->Script)))
    {
        place = ShapingEngines[item->Script].Place;
    }

    ScriptAnalysis analysis(item, formatFlags, engineState ? *engineState : 0);

    SIZE_CACHE sizeCache(
        FaceCache,
        faceRealization,
        style,
        (item->Flags & ItemSideways) ? TRUE : FALSE,
        emX,
        emY,
        designToIdeal,
        tracking
    );

    HRESULT hr = Place(place, &sizeCache, &analysis.Sa, glyphs, glyphProperties, glyphCount,
                       advances, offsets, totalAdvance, engineState);
    if (FAILED(hr))
    {
        hr = Place(DefaultPlace, &sizeCache, &analysis.Sa, glyphs, glyphProperties, glyphCount,
                   advances, offsets, totalAdvance, engineState);
    }

    return FAILED(hr) ? GenericError : Ok;
}


HRESULT ShapingCache::Place(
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
)
{
    ABC abc = {0, 0, 0};
    const GpFontFace *face = FaceCache->Face;

    HRESULT hr = place(face, &sizeCache, glyphs, glyphCount, glyphProperties, analysis,
                       advances, offsets, &abc);
    if (FAILED(hr))
        return hr;

    hr = OtlPosition(face, &sizeCache, NULL, 0, glyphs, glyphCount, glyphProperties, NULL,
                     analysis, advances, offsets, &abc, NULL);
    if (FAILED(hr))
        return hr;

    if (totalAdvance)
    {
        *totalAdvance = abc.abcA + abc.abcB + abc.abcC;
    }
    if (engineState)
    {
        *engineState = analysis->s.fEngineReserved;
    }
    return hr;
}




/////   GetRunCharWidths
//
//      The engine of the script is used without loading it: it does not depend on the font.


GpStatus ShapingCache::GetRunCharWidths(
    const GpTextItem   *item,
    INT                 style,
    const WCHAR        *string,
    INT                 length,
    INT                 formatFlags,
    double              designToIdeal,
    INT                 maxWidth,
    INT                *advances,
    INT                *width,
    INT                *countAdvances
)
{
    HRESULT hr = ShapingEngines[item->Script].GetRunCharWidths(
        FaceCache->Face, style, string, length, formatFlags, designToIdeal,
        maxWidth, advances, width, countAdvances
    );

    return StatusFromHResult(hr);
}




/////   GetRealizedGlyphPlacement
//
//      The realized advances along the baseline: the ideal units per device unit are those of
//      the world to device transform along the baseline direction.


GpStatus ShapingCache::GetRealizedGlyphPlacement(
    const GpTextItem        *item,
    const WORD              *glyphs,
    const SCRIPT_VISATTR    *glyphProperties,
    INT                      glyphCount,
    INT                      formatFlags,
    const GpMatrix          *worldToDevice,
    REAL                     worldToIdeal,
    REAL                     emSize,
    const GpFaceRealization *faceRealization,
    INT                     *advances,
    GOFFSET                 *offsets,
    INT                     *totalAdvance
)
{
    if (!advances && !offsets && !totalAdvance)
        return InvalidParameter;

    PointF baseline(0, 0);

    if (item->Flags & ItemVertical)
        baseline.Y = 1;
    else
        baseline.X = 1;

    worldToDevice->Transform(&baseline);
    baseline.X -= worldToDevice->GetDx();
    baseline.Y -= worldToDevice->GetDy();

    double deviceLength = (double)baseline.X * baseline.X + (double)baseline.Y * baseline.Y;
    INT    emHeight     = GpRound(emSize * worldToIdeal);

    return GetGlyphPositions(
        item,
        glyphs,
        glyphProperties,
        glyphCount,
        formatFlags,
        faceRealization,
        faceRealization->GetStyle(),
        emHeight,
        emHeight,
        worldToIdeal / sqrt(deviceLength),
        1.0f,
        advances,
        offsets,
        totalAdvance,
        NULL
    );
}
