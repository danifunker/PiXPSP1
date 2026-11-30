/*++

Module Name:

    mpgaudio.cpp

Abstract:

    The MPEG Audio Codec of mpgcodec.ax (CLSID_CMpegAudioCodec): MPEG audio of layers I, II and III
    (MPEG-1, and the lower rates of MPEG-2), decoded by FFmpeg's libavcodec (lavc\mpglavc.c; its
    fixed-point decoders, which make 16-bit samples) to 16-bit PCM at the stream's rate and channels.

      - Input: MEDIATYPE_Audio with MEDIASUBTYPE_MPEG1AudioPayload, MPEG1Payload or MPEG1Packet (the
        packet's header skipped) and FORMAT_WaveFormatEx of WAVE_FORMAT_MPEG (MPEG1WAVEFORMAT: the layer
        from fwHeadLayer), as the MPEG-I Stream Splitter gives a system stream's audio or an .mpa/.mp2/.mp3
        file; and WAVE_FORMAT_MPEGLAYER3 (MPEGLAYER3WAVEFORMAT, layer III: MP3 in an AVI, or the layer III
        types the splitter offers).
      - Output: WAVE_FORMAT_PCM, 16 bits, the channels and rate of the input's type; a sample per frame
        decoded (384 samples a channel for layer I, 1152 for II and III, 576 for III at MPEG-2's rates).
      - Times: the splitter's, carried through libavcodec's parser and decoder; between them the sound is
        counted on from the last time (a time that differs from the count by less than 20 ms is taken as
        the count, so that the samples follow each other without gaps). Frames that end before the start
        of the segment are not delivered.

    Not done: a frame of another rate or number of channels than the type's (a stream that changes) is
    dropped and counted; no output of 8 bits, of fewer channels or a lower rate (XP's decoder had them
    as options of its property page); no property page.

--*/

#include <streams.h>
#include <mmreg.h>
#include <stdio.h>
#include "mpgcodec.h"

//
// The subtype of WAVE_FORMAT_MPEGLAYER3, which the XP SDK's uuids.h does not name
//

static const GUID MEDIASUBTYPE_MPEGLAYER3 =
    { WAVE_FORMAT_MPEGLAYER3, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71 } };

#define MAX_FRAME_SAMPLES 1152

CUnknown * WINAPI
CMpegAudioCodec::CreateInstance(LPUNKNOWN pUnk, HRESULT *phr)
{
    CUnknown *pObject = new CMpegAudioCodec(pUnk, phr);
    if (pObject == NULL) {
        *phr = E_OUTOFMEMORY;
    }
    return pObject;
}

CMpegAudioCodec::CMpegAudioCodec(LPUNKNOWN pUnk, HRESULT *phr) :
    CTransformFilter(NAME("MPEG Audio Codec"), pUnk, CLSID_CMpegAudioCodec),
    m_pDecoder(NULL),
    m_bSegment(FALSE)
{
    ZeroMemory(&m_In, sizeof(m_In));
}

CMpegAudioCodec::~CMpegAudioCodec()
{
    MpgLavcClose(m_pDecoder);
}

CBasePin *
CMpegAudioCodec::GetPin(int n)
{
    HRESULT hr = S_OK;

    if (m_pInput == NULL) {
        m_pInput = new CTransformInputPin(NAME("MPEG Audio Codec input"), this, &hr, L"Input");
        if (m_pInput == NULL) {
            return NULL;
        }
        m_pOutput = new CTransformOutputPin(NAME("MPEG Audio Codec output"), this, &hr, L"Output");
        if (m_pOutput == NULL) {
            delete m_pInput;
            m_pInput = NULL;
            return NULL;
        }
    }
    return n == 0 ? (CBasePin *)m_pInput : n == 1 ? (CBasePin *)m_pOutput : NULL;
}

