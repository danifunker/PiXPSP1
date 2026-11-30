/*++

Module Name:

    mpgvideo.cpp

Abstract:

    The MPEG Video Codec of mpgcodec.ax (CLSID_CMpegVideoCodec): MPEG-1 video, as the MPEG-I Stream
    Splitter delivers it, and MPEG-2 video, decoded by FFmpeg's libavcodec (lavc\mpglavc.c) and converted
    to RGB (yuvrgb.c) for the video renderers.

      - Input: MEDIATYPE_Video, MEDIASUBTYPE_MPEG1Payload or MEDIASUBTYPE_MPEG1Packet (the packet with its
        header, which is skipped), FORMAT_MPEGVideo (MPEG1VIDEOINFO, the sequence header in it; also
        FORMAT_VideoInfo with an MPEG1VIDEOINFO, as the splitter itself takes); MEDIASUBTYPE_MPEG2_VIDEO
        with FORMAT_MPEG2Video (MPEG2VIDEOINFO).
      - Output: RGB32, RGB24, RGB565 and RGB555 (VIDEOINFO), that of the display first; bottom-up as the
        types are offered, and top-down or with another stride or target rectangle when the renderer asks
        for it (QueryAccept, then the type on a sample, as for a surface of DirectDraw). Palettized and YUV
        formats are not offered and are refused.
      - Times: the splitter's (those of the first picture that starts in a sample), carried through
        libavcodec's parser and decoder, which give the pictures in display order; a picture without one
        gets the time of the last plus the frame's duration (frame rate, repeated fields). Pictures that end
        before the start of the segment (the preroll of a seek) are decoded and not delivered.
      - Quality: when the renderer says it is late, libavcodec leaves the B pictures undecoded (more than a
        second late: all but the I pictures) until it has caught up.

    Not done: MPEG-2 program and transport streams have no splitter here (the tree's is MPEG-1 only), so
    MPEG-2 video decodes only if something delivers it; no change of the picture size within a stream
    (a larger picture is cut, a smaller one leaves the rest of the frame as it was); no aspect ratio
    (VIDEOINFOHEADER2), no deinterlacing, no post-processing, no hardware decoding, no property page.

--*/

#include <streams.h>
#include <mmreg.h>
#include <dvdmedia.h>
#include <stdio.h>
#include "mpgcodec.h"

//
// The duration of a frame by the picture rate code of the sequence header (ISO/IEC 11172-2 2.4.3.2)
//

static const REFERENCE_TIME g_PictureTimes[16] = {
    0, 417083, 416667, 400000, 333667, 333333, 200000, 166833, 166667
};

CUnknown * WINAPI
CMpegVideoCodec::CreateInstance(LPUNKNOWN pUnk, HRESULT *phr)
{
    CUnknown *pObject = new CMpegVideoCodec(pUnk, phr);
    if (pObject == NULL) {
        *phr = E_OUTOFMEMORY;
    }
    return pObject;
}

CMpegVideoCodec::CMpegVideoCodec(LPUNKNOWN pUnk, HRESULT *phr) :
    CTransformFilter(NAME("MPEG Video Codec"), pUnk, CLSID_CMpegVideoCodec),
    m_pbHeader(NULL),
    m_pDecoder(NULL),
    m_OutFormat(0),
    m_lOutOffset(0),
    m_lOutPitch(0),
    m_lOutWidth(0),
    m_lOutHeight(0),
    m_cbOutImage(0),
    m_iSkip(0),
    m_bSegment(FALSE)
{
    ZeroMemory(&m_In, sizeof(m_In));
    YuvRgbInitialize();
}

CMpegVideoCodec::~CMpegVideoCodec()
{
    MpgLavcClose(m_pDecoder);
    delete [] m_pbHeader;
}

//
// The pins, named as XP's
//

