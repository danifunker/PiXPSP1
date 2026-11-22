////    OTLSHAPE.CPP - OpenType layout of shaped glyphs, through OTLS
//
//      Reconstructed from the SP1 gdiplus.dll: after every engine has shaped a run, GSUB of the
//      script (SubstituteOtlGlyphs) when the font's GSUB lists the script; after placement, GPOS
//      (PositionOtlGlyphs) when its GPOS lists it. Without a feature set from the engine only the
//      required features of the script apply. Between the two the cluster of each glyph is kept
//      in its visual attributes (fShapeReserved, PackClusters). The OTLS
//      client gives OTLS the tables GpFontFace keeps, the cmap and the advances of the size cache.


#include "precomp.hpp"


const otlTag OtlScriptTags[SCRIPT_ENGINE_COUNT] =
{
    OTL_DEFAULT_TAG,            // ScriptNone
    OTLTAG('l','a','t','n'),    // ScriptLatin
    OTL_DEFAULT_TAG,            // ScriptLatinNumber
    OTLTAG('g','r','e','k'),
    OTLTAG('c','y','r','l'),
    OTLTAG('a','r','m','n'),
    OTLTAG('h','e','b','r'),
    OTLTAG('a','r','a','b'),
    OTLTAG('s','y','r','c'),
    OTLTAG('t','h','a','a'),
    OTLTAG('d','e','v','a'),    // 10
    OTLTAG('b','e','n','g'),
    OTLTAG('g','u','r','u'),
    OTLTAG('g','u','j','r'),
    OTLTAG('o','r','y','a'),
    OTLTAG('t','a','m','l'),
    OTLTAG('t','e','l','u'),
    OTLTAG('k','n','d','a'),
    OTLTAG('m','l','y','m'),
    OTLTAG('s','i','n','h'),
    OTLTAG('t','h','a','i'),    // 20
    OTLTAG('l','a','o',' '),
    OTLTAG('t','i','b','t'),
    OTLTAG('m','y','m','r'),
    OTLTAG('g','e','o','r'),
    OTLTAG('e','t','h','i'),
    OTLTAG('c','h','e','r'),
    OTLTAG('c','a','n','s'),
    OTLTAG('o','g','a','m'),
    OTLTAG('r','u','n','r'),
    OTLTAG('k','h','m','r'),    // 30
    OTLTAG('m','o','n','g'),
    OTLTAG('b','r','a','i'),
    OTLTAG('b','o','p','o'),
    OTLTAG('h','a','n','i'),
    OTLTAG('j','a','m','o'),
    OTLTAG('h','a','n','g'),
    OTL_DEFAULT_TAG,            // ScriptKana
    OTLTAG('h','i','r','a'),
    OTLTAG('k','a','n','a'),
    OTL_DEFAULT_TAG,            // 40 ScriptHan
    OTLTAG('y','i',' ',' '),
    OTL_DEFAULT_TAG,            // ScriptPrivate
    OTL_DEFAULT_TAG,            // ScriptSurrogate
    OTL_DEFAULT_TAG,            // ScriptControl
    OTLTAG('a','r','a','b'),    // ScriptArabicNum
    OTLTAG('t','h','a','i'),
    OTLTAG('d','e','v','a'),
    OTLTAG('t','a','m','l'),
    OTLTAG('b','e','n','g'),
    OTLTAG('g','u','r','u'),    // 50
    OTLTAG('g','u','j','r'),
    OTLTAG('o','r','y','a'),
    OTLTAG('t','e','l','u'),
    OTLTAG('k','n','d','a'),
    OTLTAG('m','l','y','m'),
    OTLTAG('t','i','b','t'),
    OTLTAG('l','a','o',' '),
    OTLTAG('k','h','m','r'),
    OTLTAG('m','y','m','r'),
    OTLTAG('m','o','n','g'),    // 60
    OTLTAG('a','r','a','b'),    // ScriptUrduNum
    OTLTAG('a','r','a','b'),    // ScriptFarsiNum
    OTLTAG('d','e','v','a'),    // ScriptHindiNum
    OTL_DEFAULT_TAG,            // ScriptContextNum
    OTL_DEFAULT_TAG             // ScriptMirror
};




