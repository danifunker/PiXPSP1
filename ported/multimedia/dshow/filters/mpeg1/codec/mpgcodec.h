/*++

Module Name:

    mpgcodec.h

Abstract:

    The classes of mpgcodec.ax, the port's MPEG Video Codec and MPEG Audio Codec (mpgvideo.cpp,
    mpgaudio.cpp; mpgcodec.cpp has the DLL's table and registration). See mpgcodec.cpp.

--*/

#ifndef _MPGCODEC_H_
#define _MPGCODEC_H_

#include "lavc\mpglavc.h"
#include "yuvrgb.h"

//
// mpgcodec.cpp: the part of the MPEG-1 or MPEG-2 stream a sample of a "Packet" subtype carries (the
// packet's header skipped), and the statistics line of a decoder at its stop, written to the file
// named by the environment variable PIXP_MPGCODEC_STATS if it is set (dsplay's tests)
//

const BYTE *MpgPacketPayload(const BYTE *pbData, LONG *plData);
void MpgStatistics(const char *pszFormat, ...);

//
// The MPEG Video Codec: MPEG-1 video from the MPEG-I Stream Splitter (MEDIATYPE_Video,
// MEDIASUBTYPE_MPEG1Payload or MPEG1Packet, FORMAT_MPEGVideo) or MPEG-2 video
// (MEDIASUBTYPE_MPEG2_VIDEO, FORMAT_MPEG2Video) to RGB32, RGB24, RGB565 or RGB555
//

class CMpegVideoCodec : public CTransformFilter
{
public:
    static CUnknown * WINAPI CreateInstance(LPUNKNOWN pUnk, HRESULT *phr);

    CMpegVideoCodec(LPUNKNOWN pUnk, HRESULT *phr);
    ~CMpegVideoCodec();

    CBasePin *GetPin(int n);

    HRESULT CheckInputType(const CMediaType *mtIn);
    HRESULT CheckTransform(const CMediaType *mtIn, const CMediaType *mtOut);
    HRESULT GetMediaType(int iPosition, CMediaType *pMediaType);
    HRESULT DecideBufferSize(IMemAllocator *pAlloc, ALLOCATOR_PROPERTIES *pProperties);
    HRESULT SetMediaType(PIN_DIRECTION direction, const CMediaType *pmt);
    HRESULT BreakConnect(PIN_DIRECTION dir);

    HRESULT StartStreaming();
    HRESULT StopStreaming();
    HRESULT Receive(IMediaSample *pSample);
    HRESULT EndOfStream();
    HRESULT EndFlush();
    HRESULT NewSegment(REFERENCE_TIME tStart, REFERENCE_TIME tStop, double dRate);
    HRESULT AlterQuality(Quality q);

private:
    struct INPUTINFO {
        int Kind;                       // MPGLAVC_MPEG1VIDEO, MPGLAVC_MPEG2VIDEO
        BOOL bPacket;                   // MEDIASUBTYPE_MPEG1Packet: a packet with its header
        const BYTE *pbHeader;           // the sequence header in the format block
        LONG cbHeader;
        LONG lWidth;
        LONG lHeight;
        REFERENCE_TIME AvgTimePerFrame;
    };

    static HRESULT ParseInputType(const CMediaType *pmt, INPUTINFO *pInfo);
    static int OutputFormat(const CMediaType *pmt);
    static int __cdecl OnPicture(void *Context, const MPGLAVC_PICTURE *Picture);
    int DeliverPicture(const MPGLAVC_PICTURE *Picture);
    void SetOutputLayout(const CMediaType *pmt);

    INPUTINFO m_In;
    BYTE *m_pbHeader;                   // a copy of the sequence header, for the decoder
    MPGLAVC *m_pDecoder;

    // the output: its format, the first byte of the top row of the target rectangle and the step from
    // a row to the next (negative for a bottom-up DIB), the size of the target, of the image
    int m_OutFormat;
    LONG m_lOutOffset;
    LONG m_lOutPitch;
    LONG m_lOutWidth;
    LONG m_lOutHeight;
    LONG m_cbOutImage;

