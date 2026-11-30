/*++

Module Name:

    mpglavc.h

Abstract:

    The interface between the port's MPEG decoders (mpgcodec.ax: mpgvideo.cpp, mpgaudio.cpp, compiled with
    the XP tree's headers) and FFmpeg's libavcodec (mpglavc.c, compiled with FFmpeg's headers and those of
    the compiler by build/make-ffmpeglib.sh). Plain C types only: neither side sees the other's headers.

    A decoder takes the elementary stream as it comes (MPEG-1 or MPEG-2 video, MPEG audio of layer I, II or
    III), in pieces of any size, each with the time of the first frame that starts in it if it has one
    (100 ns units, as DirectShow's); libavcodec's parser cuts it into frames and its decoder decodes them,
    and each picture or block of sound is handed to a callback in display order with its time.

--*/

#ifndef _MPGLAVC_H_
#define _MPGLAVC_H_

#ifdef __cplusplus
extern "C" {
#endif

#define MPGLAVC_MPEG1VIDEO  1
#define MPGLAVC_MPEG2VIDEO  2
#define MPGLAVC_MPEGAUDIO1  3       // layer I
#define MPGLAVC_MPEGAUDIO2  4       // layer II
#define MPGLAVC_MPEGAUDIO3  5       // layer III

#define MPGLAVC_NOTIME      ((__int64)0x8000000000000000)

typedef struct _MPGLAVC MPGLAVC;

//
// A picture: the planes of Y, U (Cb) and V (Cr), 8 bits a sample; the chroma planes are subsampled by
// 1 << ChromaShiftX across and 1 << ChromaShiftY down (1, 1 for 4:2:0). Time is MPGLAVC_NOTIME when the
// stream gave none for it; Duration is that of one frame, with the repeated fields of MPEG-2 (repeat_pict).
//

typedef struct _MPGLAVC_PICTURE {
    const unsigned char *Plane[3];
    int Pitch[3];
    int Width;
    int Height;
    int ChromaShiftX;
    int ChromaShiftY;
    int KeyFrame;
    char PictureType;               // 'I', 'P', 'B' or '?'
    __int64 Time;
    __int64 Duration;
} MPGLAVC_PICTURE;

//
// A block of sound: 16-bit samples, the channels interleaved
//

typedef struct _MPGLAVC_SOUND {
    const short *Samples;
    int Count;                      // per channel
    int Channels;
    int Rate;
    __int64 Time;
} MPGLAVC_SOUND;

typedef int (*MPGLAVC_PICTURE_CALLBACK)(void *Context, const MPGLAVC_PICTURE *Picture);
typedef int (*MPGLAVC_SOUND_CALLBACK)(void *Context, const MPGLAVC_SOUND *Sound);

//
// MpgLavcOpen: a decoder of the kind given; Header, if not NULL, is the video's sequence header (with its
// extensions), given to the decoder ahead of the stream and again after every flush, as the stream after
// a seek may not repeat it before its first picture. NULL if the decoder cannot be made.
//

MPGLAVC *MpgLavcOpen(int Kind, const unsigned char *Header, int HeaderLength);
void MpgLavcClose(MPGLAVC *Decoder);

//
// MpgLavcDecode: Length bytes of the stream, Time that of the first frame that starts in them (or
// MPGLAVC_NOTIME). Each picture or sound decoded goes to the callback of the decoder's kind before this
// returns; a callback that returns nonzero stops the decoding of this piece (what it did not take is
// dropped) and MpgLavcDecode returns that value. Data NULL: the end of the stream, everything still in
// the parser and the decoder is decoded and handed on, and the decoder is ready for a new stream.
// Returns 0, or what a callback returned.
//

int MpgLavcDecode(MPGLAVC *Decoder, const unsigned char *Data, int Length, __int64 Time,
                  void *Context, MPGLAVC_PICTURE_CALLBACK OnPicture, MPGLAVC_SOUND_CALLBACK OnSound);

//
// MpgLavcFlush: forget everything in the parser and the decoder (a seek)
//

void MpgLavcFlush(MPGLAVC *Decoder);

//
// MpgLavcSkip: what the video decoder may leave undecoded when the renderer is late: 0 nothing, 1 the
// pictures nothing refers to (B), 2 all but the key frames (I)
//

void MpgLavcSkip(MPGLAVC *Decoder, int Level);

//
// MpgLavcStatistics: the frames decoded since the decoder was opened and the time spent in libavcodec's
// parser and decoder for them, in microseconds
//

void MpgLavcStatistics(MPGLAVC *Decoder, unsigned long *Frames, unsigned __int64 *Microseconds);

//
// MpgLavcVersion: libavcodec's version string ("4.4.5")
//

const char *MpgLavcVersion(void);

#ifdef __cplusplus
}
#endif

#endif // _MPGLAVC_H_