CBasePin *
CMpegVideoCodec::GetPin(int n)
{
    HRESULT hr = S_OK;

    if (m_pInput == NULL) {
        m_pInput = new CTransformInputPin(NAME("MPEG Video Codec input"), this, &hr, L"Input");
        if (m_pInput == NULL) {
            return NULL;
        }
        m_pOutput = new CTransformOutputPin(NAME("MPEG Video Codec output"), this, &hr, L"Output");
        if (m_pOutput == NULL) {
            delete m_pInput;
            m_pInput = NULL;
            return NULL;
        }
    }
    return n == 0 ? (CBasePin *)m_pInput : n == 1 ? (CBasePin *)m_pOutput : NULL;
}

//
// The input: the kind of video, the sequence header, the size and the frame rate
//

HRESULT
CMpegVideoCodec::ParseInputType(const CMediaType *pmt, INPUTINFO *pInfo)
{
    const VIDEOINFOHEADER *pvi = NULL;
    const BITMAPINFOHEADER *pbmi;

    ZeroMemory(pInfo, sizeof(*pInfo));
    if (*pmt->Type() != MEDIATYPE_Video || pmt->Format() == NULL) {
        return VFW_E_TYPE_NOT_ACCEPTED;
    }

    if (*pmt->Subtype() == MEDIASUBTYPE_MPEG1Payload || *pmt->Subtype() == MEDIASUBTYPE_MPEG1Packet) {
        if ((*pmt->FormatType() != FORMAT_MPEGVideo && *pmt->FormatType() != FORMAT_VideoInfo) ||
            pmt->FormatLength() < sizeof(MPEG1VIDEOINFO)) {
            return VFW_E_TYPE_NOT_ACCEPTED;
        }
        const MPEG1VIDEOINFO *pmvi = (const MPEG1VIDEOINFO *)pmt->Format();
        if (pmvi->cbSequenceHeader > pmt->FormatLength() - FIELD_OFFSET(MPEG1VIDEOINFO, bSequenceHeader[0])) {
            return VFW_E_TYPE_NOT_ACCEPTED;
        }
        pInfo->Kind = MPGLAVC_MPEG1VIDEO;
        pInfo->bPacket = *pmt->Subtype() == MEDIASUBTYPE_MPEG1Packet;
        pInfo->pbHeader = pmvi->bSequenceHeader;
        pInfo->cbHeader = pmvi->cbSequenceHeader;
        pvi = &pmvi->hdr;
        pbmi = &pvi->bmiHeader;
        pInfo->AvgTimePerFrame = pvi->AvgTimePerFrame;
    } else if (*pmt->Subtype() == MEDIASUBTYPE_MPEG2_VIDEO) {
        if (*pmt->FormatType() != FORMAT_MPEG2Video || pmt->FormatLength() < sizeof(MPEG2VIDEOINFO)) {
            return VFW_E_TYPE_NOT_ACCEPTED;
        }
        const MPEG2VIDEOINFO *pm2vi = (const MPEG2VIDEOINFO *)pmt->Format();
        if (pm2vi->cbSequenceHeader > pmt->FormatLength() - FIELD_OFFSET(MPEG2VIDEOINFO, dwSequenceHeader[0])) {
            return VFW_E_TYPE_NOT_ACCEPTED;
        }
        pInfo->Kind = MPGLAVC_MPEG2VIDEO;
        pInfo->pbHeader = (const BYTE *)pm2vi->dwSequenceHeader;
        pInfo->cbHeader = pm2vi->cbSequenceHeader;
        pbmi = &pm2vi->hdr.bmiHeader;
        pInfo->AvgTimePerFrame = pm2vi->hdr.AvgTimePerFrame;
    } else {
        return VFW_E_TYPE_NOT_ACCEPTED;
    }

    pInfo->lWidth = pbmi->biWidth;
    pInfo->lHeight = abs(pbmi->biHeight);

    //
    // (and from the sequence header, where the format block lacks them)
    //

    const BYTE *h = pInfo->pbHeader;
    if (pInfo->cbHeader >= 8 && h[0] == 0 && h[1] == 0 && h[2] == 1 && h[3] == 0xB3) {
        if (pInfo->lWidth <= 0 || pInfo->lHeight <= 0) {
            pInfo->lWidth = (h[4] << 4) | (h[5] >> 4);
            pInfo->lHeight = ((h[5] & 0x0F) << 8) | h[6];
        }
        if (pInfo->AvgTimePerFrame <= 0) {
            pInfo->AvgTimePerFrame = g_PictureTimes[h[7] & 0x0F];
        }
    } else {
        pInfo->cbHeader = 0;
        pInfo->pbHeader = NULL;
    }

    if (pInfo->lWidth <= 0 || pInfo->lHeight <= 0 || pInfo->lWidth > 4096 || pInfo->lHeight > 4096) {
        return VFW_E_TYPE_NOT_ACCEPTED;
    }
    if (pInfo->AvgTimePerFrame <= 0) {
        pInfo->AvgTimePerFrame = 400000;
    }
    return S_OK;
}

