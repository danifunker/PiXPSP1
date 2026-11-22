////    FAMILYFALLBACK.CPP - Font fallback of a font family
//
//      Reconstructed from the SP1 gdiplus.dll (GpFamilyFallback and FallbackFactory of
//      entry\family.hpp). The order of the search is the binary's: the family itself in another
//      style, the surrogate fallback of the registry for supplementary planes, the linked fonts
//      for Far East scripts, the EUDC fonts for private use codepoints, the family of the script,
//      the linked fonts, and the family itself at last.


#include "precomp.hpp"


//  Fallback families by script (index into FallbackFamilyNames; 0: the generic sans serif)

static const BYTE ScriptFallbackFamily[SCRIPT_ENGINE_COUNT] =
{
    0, 0, 0, 0, 0, 5, 0, 0, 4,10,   // None Latin LatinNumber Greek Cyrillic Armenian Hebrew Arabic Syriac Thaana
    1, 0, 6, 7, 0, 2, 9, 8, 0, 0,   // Devanagari Bengali Gurmukhi Gujarati Oriya Tamil Telugu Kannada Malayalam Sinhala
    0, 0, 0, 0, 5, 0, 0, 0, 0, 0,   // Thai Lao Tibetan Myanmar Georgian Ethiopic Cherokee Canadian Ogham Runic
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0,   // Khmer Mongolian Braille Bopomofo Ideographic HangulJamo Hangul Kana Hiragana Katakana
    0, 0, 0, 0, 3, 0, 0, 1, 2, 0,   // Han Yi Private Surrogate Control ArabicNum ThaiNum DevanagariNum TamilNum BengaliNum
    6, 7, 0, 9, 8, 0, 0, 0, 0, 0,   // GurmukhiNum GujaratiNum OriyaNum TeluguNum KannadaNum MalayalamNum TibetanNum LaoNum KhmerNum MyanmarNum
    0, 0, 0, 1, 0, 0                // MongolianNum UrduNum FarsiNum HindiNum ContextNum Mirror
};

static const WCHAR * const FallbackFamilyNames[] =
{
    L"Microsoft Sans Serif",
    L"Mangal",
    L"Latha",
    L"Arial",
    L"Estrangelo Edessa",
    L"Sylfaen",
    L"Raavi",
    L"Shruti",
    L"Tunga",
    L"Gautami",
    L"Mv Boli"
};


//  The style to use of a fallback family, by the styles it displays a codepoint in (bold 1,
//  italic 2, bold italic 4) and the style asked for

static const BYTE FallbackStyle[8][4] =
{
    {0, 0, 0, 0},
    {0, 1, 0, 1},
    {0, 0, 2, 2},
    {0, 1, 2, 2},
    {0, 0, 0, 3},
    {0, 1, 0, 3},
    {0, 0, 2, 3},
    {0, 1, 2, 3}
};

#define CACHE_FAMILY_MASK   0x1F
#define CACHE_STYLE_SHIFT   5




/////   Codepoint at a string index, with its length in UTF-16 units


static INT GetCodepoint(const WCHAR *string, INT length, INT index, INT *units)
{
    if (    index < length - 1
        &&  HISURROGATE(string[index])
        &&  LOSURROGATE(string[index + 1]))
    {
        *units = 2;
        return (((string[index] & 0x3FF) << 10) | (string[index + 1] & 0x3FF)) + 0x10000;
    }

    *units = 1;
    return string[index];
}




/////   Construction


GpFamilyFallback::GpFamilyFallback(const GpFontFamily *family)
:   Status      (Ok),
    FamilyCount (2)
{
    for (INT i = 0; i < FALLBACK_FAMILY_MAX; i++)
    {
        Families[i] = NULL;
    }
    Families[1] = family;

    CharCache = new IntMap<BYTE>;
    if (!CharCache)
    {
        Status = OutOfMemory;
    }
}


GpFamilyFallback::~GpFamilyFallback()
{
    if (Status == Ok && CharCache)
    {
        delete CharCache;
    }
}


GpStatus FallbackFactory::Create(const GpFontFamily *family)
{
    familyfallback = new GpFamilyFallback(family);
    return familyfallback ? Ok : OutOfMemory;
}


void FallbackFactory::Destroy()
{
    if (familyfallback)
    {
        delete familyfallback;
    }
    familyfallback = NULL;
}




/////   What a family displays


//  The face of the style has a glyph for the codepoint