HRESULT
CMpegAudioCodec::ParseInputType(const CMediaType *pmt, INPUTINFO *pInfo)
{
    ZeroMemory(pInfo, sizeof(*pInfo));
    if (*pmt->Type() != MEDIATYPE_Audio || *pmt->FormatType() != FORMAT_WaveFormatEx ||
        pmt->Format() == NULL || pmt->FormatLength() < sizeof(WAVEFORMATEX)) {
        return VFW_E_TYPE_NOT_ACCEPTED;
    }

    const WAVEFORMATEX *pwfx = (const WAVEFORMATEX *)pmt->Format();
    const GUID *pSubtype = pmt->Subtype();
    if (pwfx->wFormatTag == WAVE_FORMAT_MPEG &&
        (*pSubtype == MEDIASUBTYPE_MPEG1AudioPayload || *pSubtype == MEDIASUBTYPE_MPEG1Payload ||
         *pSubtype == MEDIASUBTYPE_MPEG1Packet)) {
        if (pmt->FormatLength() < sizeof(MPEG1WAVEFORMAT)) {
            return VFW_E_TYPE_NOT_ACCEPTED;
        }
        switch (((const MPEG1WAVEFORMAT *)pwfx)->fwHeadLayer) {
        case ACM_MPEG_LAYER1: pInfo->Kind = MPGLAVC_MPEGAUDIO1; break;
        case ACM_MPEG_LAYER2: pInfo->Kind = MPGLAVC_MPEGAUDIO2; break;
        case ACM_MPEG_LAYER3: pInfo->Kind = MPGLAVC_MPEGAUDIO3; break;
        default: return VFW_E_TYPE_NOT_ACCEPTED;
        }
        pInfo->bPacket = *pSubtype == MEDIASUBTYPE_MPEG1Packet;
    } else if (pwfx->wFormatTag == WAVE_FORMAT_MPEGLAYER3 &&
               (*pSubtype == MEDIASUBTYPE_MPEGLAYER3 || *pSubtype == MEDIASUBTYPE_MPEG1Payload ||
                *pSubtype == MEDIASUBTYPE_MPEG1Packet)) {
        pInfo->Kind = MPGLAVC_MPEGAUDIO3;
        pInfo->bPacket = *pSubtype == MEDIASUBTYPE_MPEG1Packet;
    } else {
        return VFW_E_TYPE_NOT_ACCEPTED;
    }

    // (the rates of MPEG-1, MPEG-2 and MPEG 2.5)
    pInfo->nChannels = pwfx->nChannels;
    pInfo->nSamplesPerSec = pwfx->nSamplesPerSec;
    if (pInfo->nChannels < 1 || pInfo->nChannels > 2 || pInfo->nSamplesPerSec < 8000 || pInfo->nSamplesPerSec > 48000) {
        return VFW_E_TYPE_NOT_ACCEPTED;
    }
    return S_OK;
}

HRESULT
CMpegAudioCodec::CheckInputType(const CMediaType *mtIn)
{
    INPUTINFO Info;
    return ParseInputType(mtIn, &Info);
}

HRESULT
CMpegAudioCodec::CheckTransform(const CMediaType *mtIn, const CMediaType *mtOut)
{
    INPUTINFO Info;
    HRESULT hr = ParseInputType(mtIn, &Info);
    if (FAILED(hr)) {
        return hr;
    }

    if (*mtOut->Type() != MEDIATYPE_Audio || *mtOut->Subtype() != MEDIASUBTYPE_PCM ||
        *mtOut->FormatType() != FORMAT_WaveFormatEx || mtOut->Format() == NULL ||
        mtOut->FormatLength() < sizeof(PCMWAVEFORMAT)) {
        return VFW_E_TYPE_NOT_ACCEPTED;
    }
    const WAVEFORMATEX *pwfx = (const WAVEFORMATEX *)mtOut->Format();
    if (pwfx->wFormatTag != WAVE_FORMAT_PCM || pwfx->wBitsPerSample != 16 ||
        pwfx->nChannels != Info.nChannels || pwfx->nSamplesPerSec != Info.nSamplesPerSec ||
        pwfx->nBlockAlign != 2 * Info.nChannels) {
        return VFW_E_TYPE_NOT_ACCEPTED;
    }
    return S_OK;
}

HRESULT
CMpegAudioCodec::GetMediaType(int iPosition, CMediaType *pmt)
{
    if (!m_pInput->IsConnected()) {
        return E_UNEXPECTED;
    }
    if (iPosition < 0) {
        return E_INVALIDARG;
    }
    if (iPosition > 0) {
        return VFW_S_NO_MORE_ITEMS;
    }

    INPUTINFO Info;
    HRESULT hr = ParseInputType(&m_pInput->CurrentMediaType(), &Info);
    if (FAILED(hr)) {
        return hr;
    }

    WAVEFORMATEX wfx;
    wfx.wFormatTag = WAVE_FORMAT_PCM;
    wfx.nChannels = Info.nChannels;
    wfx.nSamplesPerSec = Info.nSamplesPerSec;
    wfx.wBitsPerSample = 16;
    wfx.nBlockAlign = (WORD)(2 * Info.nChannels);
    wfx.nAvgBytesPerSec = wfx.nSamplesPerSec * wfx.nBlockAlign;
    wfx.cbSize = 0;
    return CreateAudioMediaType(&wfx, pmt, TRUE);
}

