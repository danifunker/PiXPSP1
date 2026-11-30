/*++

Module Name:

    yuvrgb.c

Abstract:

    The colour conversion of the MPEG Video Codec (mpgvideo.cpp): the pictures libavcodec decodes, planes
    of Y', Cb and Cr with BT.601's studio range, to RGB32, RGB24, RGB565 or RGB555. Integer arithmetic,
    by tables made once: for each value of Y', Cb and Cr its part of R, G and B scaled by 65536, the sum
    rounded and limited to 0-255 by a table. No dithering of the 16-bit formats; no scaling.

        R = 1.164 (Y' - 16)                    + 1.596 (Cr - 128)
        G = 1.164 (Y' - 16) - 0.392 (Cb - 128) - 0.813 (Cr - 128)
        B = 1.164 (Y' - 16) + 2.017 (Cb - 128)

--*/

#include <windows.h>
#include "yuvrgb.h"

static long TableY[256];
static long TableRV[256];
static long TableGU[256];
static long TableGV[256];
static long TableBU[256];

//
// 0-255 for the sums, which lie between -278 and 535: index + CLIP_BIAS
//

#define CLIP_BIAS 384
static unsigned char Clip[1024];
static LONG Initialized;

void
YuvRgbInitialize(
    void
    )
{
    int i;

    if (Initialized) {
        return;
    }

    for (i = 0; i < 256; i++) {
        TableY[i] = 76309 * (i - 16) + 32768;    // 1.164383 * 65536, and the rounding
        TableRV[i] = 104597 * (i - 128);         // 1.596027
        TableGU[i] = -25675 * (i - 128);         // 0.391762
        TableGV[i] = -53279 * (i - 128);         // 0.812968
        TableBU[i] = 132201 * (i - 128);         // 2.017232
    }

    for (i = 0; i < 1024; i++) {
        int v = i - CLIP_BIAS;

        Clip[i] = (unsigned char)(v < 0 ? 0 : v > 255 ? 255 : v);
    }

    InterlockedExchange(&Initialized, 1);
}

int
YuvRgbBitsPerPixel(
    int Format
    )
{
    switch (Format) {
    case YUVRGB_RGB32: return 32;
    case YUVRGB_RGB24: return 24;
    case YUVRGB_RGB565:
    case YUVRGB_RGB555: return 16;
    }
    return 0;
}

//
// One pixel's R, G and B (the >> of a negative long is arithmetic with Microsoft C)
//

#define PIXEL(y, u, v)                                                  \
    {                                                                   \
        long l = TableY[y];                                             \
        r = Clip[((l + TableRV[v]) >> 16) + CLIP_BIAS];                 \
        g = Clip[((l + TableGU[u] + TableGV[v]) >> 16) + CLIP_BIAS];    \
        b = Clip[((l + TableBU[u]) >> 16) + CLIP_BIAS];                 \
    }

void
YuvRgbConvert(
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
    )
{
    int row, x;
    unsigned int r, g, b;

    for (row = 0; row < Height; row++) {
        const unsigned char *Yr = Y + row * PitchY;
        const unsigned char *Ur = U + (row >> ShiftY) * PitchU;
        const unsigned char *Vr = V + (row >> ShiftY) * PitchV;
        unsigned char *d = Destination + row * Pitch;

        switch (Format) {
        case YUVRGB_RGB32:
            for (x = 0; x < Width; x++) {
                PIXEL(Yr[x], Ur[x >> ShiftX], Vr[x >> ShiftX]);
                d[0] = (unsigned char)b;
                d[1] = (unsigned char)g;
                d[2] = (unsigned char)r;
                d[3] = 0;
                d += 4;
            }
            break;

        case YUVRGB_RGB24:
            for (x = 0; x < Width; x++) {
                PIXEL(Yr[x], Ur[x >> ShiftX], Vr[x >> ShiftX]);
                d[0] = (unsigned char)b;
                d[1] = (unsigned char)g;
                d[2] = (unsigned char)r;
                d += 3;
            }
            break;

        case YUVRGB_RGB565:
            for (x = 0; x < Width; x++) {
                PIXEL(Yr[x], Ur[x >> ShiftX], Vr[x >> ShiftX]);
                ((unsigned short *)d)[x] = (unsigned short)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
            }
            break;

        case YUVRGB_RGB555:
            for (x = 0; x < Width; x++) {
                PIXEL(Yr[x], Ur[x >> ShiftX], Vr[x >> ShiftX]);
                ((unsigned short *)d)[x] = (unsigned short)(((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3));
            }
            break;
        }
    }
}