HRESULT
CMpegVideoCodec::CheckInputType(const CMediaType *mtIn)
{
    INPUTINFO Info;
    return ParseInputType(mtIn, &Info);
}

//
// The output formats, and which of them a type is
//

static const GUID * const g_OutputSubtypes[] = {
    NULL, &MEDIASUBTYPE_RGB32, &MEDIASUBTYPE_RGB24, &MEDIASUBTYPE_RGB565, &MEDIASUBTYPE_RGB555
};

int
CMpegVideoCodec::OutputFormat(const CMediaType *pmt)
{
    if (*pmt->Type() != MEDIATYPE_Video || *pmt->FormatType() != FORMAT_VideoInfo ||
        pmt->Format() == NULL || pmt->FormatLength() < sizeof(VIDEOINFOHEADER)) {
        return 0;
    }

    const VIDEOINFOHEADER *pvi = (const VIDEOINFOHEADER *)pmt->Format();
    const BITMAPINFOHEADER *pbmi = &pvi->bmiHeader;
    const DWORD *pdwMasks = (const DWORD *)((const BYTE *)pbmi + pbmi->biSize);
    BOOL bMasks = pbmi->biCompression == BI_BITFIELDS &&
                  pmt->FormatLength() >= FIELD_OFFSET(VIDEOINFOHEADER, bmiHeader) + pbmi->biSize + 3 * sizeof(DWORD);

    if (*pmt->Subtype() == MEDIASUBTYPE_RGB32 && pbmi->biBitCount == 32) {
        if (pbmi->biCompression == BI_RGB ||
            (bMasks && pdwMasks[0] == 0xFF0000 && pdwMasks[1] == 0x00FF00 && pdwMasks[2] == 0x0000FF)) {
            return YUVRGB_RGB32;
        }
    } else if (*pmt->Subtype() == MEDIASUBTYPE_RGB24 && pbmi->biBitCount == 24 && pbmi->biCompression == BI_RGB) {
        return YUVRGB_RGB24;
    } else if (*pmt->Subtype() == MEDIASUBTYPE_RGB565 && pbmi->biBitCount == 16) {
        if (bMasks && pdwMasks[0] == 0xF800 && pdwMasks[1] == 0x07E0 && pdwMasks[2] == 0x001F) {
            return YUVRGB_RGB565;
        }
    } else if (*pmt->Subtype() == MEDIASUBTYPE_RGB555 && pbmi->biBitCount == 16) {
        if (pbmi->biCompression == BI_RGB ||
            (bMasks && pdwMasks[0] == 0x7C00 && pdwMasks[1] == 0x03E0 && pdwMasks[2] == 0x001F)) {
            return YUVRGB_RGB555;
        }
    }
    return 0;
}

HRESULT
CMpegVideoCodec::CheckTransform(const CMediaType *mtIn, const CMediaType *mtOut)
{
    INPUTINFO Info;
    HRESULT hr = ParseInputType(mtIn, &Info);
    if (FAILED(hr)) {
        return hr;
    }

    if (OutputFormat(mtOut) == 0) {
        return VFW_E_TYPE_NOT_ACCEPTED;
    }

    //
    // The picture whole within the bitmap: the target rectangle (or, when it is empty, the bitmap) as
    // large as the picture, no stretching
    //

    const VIDEOINFOHEADER *pvi = (const VIDEOINFOHEADER *)mtOut->Format();
    LONG lWidth = pvi->bmiHeader.biWidth;
    LONG lHeight = abs(pvi->bmiHeader.biHeight);
    RECT rcTarget = pvi->rcTarget;
    if (IsRectEmpty(&rcTarget)) {
        SetRect(&rcTarget, 0, 0, Info.lWidth, Info.lHeight);
    }

    if (rcTarget.right - rcTarget.left != Info.lWidth || rcTarget.bottom - rcTarget.top != Info.lHeight ||
        rcTarget.left < 0 || rcTarget.top < 0 || rcTarget.right > lWidth || rcTarget.bottom > lHeight) {
        return VFW_E_TYPE_NOT_ACCEPTED;
    }
    return S_OK;
}