BOOL GpFamilyFallback::FamilyHasCodepoint(const GpFontFamily *family, INT codepoint, INT style)
{
    if (Status != Ok)
        return FALSE;

    const GpFontFace *face = family->GetFace(style);

    return     face
           &&  face->GetCmap().Lookup(codepoint) != face->GetMissingGlyph();
}


//  The style asked for (exactStyle), or a style the asked one is simulated from

BOOL GpFamilyFallback::FamilySupportsCodepoint(
    const GpFontFamily *family,
    INT                 codepoint,
    INT                 style,
    BOOL                exactStyle
)
{
    if (Status != Ok)
        return FALSE;

    if (exactStyle && FamilyHasCodepoint(family, codepoint, style))
        return TRUE;

    switch (style & 3)
    {
    case FontStyleBold:
    case FontStyleItalic:
        return FamilyHasCodepoint(family, codepoint, FontStyleRegular);

    case FontStyleBoldItalic:
        return     FamilyHasCodepoint(family, codepoint, FontStyleBold)
               ||  FamilyHasCodepoint(family, codepoint, FontStyleItalic)
               ||  FamilyHasCodepoint(family, codepoint, FontStyleRegular);
    }
    return FALSE;
}


//  A face of the family nearest the style has a glyph with an advance for the codepoint

BOOL GpFamilyFallback::FamilyDisplaysCodepoint(const GpFontFamily *family, INT codepoint, INT style)
{
    if (Status != Ok)
        return FALSE;

    const GpFontFace *face = family->GetFace(style);

    if (!face)
    {
        switch (style & 3)
        {
        case FontStyleBoldItalic:
            face = family->GetFace(FontStyleBold);
            if (!face)
                face = family->GetFace(FontStyleItalic);
            if (!face)
                face = family->GetFace(FontStyleRegular);
            break;

        case FontStyleBold:
        case FontStyleItalic:
            face = family->GetFace(FontStyleRegular);
            break;
        }
        if (!face)
            return FALSE;
    }

    UINT16 glyph = face->GetCmap().Lookup(codepoint);

    return     glyph != face->GetMissingGlyph()
           &&  face->GetDesignAdvance().Lookup(glyph) != 0;
}




/////   Fallback families


//  The surrogate fallback the registry names for each supplementary plane

static void LoadSurrogateFontsTable()
{
    HKEY key;

    Globals::SurrogateFontsTable = NULL;

    if (RegOpenKeyExW(
            HKEY_LOCAL_MACHINE,
            L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\LanguagePack\\SurrogateFallback",
            0,
            KEY_QUERY_VALUE | KEY_ENUMERATE_SUB_KEYS,
            &key) != ERROR_SUCCESS)
    {
        return;
    }

    GpInstalledFontCollection *collection = GpInstalledFontCollection::GetGpInstalledFontCollection();
    GpFontTable *fontTable = collection ? collection->GetFontTable() : NULL;

    if (!fontTable)
    {
        RegCloseKey(key);
        return;
    }

    DWORD index = 0;
    LONG  error;

    do
    {
        WCHAR valueName[8];
        WCHAR familyName[32];
        DWORD valueNameLength = 8;
        DWORD dataLength      = sizeof(familyName);

        error = RegEnumValueW(key, index, valueName, &valueNameLength, NULL, NULL,
                              (BYTE *)familyName, &dataLength);

        if (error == ERROR_SUCCESS)
        {
            //  "Plane1" to "Plane16"

            WCHAR digit = valueName[5];
            valueName[5] = 0;

            INT plane = -1;

            if (    (    valueNameLength == 6
                     ||  valueNameLength == 7 && valueName[6] >= '0' && valueName[6] <= '6')
                &&  digit >= '1' && digit <= '9'
                &&  lstrcmpiW(valueName, L"plane") == 0)
            {
                plane = valueNameLength == 7
                        ?  (digit - '0') * 10 + (valueName[6] - '0') - 1
                        :  digit - '1';
            }

            if (plane >= 0)
            {
                GpFontFamily *family = fontTable->GetFontFamily(familyName);

                if (family)
                {
                    if (!Globals::SurrogateFontsTable)
                    {
                        Globals::SurrogateFontsTable = (GpFontFamily **)GpMalloc(16 * sizeof(GpFontFamily *));
                        if (!Globals::SurrogateFontsTable)
                            break;
                        GpMemset(Globals::SurrogateFontsTable, 0, 16 * sizeof(GpFontFamily *));
                    }
                    Globals::SurrogateFontsTable[plane] = family;
                }
            }
        }
        index++;
    }
    while (error == ERROR_SUCCESS);

    RegCloseKey(key);
}