//
// A frame a buffer: the largest (1152 samples a channel), and enough of them for some 0.4 s
//

HRESULT
CMpegAudioCodec::DecideBufferSize(IMemAllocator *pAlloc, ALLOCATOR_PROPERTIES *pProperties)
{
    ALLOCATOR_PROPERTIES Actual;

    pProperties->cBuffers = max(pProperties->cBuffers, 16);
    pProperties->cbBuffer = max(pProperties->cbBuffer, (LONG)(MAX_FRAME_SAMPLES * 2 * m_In.nChannels));
    pProperties->cbAlign = max(pProperties->cbAlign, 1);
    HRESULT hr = pAlloc->SetProperties(pProperties, &Actual);
    if (FAILED(hr)) {
        return hr;
    }
    if (Actual.cbBuffer < (LONG)(MAX_FRAME_SAMPLES * 2 * m_In.nChannels) || Actual.cBuffers < 1) {
        return E_FAIL;
    }
    return S_OK;
}

HRESULT
CMpegAudioCodec::SetMediaType(PIN_DIRECTION direction, const CMediaType *pmt)
{
    if (direction == PINDIR_INPUT) {
        return ParseInputType(pmt, &m_In);
    }
    return S_OK;
}

HRESULT
CMpegAudioCodec::StartStreaming()
{
    MpgLavcClose(m_pDecoder);
    m_pDecoder = MpgLavcOpen(m_In.Kind, NULL, 0);
    if (m_pDecoder == NULL) {
        return E_OUTOFMEMORY;
    }

    m_rtNext = 0;
    m_bClock = FALSE;
    m_bSegment = FALSE;
    m_bDiscontinuity = TRUE;
    m_cIn = m_cInTimed = m_cInBreak = m_cSegments = 0;
    m_cDelivered = 0;
    m_cSamples = 0;
    m_cMismatch = 0;
    m_rtFirst = m_rtLast = -1;
    return S_OK;
}

HRESULT
CMpegAudioCodec::StopStreaming()
{
    if (m_pDecoder != NULL) {
        ULONG cFrames;
        unsigned __int64 ullDecode;

        MpgLavcStatistics(m_pDecoder, &cFrames, &ullDecode);
        MpgStatistics("audio: layer %d %lu Hz %u ch, %lu frames decoded in %lu ms (%lu us each), %lu delivered "
                      "(%lu samples), %lu of another format, times %ld-%ld ms; in: %lu samples, %lu with a time, %lu discontinuous, "
                      "%lu NewSegment",
                      m_In.Kind - MPGLAVC_MPEGAUDIO1 + 1, m_In.nSamplesPerSec, m_In.nChannels,
                      cFrames, (ULONG)(ullDecode / 1000), cFrames ? (ULONG)(ullDecode / cFrames) : 0,
                      m_cDelivered, (ULONG)m_cSamples, m_cMismatch, (LONG)(m_rtFirst / 10000), (LONG)(m_rtLast / 10000),
                      m_cIn, m_cInTimed, m_cInBreak, m_cSegments);
        MpgLavcClose(m_pDecoder);
        m_pDecoder = NULL;
    }
    return S_OK;
}

int __cdecl
CMpegAudioCodec::OnSound(void *Context, const MPGLAVC_SOUND *Sound)
{
    return ((CMpegAudioCodec *)Context)->DeliverSound(Sound);
}