//
// The output types offered: that of the display's depth first, then RGB32, RGB24, RGB565, RGB555
//

HRESULT
CMpegVideoCodec::GetMediaType(int iPosition, CMediaType *pmt)
{
    if (!m_pInput->IsConnected()) {
        return E_UNEXPECTED;
    }
    if (iPosition < 0) {
        return E_INVALIDARG;
    }
    if (iPosition >= 4) {
        return VFW_S_NO_MORE_ITEMS;
    }

    int Order[4] = { YUVRGB_RGB32, YUVRGB_RGB24, YUVRGB_RGB565, YUVRGB_RGB555 };
    int First = YUVRGB_RGB32;
    HDC hdc = GetDC(NULL);
    if (hdc != NULL) {
        switch (GetDeviceCaps(hdc, BITSPIXEL) * GetDeviceCaps(hdc, PLANES)) {
        case 24: First = YUVRGB_RGB24; break;
        case 16: First = YUVRGB_RGB565; break;
        case 15: First = YUVRGB_RGB555; break;
        }
        ReleaseDC(NULL, hdc);
    }
    for (int i = 0, j = 1; i < 4; i++) {
        if (Order[i] != First) {
            Order[j++] = Order[i];
        }
    }
    Order[0] = First;
    int Format = Order[iPosition];

    INPUTINFO Info;
    HRESULT hr = ParseInputType(&m_pInput->CurrentMediaType(), &Info);
    if (FAILED(hr)) {
        return hr;
    }

    // (VIDEOINFO with the three masks of BI_BITFIELDS for RGB565, as DirectShow's other filters give it)
    ULONG cbFormat = Format == YUVRGB_RGB565 ? SIZE_VIDEOHEADER + 3 * sizeof(DWORD) : SIZE_VIDEOHEADER;
    VIDEOINFO *pvi = (VIDEOINFO *)pmt->AllocFormatBuffer(cbFormat);
    if (pvi == NULL) {
        return E_OUTOFMEMORY;
    }
    ZeroMemory(pvi, cbFormat);

    pvi->bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    pvi->bmiHeader.biWidth = Info.lWidth;
    pvi->bmiHeader.biHeight = Info.lHeight;
    pvi->bmiHeader.biPlanes = 1;
    pvi->bmiHeader.biBitCount = (WORD)YuvRgbBitsPerPixel(Format);
    pvi->bmiHeader.biCompression = BI_RGB;
    if (Format == YUVRGB_RGB565) {
        pvi->bmiHeader.biCompression = BI_BITFIELDS;
        pvi->dwBitMasks[0] = 0xF800;
        pvi->dwBitMasks[1] = 0x07E0;
        pvi->dwBitMasks[2] = 0x001F;
    }
    pvi->bmiHeader.biSizeImage = GetBitmapSize(&pvi->bmiHeader);
    SetRect(&pvi->rcSource, 0, 0, Info.lWidth, Info.lHeight);
    SetRect(&pvi->rcTarget, 0, 0, Info.lWidth, Info.lHeight);
    pvi->AvgTimePerFrame = Info.AvgTimePerFrame;
    pvi->dwBitRate = (DWORD)MulDiv(pvi->bmiHeader.biSizeImage * 8, 10000000, (int)Info.AvgTimePerFrame);

    pmt->SetType(&MEDIATYPE_Video);
    pmt->SetSubtype(g_OutputSubtypes[Format]);
    pmt->SetFormatType(&FORMAT_VideoInfo);
    pmt->SetTemporalCompression(FALSE);
    pmt->SetSampleSize(pvi->bmiHeader.biSizeImage);
    return S_OK;
}