BOOL GpFamilyFallback::GetSurrogateFamily(INT codepoint, INT style, const GpFontFamily **family)
{
    if (Status != Ok)
        return FALSE;

    if (Globals::SurrogateFontsTable == (GpFontFamily **)-1)
        LoadSurrogateFontsTable();

    if (!Globals::SurrogateFontsTable)
        return FALSE;

    *family = Globals::SurrogateFontsTable[((codepoint >> 16) & 0x1F) - 1];

    return     *family
           &&  FamilyDisplaysCodepoint(*family, codepoint, style);
}


static BOOL EnsureFontLinkTable()
{
    if (!Globals::FontLinkTable)
    {
        Globals::FontLinkTable = new GpFontLink;
    }
    return Globals::FontLinkTable != NULL;
}


BOOL GpFamilyFallback::GetLinkedFamily(
    const GpFontFamily  *base,
    INT                  codepoint,
    INT                  style,
    const GpFontFamily **family
)
{
    if (Status != Ok || !EnsureFontLinkTable())
        return FALSE;

    const AssociatedFamilies *linked = Globals::FontLinkTable->GetLinkedFonts(base);

    for (; linked; linked = linked->next)
    {
        if (FamilySupportsCodepoint(linked->family, codepoint, style, TRUE))
        {
            *family = linked->family;
            return TRUE;
        }
    }

    for (linked = Globals::FontLinkTable->GetDefaultFamily(); linked; linked = linked->next)
    {
        if (FamilySupportsCodepoint(linked->family, codepoint, style, TRUE))
        {
            *family = linked->family;
            return TRUE;
        }
    }
    return FALSE;
}


BOOL GpFamilyFallback::GetEudcFamily(
    const GpFontFamily  *base,
    INT                  codepoint,
    INT                  style,
    const GpFontFamily **family
)
{
    if (Status != Ok || !EnsureFontLinkTable())
        return FALSE;

    *family = Globals::FontLinkTable->GetMappedEUDCFamily(base);
    if (*family && FamilyDisplaysCodepoint(*family, codepoint, style))
        return TRUE;

    *family = Globals::FontLinkTable->GetDefaultEUDCFamily();
    if (*family)
        return FamilyDisplaysCodepoint(*family, codepoint, style);

    return FALSE;
}


BOOL GpFamilyFallback::GetScriptFamily(INT script, const GpFontFamily **family)
{
    if (Status != Ok)
        return FALSE;

    GpInstalledFontCollection *collection = GpInstalledFontCollection::GetGpInstalledFontCollection();
    if (!collection)
        return FALSE;

    INT index = ScriptFallbackFamily[script];

    if (index == 0)
    {
        GpFontFamily *sansSerif;
        if (GpFontFamily::GetGenericFontFamilySansSerif(&sansSerif) != Ok)
        {
            *family = NULL;
            return FALSE;
        }
        *family = sansSerif;
        return TRUE;
    }

    *family = collection->GetFontTable()->GetFontFamily(FallbackFamilyNames[index]);
    return *family != NULL;
}




/////   Find and cache the fallback family of a codepoint


GpStatus GpFamilyFallback::CacheFamily(const GpFontFamily *family, INT codepoint)
{
    if (Status != Ok)
        return Status;

    BYTE entry;
    INT  i = 1;

    while (i < FamilyCount && Families[i] != family)
    {
        i++;
    }

    if (i < FamilyCount)
    {
        entry = (BYTE)(i & CACHE_FAMILY_MASK);
    }
    else if (i < FALLBACK_FAMILY_MAX)
    {
        Families[FamilyCount] = family;
        entry = (BYTE)(FamilyCount & CACHE_FAMILY_MASK);
        FamilyCount++;
    }
    else
    {
        family = Families[1];   // No room: the family itself
        entry  = 1;
    }

    if (FamilyHasCodepoint(family, codepoint, FontStyleBold))
        entry |= 1 << CACHE_STYLE_SHIFT;
    if (FamilyHasCodepoint(family, codepoint, FontStyleItalic))
        entry |= 2 << CACHE_STYLE_SHIFT;
    if (FamilyHasCodepoint(family, codepoint, FontStyleBoldItalic))
        entry |= 4 << CACHE_STYLE_SHIFT;

    return CharCache->Insert(codepoint, entry);
}