    // the clock: the time of the next picture, from the stream's times and the frame rate
    REFERENCE_TIME m_rtNext;
    BOOL m_bClock;
    BOOL m_bSegment;                    // the last segment (NewSegment), to see a new one
    REFERENCE_TIME m_rtSegStart;
    REFERENCE_TIME m_rtSegStop;
    double m_dSegRate;
    BOOL m_bDiscontinuity;
    BOOL m_bSkipped;
    HRESULT m_hrDeliver;
    int m_iSkip;                        // MpgLavcSkip's level, from the renderer's quality messages

    // for the statistics
    ULONG m_cIn;                        // samples in: all, with a time, marked discontinuous; NewSegment calls
    ULONG m_cInTimed;
    ULONG m_cInBreak;
    ULONG m_cSegments;
    ULONG m_cUntimed;                   // pictures delivered without a time
    ULONG m_cDelivered;
    ULONG m_cPreroll;
    ULONG m_cConverted;
    unsigned __int64 m_ullConvert;      // counter ticks in the conversion
    REFERENCE_TIME m_rtFirst;
    REFERENCE_TIME m_rtLast;
};

//
// The MPEG Audio Codec: MPEG audio of layer I, II or III from the MPEG-I Stream Splitter
// (MEDIATYPE_Audio; MEDIASUBTYPE_MPEG1AudioPayload, MPEG1Payload or MPEG1Packet; MPEG1WAVEFORMAT) or as
// WAVE_FORMAT_MPEGLAYER3 (an AVI's MP3) to 16-bit PCM
//

class CMpegAudioCodec : public CTransformFilter
{
public:
    static CUnknown * WINAPI CreateInstance(LPUNKNOWN pUnk, HRESULT *phr);

    CMpegAudioCodec(LPUNKNOWN pUnk, HRESULT *phr);
    ~CMpegAudioCodec();

    CBasePin *GetPin(int n);

    HRESULT CheckInputType(const CMediaType *mtIn);
    HRESULT CheckTransform(const CMediaType *mtIn, const CMediaType *mtOut);
    HRESULT GetMediaType(int iPosition, CMediaType *pMediaType);
    HRESULT DecideBufferSize(IMemAllocator *pAlloc, ALLOCATOR_PROPERTIES *pProperties);
    HRESULT SetMediaType(PIN_DIRECTION direction, const CMediaType *pmt);

    HRESULT StartStreaming();
    HRESULT StopStreaming();
    HRESULT Receive(IMediaSample *pSample);
    HRESULT EndOfStream();
    HRESULT EndFlush();
    HRESULT NewSegment(REFERENCE_TIME tStart, REFERENCE_TIME tStop, double dRate);

private:
    struct INPUTINFO {
        int Kind;                       // MPGLAVC_MPEGAUDIO1, 2, 3
        BOOL bPacket;
        WORD nChannels;
        DWORD nSamplesPerSec;
    };

    static HRESULT ParseInputType(const CMediaType *pmt, INPUTINFO *pInfo);
    static int __cdecl OnSound(void *Context, const MPGLAVC_SOUND *Sound);
    int DeliverSound(const MPGLAVC_SOUND *Sound);

    INPUTINFO m_In;
    MPGLAVC *m_pDecoder;
    REFERENCE_TIME m_rtNext;
    BOOL m_bClock;
    BOOL m_bSegment;                    // the last segment (NewSegment), to see a new one
    REFERENCE_TIME m_rtSegStart;
    REFERENCE_TIME m_rtSegStop;
    double m_dSegRate;
    BOOL m_bDiscontinuity;
    HRESULT m_hrDeliver;

    ULONG m_cIn;
    ULONG m_cInTimed;
    ULONG m_cInBreak;
    ULONG m_cSegments;
    ULONG m_cDelivered;
    ULONGLONG m_cSamples;
    ULONG m_cMismatch;                  // frames of another rate or channel count than the stream's type
    REFERENCE_TIME m_rtFirst;
    REFERENCE_TIME m_rtLast;
};

extern const AMOVIESETUP_FILTER sudMpegVideoCodec;
extern const AMOVIESETUP_FILTER sudMpegAudioCodec;

#endif // _MPGCODEC_H_
