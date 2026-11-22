////    SIMPLE.CPP - The shaping engines of the simple scripts, and the engine table
//
//      Reconstructed from the SP1 gdiplus.dll: the default engine (one glyph per codepoint
//      through the cmap), the control character engine, the digit substitution engine of the
//      number scripts and the symmetric swapping engine, with the placement they share.
//
//      The binary has engines of their own for Hebrew and Thaana, Arabic and Syriac, the Indic
//      scripts, Thai, and Hangul (composition of jamo); they are not reconstructed. Those scripts
//      use the default engine here: nominal glyphs, one per codepoint, in logical order, with the
//      OpenType processing every engine gets (OtlSubstitute, OtlPosition: the required features).


#include "precomp.hpp"


//  Native digits of the number scripts (the item analysis' ScriptArabicNum...), as the binary's
//  table has them; LatinNumber keeps the European digits

const WCHAR languageDigits[SCRIPT_ENGINE_COUNT][10] =
{
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 0
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 1
    {0x0030,0x0031,0x0032,0x0033,0x0034,0x0035,0x0036,0x0037,0x0038,0x0039},   // 2
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 3
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 4
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 5
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 6
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 7
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 8
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 9
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 10
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 11
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 12
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 13
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 14
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 15
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 16
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 17
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 18
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 19
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 20
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 21
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 22
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 23
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 24
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 25
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 26
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 27
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 28
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 29
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 30
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 31
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 32
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 33
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 34
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 35
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 36
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 37
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 38
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 39
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 40
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 41
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 42
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 43
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 44
    {0x0660,0x0661,0x0662,0x0663,0x0664,0x0665,0x0666,0x0667,0x0668,0x0669},   // 45
    {0x0e50,0x0e51,0x0e52,0x0e53,0x0e54,0x0e55,0x0e56,0x0e57,0x0e58,0x0e59},   // 46
    {0x0966,0x0967,0x0968,0x0969,0x096a,0x096b,0x096c,0x096d,0x096e,0x096f},   // 47
    {0x0030,0x0be7,0x0be8,0x0be9,0x0bea,0x0beb,0x0bec,0x0bed,0x0bee,0x0bef},   // 48
    {0x09e6,0x09e7,0x09e8,0x09e9,0x09ea,0x09eb,0x09ec,0x09ed,0x09ee,0x09ef},   // 49
    {0x0a66,0x0a67,0x0a68,0x0a69,0x0a6a,0x0a6b,0x0a6c,0x0a6d,0x0a6e,0x0a6f},   // 50
    {0x0ae6,0x0ae7,0x0ae8,0x0ae9,0x0aea,0x0aeb,0x0aec,0x0aed,0x0aee,0x0aef},   // 51
    {0x0b66,0x0b67,0x0b68,0x0b69,0x0b6a,0x0b6b,0x0b6c,0x0b6d,0x0b6e,0x0b6f},   // 52
    {0x0c66,0x0c67,0x0c68,0x0c69,0x0c6a,0x0c6b,0x0c6c,0x0c6d,0x0c6e,0x0c6f},   // 53
    {0x0ce6,0x0ce7,0x0ce8,0x0ce9,0x0cea,0x0ceb,0x0cec,0x0ced,0x0cee,0x0cef},   // 54
    {0x0d66,0x0d67,0x0d68,0x0d69,0x0d6a,0x0d6b,0x0d6c,0x0d6d,0x0d6e,0x0d6f},   // 55
    {0x0f20,0x0f21,0x0f22,0x0f23,0x0f24,0x0f25,0x0f26,0x0f27,0x0f28,0x0f29},   // 56
    {0x0ed0,0x0ed1,0x0ed2,0x0ed3,0x0ed4,0x0ed5,0x0ed6,0x0ed7,0x0ed8,0x0ed9},   // 57
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 58
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 59
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 60
    {0x06f0,0x06f1,0x06f2,0x06f3,0x06f4,0x06f5,0x06f6,0x06f7,0x06f8,0x06f9},   // 61
    {0x06f0,0x06f1,0x06f2,0x06f3,0x06f4,0x06f5,0x06f6,0x06f7,0x06f8,0x06f9},   // 62
    {0x0966,0x0967,0x0968,0x0969,0x096a,0x096b,0x096c,0x096d,0x096e,0x096f},   // 63
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 64
    {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},   // 65
};




