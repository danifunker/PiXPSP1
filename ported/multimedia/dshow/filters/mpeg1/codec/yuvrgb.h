/*++

Module Name:

    yuvrgb.h

Abstract:

    The colour conversion of the MPEG Video Codec: Y'CbCr of ITU-R BT.601 (studio range, Y' 16-235,
    Cb and Cr 16-240, as MPEG-1 and MPEG-2 video are coded) to the RGB of a DIB.

--*/

#ifndef _YUVRGB_H_
#define _YUVRGB_H_

#ifdef __cplusplus
extern "C" {
#endif

#define YUVRGB_RGB32    1       // B, G, R, 0
#define YUVRGB_RGB24    2       // B, G, R
#define YUVRGB_RGB565   3       // 5-6-5 in a WORD
#define YUVRGB_RGB555   4       // 5-5-5 in a WORD

void YuvRgbInitialize(void);

//
// YuvRgbConvert: Width x Height pixels to Destination, whose first row (the top of the picture) is at
// Destination and the next at Destination + Pitch (negative for a bottom-up DIB: Destination is then its
// last row). The chroma planes are subsampled by 1 << ShiftX across and 1 << ShiftY down.
//

void YuvRgbConvert(
    int Format,
    unsigned char *Destination,
    long Pitch,
    const unsigned char *Y,
    int PitchY,
    const unsigned char *U,
    int PitchU,
    const unsigned char *V,
    int PitchV,
    int Width,
    int Height,
    int ShiftX,
    int ShiftY
    );

int YuvRgbBitsPerPixel(int Format);

#ifdef __cplusplus
}
#endif

#endif // _YUVRGB_H_