/////   Script lists
//
//      The bitmaps of the face cache: which scripts the font's GSUB and GPOS list.


static inline UINT16 BE16(const BYTE *p)
{
    return (UINT16)((p[0] << 8) | p[1]);
}


static void FillScriptBitmap(
    const BYTE  *scriptRecords,     // tag, offset
    INT          count,
    const BYTE  *tableEnd,
    DWORD       *bitmap
)
{
    INT found = 0;

    for (INT script = 0; script < SCRIPT_ENGINE_COUNT; script++)
    {
        if (OtlScriptTags[script] == OTL_DEFAULT_TAG)
            continue;

        for (INT i = 0; i < count; i++)
        {
            const BYTE *record = scriptRecords + 6*i;

            if (record + 6 > tableEnd)
            {
                if (found > 0)
                {
                    for (INT j = 0; j < SCRIPT_BITMAP_DWORDS; j++)
                        bitmap[j] = 0;
                }
                return;
            }

            if (*(const otlTag *)record == OtlScriptTags[script])
            {
                SCRIPTBIT_SET(bitmap, script);
                found++;
            }
        }
    }
}


//  The script list of a GSUB or GPOS copy (its first DWORD is its size)

static void LoadScripts(const BYTE *table, DWORD *bitmap)
{
    UINT32 size       = *(const UINT32 *)table;
    UINT   scriptList = BE16(table + 4);

    if (size < scriptList + 2)
        return;

    INT count = BE16(table + scriptList);

    if (size < scriptList + 6 * count + 2)
        return;

    FillScriptBitmap(table + scriptList + 2, count, table + size, bitmap);
}


static void LoadGsubScripts(const BYTE *gsub, DWORD *bitmap)
{
    UINT32 size        = *(const UINT32 *)gsub;
    UINT   featureList = BE16(gsub + 6);

    if (size < featureList + 2)
        return;

    INT featureCount = BE16(gsub + featureList);

    if (size < featureList + 6 * featureCount + 2)
        return;

    //  A GSUB with only a 'vert' feature is for vertical text alone (GpFontFace loads it)

    if (    featureCount == 1
        &&  *(const otlTag *)(gsub + featureList + 2) == OTLTAG('v','e','r','t'))
    {
        return;
    }

    LoadScripts(gsub, bitmap);
}


static HRESULT LoadOtlTables(const GpFontFace *face, FACE_CACHE *faceCache)
{
    if (!faceCache->OtlTables)
    {
        OTL_TABLES *tables = (OTL_TABLES *)GpMalloc(sizeof(OTL_TABLES));
        if (!tables)
        {
            faceCache->OtlTables = OTL_TABLES_FAILED;
            return E_OUTOFMEMORY;
        }

        tables->Gdef = face->GetGDEF();
        tables->Gsub = face->GetGSUB();
        tables->Gpos = face->GetGPOS();
        faceCache->OtlTables = tables;

        if (tables->Gpos)
            LoadScripts(tables->Gpos, faceCache->GposScripts);

        if (tables->Gsub)
            LoadGsubScripts(tables->Gsub, faceCache->GsubScripts);
    }

    return faceCache->OtlTables == OTL_TABLES_FAILED ? E_OUTOFMEMORY : S_OK;
}




/////   OTLS client


class UspOtlClient : public IOTLClient
{
public:
    UspOtlClient(
        const GpFontFace       *face,
        SIZE_CACHE             *sizeCache,
        IntMap<UINT16>         *cmap,
        OTL_TABLES             *tables,
        const SCRIPT_VISATTR   *visAttr
    )
    :   Face(face), SizeCache(sizeCache), Cmap(cmap), Tables(tables), VisAttr(visAttr), Result(S_OK)
    {}