/////   Advances


HRESULT WINAPI GetGlyphAdvances(
    const GpFontFace   *face,
    SIZE_CACHE         *sizeCache,
    const WORD         *glyphs,
    INT                 glyphCount,
    INT                *advances
)
{
    if (!sizeCache->FaceRealization)
    {
        face->GetGlyphDesignAdvancesIdeal(
            glyphs,
            glyphCount,
            sizeCache->Style,
            sizeCache->Vertical,
            (REAL)sizeCache->DesignToIdeal,
            sizeCache->Tracking,
            advances
        );
        return S_OK;
    }

    GpStatus status = sizeCache->FaceRealization->GetGlyphStringIdealAdvanceVector(
        glyphs,
        glyphCount,
        (REAL)sizeCache->DesignToIdeal,
        sizeCache->Vertical,
        advances
    );
    return status == Ok ? S_OK : E_FAIL;
}


HRESULT WINAPI GetGlyphABC(
    const GpFontFace   *face,
    SIZE_CACHE         *sizeCache,
    const WORD         *glyphs,
    INT                 glyphCount,
    const INT          *advances,
    INT                 overhang,
    INT                *abcA,
    INT                *abcC
)
{
    *abcA = 0;
    *abcC = 0;
    return S_OK;
}


static void SetABC(
    const GpFontFace   *face,
    SIZE_CACHE         *sizeCache,
    const WORD         *glyphs,
    INT                 glyphCount,
    const INT          *advances,
    INT                 total,
    ABC                *abc
)
{
    INT abcA, abcC;

    if (SUCCEEDED(GetGlyphABC(face, sizeCache, glyphs, glyphCount, advances, 0, &abcA, &abcC)))
    {
        abc->abcA = abcA;
        abc->abcC = abcC;
        abc->abcB = total - abcA - abcC;
    }
}




/////   Default engine
//
//      One glyph per codepoint (a surrogate pair is one), in visual order if the analysis asks
//      for it. Zero width characters and hotkey markers get the blank glyph with no width
//      unless format controls are displayed; unpaired surrogates the invalid glyph.


HRESULT WINAPI DefaultShape(
    const GpFontFace       *face,
    SIZE_CACHE            **sizeCache,
    const WCHAR            *string,
    INT                     length,
    INT                     maxGlyphs,
    SCRIPT_ANALYSIS        *analysis,
    WORD                   *glyphs,
    WORD                   *logClust,
    SCRIPT_VISATTR         *visAttr,
    INT                    *glyphCount
)
{
    if (length > maxGlyphs)
        return E_OUTOFMEMORY;

    INT pairs = 0;
    INT i;

    for (i = 0; i < length; i++)
    {
        if (    HISURROGATE(string[i])
            &&  i + 1 < length
            &&  LOSURROGATE(string[i + 1]))
        {
            pairs++;
        }
    }

    FACE_CACHE     *faceCache = (*sizeCache)->FaceCache;
    IntMap<UINT16> *cmap      = faceCache->Cmap[analysis->s.fInhibitSymSwap ? 0 : analysis->fRTL];
    WORD            blank     = faceCache->FontProperties.wgBlank;

    *glyphCount = length - pairs;

    BOOL reversed   = ANALYSIS_REVERSED(analysis);
    BOOL displayZwg = analysis->s.fDisplayZWG;
    INT  character  = reversed ? length - 1 : 0;

    for (INT glyph = 0; glyph < length - pairs; glyph++)
    {
        WCHAR ch        = string[character];
        BOOL  surrogate = FALSE;

        if (ISSURROGATE(ch))
        {
            INT codepoint = -1;

            if (!LOSURROGATE(ch))
            {
                if (character + 1 < length && LOSURROGATE(string[character + 1]))
                    codepoint = (((ch & 0x3FF) << 10) | (string[character + 1] & 0x3FF)) + 0x10000;
            }
            else
            {
                if (character - 1 > 0 && HISURROGATE(string[character - 1]))
                    codepoint = (((string[character - 1] & 0x3FF) << 10) | (ch & 0x3FF)) + 0x10000;
            }

            if (codepoint >= 0)
            {
                surrogate = TRUE;
                glyphs[glyph] = cmap->Lookup(codepoint);
                VISATTR_WORD(visAttr[glyph]) = VISATTR_FOR_GLYPH(glyphs[glyph], blank);
            }
            else
            {
                glyphs[glyph] = faceCache->FontProperties.wgInvalid;
                VISATTR_WORD(visAttr[glyph]) = VISATTR_CHARACTER;
            }
        }
        else if (    (ch >= U_ZWSP && ch <= U_RLM)
                 ||  ch == U_ZWNBSP)
        {
            glyphs[glyph] = displayZwg ? cmap->Lookup(ch) : blank;
            VISATTR_WORD(visAttr[glyph]) = VISATTR_ZEROWIDTH;
        }
        else if (ch == WCH_IGNORABLE)
        {
            glyphs[glyph] = blank;
            VISATTR_WORD(visAttr[glyph]) = VISATTR_ZEROWIDTH;
        }
        else
        {
            glyphs[glyph] = cmap->Lookup(ch);
            VISATTR_WORD(visAttr[glyph]) = VISATTR_FOR_GLYPH(glyphs[glyph], blank);
        }

        if (logClust)
        {
            logClust[character] = (WORD)glyph;
            if (surrogate)
                logClust[reversed ? character - 1 : character + 1] = (WORD)glyph;
        }

        INT step = surrogate ? 2 : 1;
        character += reversed ? -step : step;
    }

    return S_OK;
}