HRESULT
CMpegVideoCodec::DecideBufferSize(IMemAllocator *pAlloc, ALLOCATOR_PROPERTIES *pProperties)
{
    const VIDEOINFOHEADER *pvi = (const VIDEOINFOHEADER *)m_pOutput->CurrentMediaType().Format();
    ALLOCATOR_PROPERTIES Actual;

    pProperties->cBuffers = max(pProperties->cBuffers, 1);
    pProperties->cbBuffer = max(pProperties->cbBuffer, (LONG)GetBitmapSize(&pvi->bmiHeader));
    pProperties->cbAlign = max(pProperties->cbAlign, 1);
    HRESULT hr = pAlloc->SetProperties(pProperties, &Actual);
    if (FAILED(hr)) {
        return hr;
    }
    if (Actual.cbBuffer < pProperties->cbBuffer || Actual.cBuffers < 1) {
        return E_FAIL;
    }
    return S_OK;
}

//
// Where the picture goes in a buffer of the output type: the target rectangle (the bitmap, when it is
// empty), its rows from the top down
//

void
CMpegVideoCodec::SetOutputLayout(const CMediaType *pmt)
{
    const VIDEOINFOHEADER *pvi = (const VIDEOINFOHEADER *)pmt->Format();
    const BITMAPINFOHEADER *pbmi = &pvi->bmiHeader;
    LONG lHeight = abs(pbmi->biHeight);
    LONG lStride = DIBWIDTHBYTES(*pbmi);
    RECT rcTarget = pvi->rcTarget;

    m_OutFormat = OutputFormat(pmt);
    if (IsRectEmpty(&rcTarget)) {
        SetRect(&rcTarget, 0, 0, pbmi->biWidth, lHeight);
    }

    m_lOutWidth = rcTarget.right - rcTarget.left;
    m_lOutHeight = rcTarget.bottom - rcTarget.top;
    m_cbOutImage = lStride * lHeight;
    LONG lLeft = rcTarget.left * (YuvRgbBitsPerPixel(m_OutFormat) / 8);
    if (pbmi->biHeight < 0) {
        m_lOutOffset = rcTarget.top * lStride + lLeft;
        m_lOutPitch = lStride;
    } else {
        m_lOutOffset = (lHeight - 1 - rcTarget.top) * lStride + lLeft;
        m_lOutPitch = -lStride;
    }
}

HRESULT
CMpegVideoCodec::SetMediaType(PIN_DIRECTION direction, const CMediaType *pmt)
{
    if (direction == PINDIR_INPUT) {
        HRESULT hr = ParseInputType(pmt, &m_In);
        if (FAILED(hr)) {
            return hr;
        }

        // (a copy of the sequence header, which the decoder keeps for after a flush)
        delete [] m_pbHeader;
        m_pbHeader = NULL;
        if (m_In.cbHeader > 0) {
            m_pbHeader = new BYTE[m_In.cbHeader];
            if (m_pbHeader == NULL) {
                return E_OUTOFMEMORY;
            }
            CopyMemory(m_pbHeader, m_In.pbHeader, m_In.cbHeader);
        }
        m_In.pbHeader = m_pbHeader;
    } else {
        SetOutputLayout(pmt);
    }
    return S_OK;
}

HRESULT
CMpegVideoCodec::BreakConnect(PIN_DIRECTION dir)
{
    if (dir == PINDIR_INPUT && m_pOutput != NULL && m_pOutput->IsConnected()) {
        // (the output's type depends on the input's)
        m_pOutput->GetConnected()->Disconnect();
        m_pOutput->Disconnect();
    }
    return S_OK;
}

//
// Streaming
//