    BYTE* GetOtlTable(const otlTag tagTableName)
    {
        switch (tagTableName)
        {
        case OTL_GSUB_TAG: return Tables->Gsub;
        case OTL_GPOS_TAG: return Tables->Gpos;
        case OTL_GDEF_TAG: return Tables->Gdef;
        }
        return NULL;
    }

    void FreeOtlTable(BYTE *pvTable, const otlTag tagTableName)
    {
    }

    //  The lists are allocated as large as they can get: no reallocation

    otlErrCode ReallocOtlList(otlList *pList, USHORT cbNewDataSize, USHORT celmNewMaxLen,
                              otlReallocOptions optPreserveContent)
    {
        Result = E_OUTOFMEMORY;
        return OTL_ERR_INSUFFICIENT_MEMORY;
    }

    otlErrCode GetDefaultGlyphs(const otlList *pliChars, otlList *pliGlyphInfo)
    {
        for (USHORT i = 0; i < pliChars->length(); i++)
        {
            ((otlGlyphInfo *)pliGlyphInfo->elementAt(i))->glyph =
                Cmap->Lookup(*(const WCHAR *)pliChars->readAt(i));
        }
        return OTL_SUCCESS;
    }

    //  The advances of the size cache; zero width glyphs have none

    otlErrCode GetDefaultAdv(const otlList *pliGlyphInfo, otlList *pliduGlyphAdv)
    {
        USHORT i;

        for (i = 0; i < pliGlyphInfo->length(); i++)
        {
            INT advance;

            Result = GetGlyphAdvances(
                Face,
                SizeCache,
                &((const otlGlyphInfo *)pliGlyphInfo->readAt(i))->glyph,
                1,
                &advance
            );
            if (FAILED(Result))
                return OTL_ERR_ADVANCE_NOT_FOUND;

            *(long *)pliduGlyphAdv->elementAt(i) = advance;
        }

        if (VisAttr)
        {
            for (i = 0; i < pliGlyphInfo->length(); i++)
            {
                if (VISATTR_WORD(VisAttr[i]) & VISATTR_ZEROWIDTH_BIT)
                    *(long *)pliduGlyphAdv->elementAt(i) = 0;
            }
        }
        return OTL_SUCCESS;
    }

    otlErrCode GetGlyphPointCoords(const otlGlyphID glyph, otlPlacement **prgplc)
    {
        *prgplc = NULL;
        return OTL_SUCCESS;
    }

    otlErrCode FreeGlyphPointCoords(const otlGlyphID glyph, otlPlacement *rgplc)
    {
        return OTL_SUCCESS;
    }

    const GpFontFace       *Face;
    SIZE_CACHE             *SizeCache;
    IntMap<UINT16>         *Cmap;
    OTL_TABLES             *Tables;
    const SCRIPT_VISATTR   *VisAttr;
    HRESULT                 Result;     // Of the last callback that failed
};


//  One OTLS call: the client, the run properties and the workspace

#define OTL_WORKSPACE_SIZE  0x100

class UspOtlRun
{
public:
    UspOtlRun(
        const GpFontFace       *face,
        SIZE_CACHE             *sizeCache,
        IntMap<UINT16>         *cmap,
        OTL_TABLES             *tables,
        BOOL                    rtl,
        otlTag                  script,
        const SCRIPT_VISATTR   *visAttr
    )
    :   Client      (face, sizeCache, cmap, tables, visAttr),
        Workspace   (WorkspaceData, 1, 0, OTL_WORKSPACE_SIZE)
    {
        RunProp.pClient      = &Client;
        RunProp.lVersion     = OtlVersion();
        RunProp.tagScript    = script;
        RunProp.tagLangSys   = OTL_DEFAULT_TAG;
        RunProp.metr.layout  = rtl ? otlRunRTL : otlRunLTR;
        RunProp.metr.cFUnits = sizeCache->DesignEmHeight;
        RunProp.metr.cPPEmX  = (USHORT)sizeCache->PixelsPerEmX;
        RunProp.metr.cPPEmY  = (USHORT)sizeCache->PixelsPerEmY;
    }

