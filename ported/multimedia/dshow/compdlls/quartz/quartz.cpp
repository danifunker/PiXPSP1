/*++

Module Name:

    quartz.cpp

Abstract:

    The class factory table and the entry points of quartz.dll, DirectShow's run-time. The XP
    tree builds the filter graph and the filters as libraries (-DFILTER_LIB); with FILTER_LIB
    each library leaves out its own g_Templates (it is under #ifdef FILTER_DLL) and expects
    the DLL's one table to name its classes. That table, the DllRegisterServer and the
    DllMain of quartz.dll were in dshow\compdlls\quartz, which no tree has (XP SP1, Server
    2003, Windows 2000), so the port writes them here.

    What it is made from:

      - the table: that of XP SP1's quartz.dll (the CD image, 6.04.2600.1106), whose 57
        entries (name, class identifier, creator, init routine, registration data) were read
        from its .data section and the creators found in the libraries' own FILTER_DLL
        tables and headers (each entry below says where). XP's order is kept.
      - DllMain, DllGetClassObject, DllCanUnloadNow, DllRegisterServer and
        DllUnregisterServer: what XP's do, read from their code in the same image: the base
        classes' entries (strmbase, dllentry.cpp and dllsetup.cpp), the proxy of strmif.idl
        (streamps.lib, published\dxmdev\dshowdev\proxy), dynlink.lib's CAMDynLinkLoad, the
        registry entries by which a file's type and a URL's protocol find their source filter
        (util.lib, ftype.cpp), the type library of control.odl, and the MJPEG compressor's
        entry among the video compressors.

    What XP's has and this does not, because its library is in no tree:

      - MPEG Audio Codec, MPEG Audio Decoder Property Page, MPEG Video Codec, MPEG Video
        Decoder Property Page (CLSID_CMpegAudioCodec, CLSID_CMpegVideoCodec and their pages:
        filters\mpeg1\codec, which filters\mpeg1\dirs names)
      - QuickTime Movie Parser, QT Decompressor (CLSID_QuickTimeParser, CLSID_QTDec:
        filterus\qt, which filterus\dirs names)
      - the performance logging of DllMain (HKLM\SOFTWARE\Microsoft\DirectX,
        GlitchInstrumentation: an event trace of audio glitches, off unless that value is set;
        its trace GUIDs are in no source)
      - the icons of quartz.dll's resources (20 icons, in no tree)

    The libraries' file types, protocols and pages are registered as XP's are, the MPEG and
    QuickTime ones included: they name the source filter (File Source (Async.), File Source
    (URL)), which is here; a graph for such a file stops where its decoder is missing.

--*/

#include <streams.h>
#include <seekpt.h>             // CSeekingPassThru (strmbase)
#include <ks.h>
#include <ksmedia.h>            // KSPROPSETID_Sysaudio, KSPROPSETID_Audio
#include <ftype.h>              // SetMediaTypeFile, RegisterExtension, AddProtocol (util.lib)
#include "qzlibs.h"

//
// The proxy and stubs of strmif.idl (streamps.lib: dlldatax.c, ENTRY_PREFIX=StreamPS), which
// quartz.dll carries, as XP's does (it exports GetProxyDllInfo)
//

EXTERN_C BOOL WINAPI StreamPSDllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved);
EXTERN_C HRESULT STDAPICALLTYPE StreamPSDllGetClassObject(REFCLSID rclsid, REFIID riid, void **ppv);
EXTERN_C HRESULT STDAPICALLTYPE StreamPSDllCanUnloadNow(void);
EXTERN_C HRESULT STDAPICALLTYPE StreamPSDllRegisterServer(void);
EXTERN_C HRESULT STDAPICALLTYPE StreamPSDllUnregisterServer(void);

// the base classes' (strmbase, dllentry.cpp; dllsetup.cpp:217, which dllsetup.h does not declare)
EXTERN_C BOOL WINAPI DllEntryPoint(HINSTANCE hInstance, ULONG ulReason, LPVOID pv);
STDAPI AMovieSetupUnregisterServer(CLSID clsServer);

