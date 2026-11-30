/*++

Module Name:

    dsplay.c

Abstract:

    dsplay [-a] FILE [seconds]: renders FILE with DirectShow's filter graph (IGraphBuilder::RenderFile),
    prints the filters of the graph it built and the size of the video, runs it and waits for its
    end (at most the given seconds, 60), printing the result of each call, the position reached and
    the time the run took.

    -a: the graph by hand, for an MPEG file on a machine without a sound device: the file's source, the
    MPEG-I Stream Splitter, its video rendered as RenderFile would, its audio through the MPEG Audio Codec
    into qedit's Sample Grabber and Null Renderer, which count the PCM and measure its frequency by the
    rising crossings of its first channel (with a margin of 512 about zero) (a test tone of 440 Hz shows as such).

    The MPEG decoders (mpgcodec.ax) write a line of statistics each at their stop to the file the variable
    PIXP_MPGCODEC_STATS names: dsplay sets it to a file of its own and prints those lines at the end.

--*/

#define COBJMACROS
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <mmsystem.h>
#include <strmif.h>
#include <control.h>
#include <uuids.h>
#include <evcode.h>

static void
Check (
    const char *What,
    HRESULT Result
    )
{
    printf("%-36s %s (0x%08lx)\n", What, SUCCEEDED(Result) ? "ok" : "FAILED", (unsigned long)Result);
}

//
// When RenderFile fails: the same by hand, a step at a time, to see which step it is. The source
// filter for the file; the AVI splitter connected to it; the old Video Renderer put into the graph
// (so that the graph does not need the Video Mixing Renderer); each output pin of the splitter
// rendered.
//

static IPin *
FirstPin (
    IBaseFilter *Filter,
    PIN_DIRECTION Wanted
    )
{
    IEnumPins *Pins = NULL;
    IPin *Pin;

    if (FAILED(IBaseFilter_EnumPins(Filter, &Pins))) {
        return NULL;
    }

    while (IEnumPins_Next(Pins, 1, &Pin, NULL) == S_OK) {
        PIN_DIRECTION Direction;

        if (SUCCEEDED(IPin_QueryDirection(Pin, &Direction)) && Direction == Wanted) {
            IEnumPins_Release(Pins);
            return Pin;
        }

        IPin_Release(Pin);
    }

    IEnumPins_Release(Pins);
    return NULL;
}

static void
Diagnose (
    IGraphBuilder *Graph,
    const wchar_t *File
    )
{
    IBaseFilter *Source = NULL, *Splitter = NULL, *Renderer = NULL;
    IPin *Out, *In;
    HRESULT Result;

    printf("by hand:\n");
    Result = IGraphBuilder_AddSourceFilter(Graph, File, L"Source", &Source);
    Check("  AddSourceFilter", Result);
    if (FAILED(Result)) {
        return;
    }

    Result = CoCreateInstance(&CLSID_AviSplitter, NULL, CLSCTX_INPROC_SERVER, &IID_IBaseFilter, (VOID **)&Splitter);
    Check("  CoCreateInstance(AVI Splitter)", Result);
    if (SUCCEEDED(Result)) {
        Check("  AddFilter(AVI Splitter)", IGraphBuilder_AddFilter(Graph, Splitter, L"AVI Splitter"));
        Out = FirstPin(Source, PINDIR_OUTPUT);
        In = FirstPin(Splitter, PINDIR_INPUT);
        printf("  pins: source output %p, splitter input %p\n", Out, In);
        if (Out != NULL && In != NULL) {
            Check("  ConnectDirect(source, splitter)", IGraphBuilder_ConnectDirect(Graph, Out, In, NULL));
        }
    }

    Result = CoCreateInstance(&CLSID_VideoRenderer, NULL, CLSCTX_INPROC_SERVER, &IID_IBaseFilter, (VOID **)&Renderer);
    Check("  CoCreateInstance(Video Renderer)", Result);
    if (SUCCEEDED(Result)) {
        Check("  AddFilter(Video Renderer)", IGraphBuilder_AddFilter(Graph, Renderer, L"Video Renderer"));
    }

    if (Splitter != NULL) {
        Out = FirstPin(Splitter, PINDIR_OUTPUT);
        printf("  splitter output %p\n", Out);
        if (Out != NULL) {
            In = Renderer != NULL ? FirstPin(Renderer, PINDIR_INPUT) : NULL;
            if (In != NULL) {
                Check("  ConnectDirect(splitter, renderer)", IGraphBuilder_ConnectDirect(Graph, Out, In, NULL));
                Check("  Connect(splitter, renderer)", IGraphBuilder_Connect(Graph, Out, In));
            }

            Check("  Render(splitter output)", IGraphBuilder_Render(Graph, Out));
        }
    }
}