    ~UspOtlRun()
    {
        FreeOtlResources(&RunProp, &Workspace);
    }

    //  The HRESULT of an OTLS error: minor errors (no script, no feature) are none

    HRESULT Result(otlErrCode error)
    {
        if (ERRORLEVEL(error) <= OTL_ERRORLEVEL_MINOR)
            return S_OK;
        return FAILED(Client.Result) ? Client.Result : E_FAIL;
    }

    static long OtlVersion()
    {
        static long version = 0;
        if (!version)
            GetOtlVersion(&version);
        return version;
    }

    BYTE            WorkspaceData[OTL_WORKSPACE_SIZE];
    UspOtlClient    Client;
    otlRunProp      RunProp;
    otlList         Workspace;
};




/////   Visual and logical order
//
//      OTLS works in logical order; glyphs of a run the analysis wants in visual order are
//      reversed for it and back after.


class LogicalOrder
{
public:
    LogicalOrder(WORD *glyphs, SCRIPT_VISATTR *visAttr, WORD *logClust,
                 INT glyphCount, INT length, BOOL reversed)
    :   Glyphs(glyphs), VisAttr(visAttr), LogClust(logClust),
        GlyphCount(glyphCount), Length(length), Reversed(reversed)
    {
        if (Reversed)
            Reverse();
    }

    void Restore(INT glyphCount)
    {
        if (Reversed)
        {
            GlyphCount = glyphCount;
            Reverse();
        }
    }

private:
    void Reverse()
    {
        if (!GlyphCount)
            return;

        for (INT i = 0, j = GlyphCount - 1; i < j; i++, j--)
        {
            WORD glyph = Glyphs[i]; Glyphs[i] = Glyphs[j]; Glyphs[j] = glyph;

            if (VisAttr)
            {
                SCRIPT_VISATTR attr = VisAttr[i]; VisAttr[i] = VisAttr[j]; VisAttr[j] = attr;
            }
        }

        if (LogClust)
        {
            for (INT i = 0; i < Length; i++)
                LogClust[i] = (WORD)(GlyphCount - LogClust[i] - 1);
        }
    }

    WORD            *Glyphs;
    SCRIPT_VISATTR  *VisAttr;
    WORD            *LogClust;
    INT              GlyphCount;
    INT              Length;
    BOOL             Reversed;
};




/////   Clusters kept in the visual attributes
//
//      fShapeReserved of each glyph: the number of characters of its ligature (low nibble) and
//      how many of them come before characters of earlier glyphs (high nibble), so that the
//      character map and glyph information can be built again for GPOS.


static void PackClusters(
    INT                     glyphCount,
    const otlGlyphInfo     *glyphInfo,
    INT                     length,
    const WORD             *charMap,
    SCRIPT_VISATTR         *visAttr
)
{
    INT end = 0;    // Characters reached by the glyphs so far

    for (INT glyph = 0; glyph < glyphCount; glyph++)
    {
        const otlGlyphInfo *info = &glyphInfo[glyph];
        INT before = 0;

        for (INT c = info->iChar; c < end; c++)
        {
            if (charMap[c] < glyph)
                before++;
        }

        BYTE *reserved = (BYTE *)&visAttr[glyph] + 1;
        *reserved = (BYTE)((before << 4) | (info->cchLig & 0xF));

        INT c     = info->iChar;
        INT found = 0;

        while (found < info->cchLig && c < length)
        {
            if (charMap[c] == glyph)
                found++;
            c++;
        }

        if (end <= c)
            end = c;
    }
}


