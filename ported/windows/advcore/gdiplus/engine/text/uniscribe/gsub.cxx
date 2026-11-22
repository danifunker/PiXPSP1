////    GSUB.CXX - Vertical glyph substitution from GSUB 'vert' or the 'mort' table
//
//      Declared in entry\textimager.hpp ("in engine\text\uniscribe\gsub.cxx"): GpFontFace loads
//      the substitution pairs once (entry\font.cpp InitializeImagerTables) and the imager and
//      ShapingCache::GetGlyphs substitute sideways glyphs with them. Reconstructed from the SP1
//      gdiplus.dll. The tables are as GpFontFace copies them: their first DWORD (the version)
//      overwritten with the size of the table.


#include "precomp.hpp"


static inline UINT16 BE16(const BYTE *p)
{
    return (UINT16)((p[0] << 8) | p[1]);
}




/////   LoadVerticalSubstitution
//
//      Only the simple form is used: a 'vert' feature with one lookup, of type 1 (single
//      substitution) with one subtable of format 2 whose coverage is a glyph list (format 1) of
//      as many glyphs as the subtable substitutes. The pointers returned point into the table;
//      their values stay big endian.


void LoadVerticalSubstitution(
    const BYTE     *gsub,
    UINT16         *substitutionCount,
    const UINT16  **originals,
    const UINT16  **substitutions
)
{
    *substitutionCount = 0;
    *originals         = NULL;
    *substitutions     = NULL;

    UINT32 tableSize   = *(const UINT32 *)gsub;
    UINT   featureList = BE16(gsub + 6);

    if (tableSize < featureList + 2)
        return;

    INT featureCount = BE16(gsub + featureList);

    if (tableSize < featureList + 6 * featureCount + 2)
        return;

    const BYTE *featureRecords = gsub + featureList + 2;    // tag, offset
    UINT16 i = 0;

    while (    i < featureCount
           &&  *(const UINT32 *)(featureRecords + 6*i) != 'trev')   // "vert" as stored
    {
        i++;
    }
    if (i >= featureCount)
        return;

    const BYTE *feature = gsub + featureList + BE16(featureRecords + 6*i + 4);

    if (BE16(feature + 2) != 1)                 // LookupCount
        return;

    UINT16 lookupIndex = BE16(feature + 4);
    UINT   lookupList  = BE16(gsub + 8);

    if (lookupIndex >= BE16(gsub + lookupList))
        return;

    UINT        lookupOffset = BE16(gsub + lookupList + 2 + 2*lookupIndex);
    const BYTE *lookup       = gsub + lookupList + lookupOffset;

    if (    BE16(lookup) != 1                   // LookupType: single substitution
        ||  BE16(lookup + 4) != 1)              // SubTableCount
    {
        return;
    }

    const BYTE *subtable = lookup + BE16(lookup + 6);

    if (BE16(subtable) != 2)                    // SubstFormat 2: substitute glyph array
        return;

    const BYTE *coverage = subtable + BE16(subtable + 2);

    if (    BE16(coverage) != 1                 // CoverageFormat 1: glyph array
        ||  *(const UINT16 *)(coverage + 2) != *(const UINT16 *)(subtable + 4))
    {
        return;
    }

    *substitutionCount = BE16(coverage + 2);
    *originals         = (const UINT16 *)(coverage + 4);
    *substitutions     = (const UINT16 *)(subtable + 6);
}




/////   LoadMortVerticalSubstitution
//
//      A 'mort' table of one chain whose subtable is a noncontextual glyph substitution with a
//      segment-single lookup (the words checked at 0x12 and 0x14): the glyph pairs at offset
//      0x4C, their count at 0x44. The pairs are separated in place into the
//      originals followed by the substitutions.


void LoadMortVerticalSubstitution(
    BYTE           *mort,
    UINT16         *substitutionCount,
    const UINT16  **originals,
    const UINT16  **substitutions
)
{
    *substitutionCount = 0;
    *originals         = NULL;
    *substitutions     = NULL;

    UINT16 count = (UINT16)((mort[0x44] << 8) | mort[0x45]);
    *substitutionCount = count;

    if (    (UINT)count * 4 + 0x4C > *(UINT32 *)mort
        ||  *(UINT32 *)(mort + 4)  != 0x01000000          // nChains 1 (big endian)
        ||  *(UINT16 *)(mort + 0x12) != 0x0100          // 1 (big endian)
        ||  *(UINT16 *)(mort + 0x14) != 0x0300          // 3
        ||  count == 0)
    {
        *substitutionCount = 0;
        return;
    }

    UINT16 *pairs;
    if (FAILED(UspAllocTemp(count * 2 * sizeof(UINT16), (void **)&pairs)))
    {
        *substitutionCount = 0;
        return;
    }

    UINT16 *source = (UINT16 *)(mort + 0x4C);

    for (UINT16 i = 0; i < count; i++)
    {
        pairs[i]         = source[2*i];
        pairs[count + i] = source[2*i + 1];
    }

    memcpy(mort, pairs, count * 2 * sizeof(UINT16));

    *originals     = (const UINT16 *)mort;
    *substitutions = (const UINT16 *)mort + count;

    UspFreeMem(pairs);
}




/////   SubstituteVerticalGlyphs


void SubstituteVerticalGlyphs(
    UINT16        *glyphs,
    UINT16         glyphCount,
    UINT16         substitutionCount,
    const UINT16  *originals,
    const UINT16  *substitutions
)
{
    for (UINT16 i = 0; i < glyphCount; i++)
    {
        for (UINT16 j = 0; j < substitutionCount; j++)
        {
            if (glyphs[i] == BE16((const BYTE *)(originals + j)))
            {
                glyphs[i] = BE16((const BYTE *)(substitutions + j));
                break;
            }
        }
    }
}