HRESULT
CMpegVideoCodec::StartStreaming()
{
    MpgLavcClose(m_pDecoder);
    m_pDecoder = MpgLavcOpen(m_In.Kind, m_In.pbHeader, m_In.cbHeader);
    if (m_pDecoder == NULL) {
        return E_OUTOFMEMORY;
    }

    m_rtNext = 0;
    m_bClock = FALSE;
    m_bSegment = FALSE;
    m_bDiscontinuity = TRUE;
    m_bSkipped = FALSE;
    m_iSkip = 0;
    m_cIn = m_cInTimed = m_cInBreak = m_cSegments = m_cUntimed = 0;
    m_cDelivered = 0;
    m_cPreroll = 0;
    m_cConverted = 0;
    m_ullConvert = 0;
    m_rtFirst = m_rtLast = -1;
    return S_OK;
}

HRESULT
CMpegVideoCodec::StopStreaming()
{
    if (m_pDecoder != NULL) {
        ULONG cFrames;
        unsigned __int64 ullDecode;
        LARGE_INTEGER liFrequency;

        MpgLavcStatistics(m_pDecoder, &cFrames, &ullDecode);
        QueryPerformanceFrequency(&liFrequency);
        unsigned __int64 ullConvert = liFrequency.QuadPart != 0 ? m_ullConvert * 1000000 / liFrequency.QuadPart : 0;
        MpgStatistics("video: %s %ldx%ld, %lu decoded in %lu ms (%lu us each), %lu converted (%lu us each), "
                      "%lu delivered (%lu without a time), %lu preroll, times %ld-%ld ms; in: %lu samples, %lu with a time, "
                      "%lu discontinuous, %lu NewSegment",
                      m_In.Kind == MPGLAVC_MPEG2VIDEO ? "MPEG-2" : "MPEG-1", m_In.lWidth, m_In.lHeight,
                      cFrames, (ULONG)(ullDecode / 1000), cFrames ? (ULONG)(ullDecode / cFrames) : 0,
                      m_cConverted, m_cConverted ? (ULONG)(ullConvert / m_cConverted) : 0,
                      m_cDelivered, m_cUntimed, m_cPreroll, (LONG)(m_rtFirst / 10000), (LONG)(m_rtLast / 10000),
                      m_cIn, m_cInTimed, m_cInBreak, m_cSegments);
        MpgLavcClose(m_pDecoder);
        m_pDecoder = NULL;
    }
    return S_OK;
}

int __cdecl
CMpegVideoCodec::OnPicture(void *Context, const MPGLAVC_PICTURE *Picture)
{
    return ((CMpegVideoCodec *)Context)->DeliverPicture(Picture);
}

//
// A picture decoded: its time, a buffer of the renderer's (with the type the renderer may have put on
// it), the conversion, the delivery. Nonzero to stop.
//