static void UnpackClusters(
    const WORD             *glyphs,
    INT                     glyphCount,
    otlGlyphInfo           *glyphInfo,
    INT                     length,
    WORD                   *charMap,
    const SCRIPT_VISATTR   *visAttr
)
{
    INT character = 0;

    for (INT glyph = 0; glyph < glyphCount; glyph++)
    {
        otlGlyphInfo *info     = &glyphInfo[glyph];
        BYTE          reserved = *((const BYTE *)&visAttr[glyph] + 1);
        INT           before   = reserved >> 4;

        info->glyph  = glyphs[glyph];
        info->grf    = otlUnresolved;
        info->cchLig = reserved & 0xF;

        if (before)
        {
            info->iChar = (USHORT)(character - before);

            if (info->iChar < character)
            {
                INT highest = 0;
                for (INT c = info->iChar; c < character; c++)
                {
                    if (charMap[c] > highest)
                        highest = charMap[c];
                }

                if (highest < glyph)
                {
                    info->iChar = (USHORT)(info->iChar + before * (glyph - highest));
                }
            }

            GpMemmove(&charMap[info->iChar + info->cchLig], &charMap[info->iChar], before * sizeof(WORD));
        }
        else
        {
            info->iChar = (USHORT)character;
        }

        for (INT c = info->iChar; c < info->iChar + info->cchLig; c++)
        {
            charMap[c] = (WORD)glyph;
        }

        character += info->cchLig;
    }
}




/////   OtlMapGlyphs
//
//      The engines' visual attributes kept for clusters GSUB left as they were; the glyphs of a
//      changed cluster get a cluster start on the first and the diacritic flag where GDEF says
//      mark.


HRESULT WINAPI OtlMapGlyphs(
    const GpFontFace       *face,
    SIZE_CACHE            **sizeCache,
    const SCRIPT_ANALYSIS  *analysis,
    const WCHAR            *string,
    INT                     length,
    INT                     oldGlyphCount,
    const WORD             *oldCharMap,
    const WORD             *oldGlyphs,
    const SCRIPT_VISATTR   *oldVisAttr,
    const WORD             *charMap,
    otlList                *glyphInfoList,
    WORD                   *logClust,
    SCRIPT_VISATTR         *visAttr
)
{
    const otlGlyphInfo *glyphInfo = (const otlGlyphInfo *)glyphInfoList->data();

    INT character = 0;
    INT glyph     = 0;
    INT oldGlyph  = 0;

    while (character < length)
    {
        INT characters = glyphInfo[glyph].cchLig;
        INT glyphs, oldClusterGlyphs;

        if (character + characters == length)
        {
            glyphs    = glyphInfoList->length() - glyph;
            oldClusterGlyphs = oldGlyphCount - oldGlyph;
        }
        else
        {
            glyphs    = charMap[character + characters] - glyph;
            oldClusterGlyphs = oldCharMap[character + characters] - oldGlyph;
        }

        for (INT c = character; c < character + characters; c++)
        {
            logClust[c] = (WORD)glyph;
        }

        INT same = 0;
        if (glyphs == oldClusterGlyphs)
        {
            while (same < glyphs && glyphInfo[glyph + same].glyph == oldGlyphs[oldGlyph + same])
                same++;
        }

        if (glyphs == oldClusterGlyphs && same == glyphs)
        {
            for (INT g = 0; g < glyphs; g++)
                visAttr[glyph + g] = oldVisAttr[oldGlyph + g];
        }
        else
        {
            for (INT g = glyph; g < glyph + glyphs; g++)
            {
                WORD attributes = (WORD)(g == glyph ? VISATTR_CHARACTER : 0);

                if ((glyphInfo[g].grf & OTL_GFLAG_CLASS) == otlMarkGlyph)
                    attributes |= VISATTR_DIACRITIC_BIT;

                VISATTR_WORD(visAttr[g]) = attributes;
            }
        }

        character += characters;
        glyph     += glyphs;
        oldGlyph  += oldClusterGlyphs;
    }

    return S_OK;
}




