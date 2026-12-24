/*++

Module Name:

    camtest.c

Abstract:

    A test of video capture through DirectShow: the video capture devices
    are listed, the first (or the one of the number given) is put into a
    filter graph, its output pin is rendered to a window, and the graph
    runs for some seconds. Each step prints its result; at the end the
    count of pictures the renderer drew is printed, with the size of the
    picture.

    camtest [device-number [seconds]]       default: device 0, 10 seconds
    camtest list                            lists the devices only

    The port's own (GAPS.md).

--*/

#define COBJMACROS
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <strmif.h>
#include <control.h>
#include <uuids.h>
#include <amvideo.h>

static HRESULT
Check(
    const char *What,
    HRESULT Result
    )
{
    printf("%-44s %s (0x%08lX)\n", What, SUCCEEDED(Result) ? "ok" : "FAILED", (ULONG)Result);
    fflush(stdout);
    return Result;
}

int __cdecl
wmain(
    int Count,
    WCHAR **Arguments
    )
{
    ICreateDevEnum *Devices = NULL;
    IEnumMoniker *Monikers = NULL;
    IMoniker *Moniker = NULL;
    IMoniker *Chosen = NULL;
    IPropertyBag *Bag;
    IBaseFilter *Camera = NULL;
    IGraphBuilder *Graph = NULL;
    IEnumPins *Pins = NULL;
    IPin *Pin;
    IPin *Output = NULL;
    PIN_DIRECTION Direction;
    IMediaControl *Control = NULL;
    IBasicVideo *Video = NULL;
    IQualProp *Quality = NULL;
    IEnumFilters *Filters = NULL;
    IBaseFilter *Filter;
    FILTER_INFO Information;
    VARIANT Name;
    HRESULT Result;
    BOOL ListOnly = Count > 1 && _wcsicmp(Arguments[1], L"list") == 0;
    ULONG Wanted = Count > 1 && !ListOnly ? wcstoul(Arguments[1], NULL, 10) : 0;
    ULONG Seconds = Count > 2 ? wcstoul(Arguments[2], NULL, 10) : 10;
    ULONG Number = 0;
    ULONG Fetched;
    DWORD End;
    long Width = 0;
    long Height = 0;
    int Drawn = 0;
    int Dropped = 0;
    int Rate = 0;
    MSG Message;

    Check("CoInitialize", CoInitialize(NULL));
    Result = Check("CoCreateInstance(SystemDeviceEnum)",
                   CoCreateInstance(&CLSID_SystemDeviceEnum, NULL, CLSCTX_INPROC_SERVER, &IID_ICreateDevEnum,
                                    (VOID **)&Devices));

    if (FAILED(Result)) {
        return 1;
    }

    Result = Check("video capture devices",
                   ICreateDevEnum_CreateClassEnumerator(Devices, &CLSID_VideoInputDeviceCategory, &Monikers, 0));

    if (Result != S_OK || Monikers == NULL) {
        printf("no video capture device\n");
        return 1;
    }

    while (IEnumMoniker_Next(Monikers, 1, &Moniker, &Fetched) == S_OK) {
        VariantInit(&Name);
        if (SUCCEEDED(IMoniker_BindToStorage(Moniker, NULL, NULL, &IID_IPropertyBag, (VOID **)&Bag))) {
            if (SUCCEEDED(IPropertyBag_Read(Bag, L"FriendlyName", &Name, NULL)) && Name.vt == VT_BSTR) {
                printf("  device %lu: %ls\n", Number, Name.bstrVal);
            }

            VariantClear(&Name);
            IPropertyBag_Release(Bag);
        }

        if (Number == Wanted && Chosen == NULL) {
            Chosen = Moniker;

        } else {
            IMoniker_Release(Moniker);
        }

        Number += 1;
    }

    if (ListOnly || Chosen == NULL) {
        printf("%lu device(s)\n", Number);
        return Chosen == NULL;
    }

    Result = Check("the device's filter", IMoniker_BindToObject(Chosen, NULL, NULL, &IID_IBaseFilter, (VOID **)&Camera));
    if (FAILED(Result)) {
        return 1;
    }

    Check("CoCreateInstance(FilterGraph)",
          CoCreateInstance(&CLSID_FilterGraph, NULL, CLSCTX_INPROC_SERVER, &IID_IGraphBuilder, (VOID **)&Graph));

    if (Graph == NULL) {
        return 1;
    }

    //
    // The first output pin of the camera is rendered by the graph itself (the capture graph builder
    // would put a tee in between).
    //

    Check("AddFilter(camera)", IGraphBuilder_AddFilter(Graph, Camera, L"Camera"));
    Result = E_FAIL;
    if (SUCCEEDED(IBaseFilter_EnumPins(Camera, &Pins))) {
        while (Output == NULL && IEnumPins_Next(Pins, 1, &Pin, &Fetched) == S_OK) {
            if (SUCCEEDED(IPin_QueryDirection(Pin, &Direction)) && Direction == PINDIR_OUTPUT) {
                Output = Pin;

            } else {
                IPin_Release(Pin);
            }
        }

        IEnumPins_Release(Pins);
    }

    if (Output != NULL) {
        Result = Check("Render(the camera's output pin)", IGraphBuilder_Render(Graph, Output));

    } else {
        printf("the camera has no output pin\n");
    }

    if (SUCCEEDED(IGraphBuilder_EnumFilters(Graph, &Filters))) {
        while (IEnumFilters_Next(Filters, 1, &Filter, &Fetched) == S_OK) {
            if (SUCCEEDED(IBaseFilter_QueryFilterInfo(Filter, &Information))) {
                printf("  filter: %ls\n", Information.achName);
                if (Information.pGraph != NULL) {
                    IFilterGraph_Release(Information.pGraph);
                }
            }

            if (Quality == NULL) {
                IBaseFilter_QueryInterface(Filter, &IID_IQualProp, (VOID **)&Quality);
            }

            IBaseFilter_Release(Filter);
        }

        IEnumFilters_Release(Filters);
    }

    if (FAILED(Result)) {
        return 1;
    }

    IGraphBuilder_QueryInterface(Graph, &IID_IMediaControl, (VOID **)&Control);
    if (SUCCEEDED(IGraphBuilder_QueryInterface(Graph, &IID_IBasicVideo, (VOID **)&Video))) {
        IBasicVideo_GetVideoSize(Video, &Width, &Height);
        printf("  picture: %ld x %ld\n", Width, Height);
    }

    Result = Check("Run", IMediaControl_Run(Control));
    End = GetTickCount() + Seconds * 1000;
    while ((LONG)(End - GetTickCount()) > 0) {
        while (PeekMessage(&Message, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&Message);
            DispatchMessage(&Message);
        }

        Sleep(50);
    }

    if (Quality != NULL) {
        Quality->lpVtbl->get_FramesDrawn(Quality, &Drawn);
        Quality->lpVtbl->get_FramesDroppedInRenderer(Quality, &Dropped);
        Quality->lpVtbl->get_AvgFrameRate(Quality, &Rate);
        printf("  after %lu seconds: %d pictures drawn, %d dropped by the renderer, %d.%02d a second\n", Seconds, Drawn,
               Dropped, Rate / 100, Rate % 100);

    } else {
        printf("  the renderer does not count pictures\n");
    }

    Check("Stop", IMediaControl_Stop(Control));
    printf("camtest: %s\n", Drawn > 0 ? "pictures were shown" : "NO picture was shown");
    return Drawn > 0 ? 0 : 1;
}
