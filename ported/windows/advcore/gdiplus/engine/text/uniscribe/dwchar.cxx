////    DWCHAR.CXX - Unicode string mapped to codepoints (text\inc\dwchar.hxx)
//
//      Reconstructed from the SP1 gdiplus.dll (the imager's bidi analysis uses it). A string
//      without surrogate pairs is used as it is; otherwise each pair becomes one codepoint and
//      the map gives, for each UTF-16 index, the index of its codepoint (both halves of a pair
//      map to the same one). Strings of up to MAX_STRINGLENGTH use the buffers in the object.


#include "precomp.hpp"
#include "dwchar.hxx"


DoubleWideCharMappedString::DoubleWideCharMappedString(
    const WCHAR     *string,
    int             length
)
{
    fIdentical  = TRUE;
    piMap       = NULL;
    pdwchString = NULL;
    pwchString  = string;
    wchLength   = length;
    dwchLength  = length;

    for (int i = 0; i < length - 1; i++)
    {
        if (HISURROGATE(string[i]) && LOSURROGATE(string[i + 1]))
        {
            fIdentical = FALSE;
            break;
        }
    }

    if (fIdentical)
        return;

    if (length > MAX_STRINGLENGTH)
    {
        //  One allocation: the codepoints, then the map

        if (FAILED(UspAllocTemp(length * (sizeof(DWCHAR) + sizeof(int)), (void **)&pdwchString)))
            return;

        piMap = (int *)(pdwchString + length);
    }
    else
    {
        pdwchString = rgdwchString;
        piMap       = rgiMap;
    }

    dwchLength = 0;

    for (int i = 0; i < length; i++)
    {
        if (    i < length - 1
            &&  HISURROGATE(string[i])
            &&  LOSURROGATE(string[i + 1]))
        {
            piMap[i + 1] = dwchLength;
            piMap[i]     = piMap[i + 1];

            pdwchString[dwchLength++] =
                (((string[i] & 0x3FF) << 10) | (string[i + 1] & 0x3FF)) + 0x10000;
            i++;
        }
        else
        {
            piMap[i] = dwchLength;
            pdwchString[dwchLength++] = string[i];
        }
    }
}


DoubleWideCharMappedString::~DoubleWideCharMappedString()
{
    if (    !fIdentical
        &&  pdwchString
        &&  pdwchString != rgdwchString)
    {
        UspFreeMem(pdwchString);
    }
}