//
// -a: qedit's Sample Grabber and its callback (the interfaces of qedit.idl, declared here)
//

static const CLSID CLSID_PxSampleGrabber = { 0xC1F400A0, 0x3F08, 0x11d3, { 0x9F, 0x0B, 0x00, 0x60, 0x08, 0x03, 0x9E, 0x37 } };
static const CLSID CLSID_PxNullRenderer  = { 0xC1F400A4, 0x3F08, 0x11d3, { 0x9F, 0x0B, 0x00, 0x60, 0x08, 0x03, 0x9E, 0x37 } };
static const IID IID_PxISampleGrabber    = { 0x6B652FFF, 0x11FE, 0x4fce, { 0x92, 0xAD, 0x02, 0x66, 0xB5, 0xD7, 0xC7, 0x8F } };
static const IID IID_PxISampleGrabberCB  = { 0x0579154A, 0x2B53, 0x4994, { 0xB0, 0xD0, 0xE7, 0x73, 0x14, 0x8E, 0xFF, 0x85 } };
static const CLSID CLSID_PxMpegAudioCodec = { 0x4a2286e0, 0x7bef, 0x11ce, { 0x9b, 0xd9, 0x00, 0x00, 0xe2, 0x02, 0x59, 0x9c } };

typedef struct PXGRABBERCB PXGRABBERCB;
typedef struct {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(PXGRABBERCB *This, REFIID riid, void **ppv);
    ULONG (STDMETHODCALLTYPE *AddRef)(PXGRABBERCB *This);
    ULONG (STDMETHODCALLTYPE *Release)(PXGRABBERCB *This);
    HRESULT (STDMETHODCALLTYPE *SampleCB)(PXGRABBERCB *This, double Time, IMediaSample *Sample);
    HRESULT (STDMETHODCALLTYPE *BufferCB)(PXGRABBERCB *This, double Time, BYTE *Buffer, long Length);
} PXGRABBERCBVTBL;
struct PXGRABBERCB { const PXGRABBERCBVTBL *lpVtbl; };

typedef struct PXGRABBER PXGRABBER;
typedef struct {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(PXGRABBER *This, REFIID riid, void **ppv);
    ULONG (STDMETHODCALLTYPE *AddRef)(PXGRABBER *This);
    ULONG (STDMETHODCALLTYPE *Release)(PXGRABBER *This);
    HRESULT (STDMETHODCALLTYPE *SetOneShot)(PXGRABBER *This, BOOL OneShot);
    HRESULT (STDMETHODCALLTYPE *SetMediaType)(PXGRABBER *This, const AM_MEDIA_TYPE *Type);
    HRESULT (STDMETHODCALLTYPE *GetConnectedMediaType)(PXGRABBER *This, AM_MEDIA_TYPE *Type);
    HRESULT (STDMETHODCALLTYPE *SetBufferSamples)(PXGRABBER *This, BOOL Buffer);
    HRESULT (STDMETHODCALLTYPE *GetCurrentBuffer)(PXGRABBER *This, long *Size, long *Buffer);
    HRESULT (STDMETHODCALLTYPE *GetCurrentSample)(PXGRABBER *This, IMediaSample **Sample);
    HRESULT (STDMETHODCALLTYPE *SetCallback)(PXGRABBER *This, PXGRABBERCB *Callback, long Which);
} PXGRABBERVTBL;
struct PXGRABBER { const PXGRABBERVTBL *lpVtbl; };

//
// What the callback counts: the bytes, and of the first channel the rising zero crossings and the peak
//

static int PcmChannels = 2;
static int PcmRate = 44100;
static LONG PcmBuffers;
static LONGLONG PcmBytes;
static LONGLONG PcmFrames;
static LONG PcmCrossings;
static int PcmPeak;
static int PcmLast;
static double PcmFirstTime = -1, PcmLastTime;

