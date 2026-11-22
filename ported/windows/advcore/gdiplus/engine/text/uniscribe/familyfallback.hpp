////    FAMILYFALLBACK.HPP - Font fallback of a font family
//
//      GpFontFamily::GetFamilyFallback (entry\family.hpp) creates one through FallbackFactory;
//      the imager's CreateTextRuns asks it for the face that can display characters the
//      family's own face has no glyph for. Missing from the XP and 2003 trees; reconstructed
//      from the SP1 gdiplus.dll (an object of 0x8C bytes).
//
//      Each codepoint looked up is cached in a byte: the index of the fallback family (1 is the
//      family itself) in the low five bits, and above them which of bold, italic and bold
//      italic that family can display it in.


#ifndef _FAMILYFALLBACK_HPP_
#define _FAMILYFALLBACK_HPP_


class GpFontFamily;
class GpFontFace;


#define FALLBACK_FAMILY_MAX     32


class GpFamilyFallback
{
public:
    GpFamilyFallback(const GpFontFamily *family);
    ~GpFamilyFallback();

    GpStatus GetStatus() const { return Status; }

    //  The face for a run of characters: the longest prefix of the string the same fallback
    //  face (as found for its first character) displays

    GpStatus GetUniformFallbackFace(
        const WCHAR         *string,
        INT                  length,
        INT                  style,
        INT                  script,        // ItemScript of the run
        const GpFontFace   **face,          // Out: unchanged if no face is found
        INT                 *uniformLength  // Out
    );

private:
    GpStatus FindFallbackFamily(INT codepoint, INT style, INT script, BOOL exactStyle);
    GpStatus CacheFamily(const GpFontFamily *family, INT codepoint);

    BOOL FamilyHasCodepoint(const GpFontFamily *family, INT codepoint, INT style);
    BOOL FamilySupportsCodepoint(const GpFontFamily *family, INT codepoint, INT style, BOOL exactStyle);
    BOOL FamilyDisplaysCodepoint(const GpFontFamily *family, INT codepoint, INT style);

    BOOL GetSurrogateFamily(INT codepoint, INT style, const GpFontFamily **family);
    BOOL GetLinkedFamily(const GpFontFamily *base, INT codepoint, INT style, const GpFontFamily **family);
    BOOL GetEudcFamily(const GpFontFamily *base, INT codepoint, INT style, const GpFontFamily **family);
    BOOL GetScriptFamily(INT script, const GpFontFamily **family);

    GpStatus             Status;
    IntMap<BYTE>        *CharCache;
    const GpFontFamily  *Families[FALLBACK_FAMILY_MAX];     // [1] is the family itself
    BYTE                 FamilyCount;
};


#endif  // _FAMILYFALLBACK_HPP_
