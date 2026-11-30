/*++

Module Name:

    mpgcodec.cpp

Abstract:

    mpgcodec.ax: the port's MPEG decoders for DirectShow, in place of XP's "MPEG Video Codec" and "MPEG
    Audio Codec", which XP's quartz.dll carries and whose source (dshow\filters\mpeg1\codec, named by
    filters\mpeg1\dirs) is in no tree: XP SP1, Server 2003, Windows 2000 (ported\...\compdlls\quartz\
    quartz.cpp). The decoding is that of FFmpeg's libavcodec, release 4.4.5 (LGPL 2.1 or later), whose
    files the port carries in third_party\ffmpeg and builds into the static libraries this DLL links
    (build\make-ffmpeglib.sh): the MPEG-1 and MPEG-2 video decoders, the fixed-point MPEG audio decoders
    of layers I, II and III, and their parsers, in plain C (no assembler, no threads). FFmpeg is kept in
    this one image, apart from quartz.dll.

    This file: the class factory table, the filters' registration and the DLL's entries. The filters are
    in mpgvideo.cpp and mpgaudio.cpp, the colour conversion in yuvrgb.c, the calls of libavcodec in
    lavc\mpglavc.c.

    Registered as XP's quartz.dll registers them (its table and setup data, read from the CD image,
    6.04.2600.1106): the classes CLSID_CMpegVideoCodec "MPEG Video Codec" and CLSID_CMpegAudioCodec "MPEG
    Audio Codec"; the filters "MPEG Video Decoder", merit 0x40000001, and "MPEG Audio Decoder", merit
    0x03680001, with the pins and types of XP's. Beyond XP's: MEDIASUBTYPE_MPEG2_VIDEO among the video
    decoder's input types and WAVE_FORMAT_MPEGLAYER3 among the audio decoder's (XP decoded MP3 with a
    separate decoder, l3codecx.ax, which no tree has either), each marked below.

    What these do not do: split MPEG-2 program or transport streams (the tree's MPEG-I Stream Splitter
    is MPEG-1 only: MPEG-2 video decodes only if something delivers it), use hardware or DirectX VA,
    post-process, or show property pages (XP's had two: MPEG Video and Audio Decoder Property Page,
    which are not here).

--*/

#include <streams.h>
#include <mmreg.h>
#include <dvdmedia.h>
#include <stdio.h>
#include <stdarg.h>
#include "mpgcodec.h"

//
// The setup data, as XP's quartz.dll has it
//

static const AMOVIESETUP_MEDIATYPE sudMpgVideoInputTypes[] = {
    { &MEDIATYPE_Video, &MEDIASUBTYPE_MPEG1Packet },
    { &MEDIATYPE_Video, &MEDIASUBTYPE_MPEG1Payload },
    { &MEDIATYPE_Video, &MEDIASUBTYPE_MPEG2_VIDEO },            // (the port's: not in XP's)
};

static const AMOVIESETUP_MEDIATYPE sudMpgVideoOutputTypes[] = {
    { &MEDIATYPE_Video, &GUID_NULL },
};

static const AMOVIESETUP_PIN sudMpgVideoPins[] = {
    { L"Input", FALSE, FALSE, FALSE, FALSE, &CLSID_NULL, L"Output",
      NUMELMS(sudMpgVideoInputTypes), sudMpgVideoInputTypes },
    { L"Video Output", FALSE, TRUE, FALSE, FALSE, &CLSID_NULL, L"Input",
      NUMELMS(sudMpgVideoOutputTypes), sudMpgVideoOutputTypes },
};

const AMOVIESETUP_FILTER sudMpegVideoCodec = {
    &CLSID_CMpegVideoCodec, L"MPEG Video Decoder", 0x40000001, NUMELMS(sudMpgVideoPins), sudMpgVideoPins
};

static const GUID MEDIASUBTYPE_MPEGLAYER3_REG =
    { WAVE_FORMAT_MPEGLAYER3, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71 } };

static const AMOVIESETUP_MEDIATYPE sudMpgAudioInputTypes[] = {
    { &MEDIATYPE_Audio, &MEDIASUBTYPE_MPEG1Packet },
    { &MEDIATYPE_Audio, &MEDIASUBTYPE_MPEG1Payload },
    { &MEDIATYPE_Audio, &MEDIASUBTYPE_MPEG1AudioPayload },
    { &MEDIATYPE_Audio, &MEDIASUBTYPE_MPEGLAYER3_REG },         // (the port's: not in XP's)
};

static const AMOVIESETUP_MEDIATYPE sudMpgAudioOutputTypes[] = {
    { &MEDIATYPE_Audio, &MEDIASUBTYPE_PCM },
};