//  Nominal advances; zero width glyphs have none, a diacritic overlaps the glyph before it

HRESULT WINAPI DefaultPlace(
    const GpFontFace       *face,
    SIZE_CACHE            **sizeCache,
    const WORD             *glyphs,
    INT                     glyphCount,
    const SCRIPT_VISATTR   *visAttr,
    SCRIPT_ANALYSIS        *analysis,
    INT                    *advances,
    GOFFSET                *offsets,
    ABC                    *abc
)
{
    if (offsets)
    {
        GpMemset(offsets, 0, glyphCount * sizeof(GOFFSET));
    }

    HRESULT hr = GetGlyphAdvances(face, *sizeCache, glyphs, glyphCount, advances);
    if (FAILED(hr))
        return hr;

    INT total = 0;

    if (visAttr)
    {
        for (INT i = 0; i < glyphCount; i++)
        {
            WORD attributes = VISATTR_WORD(visAttr[i]);

            if (attributes & VISATTR_ZEROWIDTH_BIT)
            {
                advances[i] = 0;
            }
            else if (    (attributes & VISATTR_DIACRITIC_BIT)
                     &&  analysis->fRTL)
            {
                advances[i] = 0;
            }
            else if (    (attributes & VISATTR_DIACRITIC_BIT)
                     &&  i > 0)
            {
                advances[i - 1] -= advances[i];
            }
            else
            {
                total += advances[i];
            }
        }
    }
    else
    {
        for (INT i = 0; i < glyphCount; i++)
        {
            total += advances[i];
        }
    }

    if (abc)
    {
        SetABC(face, *sizeCache, glyphs, glyphCount, advances, total, abc);
    }
    return S_OK;
}


//  Latin, Hebrew and a third script the binary tests for ('b', the sheqel sign, '!'): the font
//  must have the character. Any other script loads.

HRESULT WINAPI DefaultLoad(
    const GpFontFace       *face,
    FACE_CACHE             *faceCache,
    INT                     script
)
{
    INT probe;

    switch (script)
    {
    case ScriptLatin:   probe = 'b';    break;
    case ScriptHebrew:  probe = 0x20AA; break;
    case 0x43:          probe = '!';    break;
    default:            probe = -1;
    }

    if (    probe >= 0
        &&  faceCache->Cmap[0]->Lookup(probe) == faceCache->FontProperties.wgDefault)
    {
        faceCache->EngineData[script] = ENGINE_NOT_SUPPORTED;
        return USP_E_SCRIPT_NOT_IN_FONT;
    }

    faceCache->EngineData[script] = ENGINE_LOADED;
    return S_OK;
}