static HRESULT STDMETHODCALLTYPE CbQueryInterface(PXGRABBERCB *This, REFIID riid, void **ppv)
{
    if (IsEqualIID(riid, &IID_IUnknown) || IsEqualIID(riid, &IID_PxISampleGrabberCB)) {
        *ppv = This;
        return S_OK;
    }
    *ppv = NULL;
    return E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE CbAddRef(PXGRABBERCB *This) { return 2; }
static ULONG STDMETHODCALLTYPE CbRelease(PXGRABBERCB *This) { return 1; }
static HRESULT STDMETHODCALLTYPE CbSampleCB(PXGRABBERCB *This, double Time, IMediaSample *Sample) { return S_OK; }

static HRESULT STDMETHODCALLTYPE
CbBufferCB(PXGRABBERCB *This, double Time, BYTE *Buffer, long Length)
{
    const short *Pcm = (const short *)Buffer;
    long Frames = Length / (2 * PcmChannels), i;

    PcmBuffers++;
    PcmBytes += Length;
    PcmFrames += Frames;
    if (PcmFirstTime < 0) {
        PcmFirstTime = Time;
    }
    PcmLastTime = Time;
    for (i = 0; i < Frames; i++) {
        int v = Pcm[i * PcmChannels];

        // (a crossing counted from below -512 to above +512: the noise about zero of a coded tone is not one)
        if (v < -512) {
            PcmLast = -1;
        } else if (v > 512 && PcmLast < 0) {
            PcmCrossings++;
            PcmLast = 1;
        }
        if (abs(v) > PcmPeak) {
            PcmPeak = abs(v);
        }
    }
    return S_OK;
}

static const PXGRABBERCBVTBL CbVtbl = { CbQueryInterface, CbAddRef, CbRelease, CbSampleCB, CbBufferCB };
static PXGRABBERCB Callback = { &CbVtbl };

static IPin *
PinOfType (
    IBaseFilter *Filter,
    const GUID *Major
    )
{
    IEnumPins *Pins = NULL;
    IPin *Pin;

    if (FAILED(IBaseFilter_EnumPins(Filter, &Pins))) {
        return NULL;
    }

    while (IEnumPins_Next(Pins, 1, &Pin, NULL) == S_OK) {
        PIN_DIRECTION Direction;
        IEnumMediaTypes *Types;
        AM_MEDIA_TYPE *Type;
        BOOL Found = FALSE;

        if (SUCCEEDED(IPin_QueryDirection(Pin, &Direction)) && Direction == PINDIR_OUTPUT &&
            SUCCEEDED(IPin_EnumMediaTypes(Pin, &Types))) {
            if (IEnumMediaTypes_Next(Types, 1, &Type, NULL) == S_OK) {
                Found = IsEqualGUID(&Type->majortype, Major);
                if (Type->pbFormat != NULL) {
                    CoTaskMemFree(Type->pbFormat);
                }
                CoTaskMemFree(Type);
            }
            IEnumMediaTypes_Release(Types);
        }
        if (Found) {
            IEnumPins_Release(Pins);
            return Pin;
        }
        IPin_Release(Pin);
    }

    IEnumPins_Release(Pins);
    return NULL;
}

static IBaseFilter *
AddNew (
    IGraphBuilder *Graph,
    const CLSID *Class,
    const wchar_t *Name
    )
{
    IBaseFilter *Filter = NULL;
    char What[80];
    HRESULT Result = CoCreateInstance(Class, NULL, CLSCTX_INPROC_SERVER, &IID_IBaseFilter, (VOID **)&Filter);

    sprintf(What, "  new %ls", Name);
    Check(What, Result);
    if (SUCCEEDED(Result)) {
        IGraphBuilder_AddFilter(Graph, Filter, Name);
    }
    return Filter;
}

static HRESULT
BuildByHand (
    IGraphBuilder *Graph,
    const wchar_t *File
    )
{
    IBaseFilter *Source = NULL, *Splitter, *Codec, *Grabber, *Null;
    PXGRABBER *Sample = NULL;
    IPin *Out, *In, *Video, *Audio;
    AM_MEDIA_TYPE Type;
    HRESULT Result;

    Result = IGraphBuilder_AddSourceFilter(Graph, File, L"Source", &Source);
    Check("  AddSourceFilter", Result);
    Splitter = AddNew(Graph, &CLSID_MPEG1Splitter, L"MPEG-I Stream Splitter");
    if (FAILED(Result) || Splitter == NULL) {
        return E_FAIL;
    }

    Out = FirstPin(Source, PINDIR_OUTPUT);
    In = FirstPin(Splitter, PINDIR_INPUT);
    Result = IGraphBuilder_ConnectDirect(Graph, Out, In, NULL);
    Check("  Connect(source, splitter)", Result);
    if (FAILED(Result)) {
        return Result;
    }

    Video = PinOfType(Splitter, &MEDIATYPE_Video);
    if (Video != NULL) {
        Check("  Render(video)", IGraphBuilder_Render(Graph, Video));
    }

    Audio = PinOfType(Splitter, &MEDIATYPE_Audio);
    if (Audio == NULL) {
        return S_OK;
    }

    Codec = AddNew(Graph, &CLSID_PxMpegAudioCodec, L"MPEG Audio Codec");
    Grabber = AddNew(Graph, &CLSID_PxSampleGrabber, L"Sample Grabber");
    Null = AddNew(Graph, &CLSID_PxNullRenderer, L"Null Renderer");
    if (Codec == NULL || Grabber == NULL || Null == NULL ||
        FAILED(IBaseFilter_QueryInterface(Grabber, &IID_PxISampleGrabber, (VOID **)&Sample))) {
        return E_FAIL;
    }

    ZeroMemory(&Type, sizeof(Type));
    Type.majortype = MEDIATYPE_Audio;
    Type.subtype = MEDIASUBTYPE_PCM;
    Sample->lpVtbl->SetMediaType(Sample, &Type);
    Sample->lpVtbl->SetBufferSamples(Sample, FALSE);
    Sample->lpVtbl->SetCallback(Sample, &Callback, 1);

    Check("  Connect(audio, codec)", IGraphBuilder_ConnectDirect(Graph, Audio, FirstPin(Codec, PINDIR_INPUT), NULL));
    Check("  Connect(codec, grabber)", IGraphBuilder_ConnectDirect(Graph, FirstPin(Codec, PINDIR_OUTPUT), FirstPin(Grabber, PINDIR_INPUT), NULL));
    Result = IGraphBuilder_ConnectDirect(Graph, FirstPin(Grabber, PINDIR_OUTPUT), FirstPin(Null, PINDIR_INPUT), NULL);
    Check("  Connect(grabber, null renderer)", Result);

    if (SUCCEEDED(Sample->lpVtbl->GetConnectedMediaType(Sample, &Type))) {
        if (Type.pbFormat != NULL && Type.cbFormat >= sizeof(WAVEFORMATEX)) {
            WAVEFORMATEX *Format = (WAVEFORMATEX *)Type.pbFormat;

            PcmChannels = Format->nChannels;
            PcmRate = Format->nSamplesPerSec;
            printf("  PCM: tag %u, %lu Hz, %u channels, %u bits\n", Format->wFormatTag,
                   (unsigned long)Format->nSamplesPerSec, Format->nChannels, Format->wBitsPerSample);
            CoTaskMemFree(Type.pbFormat);
        }
    }
    return Result;
}

int __cdecl
wmain (
    int argc,
    wchar_t **argv
    )
{
    IGraphBuilder *Graph = NULL;
    IMediaControl *Control = NULL;
    IMediaEvent *Event = NULL;
    IMediaSeeking *Seeking = NULL;
    IBasicVideo *Video = NULL;
    IEnumFilters *Filters = NULL;
    IBaseFilter *Filter;
    HRESULT Result;
    LONG Code = 0;
    LONGLONG Duration = 0, Position = 0;
    BOOL ByHand = FALSE;
    DWORD Seconds, End, Started;
    MSG Message;
    char Stats[MAX_PATH], Line[512];
    FILE *StatsFile;

    if (argc > 1 && wcscmp(argv[1], L"-a") == 0) {
        ByHand = TRUE;
        argc--;
        argv++;
    }

    if (argc < 2) {
        printf("usage: dsplay [-a] FILE [seconds]\n");
        return 2;
    }

    Seconds = argc > 2 ? (DWORD)_wtoi(argv[2]) : 60;

    GetTempPathA(sizeof(Stats) - 20, Stats);
    strcat(Stats, "dsplay-stats.txt");
    DeleteFileA(Stats);
    SetEnvironmentVariableA("PIXP_MPGCODEC_STATS", Stats);

    Result = CoInitialize(NULL);
    Check("CoInitialize", Result);
    Result = CoCreateInstance(&CLSID_FilterGraph, NULL, CLSCTX_INPROC_SERVER, &IID_IGraphBuilder, (VOID **)&Graph);
    Check("CoCreateInstance(FilterGraph)", Result);
    if (FAILED(Result)) {
        return 1;
    }

    if (ByHand) {
        Result = BuildByHand(Graph, argv[1]);
        Check("graph by hand", Result);
    } else {
        Result = IGraphBuilder_RenderFile(Graph, argv[1], NULL);
        Check("RenderFile", Result);
    }
    if (SUCCEEDED(IGraphBuilder_EnumFilters(Graph, &Filters))) {
        while (IEnumFilters_Next(Filters, 1, &Filter, NULL) == S_OK) {
            FILTER_INFO Info;

            if (SUCCEEDED(IBaseFilter_QueryFilterInfo(Filter, &Info))) {
                printf("  filter: %ls\n", Info.achName);
                if (Info.pGraph != NULL) {
                    IFilterGraph_Release(Info.pGraph);
                }
            }

            IBaseFilter_Release(Filter);
        }

        IEnumFilters_Release(Filters);
    }

    if (FAILED(Result)) {
        if (!ByHand) {
            Diagnose(Graph, argv[1]);
        }
        if (argc < 4) {
            IGraphBuilder_Release(Graph);
            return 1;
        }
    }

    if (SUCCEEDED(IGraphBuilder_QueryInterface(Graph, &IID_IBasicVideo, (VOID **)&Video))) {
        long Width = 0, Height = 0;

        if (SUCCEEDED(IBasicVideo_GetVideoSize(Video, &Width, &Height))) {
            printf("  video: %ld x %ld\n", Width, Height);
        }

        IBasicVideo_Release(Video);
    }

    IGraphBuilder_QueryInterface(Graph, &IID_IMediaControl, (VOID **)&Control);
    IGraphBuilder_QueryInterface(Graph, &IID_IMediaEvent, (VOID **)&Event);
    IGraphBuilder_QueryInterface(Graph, &IID_IMediaSeeking, (VOID **)&Seeking);
    if (Seeking != NULL && SUCCEEDED(IMediaSeeking_GetDuration(Seeking, &Duration))) {
        printf("  duration: %ld ms\n", (long)(Duration / 10000));
    }

    Started = GetTickCount();
    Result = IMediaControl_Run(Control);
    Check("Run", Result);

    End = Started + Seconds * 1000;
    Result = E_ABORT;
    while ((LONG)(End - GetTickCount()) > 0) {
        while (PeekMessage(&Message, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&Message);
            DispatchMessage(&Message);
        }

        Result = IMediaEvent_WaitForCompletion(Event, 100, &Code);
        if (Result != E_ABORT) {
            break;
        }
    }

    if (Result == E_ABORT) {
        printf("%-36s not within %lu s\n", "the end of the stream", Seconds);
    } else {
        Check("WaitForCompletion", Result);
        printf("  event code %ld (1 = EC_COMPLETE) after %lu ms of running\n", Code, GetTickCount() - Started);
    }

    if (Seeking != NULL && SUCCEEDED(IMediaSeeking_GetCurrentPosition(Seeking, &Position))) {
        printf("  position reached: %ld ms\n", (long)(Position / 10000));
    }

    fflush(stdout);
    Sleep(4000);
    Check("Stop", IMediaControl_Stop(Control));

    if (ByHand && PcmBuffers > 0) {
        double Seconds2 = (double)PcmFrames / PcmRate;

        printf("  PCM: %ld buffers, %ld bytes, %ld frames = %ld ms, times %ld-%ld ms\n", PcmBuffers, (long)PcmBytes,
               (long)PcmFrames, (long)(Seconds2 * 1000), (long)(PcmFirstTime * 1000), (long)(PcmLastTime * 1000));
        printf("  PCM: peak %d, %ld cycles (rising through -512 to +512) = %ld Hz\n", PcmPeak, PcmCrossings,
               Seconds2 > 0 ? (long)(PcmCrossings / Seconds2 + 0.5) : 0L);
    } else if (ByHand) {
        printf("  PCM: none\n");
    }

    StatsFile = fopen(Stats, "r");
    if (StatsFile != NULL) {
        while (fgets(Line, sizeof(Line), StatsFile) != NULL) {
            printf("  %s", Line);
        }
        fclose(StatsFile);
    }

    if (Seeking != NULL) IMediaSeeking_Release(Seeking);
    if (Event != NULL) IMediaEvent_Release(Event);
    if (Control != NULL) IMediaControl_Release(Control);
    IGraphBuilder_Release(Graph);
    CoUninitialize();
    return 0;
}