// dynlink.lib (filters\core\dynlink\dynlink.cpp): "Quartz.DLL will call us when it gets loaded"
void __stdcall CAMDynLinkLoad(BOOL fLoading);

// The identifier of IAMAudioDeviceConfig (filters\wav\audio\dsndcap\filter\dshowaec.idl), which
// the audio renderer answers (waveout.lib, waveout.cpp) and which no library of the tree defines:
// MIDL writes it to dshowaec_i.c, which no sources file compiles, and strmiids.lib lacks it. XP's
// quartz.dll carries it; this is its value, that of the idl.
EXTERN_C const IID IID_IAMAudioDeviceConfig =
    { 0x4ec0cf93, 0x3a74, 0x4c7a, { 0x95, 0x33, 0x7f, 0xae, 0xa7, 0x0b, 0x3d, 0x4e } };

//
// The class factory table of quartz.dll, in the order of XP SP1's
//

CFactoryTemplate g_Templates[] = {

    // filters\core\filgraph\filgraph (filgraph.cpp, FILTER_DLL table; mapper.cpp): both mappers
    // are CFilterMapper2's, as in XP's image (one creator for the two)
    { L"Filter Mapper"
    , &CLSID_FilterMapper
    , CFilterMapper2::CreateInstance
    , NULL
    , NULL }
  , { L"Filter Mapper2"
    , &CLSID_FilterMapper2
    , CFilterMapper2::CreateInstance
    , CFilterMapper2::MapperInit
    , NULL }

    // filgraph.cpp: the graph made on quartz's object thread (CreateThreadedInstance), and the one
    // made on the caller's thread, which carries the init routine of the class in XP's table
  , { L"Filter Graph"
    , &CLSID_FilterGraph
    , CFilterGraph::CreateThreadedInstance
    , NULL
    , NULL }
  , { L"Filter Graph no thread"
    , &CLSID_FilterGraphNoThread
    , CFilterGraph::CreateInstance
    , CFilterGraph::InitClass
    , NULL }

    // strmbase, sysclock.cpp
  , { L"System Clock"
    , &CLSID_SystemClock
    , CSystemClock::CreateInstance
    , NULL
    , NULL }

    // filters\avi\avisrc\avisrc.cpp
  , { L"AVI/WAV File Source"
    , &CLSID_AVIDoc
    , CAVIDocument::CreateInstance
    , NULL
    , &sudAVIDoc }

    // filters\avi\dec\dec.cpp
  , { L"AVI Decompressor"
    , &CLSID_AVIDec
    , CAVIDec::CreateInstance
    , NULL
    , &sudAVIDec }

    // filters\avi\draw\draw.cpp
  , { L"AVI Draw Filter"
    , &CLSID_AVIDraw
    , CAVIDraw::CreateInstance
    , NULL
    , &sudAVIDraw }

    // filters\image\colour\colour.cpp
  , { L"Color Space Converter"
    , &CLSID_Colour
    , CColour::CreateInstance
    , NULL
    , &sudColourFilter }

    // filters\image\dither\dither.cpp
  , { L"VGA 16 color ditherer"
    , &CLSID_Dither
    , CDither::CreateInstance
    , NULL
    , &sudDitherFilter }

    // filters\image\modex\modex.cpp; the page of filters\image\vidprop\vidprop.cpp
  , { L"Full Screen Renderer"
    , &CLSID_ModexRenderer
    , CModexRenderer::CreateInstance
    , NULL
    , &sudModexFilter }
  , { L"Full Screen Renderer Property Page"
    , &CLSID_ModexProperties
    , CModexProperties::CreateInstance
    , NULL
    , NULL }

    // filters\image\video\image.cpp, with hook.cpp's OnProcessAttachment
  , { L"Video Renderer"
    , &CLSID_VideoRenderer
    , CRenderer::CreateInstance
    , OnProcessAttachment
    , &sudVideoFilter }

    // filters\image2\video\vmrfilter.cpp: CreateInstance2 makes the VMR as the default renderer,
    // or the Video Renderer above (CRenderer_CreateInstance of image.cpp) where DirectDraw's
    // capabilities do not suit it
  , { L"Default Video Renderer"
    , &CLSID_VideoRendererDefault
    , CVMRFilter::CreateInstance2
    , NULL
    , &sudVMRFilter }
  , { L"Video Mixing Renderer"
    , &CLSID_VideoMixingRenderer
    , CVMRFilter::CreateInstance
    , NULL
    , NULL }

    // filters\image2\ap\ap.cpp
  , { L"VMR Allocator Presenter"
    , &CLSID_AllocPresenter
    , CAllocatorPresenter::CreateInstance
    , NULL
    , NULL }
  , { L"VMR Allocator Presenter DDXcl Mode"
    , &CLSID_AllocPresenterDDXclMode
    , CAllocatorPresenter::CreateInstanceDDXclMode
    , NULL
    , NULL }

    // filters\image2\mixer\mixer.cpp
  , { L"VMR Mixer"
    , &CLSID_VideoMixer
    , CVideoMixer::CreateInstance
    , NULL
    , NULL }

    // filters\image2\core\imagesync.cpp
  , { L"VMR ImageSync"
    , &CLSID_ImageSynchronization
    , CImageSync::CreateInstance
    , NULL
    , NULL }

    // filters\image2\vpm\vpmfilter.cpp
  , { L"Video Port Manager"
    , &CLSID_VideoPortManager
    , CVPMFilter::CreateInstance
    , NULL
    , &sudVPManager }

    // filters\image\vidprop\vidprop.cpp (image.cpp's FILTER_DLL table)
  , { L"DirectDraw Property Page"
    , &CLSID_DirectDrawProperties
    , CVideoProperties::CreateInstance
    , NULL
    , NULL }
  , { L"Quality Management Property Page"
    , &CLSID_QualityProperties
    , CQualityProperties::CreateInstance
    , NULL
    , NULL }
  , { L"Performance Property Page"
    , &CLSID_PerformanceProperties
    , CPerformanceProperties::CreateInstance
    , NULL
    , NULL }

    // filters\wav\audio\waveout (waveout.cpp's FILTER_DLL table: wave.cpp, audprop.cpp, dsr.cpp,
    // midiout.cpp). The audio renderers have no registration data here: devenum lists them in
    // the audio renderer category
  , { L"Audio Renderer"
    , &CLSID_AudioRender
    , CWaveOutDevice::CreateInstance
    , NULL
    , NULL }
  , { L"Audio Renderer Property Page"
    , &CLSID_AudioProperties
    , CAudioRendererProperties::CreateInstance
    , NULL
    , NULL }
  , { L"DirectSound Audio Renderer"
    , &CLSID_DSoundRender
    , CDSoundDevice::CreateInstance
    , CDSoundDevice::InitClass
    , NULL }
  , { L"MIDI Renderer"
    , &CLSID_AVIMIDIRender
    , CMidiOutDevice::CreateInstance
    , NULL
    , NULL }

    // (XP's MPEG Audio Codec, MPEG Audio Decoder Property Page, MPEG Video Codec and MPEG Video
    // Decoder Property Page stood here: filters\mpeg1\codec is in no tree)

    // filters\mpeg1\mpgsplit\mpgsplit.cpp
  , { L"MPEG-I Stream Splitter"
    , &CLSID_MPEG1Splitter
    , CMpeg1Splitter::CreateInstance
    , NULL
    , &sudMpgsplit }

    // filters\core\asyncrdr\code\asyncrdr.cpp
  , { L"File Source (Async.)"
    , &CLSID_AsyncReader
    , CAsyncReader::CreateInstance
    , NULL
    , &sudAsyncRdr }

    // (XP's QuickTime Movie Parser and QT Decompressor stood here: filterus\qt is in no tree)

    // filterus\avi\avimsr\avimsr.cpp
  , { L"AVI Splitter"
    , &CLSID_AviSplitter
    , CAviMSRFilter::CreateInstance
    , NULL
    , &sudAvimsrDll }
  , { L"CMediaPropertyBag"
    , &CLSID_MediaPropertyBag
    , CMediaPropertyBag::CreateInstance
    , NULL
    , NULL }

    // filterus\wav\wavemsr\wavemsr.cpp
  , { L"Wave Parser"
    , &CLSID_WAVEParser
    , CWAVEParse::CreateInstance
    , NULL
    , &sudWAVEParse }

    // filterus\wav\acmwrap\acmwrap.cpp
  , { L"ACM Wrapper"
    , &CLSID_ACMWrapper
    , CACMWrapper::CreateInstance
    , NULL
    , &sudAcmWrap }

    // filterus\midi\midirdr\midirdr.cpp
  , { L"MIDI Parser"
    , &CLSID_MIDIParser
    , CMIDIParse::CreateInstance
    , NULL
    , &sudMIDIParse }

    // filterus\text\lyrread\lyrread.cpp
  , { L"Simple Text Reader"
    , &CLSID_LyricReader
    , CLyricRead::CreateInstance
    , NULL
    , &sudLyricRead }

    // filterus\text\sami\samiread.cpp
  , { L"SAMI (CC) Reader"
    , &CLSID_SAMIReader
    , CreateSAMIInstance
    , NULL
    , &sudSAMIRead }

    // filterus\text\textrend\textrend.cpp: XP's table gives it its registration data, which
    // the library's own table leaves out
  , { L"Internal Text Renderer"
    , &CLSID_TextThing
    , CTextThing::CreateInstance
    , NULL
    , &sudTextRend }

    // filterus\core\filerend\filerend.cpp
  , { L"Multi-file Parser"
    , &CLSID_MultFile
    , CMultFilter::CreateInstance
    , NULL
    , &sudMultiParse }
  , { L"File stream renderer"
    , &CLSID_FileRend
    , CFileRendFilter::CreateInstance
    , NULL
    , &sudFileRend }

    // filters\core\asyncrdr\url\urlrdr.cpp
  , { L"File Source (URL)"
    , &CLSID_URLReader
    , CURLReader::CreateInstance
    , NULL
    , &sudURLRdr }

    // strmbase, seekpt.cpp and amfilter.cpp
  , { L"Seeking"
    , &CLSID_SeekingPassThru
    , CSeekingPassThru::CreateInstance
    , NULL
    , NULL }
  , { L"Memory Allocator"
    , &CLSID_MemoryAllocator
    , CMemAllocator::CreateInstance
    , NULL
    , NULL }

    // filters\core\asyncrdr\url\pmkrpid.cpp (urlrdr.cpp's FILTER_DLL table)
  , { L"IPersistMoniker Plug In Distributor"
    , &CLSID_PersistMonikerPID
    , CPersistMoniker::CreateInstance
    , NULL
    , NULL }

    // filters\wav\audio\qksaud\qksaud.cpp: the audio interface handler ksproxy takes for these
    // property sets, and audpropi.cpp's page
  , { L"QKsAudIntfHandler"
    , &KSPROPSETID_Sysaudio
    , CQKsAudIntfHandler::CreateInstance
    , NULL
    , NULL }
  , { L"QKsAudioIntfHandler"
    , &KSPROPSETID_Audio
    , CQKsAudIntfHandler::CreateInstance
    , NULL
    , NULL }
  , { L"QKs AudioInputMixer Property Page"
    , &CLSID_AudioInputMixerProperties
    , CAudioInputMixerProperties::CreateInstance
    , NULL
    , NULL }

    // filters\xmlgraph\xmlgraph.cpp
  , { L"XML Graphbuilder"
    , &CLSID_XMLGraphBuilder
    , CreateXMLGraphInstance
    , NULL
    , NULL }

    // filters\wav\audio\waveout\audprop.cpp
  , { L"Audio Renderer Advanced Properties"
    , &CLSID_AudioRendererAdvancedProperties
    , CAudioRendererAdvancedProperties::CreateInstance
    , NULL
    , NULL }

    // filters\avi\mjpeg\decode\mjpeg.cpp, filters\avi\mjpeg\encode\mjpgenc.cpp (the compressor is
    // registered among the video compressors by DllRegisterServer, below)
  , { L"MJPEG Decompressor"
    , &CLSID_MjpegDec
    , CMjpegDec::CreateInstance
    , NULL
    , &sudMjpegDec }
  , { L"MJPEG Compressor"
    , &CLSID_MJPGEnc
    , CMJPGEnc::CreateInstance
    , NULL
    , NULL }

    // filters\lin21dec2\l21dfilt.cpp
  , { L"Line 21 Decoder 2"
    , &CLSID_Line21Decoder2
    , CLine21DecFilter2::CreateInstance
    , NULL
    , &sudLine21Dec2 }
};