HRESULT WINAPI DefaultFree(FACE_CACHE *faceCache, INT script)
{
    faceCache->EngineData[script] = ENGINE_NOT_LOADED;
    return S_OK;
}


//  Widths for Line Services' fetch: nominal advances of the cmap glyphs, until maxWidth

HRESULT WINAPI DefaultGetRunCharWidths(
    const GpFontFace       *face,
    INT                     style,
    const WCHAR            *string,
    INT                     length,
    INT                     formatFlags,
    double                  designToIdeal,
    INT                     maxWidth,
    INT                    *advances,
    INT                    *width,
    INT                    *countAdvances
)
{
    const IntMap<UINT16> &cmap = face->GetCmap();
    UINT16 glyph;
    UINT16 advance;

    glyph = cmap.Lookup(string[0]);
    face->GetGlyphDesignAdvances(&glyph, 1, style, FALSE, 1.0f, &advance);

    advances[0] = *width = GpRound(TOREAL(advance * designToIdeal));

    INT i = 1;
    while (i < length && *width < maxWidth)
    {
        glyph = cmap.Lookup(string[i]);
        face->GetGlyphDesignAdvances(&glyph, 1, style, FALSE, 1.0f, &advance);

        advances[i] = GpRound(TOREAL(advance * designToIdeal));
        *width += advances[i];
        i++;
    }

    *countAdvances = i;
    return S_OK;
}


REAL WINAPI DefaultGlyphBufferFactor()
{
    return 1.0f;
}




/////   Control characters
//
//      One glyph each. C0 controls the font has a glyph for show it; the layout controls (tab,
//      line feed, carriage return and the separators from U+001C) and every other character
//      get a zero width blank, except that format controls are shown when they are displayed.


HRESULT WINAPI ControlShape(
    const GpFontFace       *face,
    SIZE_CACHE            **sizeCache,
    const WCHAR            *string,
    INT                     length,
    INT                     maxGlyphs,
    SCRIPT_ANALYSIS        *analysis,
    WORD                   *glyphs,
    WORD                   *logClust,
    SCRIPT_VISATTR         *visAttr,
    INT                    *glyphCount
)
{
    if (length > maxGlyphs)
        return E_FAIL;

    *glyphCount = length;

    FACE_CACHE     *faceCache = (*sizeCache)->FaceCache;
    IntMap<UINT16> *cmap      = faceCache->Cmap[analysis->fRTL];
    WORD            missing   = faceCache->FontProperties.wgDefault;
    WORD            blank     = faceCache->FontProperties.wgBlank;
    INT             i;

    if (visAttr)
    {
        for (i = 0; i < length; i++)
        {
            VISATTR_WORD(visAttr[i]) = VISATTR_CONTROL;
        }
    }

    for (i = 0; i < length; i++)
    {
        WCHAR ch = string[i];
        BOOL  zeroWidth;

        if (ch < 0x20)
        {
            glyphs[i] = cmap->Lookup(ch);
            zeroWidth =     glyphs[i] == missing
                        &&  (ch >= 0x1C || ch == '\t' || ch == '\n' || ch == '\r');
        }
        else if (analysis->s.fDisplayZWG && ch != WCH_IGNORABLE)
        {
            glyphs[i] = cmap->Lookup(ch);
            if (glyphs[i] == missing)
            {
                glyphs[i] = cmap->Lookup(U_ZWNJ);
                zeroWidth = glyphs[i] == missing;
            }
            else
            {
                zeroWidth = FALSE;
            }
        }
        else
        {
            zeroWidth = TRUE;
        }

        if (zeroWidth)
        {
            glyphs[i] = blank;
            if (visAttr)
                VISATTR_WORD(visAttr[i]) |= VISATTR_ZEROWIDTH_BIT;
        }
    }

    if (logClust)
    {
        if (ANALYSIS_REVERSED(analysis))
        {
            for (i = 0; i < length; i++)
                logClust[i] = (WORD)(length - i - 1);
        }
        else
        {
            for (i = 0; i < length; i++)
                logClust[i] = (WORD)i;
        }
    }

    return S_OK;
}


