////    USP_PRIV.HXX - Uniscribe private definitions, the part GDI+'s copy of Uniscribe has
//
//      GDI+ (text\uniscribe) carried its own Uniscribe; this header is missing from the XP and
//      2003 trees. Reconstructed from its uses in text\imager and text\inc and from the SP1
//      gdiplus.dll (the character class tables of unilib, the bitmaps of the face cache).


#ifndef _USP_PRIV_HXX_
#define _USP_PRIV_HXX_

#include "usp_dbg.hxx"




/////   Character classes
//
//      The Unicode partitions of unipart.hxx (CHAR_CLASS_UNICODE_MAX of them) are followed by four
//      classes that GetCharacterPlacement processing gives digits and RTL text.


#define CHAR_GCP_R      (CHAR_CLASS_UNICODE_MAX + 0)
#define CHAR_GCP_EN     (CHAR_CLASS_UNICODE_MAX + 1)
#define CHAR_GCP_AN     (CHAR_CLASS_UNICODE_MAX + 2)
#define CHAR_GCP_HN     (CHAR_CLASS_UNICODE_MAX + 3)

#define CHAR_CLASS_MAX  (CHAR_CLASS_UNICODE_MAX + 4)

#define CHAR_FLAG_FE    0x2000L     // Far East character (item.hpp notes the value)


CHAR_CLASS WINAPI CharClassFromCh(INT wch);         // unilib\classify.cxx
INT        WINAPI GetMirroredCodepoint(INT wch);    // unilib\mirror.cxx


//  Character properties by class (CharClassFlags[CharClassFromCh(c)], from the binary)

#define CCF_WHITESPACE  0x00000001  // White space: SCRIPT_LOGATTR.fWhiteSpace

extern const DWORD CharClassFlags[CHAR_CLASS_MAX];


//  The digits of the number scripts (item.hpp ScriptArabicNum...), zero where a script has none

extern const WCHAR languageDigits[66][10];




/////   Surrogates and double wide characters


#define HISURROGATE(c)  (((c) & 0xFC00) == 0xD800)
#define LOSURROGATE(c)  (((c) & 0xFC00) == 0xDC00)
#define ISSURROGATE(c)  (((c) & 0xF800) == 0xD800)

typedef DWORD DWCHAR;       // A Unicode codepoint, a surrogate pair resolved




/////   Special characters


#define WCH_IGNORABLE   0xFFFF      // A hotkey prefix the imager has taken out: no glyph, no width
#define U_ZWNJ          0x200C      // Zero width non joiner
#define U_ZWJ           0x200D      // Zero width joiner
#define U_LRM           0x200E
#define U_RLM           0x200F
#define U_ZWNBSP        0xFEFF
#define U_ZWSP          0x200B



//  A pointer value that is not NULL and points nowhere: "not computed yet"

#define PINVALID        ((void *)(LONG_PTR)-1)




/////   Memory
//
//      Uniscribe's allocator is GDI+'s here.


HRESULT WINAPI UspAllocTemp(INT size, void **ppv);     // E_OUTOFMEMORY if it fails
void    WINAPI UspFreeMem(void *pv);


#endif  // _USP_PRIV_HXX_