int g_cTemplates = sizeof(g_Templates) / sizeof(g_Templates[0]);

//
// The entry point: _DllMainCRTStartup (msvcrt) constructs the libraries' globals and calls this.
// As XP's: dynlink's locks on attach, the proxy's module handle, then the base classes' entry
// (the init routines of the table); on detach the base classes' first, then dynlink's.
//

EXTERN_C BOOL WINAPI DllMain(HINSTANCE hInstance, ULONG ulReason, LPVOID pv)
{
    if (ulReason == DLL_PROCESS_ATTACH) {
        CAMDynLinkLoad(TRUE);
    }

    StreamPSDllMain(hInstance, ulReason, pv);
    BOOL fOk = DllEntryPoint(hInstance, ulReason, pv);

    if (ulReason == DLL_PROCESS_DETACH) {
        CAMDynLinkLoad(FALSE);
    }
    return fOk;
}

//
// The COM entries (quartz.def exports them by their names): the table's classes, then the
// proxy's
//

STDAPI QUARTZ_DllGetClassObject(REFCLSID rClsID, REFIID riid, void **ppv)
{
    HRESULT hr = DllGetClassObject(rClsID, riid, ppv);
    if (FAILED(hr)) {
        hr = StreamPSDllGetClassObject(rClsID, riid, ppv);
    }
    return hr;
}