HRESULT WINAPI ControlPlace(
    const GpFontFace       *face,
    SIZE_CACHE            **sizeCache,
    const WORD             *glyphs,
    INT                     glyphCount,
    const SCRIPT_VISATTR   *visAttr,
    SCRIPT_ANALYSIS        *analysis,
    INT                    *advances,
    GOFFSET                *offsets,
    ABC                    *abc
)
{
    if (offsets)
    {
        GpMemset(offsets, 0, glyphCount * sizeof(GOFFSET));
    }

    HRESULT hr = GetGlyphAdvances(face, *sizeCache, glyphs, glyphCount, advances);
    if (FAILED(hr))
        return hr;

    INT total = 0;

    for (INT i = 0; i < glyphCount; i++)
    {
        if (VISATTR_WORD(visAttr[i]) & VISATTR_ZEROWIDTH_BIT)
            advances[i] = 0;
        else
            total += advances[i];
    }

    if (abc)
    {
        SetABC(face, *sizeCache, glyphs, glyphCount, advances, total, abc);
    }
    return S_OK;
}




/////   Digit substitution
//
//      The engine's data is a table of the glyphs of U+0000 - U+003F with the digits replaced by
//      the script's own; for Arabic, Urdu and Farsi numbers the percent sign and the separators
//      are the Arabic ones where the font has them.


#define DIGIT_TABLE_SIZE    0x40


HRESULT WINAPI DigitLoad(
    const GpFontFace       *face,
    FACE_CACHE             *faceCache,
    INT                     script
)
{
    if (script >= SCRIPT_ENGINE_COUNT || !languageDigits[script][0])
        return E_INVALIDARG;

    WORD *table;
    HRESULT hr = UspAllocTemp(DIGIT_TABLE_SIZE * sizeof(WORD), (void **)&table);
    if (FAILED(hr))
        return hr;

    IntMap<UINT16> *cmap    = faceCache->Cmap[0];
    WORD            missing = faceCache->FontProperties.wgDefault;
    INT             i;

    for (i = 0; i < DIGIT_TABLE_SIZE; i++)
    {
        table[i] = cmap->Lookup(i);
    }
    for (i = 0; i < 10; i++)
    {
        table['0' + i] = cmap->Lookup(languageDigits[script][i]);
    }

    if (    script == ScriptArabicNum
        ||  script == ScriptUrduNum
        ||  script == ScriptFarsiNum)
    {
        WORD glyph;

        glyph = cmap->Lookup(0x066A);               // Arabic percent sign
        if (glyph != missing)
            table['%'] = glyph;

        glyph = cmap->Lookup(0x066B);               // Arabic decimal separator
        table['.'] = glyph != missing ? glyph : cmap->Lookup(',');

        glyph = cmap->Lookup(0x066C);               // Arabic thousands separator
        table[','] = glyph != missing ? glyph : cmap->Lookup(0x060C);   // Arabic comma
    }

    faceCache->EngineData[script] = table;
    return S_OK;
}


HRESULT WINAPI DigitFree(FACE_CACHE *faceCache, INT script)
{
    UspFreeMem(faceCache->EngineData[script]);
    faceCache->EngineData[script] = ENGINE_NOT_LOADED;
    return S_OK;
}


