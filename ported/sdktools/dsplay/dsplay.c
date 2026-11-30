/*++

Module Name:

    dsplay.c

Abstract:

    dsplay FILE [seconds]: renders FILE with DirectShow's filter graph (IGraphBuilder::RenderFile),
    prints the filters of the graph it built and the size of the video, runs it and waits for its
    end (at most the given seconds, 60), printing the result of each call and the position reached.

--*/

#define COBJMACROS
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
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
    DWORD Seconds = argc > 2 ? (DWORD)_wtoi(argv[2]) : 60;
    DWORD End;
    MSG Message;

    if (argc < 2) {
        printf("usage: dsplay FILE [seconds]\n");
        return 2;
    }

    Result = CoInitialize(NULL);
    Check("CoInitialize", Result);
    Result = CoCreateInstance(&CLSID_FilterGraph, NULL, CLSCTX_INPROC_SERVER, &IID_IGraphBuilder, (VOID **)&Graph);
    Check("CoCreateInstance(FilterGraph)", Result);
    if (FAILED(Result)) {
        return 1;
    }

    Result = IGraphBuilder_RenderFile(Graph, argv[1], NULL);
    Check("RenderFile", Result);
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
        Diagnose(Graph, argv[1]);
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

    Result = IMediaControl_Run(Control);
    Check("Run", Result);

    End = GetTickCount() + Seconds * 1000;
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
        printf("  event code %ld (1 = EC_COMPLETE)\n", Code);
    }

    if (Seeking != NULL && SUCCEEDED(IMediaSeeking_GetCurrentPosition(Seeking, &Position))) {
        printf("  position reached: %ld ms\n", (long)(Position / 10000));
    }

    fflush(stdout);
    Sleep(4000);
    Check("Stop", IMediaControl_Stop(Control));
    if (Seeking != NULL) IMediaSeeking_Release(Seeking);
    if (Event != NULL) IMediaEvent_Release(Event);
    if (Control != NULL) IMediaControl_Release(Control);
    IGraphBuilder_Release(Graph);
    CoUninitialize();
    return 0;
}