/////   OtlSubstitute


HRESULT WINAPI OtlSubstitute(
    const GpFontFace       *face,
    SIZE_CACHE            **sizeCache,
    const WCHAR            *string,
    INT                     length,
    INT                     maxGlyphs,
    SCRIPT_ANALYSIS        *analysis,
    WORD                   *glyphs,
    WORD                   *logClust,
    SCRIPT_VISATTR         *visAttr,
    INT                    *glyphCount,
    FN_OTLMAPGLYPHS        *otlMapGlyphs,
    WORD                   *charMapInOut,
    const otlFeatureSet    *featureSet
)
{
    FACE_CACHE *faceCache = (*sizeCache)->FaceCache;
    INT         script    = analysis->eScript;
    BOOL        engineOtl = SCRIPTBIT_TEST(faceCache->OtlEngineScripts, script) != 0;

    HRESULT hr = LoadOtlTables(face, faceCache);
    if (FAILED(hr))
        return hr;

    if (    !faceCache->OtlTables->Gsub
        ||  (!featureSet && engineOtl)
        ||  !SCRIPTBIT_TEST(faceCache->GsubScripts, script))
    {
        return S_OK;
    }

    otlGlyphInfo *glyphInfo  = (otlGlyphInfo *)GpMalloc(maxGlyphs * sizeof(otlGlyphInfo));
    WORD         *charMap    = (WORD *)GpMalloc(length * sizeof(WORD));
    WORD         *oldCharMap = charMapInOut ? charMapInOut : (WORD *)GpMalloc(length * sizeof(WORD));
    WORD         *newVisAttr = NULL;

    if (!glyphInfo || !charMap || !oldCharMap)
    {
        hr = E_OUTOFMEMORY;
        goto done;
    }

    {
        otlFeatureSet requiredOnly;
        requiredOnly.liFeatureDesc.reset(NULL, sizeof(otlFeatureDesc), 0, 0);
        requiredOnly.ichStart = 0;
        requiredOnly.cchScope = (USHORT)length;

        if (!featureSet)
            featureSet = &requiredOnly;

        LogicalOrder order(glyphs, visAttr, logClust, *glyphCount, length, ANALYSIS_REVERSED(analysis));

        INT oldGlyphCount = *glyphCount;

        if (!charMapInOut && engineOtl)
        {
            UnpackClusters(glyphs, oldGlyphCount, glyphInfo, length, charMap, visAttr);
        }
        else
        {
            //  A glyph information for each glyph of each cluster of the logical clusters

            const WORD *clusters = charMapInOut ? charMapInOut : logClust;
            INT         first    = 0;

            for (INT c = 0; c < length; )
            {
                INT characters = 1;
                while (c + characters < length && clusters[c + characters] == clusters[c])
                    characters++;

                INT next = c + characters == length ? oldGlyphCount : clusters[c + characters];

                for (INT g = first; g < next; g++)
                {
                    glyphInfo[g].glyph  = glyphs[g];
                    glyphInfo[g].grf    = otlUnresolved;
                    glyphInfo[g].iChar  = (USHORT)c;
                    glyphInfo[g].cchLig = (USHORT)characters;
                }

                c     += characters;
                first  = next;
            }
            GpMemcpy(charMap, clusters, length * sizeof(WORD));
        }

        if (oldCharMap != charMapInOut || !charMapInOut)
            GpMemcpy(oldCharMap, charMap, length * sizeof(WORD));

        otlList charMapList(charMap, sizeof(WORD), (USHORT)length, (USHORT)length);
        otlList glyphInfoList(glyphInfo, sizeof(otlGlyphInfo), (USHORT)oldGlyphCount, (USHORT)maxGlyphs);

        UspOtlRun run(face, *sizeCache, faceCache->Cmap[analysis->fRTL], faceCache->OtlTables,
                      analysis->fRTL, OtlScriptTags[script], NULL);

        hr = run.Result(SubstituteOtlGlyphs(&run.RunProp, &run.Workspace, featureSet,
                                             &charMapList, &glyphInfoList, NULL));

        INT newGlyphCount = oldGlyphCount;

        if (SUCCEEDED(hr))
        {
            newGlyphCount = glyphInfoList.length();
            BOOL changed  = newGlyphCount != oldGlyphCount;

            for (INT g = 0; !changed && g < newGlyphCount; g++)
            {
                if (glyphInfo[g].grf & OTL_GFLAG_SUBST)
                    changed = TRUE;
            }

            if (changed)
            {
                newVisAttr = (WORD *)GpMalloc(newGlyphCount * sizeof(WORD));
                if (!newVisAttr)
                {
                    hr = E_OUTOFMEMORY;
                    newGlyphCount = oldGlyphCount;
                }
                else
                {
                    hr = otlMapGlyphs(face, sizeCache, analysis, string, length, oldGlyphCount,
                                      oldCharMap, glyphs, visAttr, charMap, &glyphInfoList,
                                      logClust, (SCRIPT_VISATTR *)newVisAttr);
                    if (SUCCEEDED(hr))
                    {
                        for (INT g = 0; g < newGlyphCount; g++)
                        {
                            glyphs[g] = glyphInfo[g].glyph;
                            VISATTR_WORD(visAttr[g]) = newVisAttr[g];
                        }
                        *glyphCount = newGlyphCount;
                    }
                    else
                    {
                        newGlyphCount = oldGlyphCount;
                    }
                }
            }

            if (SUCCEEDED(hr))
            {
                if (charMapInOut)
                {
                    GpMemcpy(charMapInOut, charMap, length * sizeof(WORD));
                }
                else if (engineOtl || SCRIPTBIT_TEST(faceCache->GposScripts, script))
                {
                    PackClusters(newGlyphCount, glyphInfo, length, charMap, visAttr);
                }
            }
        }

        order.Restore(newGlyphCount);
    }

done:
    if (newVisAttr)                         GpFree(newVisAttr);
    if (oldCharMap && !charMapInOut)        GpFree(oldCharMap);
    if (charMap)                            GpFree(charMap);
    if (glyphInfo)                          GpFree(glyphInfo);
    return hr;
}