HRESULT WINAPI DigitShape(
    const GpFontFace       *face,
    SIZE_CACHE            **sizeCache,
    const WCHAR            *string,
    INT                     length,
    INT                     maxGlyphs,
    SCRIPT_ANALYSIS        *analysis,
    WORD                   *glyphs,
    WORD                   *logClust,
    SCRIPT_VISATTR         *visAttr,
    INT                    *glyphCount
)
{
    if (length > maxGlyphs)
        return E_OUTOFMEMORY;

    *glyphCount = length;

    FACE_CACHE *faceCache = (*sizeCache)->FaceCache;
    const WORD *table     = (const WORD *)faceCache->EngineData[analysis->eScript];
    WORD        blank     = faceCache->FontProperties.wgBlank;
    BOOL        reversed  = ANALYSIS_REVERSED(analysis);

    IntMap<UINT16> *cmap = reversed ? faceCache->Cmap[1] : faceCache->Cmap[analysis->fRTL];

    for (INT glyph = 0; glyph < length; glyph++)
    {
        INT   character = reversed ? length - 1 - glyph : glyph;
        WCHAR ch        = string[character];

        if (ch < DIGIT_TABLE_SIZE)
        {
            glyphs[glyph] = table[ch];
            VISATTR_WORD(visAttr[glyph]) = VISATTR_CHARACTER;
        }
        else if (    (ch & 0xFFFE) == U_ZWNJ        // ZWNJ, ZWJ
                 &&  !analysis->s.fDisplayZWG)
        {
            glyphs[glyph] = blank;
            VISATTR_WORD(visAttr[glyph]) = VISATTR_ZEROWIDTH;
        }
        else
        {
            glyphs[glyph] = cmap->Lookup(ch);
            VISATTR_WORD(visAttr[glyph]) = VISATTR_FOR_GLYPH(glyphs[glyph], blank);
        }

        if (logClust)
        {
            logClust[character] = (WORD)glyph;
        }
    }

    return S_OK;
}




/////   Symmetric swapping
//
//      The mirrored character of each (unilib's GetMirroredCodepoint), through the RTL cmap.


HRESULT WINAPI MirrorShape(
    const GpFontFace       *face,
    SIZE_CACHE            **sizeCache,
    const WCHAR            *string,
    INT                     length,
    INT                     maxGlyphs,
    SCRIPT_ANALYSIS        *analysis,
    WORD                   *glyphs,
    WORD                   *logClust,
    SCRIPT_VISATTR         *visAttr,
    INT                    *glyphCount
)
{
    if (length > maxGlyphs)
        return E_OUTOFMEMORY;

    FACE_CACHE     *faceCache = (*sizeCache)->FaceCache;
    IntMap<UINT16> *cmap      = faceCache->Cmap[1];
    WORD            blank     = faceCache->FontProperties.wgBlank;
    BOOL            reversed  = ANALYSIS_REVERSED(analysis);

    *glyphCount = length;

    for (INT glyph = 0; glyph < length; glyph++)
    {
        INT character = reversed ? length - 1 - glyph : glyph;

        glyphs[glyph] = cmap->Lookup(GetMirroredCodepoint(string[character]));
        VISATTR_WORD(visAttr[glyph]) = VISATTR_FOR_GLYPH(glyphs[glyph], blank);

        if (logClust)
        {
            logClust[character] = (WORD)glyph;
        }
    }

    return S_OK;
}




/////   The engine table, by ItemScript


#define DEFAULT_ENGINE  { DefaultShape, DefaultPlace, DefaultLoad, DefaultFree, DefaultGetRunCharWidths, DefaultGlyphBufferFactor, OtlMapGlyphs }
#define CONTROL_ENGINE  { ControlShape, ControlPlace, DefaultLoad, DefaultFree, DefaultGetRunCharWidths, DefaultGlyphBufferFactor, OtlMapGlyphs }
#define DIGIT_ENGINE    { DigitShape,   DefaultPlace, DigitLoad,   DigitFree,   DefaultGetRunCharWidths, DefaultGlyphBufferFactor, OtlMapGlyphs }
#define MIRROR_ENGINE   { MirrorShape,  DefaultPlace, DefaultLoad, DefaultFree, DefaultGetRunCharWidths, DefaultGlyphBufferFactor, OtlMapGlyphs }

//  Engines of the binary not reconstructed (the default engine in their place)

#define HEBREW_ENGINE   DEFAULT_ENGINE      // Hebrew, Thaana
#define ARABIC_ENGINE   DEFAULT_ENGINE      // Arabic, Syriac
#define INDIC_ENGINE    DEFAULT_ENGINE      // Devanagari to Sinhala
#define THAI_ENGINE     DEFAULT_ENGINE      // Thai
#define HANGUL_ENGINE   DEFAULT_ENGINE      // Hangul jamo, Hangul