int
CMpegVideoCodec::DeliverPicture(const MPGLAVC_PICTURE *Picture)
{
    REFERENCE_TIME rtDuration = Picture->Duration > 0 ? Picture->Duration : m_In.AvgTimePerFrame;
    REFERENCE_TIME rtStart = 0, rtStop = 0;
    BOOL bTime = FALSE;

    if (Picture->Time != MPGLAVC_NOTIME) {
        rtStart = Picture->Time;
        bTime = TRUE;
    } else if (m_bClock) {
        rtStart = m_rtNext;
        bTime = TRUE;
    }
    if (bTime) {
        rtStop = rtStart + rtDuration;
        m_rtNext = rtStop;
        m_bClock = TRUE;

        // (the preroll of a seek: a picture that ends before the segment starts)
        if (rtStop <= 0) {
            m_cPreroll++;
            return 0;
        }
    }

    IMediaSample *pOut = NULL;
    HRESULT hr = m_pOutput->GetDeliveryBuffer(&pOut, bTime ? &rtStart : NULL, bTime ? &rtStop : NULL,
                                                    m_bSkipped ? AM_GBF_PREVFRAMESKIPPED : 0);
    if (FAILED(hr)) {
        m_hrDeliver = hr;
        return 1;
    }

    //
    // A new type from the renderer (another stride, top-down, a target rectangle: a surface of
    // DirectDraw): taken if it is one of ours, as QueryAccept agreed to
    //

    AM_MEDIA_TYPE *pmtNew = NULL;
    if (pOut->GetMediaType(&pmtNew) == S_OK && pmtNew != NULL) {
        CMediaType mt(*pmtNew);
        DeleteMediaType(pmtNew);
        if (FAILED(CheckTransform(&m_pInput->CurrentMediaType(), &mt))) {
            pOut->Release();
            m_hrDeliver = VFW_E_TYPE_NOT_ACCEPTED;
            return 1;
        }
        m_pOutput->SetMediaType(&mt);
    }

    BYTE *pbOut = NULL;
    pOut->GetPointer(&pbOut);
    if (pbOut == NULL || pOut->GetSize() < m_cbOutImage) {
        pOut->Release();
        m_hrDeliver = E_UNEXPECTED;
        return 1;
    }

    LARGE_INTEGER liStart, liEnd;
    QueryPerformanceCounter(&liStart);
    YuvRgbConvert(m_OutFormat, pbOut + m_lOutOffset, m_lOutPitch,
                  Picture->Plane[0], Picture->Pitch[0], Picture->Plane[1], Picture->Pitch[1],
                  Picture->Plane[2], Picture->Pitch[2],
                  min(Picture->Width, m_lOutWidth), min(Picture->Height, m_lOutHeight),
                  Picture->ChromaShiftX, Picture->ChromaShiftY);
    QueryPerformanceCounter(&liEnd);
    m_ullConvert += liEnd.QuadPart - liStart.QuadPart;
    m_cConverted++;

    pOut->SetActualDataLength(m_cbOutImage);
    pOut->SetTime(bTime ? &rtStart : NULL, bTime ? &rtStop : NULL);
    pOut->SetSyncPoint(TRUE);
    pOut->SetPreroll(FALSE);
    pOut->SetDiscontinuity(m_bDiscontinuity);
    m_bDiscontinuity = FALSE;
    m_bSkipped = FALSE;

    hr = m_pOutput->Deliver(pOut);
    pOut->Release();
    if (hr != S_OK) {
        m_hrDeliver = hr;
        return 1;
    }

    m_cDelivered++;
    if (!bTime) {
        m_cUntimed++;
    }
    if (bTime) {
        if (m_rtFirst < 0) {
            m_rtFirst = rtStart;
        }
        m_rtLast = rtStart;
    }
    return 0;
}

HRESULT
CMpegVideoCodec::Receive(IMediaSample *pSample)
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

    MpgLavcSkip(m_pDecoder, m_iSkip);
    m_hrDeliver = S_OK;
    MpgLavcDecode(m_pDecoder, pb, lData, Time, this, OnPicture, NULL);
    if (m_iSkip != 0) {
        m_bSkipped = TRUE;
    }
    return m_hrDeliver;
}

//
// The end of the stream: the pictures still in the parser and the decoder, then the end downstream
//

HRESULT
CMpegVideoCodec::EndOfStream()
{
    if (m_pDecoder != NULL) {
        m_hrDeliver = S_OK;
        MpgLavcDecode(m_pDecoder, NULL, 0, MPGLAVC_NOTIME, this, OnPicture, NULL);
    }
    return CTransformFilter::EndOfStream();
}

HRESULT
CMpegVideoCodec::EndFlush()
{
    {
        CAutoLock lck(&m_csReceive);
        if (m_pDecoder != NULL) {
            MpgLavcFlush(m_pDecoder);
        }
        m_bClock = FALSE;
        m_bDiscontinuity = TRUE;
        m_iSkip = 0;
        m_bSegment = FALSE;
    }
    return CTransformFilter::EndFlush();
}

HRESULT
CMpegVideoCodec::NewSegment(REFERENCE_TIME tStart, REFERENCE_TIME tStop, double dRate)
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

//
// The renderer's quality messages: late by more than 40 ms, the B pictures are left undecoded; by more
// than a second, all but the I pictures; on time again, everything is decoded
//

HRESULT
CMpegVideoCodec::AlterQuality(Quality q)
{
    if (q.Late > 10000000) {
        m_iSkip = 2;
    } else if (q.Late > 400000) {
        m_iSkip = 1;
    } else if (q.Late <= 0) {
        m_iSkip = 0;
    }
    return S_OK;
}