STDAPI QUARTZ_DllCanUnloadNow(void)
{
    HRESULT hr = DllCanUnloadNow();
    if (hr == S_OK) {
        hr = StreamPSDllCanUnloadNow();
    }
    return hr;
}

//
// Registration
//

// The check bytes of the file types the source filter (File Source (Async.)) serves, under
// HKCR\Media Type\{MEDIATYPE_Stream}\{subtype} (ftype.h: offset, length, mask, data; any one
// numbered list of a subtype may match). XP's, as its image has them, in its order; the
// entries of one subtype follow each other and are numbered from 0.
static const struct {
    const GUID *pSubtype;
    LPCTSTR pszCheckBytes;
} g_FileTypes[] = {
    { &MEDIASUBTYPE_MPEG1System,  TEXT("0, 16, FFFFFFFFF100010001800001FFFFFFFF, 000001BA2100010001800001000001BB") },
    { &MEDIASUBTYPE_MPEG1VideoCD, TEXT("0, 4, , 52494646, 8, 8, , 43445841666D7420, 36, 20, FFFFFFFF00000000FFFFFFFFFFFFFFFFFFFFFFFF, 646174610000000000FFFFFFFFFFFFFFFFFFFF00") },
    { &MEDIASUBTYPE_MPEG1Video,   TEXT("0, 4, , 000001B3") },
    { &MEDIASUBTYPE_MPEG1Audio,   TEXT("0, 2, FFE0, FFE0") },
    { &MEDIASUBTYPE_MPEG1Audio,   TEXT("0, 10, FFFFFFFF000000000000, 494433030080808080") },
    { &MEDIASUBTYPE_QTMovie,      TEXT("4, 4, , 6d646174") },
    { &MEDIASUBTYPE_QTMovie,      TEXT("4, 4, , 6d6f6f76") },
    { &MEDIASUBTYPE_WAVE,         TEXT("0,4,,52494646,8,4,,57415645") },
    { &MEDIASUBTYPE_AU,           TEXT("0,4,,2e736e64") },
    { &MEDIASUBTYPE_AIFF,         TEXT("0,4,,464f524d,8,4,,41494646") },
    { &MEDIASUBTYPE_AIFF,         TEXT("0,4,,464f524d,8,4,,41494643") },
    { &MEDIASUBTYPE_Avi,          TEXT("0,4,,52494646,8,4,,41564920") },
    { &MEDIATYPE_Midi,            TEXT("0,4,,52494646,8,4,,524D4944") },
    { &MEDIATYPE_Midi,            TEXT("0,4,,4D546864") },
    { &MEDIATYPE_Text,            TEXT("0,4,,4C595249") },
    { &MEDIATYPE_Text,            TEXT("0,4,,6C797269") },
    { &CLSID_MultFile,            TEXT("0,4,,3b4d554c") },
    { &CLSID_SAMIReader,          TEXT("0,4,,3C53414d") },
    { &MEDIASUBTYPE_MPEG2_PROGRAM, TEXT("0, 5, FFFFFFFFC0 ,000001BA40") },
};