GpStatus GpFamilyFallback::FindFallbackFamily(
    INT     codepoint,
    INT     style,
    INT     script,
    BOOL    exactStyle
)
{
    if (Status != Ok)
        return Status;

    const GpFontFamily *base   = Families[1];
    const GpFontFamily *family = NULL;

    if (    (style & 3)
        &&  FamilySupportsCodepoint(base, codepoint, style, exactStyle))
    {
        return CacheFamily(base, codepoint);
    }

    if (script == ScriptSurrogate)
    {
        return CacheFamily(GetSurrogateFamily(codepoint, style, &family) ? family : base, codepoint);
    }

    BOOL privateUse =     codepoint >= 0xE000  && codepoint <= 0xF8FF
                      ||  codepoint >= 0xF0000 && codepoint <= 0x10FFFF;

    if (script >= ScriptBopomofo && script <= ScriptHan)
    {
        if (GetLinkedFamily(base, codepoint, style, &family))
            return CacheFamily(family, codepoint);

        if (codepoint < 0xE7C7 || codepoint > 0xE864)
            return CacheFamily(base, codepoint);
    }
    else if (!privateUse)
    {
        if (    GetScriptFamily(script, &family)
            &&  FamilySupportsCodepoint(family, codepoint, style, TRUE))
        {
            return CacheFamily(family, codepoint);
        }
        goto linked;
    }

    if (privateUse)
    {
        if (GetEudcFamily(base, codepoint, style, &family))
            return CacheFamily(family, codepoint);

        if (codepoint >= 0xE7C7 && codepoint <= 0xE864)
            return CacheFamily(base, codepoint);
    }

linked:
    if (GetLinkedFamily(base, codepoint, style, &family))
        return CacheFamily(family, codepoint);

    return CacheFamily(base, codepoint);
}




/////   GetUniformFallbackFace


GpStatus GpFamilyFallback::GetUniformFallbackFace(
    const WCHAR         *string,
    INT                  length,
    INT                  style,
    INT                  script,
    const GpFontFace   **face,
    INT                 *uniformLength
)
{
    if (Status != Ok)
    {
        *uniformLength = length;
        return Status;
    }

    INT i = 0;
    while (i < length && string[i] == WCH_IGNORABLE)
    {
        i++;
    }
    if (i >= length)
    {
        *uniformLength = length;
        return Ok;
    }

    INT units;
    INT codepoint = GetCodepoint(string, length, i, &units);

    //  Digits are looked up as the script's own

    if (    languageDigits[script][0]
        &&  codepoint >= '0' && codepoint <= '9')
    {
        codepoint = languageDigits[script][codepoint - '0'];
    }

    BYTE entry = CharCache->Lookup(codepoint);

    if ((entry & CACHE_FAMILY_MASK) == 0)
    {
        GpStatus status = FindFallbackFamily(codepoint, style, script, FALSE);
        if (status != Ok)
            return status;

        entry = CharCache->Lookup(codepoint);
    }

    const GpFontFamily *firstFamily = Families[entry & CACHE_FAMILY_MASK];
    INT                 firstStyle  = FallbackStyle[entry >> CACHE_STYLE_SHIFT][style & 3];

    const GpFontFace *fallbackFace = firstFamily->GetFace(firstStyle);
    if (fallbackFace)
    {
        *face = fallbackFace;
    }

    i += units;

    const GpFontFamily *family      = firstFamily;
    INT                 familyStyle = firstStyle;

    //  Extend the run while the characters use the same face (hotkey markers go with it)

    while (i < length)
    {
        if (familyStyle != firstStyle || family != firstFamily)
            break;

        while (    i < length
               &&  string[i] != WCH_IGNORABLE
               &&  (entry & CACHE_FAMILY_MASK)
               &&  familyStyle == firstStyle
               &&  family == firstFamily)
        {
            codepoint = GetCodepoint(string, length, i, &units);
            entry     = CharCache->Lookup(codepoint);

            if (entry & CACHE_FAMILY_MASK)
            {
                familyStyle = FallbackStyle[entry >> CACHE_STYLE_SHIFT][style & 3];
                family      = Families[entry & CACHE_FAMILY_MASK];
                i += units;
            }
        }

        if (i < length && string[i] == WCH_IGNORABLE)
        {
            i++;
        }
        else if ((entry & CACHE_FAMILY_MASK) == 0)
        {
            //  Not cached yet: find it, then look at the character again

            GpStatus status = FindFallbackFamily(codepoint, style, script, TRUE);
            if (status != Ok)
                return status;

            entry = (BYTE)((entry & ~CACHE_FAMILY_MASK) | 1);
        }
    }

    //  The character that changed the face is not part of the run (one unit back, as the
    //  binary does)

    if (family != firstFamily || familyStyle != firstStyle)
    {
        i--;
    }

    *uniformLength = i;
    return Ok;
}