static const AMOVIESETUP_PIN sudMpgAudioPins[] = {
    { L"Input", FALSE, FALSE, FALSE, FALSE, &CLSID_NULL, NULL,
      NUMELMS(sudMpgAudioInputTypes), sudMpgAudioInputTypes },
    { L"Audio Output", FALSE, TRUE, FALSE, FALSE, &CLSID_NULL, NULL,
      NUMELMS(sudMpgAudioOutputTypes), sudMpgAudioOutputTypes },
};

const AMOVIESETUP_FILTER sudMpegAudioCodec = {
    &CLSID_CMpegAudioCodec, L"MPEG Audio Decoder", 0x03680001, NUMELMS(sudMpgAudioPins), sudMpgAudioPins
};

//
// The class factory table, with the names of XP's
//

CFactoryTemplate g_Templates[] = {
    { L"MPEG Video Codec", &CLSID_CMpegVideoCodec, CMpegVideoCodec::CreateInstance, NULL, &sudMpegVideoCodec },
    { L"MPEG Audio Codec", &CLSID_CMpegAudioCodec, CMpegAudioCodec::CreateInstance, NULL, &sudMpegAudioCodec },
};

int g_cTemplates = NUMELMS(g_Templates);

// the base classes' entry (strmbase, dllentry.cpp)
EXTERN_C BOOL WINAPI DllEntryPoint(HINSTANCE hInstance, ULONG ulReason, LPVOID pv);

// _DllMainCRTStartup (msvcrt) constructs the globals and calls this
EXTERN_C BOOL WINAPI DllMain(HINSTANCE hInstance, ULONG ulReason, LPVOID pv)
{
    return DllEntryPoint(hInstance, ulReason, pv);
}

STDAPI DllRegisterServer()
{
    return AMovieDllRegisterServer2(TRUE);
}

STDAPI DllUnregisterServer()
{
    return AMovieDllRegisterServer2(FALSE);
}

//
// The payload of a sample of a "Packet" subtype: the packet of an MPEG-1 system stream (ISO/IEC 11172-1
// 2.4.3.3: stuffing, the STD buffer size, the PTS or PTS and DTS) or an MPEG-2 PES packet (ISO/IEC 13818-1
// 2.4.3.6: its header's length in the header), its header skipped. A sample that is not a packet is the
// payload as it is.
//

const BYTE *
MpgPacketPayload(const BYTE *pbData, LONG *plData)
{
    LONG lData = *plData;

    if (pbData == NULL || lData < 6 || pbData[0] != 0 || pbData[1] != 0 || pbData[2] != 1 || pbData[3] < 0xBD) {
        return pbData;
    }

    const BYTE *pbEnd = pbData + min(lData, 6 + ((pbData[4] << 8) | pbData[5]));
    const BYTE *pb = pbData + 6;
    if (pbData[3] == 0xBE || pbData[3] == 0xBF) {               // padding, private stream 2: no header
        *plData = pbData[3] == 0xBE ? 0 : (LONG)(pbEnd - pb);
        return pb;
    }
    if (pb < pbEnd && (*pb & 0xC0) == 0x80) {                   // MPEG-2
        pb = pb + 3 <= pbEnd ? pb + 3 + pb[2] : pbEnd;
    } else {
        while (pb < pbEnd && *pb == 0xFF) {
            pb++;
        }
        if (pb < pbEnd && (*pb & 0xC0) == 0x40) {
            pb += 2;
        }
        if (pb < pbEnd) {
            if ((*pb & 0xF0) == 0x20) {
                pb += 5;
            } else if ((*pb & 0xF0) == 0x30) {
                pb += 10;
            } else {
                pb += 1;                                        // 0x0F
            }
        }
    }
    if (pb > pbEnd) {
        pb = pbEnd;
    }
    *plData = (LONG)(pbEnd - pb);
    return pb;
}

//
// A line of statistics at a decoder's stop, for the tests (dsplay): appended to the file the environment
// variable PIXP_MPGCODEC_STATS names, if it is set; nothing otherwise
//

void
MpgStatistics(const char *pszFormat, ...)
{
    char szFile[MAX_PATH], szLine[512];
    DWORD cch = GetEnvironmentVariableA("PIXP_MPGCODEC_STATS", szFile, NUMELMS(szFile));
    if (cch == 0 || cch >= NUMELMS(szFile)) {
        return;
    }

    va_list va;
    va_start(va, pszFormat);
    int cb = _vsnprintf(szLine, NUMELMS(szLine) - 3, pszFormat, va);
    va_end(va);
    if (cb < 0) {
        cb = NUMELMS(szLine) - 3;
    }
    szLine[cb++] = '\r';
    szLine[cb++] = '\n';

    HANDLE hFile = CreateFileA(szFile, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS,
                               FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile != INVALID_HANDLE_VALUE) {
        DWORD cbWritten;
        WriteFile(hFile, szLine, cb, &cbWritten, NULL);
        CloseHandle(hFile);
    }
}