// The protocols File Source (URL) serves (HKCR\<protocol>\Source Filter; AddProtocol writes it
// where the protocol's key is there)
static const LPCTSTR g_Protocols[] = {
    TEXT("gopher"),
    TEXT("ftp"),
    TEXT("file"),
    TEXT("http"),
    TEXT("https"),
};

// The name of the MJPEG compressor among the video compressors (XP's; mjpgenc.cpp's own DLL
// says "MJPEG Video Encoder")
static const WCHAR g_wszMJPGEnc[] = L"MJPEG Compressor";

// A source filter of earlier releases for HKCR\cdaudio, {6B6D0808-9ADA-11d0-A520-00A0D10129C0},
// which XP's DllRegisterServer removes; quartz.dll has none
static const CLSID CLSID_OldCDAudioSource =
    { 0x6b6d0808, 0x9ada, 0x11d0, { 0xa5, 0x20, 0x00, 0xa0, 0xd1, 0x01, 0x29, 0xc0 } };
static const WCHAR g_wszOldCDAudioSource[] = L"{6B6D0808-9ADA-11d0-A520-00A0D10129C0}";

static void RemoveOldCDAudioSource(void)
{
    BOOL fDeleteKey = TRUE;
    HKEY hk;

    AMovieSetupUnregisterServer(CLSID_OldCDAudioSource);

    if (RegOpenKeyExW(HKEY_CLASSES_ROOT, L"cdaudio", 0, KEY_ALL_ACCESS, &hk) != ERROR_SUCCESS) {
        return;
    }

    // its Source Filter value, if it names that filter
    WCHAR wsz[39];
    DWORD cb = sizeof(wsz);
    if (RegQueryValueExW(hk, L"Source Filter", NULL, NULL, (BYTE *)wsz, &cb) != ERROR_SUCCESS ||
        lstrcmpiW(wsz, g_wszOldCDAudioSource) != 0) {
        fDeleteKey = FALSE;
    } else {
        RegDeleteValueW(hk, L"Source Filter");
    }

    // and the key, if nothing else is left in it
    DWORD cch = 0;
    if (RegEnumValueW(hk, 0, NULL, &cch, NULL, NULL, NULL, NULL) != ERROR_NO_MORE_ITEMS) {
        fDeleteKey = FALSE;
    }
    cch = 0;
    if (RegEnumKeyExW(hk, 0, NULL, &cch, NULL, NULL, NULL, NULL) != ERROR_NO_MORE_ITEMS) {
        fDeleteKey = FALSE;
    }
    RegCloseKey(hk);

    if (fDeleteKey) {
        RegDeleteKeyW(HKEY_CLASSES_ROOT, L"cdaudio");
    }
}