/////   OtlPosition
//
//      GPOS replaces the advances: OTLS asks the client for them again (GetDefaultAdv).


HRESULT WINAPI OtlPosition(
    const GpFontFace       *face,
    SIZE_CACHE            **sizeCache,
    otlList                *glyphInfoIn,
    INT                     charCount,
    const WORD             *constGlyphs,
    INT                     glyphCount,
    const SCRIPT_VISATTR   *constVisAttr,
    const WORD             *charMapIn,
    SCRIPT_ANALYSIS        *analysis,
    INT                    *advances,
    GOFFSET                *offsets,
    ABC                    *abc,
    const otlFeatureSet    *featureSet
)
{
    if (!advances || !offsets)
        return S_OK;

    if (!glyphInfoIn && !constVisAttr)
        return S_OK;

    FACE_CACHE *faceCache = (*sizeCache)->FaceCache;
    INT         script    = analysis->eScript;
    BOOL        engineOtl = SCRIPTBIT_TEST(faceCache->OtlEngineScripts, script) != 0;

    HRESULT hr = LoadOtlTables(face, faceCache);
    if (FAILED(hr))
        return hr;

    if (    !faceCache->OtlTables->Gpos
        ||  (!featureSet && engineOtl)
        ||  !SCRIPTBIT_TEST(faceCache->GposScripts, script))
    {
        return S_OK;
    }

    //  Placement does not change the glyphs: reversing them for OTLS works on copies

    WORD           *glyphs  = (WORD *)GpMalloc(glyphCount * sizeof(WORD));
    SCRIPT_VISATTR *visAttr = constVisAttr ? (SCRIPT_VISATTR *)GpMalloc(glyphCount * sizeof(SCRIPT_VISATTR)) : NULL;
    otlGlyphInfo   *glyphInfo = NULL;
    WORD           *charMap   = NULL;

    if (!glyphs || (constVisAttr && !visAttr))
    {
        hr = E_OUTOFMEMORY;
        goto done;
    }

    GpMemcpy(glyphs, constGlyphs, glyphCount * sizeof(WORD));
    if (visAttr)
        GpMemcpy(visAttr, constVisAttr, glyphCount * sizeof(SCRIPT_VISATTR));

    {
        LogicalOrder order(glyphs, visAttr, NULL, glyphCount, 0, ANALYSIS_REVERSED(analysis));

        otlList *glyphInfoList = glyphInfoIn;
        otlList  ownGlyphInfo(NULL, sizeof(otlGlyphInfo), 0, 0);

        if (!glyphInfoList)
        {
            //  Only what went through GSUB has its clusters in the visual attributes

            if (!engineOtl && !SCRIPTBIT_TEST(faceCache->GsubScripts, script))
                goto done;

            charCount = 0;
            for (INT g = 0; g < glyphCount; g++)
            {
                charCount += *((const BYTE *)&visAttr[g] + 1) & 0xF;
            }
            if (!charCount)
                goto done;

            glyphInfo = (otlGlyphInfo *)GpMalloc(glyphCount * sizeof(otlGlyphInfo));
            charMap   = (WORD *)GpMalloc(charCount * sizeof(WORD));
            if (!glyphInfo || !charMap)
            {
                hr = E_OUTOFMEMORY;
                goto done;
            }

            UnpackClusters(glyphs, glyphCount, glyphInfo, charCount, charMap, visAttr);

            ownGlyphInfo.reset(glyphInfo, sizeof(otlGlyphInfo), (USHORT)glyphCount, (USHORT)glyphCount);
            glyphInfoList = &ownGlyphInfo;
            charMapIn     = charMap;
        }

        otlFeatureSet requiredOnly;
        requiredOnly.liFeatureDesc.reset(NULL, sizeof(otlFeatureDesc), 0, 0);
        requiredOnly.ichStart = 0;
        requiredOnly.cchScope = (USHORT)charCount;

        if (!featureSet)
            featureSet = &requiredOnly;

        otlList charMapList((void *)charMapIn, sizeof(WORD), (USHORT)charCount, (USHORT)charCount);
        otlList advanceList(advances, sizeof(long), (USHORT)glyphCount, (USHORT)glyphCount);
        otlList placementList(offsets, sizeof(otlPlacement), (USHORT)glyphCount, (USHORT)glyphCount);

        UspOtlRun run(face, *sizeCache, faceCache->Cmap[analysis->fRTL], faceCache->OtlTables,
                      analysis->fRTL, OtlScriptTags[script], visAttr);

        hr = run.Result(PositionOtlGlyphs(&run.RunProp, &run.Workspace, featureSet,
                                          &charMapList, glyphInfoList, &advanceList,
                                          &placementList, NULL));

        order.Restore(glyphCount);

        if (SUCCEEDED(hr) && abc)
        {
            INT total = 0;
            for (INT g = 0; g < glyphCount; g++)
            {
                total += advances[g];
            }

            INT abcA, abcC;
            hr = GetGlyphABC(face, *sizeCache, constGlyphs, glyphCount, advances, 0, &abcA, &abcC);
            if (SUCCEEDED(hr))
            {
                abc->abcA = abcA;
                abc->abcC = abcC;
                abc->abcB = total - abcA - abcC;
            }
        }
    }

done:
    if (charMap)    GpFree(charMap);
    if (glyphInfo)  GpFree(glyphInfo);
    if (visAttr)    GpFree(visAttr);
    if (glyphs)     GpFree(glyphs);
    return hr;
}
