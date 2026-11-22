////    ANALYSIS.CPP - SCRIPT_ANALYSIS from a GDI+ text item, and the size cache
//
//      Reconstructed from the SP1 gdiplus.dll (the two constructors ShapingCache calls before
//      shaping and placing).


#include "precomp.hpp"


ScriptAnalysis::ScriptAnalysis(
    const GpTextItem   *item,
    INT                 formatFlags,
    USHORT              engineState
)
{
    *(DWORD *)&Sa = 0;

    Sa.eScript       = item->Script;
    Sa.fRTL          = item->Level & 1;
    Sa.fLinkBefore   = (item->State & LeadingJoin) ? 1 : 0;
    Sa.fLogicalOrder = 1;

    Sa.s.fDigitSubstitute = (item->State & DigitSubstitute) ? 1 : 0;
    Sa.s.fCharShape       = (item->State & ArabicFormShape) ? 1 : 0;
    Sa.s.fInhibitSymSwap  = (item->State & SymmetricSwap)   ? 0 : 1;
    Sa.s.fDisplayZWG      = (formatFlags & StringFormatFlagsDisplayFormatControl) ? 1 : 0;
    Sa.s.fEngineReserved  = engineState;
}


SIZE_CACHE::SIZE_CACHE(
    FACE_CACHE              *faceCache,
    const GpFaceRealization *faceRealization,
    INT                      style,
    BOOL                     vertical,
    INT                      emX,
    INT                      emY,
    double                   designToIdeal,
    REAL                     tracking
)
:   PixelsPerEmX    (emX),
    PixelsPerEmY    (emY),
    DesignEmHeight  (faceCache->Face->GetDesignEmHeight()),
    DesignToIdeal   (designToIdeal),
    Tracking        (tracking),
    Style           (style),
    Vertical        (vertical),
    FaceCache       (faceCache),
    FaceRealization (faceRealization)
{
}