// The MJPEG compressor in the video compressor category (merit MERIT_DO_NOT_USE, no pins), and
// the Video Mixing Renderer out of the filters' list: XP's table gives it no registration data,
// and this removes what an earlier registration wrote
static HRESULT RegisterMJPGEnc(BOOL bRegister)
{
    IFilterMapper2 *pFm2 = NULL;
    HRESULT hr = CoCreateInstance(CLSID_FilterMapper2, NULL, CLSCTX_INPROC_SERVER,
                                  IID_IFilterMapper2, (void **)&pFm2);
    if (FAILED(hr)) {
        return hr;
    }

    if (bRegister) {
        REGFILTER2 rf2;
        rf2.dwVersion = 1;
        rf2.dwMerit = MERIT_DO_NOT_USE;
        rf2.cPins = 0;
        rf2.rgPins = NULL;

        hr = pFm2->RegisterFilter(CLSID_MJPGEnc, g_wszMJPGEnc, NULL,
                                  &CLSID_VideoCompressorCategory, g_wszMJPGEnc, &rf2);
        pFm2->UnregisterFilter(NULL, NULL, CLSID_VideoMixingRenderer);
    } else {
        hr = pFm2->UnregisterFilter(&CLSID_VideoCompressorCategory, g_wszMJPGEnc, CLSID_MJPGEnc);
    }

    pFm2->Release();
    return hr;
}