const SHAPING_ENGINE ShapingEngines[SCRIPT_ENGINE_COUNT] =
{
    DEFAULT_ENGINE,     // ScriptNone
    DEFAULT_ENGINE,     // ScriptLatin
    DEFAULT_ENGINE,     // ScriptLatinNumber
    DEFAULT_ENGINE,     // ScriptGreek
    DEFAULT_ENGINE,     // ScriptCyrillic
    DEFAULT_ENGINE,     // ScriptArmenian
    HEBREW_ENGINE,      // ScriptHebrew
    ARABIC_ENGINE,      // ScriptArabic
    ARABIC_ENGINE,      // ScriptSyriac
    HEBREW_ENGINE,      // ScriptThaana
    INDIC_ENGINE,       // ScriptDevanagari
    INDIC_ENGINE,       // ScriptBengali
    INDIC_ENGINE,       // ScriptGurmukhi
    INDIC_ENGINE,       // ScriptGujarati
    INDIC_ENGINE,       // ScriptOriya
    INDIC_ENGINE,       // ScriptTamil
    INDIC_ENGINE,       // ScriptTelugu
    INDIC_ENGINE,       // ScriptKannada
    INDIC_ENGINE,       // ScriptMalayalam
    INDIC_ENGINE,       // ScriptSinhala
    THAI_ENGINE,        // ScriptThai
    DEFAULT_ENGINE,     // ScriptLao
    DEFAULT_ENGINE,     // ScriptTibetan
    DEFAULT_ENGINE,     // ScriptMyanmar
    DEFAULT_ENGINE,     // ScriptGeorgian
    DEFAULT_ENGINE,     // ScriptEthiopic
    DEFAULT_ENGINE,     // ScriptCherokee
    DEFAULT_ENGINE,     // ScriptCanadian
    DEFAULT_ENGINE,     // ScriptOgham
    DEFAULT_ENGINE,     // ScriptRunic
    DEFAULT_ENGINE,     // ScriptKhmer
    DEFAULT_ENGINE,     // ScriptMongolian
    DEFAULT_ENGINE,     // ScriptBraille
    DEFAULT_ENGINE,     // ScriptBopomofo
    DEFAULT_ENGINE,     // ScriptIdeographic
    HANGUL_ENGINE,      // ScriptHangulJamo
    HANGUL_ENGINE,      // ScriptHangul
    DEFAULT_ENGINE,     // ScriptKana
    DEFAULT_ENGINE,     // ScriptHiragana
    DEFAULT_ENGINE,     // ScriptKatakana
    DEFAULT_ENGINE,     // ScriptHan
    DEFAULT_ENGINE,     // ScriptYi
    DEFAULT_ENGINE,     // ScriptPrivate
    DEFAULT_ENGINE,     // ScriptSurrogate
    CONTROL_ENGINE,     // ScriptControl
    DIGIT_ENGINE,       // ScriptArabicNum
    DIGIT_ENGINE,       // ScriptThaiNum
    DIGIT_ENGINE,       // ScriptDevanagariNum
    DIGIT_ENGINE,       // ScriptTamilNum
    DIGIT_ENGINE,       // ScriptBengaliNum
    DIGIT_ENGINE,       // ScriptGurmukhiNum
    DIGIT_ENGINE,       // ScriptGujaratiNum
    DIGIT_ENGINE,       // ScriptOriyaNum
    DIGIT_ENGINE,       // ScriptTeluguNum
    DIGIT_ENGINE,       // ScriptKannadaNum
    DIGIT_ENGINE,       // ScriptMalayalamNum
    DIGIT_ENGINE,       // ScriptTibetanNum
    DIGIT_ENGINE,       // ScriptLaoNum
    DIGIT_ENGINE,       // ScriptKhmerNum
    DIGIT_ENGINE,       // ScriptMyanmarNum
    DIGIT_ENGINE,       // ScriptMongolianNum
    DIGIT_ENGINE,       // ScriptUrduNum
    DIGIT_ENGINE,       // ScriptFarsiNum
    DIGIT_ENGINE,       // ScriptHindiNum
    DEFAULT_ENGINE,     // ScriptContextNum
    MIRROR_ENGINE       // ScriptMirror
};