int
CMpegAudioCodec::DeliverSound(const MPGLAVC_SOUND *Sound)
{
    if (Sound->Channels != m_In.nChannels || (DWORD)Sound->Rate != m_In.nSamplesPerSec ||
        Sound->Count > MAX_FRAME_SAMPLES) {
        m_cMismatch++;
        return 0;
    }

    REFERENCE_TIME rtDuration = (REFERENCE_TIME)Sound->Count * 10000000 / Sound->Rate;
    REFERENCE_TIME rtStart = 0, rtStop = 0;
    BOOL bTime = FALSE;

    if (Sound->Time != MPGLAVC_NOTIME &&
        (!m_bClock || Sound->Time > m_rtNext + 200000 || Sound->Time < m_rtNext - 200000)) {
        rtStart = Sound->Time;
        bTime = TRUE;
    } else if (m_bClock) {
        rtStart = m_rtNext;
        bTime = TRUE;
    }
    if (bTime) {
        rtStop = rtStart + rtDuration;
        m_rtNext = rtStop;
        m_bClock = TRUE;
        if (rtStop <= 0) {
            return 0;
        }
    }

    IMediaSample *pOut = NULL;
    HRESULT hr = m_pOutput->GetDeliveryBuffer(&pOut, bTime ? &rtStart : NULL, bTime ? &rtStop : NULL, 0);
    if (FAILED(hr)) {
        m_hrDeliver = hr;
        return 1;
    }

    LONG cb = Sound->Count * Sound->Channels * 2;
    BYTE *pbOut = NULL;
    pOut->GetPointer(&pbOut);
    if (pbOut == NULL || pOut->GetSize() < cb) {
        pOut->Release();
        m_hrDeliver = E_UNEXPECTED;
        return 1;
    }
    CopyMemory(pbOut, Sound->Samples, cb);
    pOut->SetActualDataLength(cb);
    pOut->SetTime(bTime ? &rtStart : NULL, bTime ? &rtStop : NULL);
    pOut->SetSyncPoint(TRUE);
    pOut->SetDiscontinuity(m_bDiscontinuity);
    m_bDiscontinuity = FALSE;

    hr = m_pOutput->Deliver(pOut);
    pOut->Release();
    if (hr != S_OK) {
        m_hrDeliver = hr;
        return 1;
    }

    m_cDelivered++;
    m_cSamples += Sound->Count;
    if (bTime) {
        if (m_rtFirst < 0) {
            m_rtFirst = rtStart;
        }
        m_rtLast = rtStart;
    }
    return 0;
}

HRESULT
CMpegAudioCodec::Receive(IMediaSample *pSample)
{
    AM_SAMPLE2_PROPERTIES * const pProps = m_pInput->SampleProps();
    if (pProps->dwStreamId != AM_STREAM_MEDIA) {
        return m_pOutput->Deliver(pSample);         // (not media: passed on as it is)
    }
    if (m_pDecoder == NULL) {
        return E_UNEXPECTED;
    }

    BYTE *pbData = NULL;
    pSample->GetPointer(&pbData);
    LONG lData = pSample->GetActualDataLength();
    const BYTE *pb = pbData;
    if (m_In.bPacket) {
        pb = MpgPacketPayload(pbData, &lData);
    }

    REFERENCE_TIME rtStart, rtStop;
    __int64 Time = MPGLAVC_NOTIME;
    HRESULT hrTime = pSample->GetTime(&rtStart, &rtStop);
    if (hrTime == S_OK || hrTime == VFW_S_NO_STOP_TIME) {
        Time = rtStart;
    }

    //
    // A break in the stream: passed on downstream. The clock goes on from the frames before it until a frame
    // comes with a time of its own, which is then taken as it is (the MPEG-I Stream Splitter puts a time on the
    // first sample after a break; of an elementary stream, on that sample alone).
    //

    m_cIn++;
    if (Time != MPGLAVC_NOTIME) {
        m_cInTimed++;
    }
    if (pSample->IsDiscontinuity() == S_OK) {
        m_cInBreak++;
        m_bDiscontinuity = TRUE;
    }

    m_hrDeliver = S_OK;
    MpgLavcDecode(m_pDecoder, pb, lData, Time, this, NULL, OnSound);
    return m_hrDeliver;
}

HRESULT
CMpegAudioCodec::EndOfStream()
{
    if (m_pDecoder != NULL) {
        m_hrDeliver = S_OK;
        MpgLavcDecode(m_pDecoder, NULL, 0, MPGLAVC_NOTIME, this, NULL, OnSound);
    }
    return CTransformFilter::EndOfStream();
}

HRESULT
CMpegAudioCodec::EndFlush()
{
    {
        CAutoLock lck(&m_csReceive);
        if (m_pDecoder != NULL) {
            MpgLavcFlush(m_pDecoder);
        }
        m_bClock = FALSE;
        m_bDiscontinuity = TRUE;
        m_bSegment = FALSE;
    }
    return CTransformFilter::EndFlush();
}

HRESULT
CMpegAudioCodec::NewSegment(REFERENCE_TIME tStart, REFERENCE_TIME tStop, double dRate)
{
    //
    // A segment that differs from the last (a seek, which EndFlush has seen first, or a new rate): the clock
    // waits for the stream's next time; the same segment again (the splitter repeats it) changes nothing
    //

    {
        CAutoLock lck(&m_csReceive);
        m_cSegments++;
        if (!m_bSegment || tStart != m_rtSegStart || tStop != m_rtSegStop || dRate != m_dSegRate) {
            m_bSegment = TRUE;
            m_rtSegStart = tStart;
            m_rtSegStop = tStop;
            m_dSegRate = dRate;
            m_bClock = FALSE;
            m_bDiscontinuity = TRUE;
        }
    }
    return CTransformFilter::NewSegment(tStart, tStop, dRate);
}