STDAPI QUARTZ_DllRegisterServer(void)
{
    // the servers of the table (InprocServer32, ThreadingModel Both) and its filters
    HRESULT hr = AMovieDllRegisterServer2(TRUE);

    // .mp3, which the file types above do not find by their bytes alone
    if (SUCCEEDED(hr)) {
        hr = RegisterExtension(TEXT(".mp3"), &MEDIASUBTYPE_MPEG1Audio);
    }

    // the file types
    DWORD dwIndex = 0;
    for (int i = 0; SUCCEEDED(hr) && i < NUMELMS(g_FileTypes); i++) {
        if (i > 0 && g_FileTypes[i].pSubtype == g_FileTypes[i - 1].pSubtype) {
            dwIndex++;
        } else {
            dwIndex = 0;
        }
        hr = SetMediaTypeFile(&MEDIATYPE_Stream, g_FileTypes[i].pSubtype, &CLSID_AsyncReader,
                              g_FileTypes[i].pszCheckBytes, dwIndex);
    }

    // the protocols
    for (int i = 0; SUCCEEDED(hr) && i < NUMELMS(g_Protocols); i++) {
        hr = AddProtocol(g_Protocols[i], &CLSID_URLReader);
    }

    // the proxy and stubs of strmif.idl
    if (SUCCEEDED(hr)) {
        hr = StreamPSDllRegisterServer();
    }

    // the type library (TYPELIB 1 of the image, that of control.odl: the automation interfaces
    // of the graph, IMediaControl and the others, which their dispatch looks up by
    // LIBID_QuartzTypeLib); as XP's, its result does not change hr
    if (SUCCEEDED(hr)) {
        char achTemp[MAX_PATH];
        WCHAR achFileName[MAX_PATH];
        ITypeLib *pTLB;

        GetModuleFileNameA(g_hInst, achTemp, sizeof(achTemp));
        MultiByteToWideChar(CP_ACP, 0, achTemp, -1, achFileName, MAX_PATH);
        if (SUCCEEDED(LoadTypeLib(achFileName, &pTLB))) {
            RegisterTypeLib(pTLB, achFileName, NULL);
            pTLB->Release();
        }
    }

    RemoveOldCDAudioSource();

    if (SUCCEEDED(hr)) {
        hr = RegisterMJPGEnc(TRUE);
    }
    return hr;
}

STDAPI QUARTZ_DllUnregisterServer(void)
{
    HRESULT hrProxy = StreamPSDllUnregisterServer();
    HRESULT hr = AMovieDllRegisterServer2(FALSE);
    HRESULT hrMJPGEnc = RegisterMJPGEnc(FALSE);

    if (FAILED(hrMJPGEnc)) {
        return hrMJPGEnc;
    }
    if (FAILED(hrProxy)) {
        return hrProxy;
    }
    return hr;
}
