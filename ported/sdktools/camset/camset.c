/*++

Module Name:

    camset.c

Abstract:

    Camera Settings: a window with the live picture of the video capture
    device and sliders for its saturation, brightness and contrast, which
    change the picture as they are moved. The values are the standard
    properties of a capture device (the property set of the video
    processing amplifier), set on the device's filter; the driver keeps
    them, so they hold for every program and after a restart. "Defaults"
    sets them back to 100, 0 and 100.

    camset [saturation=N] [brightness=N] [contrast=N]      sets values as it starts
    camset /shortcut        makes its entry in the Start menu of all users (All Programs) and ends

    The picture comes through DirectShow: the first video capture device,
    its output pin rendered into a child window. With no camera, or one
    that gives no picture, the window says so.

    The port's own (GAPS.md).

--*/

#define COBJMACROS
#include <windows.h>
#include <commctrl.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strmif.h>
#include <control.h>
#include <uuids.h>

#ifndef OATRUE
#define OATRUE                  (-1)
#define OAFALSE                 0
#endif

#define PICTURE_WIDTH           640
#define PICTURE_HEIGHT          480
#define MARGIN                  10
#define ROW_HEIGHT              32

#define ID_FIRST_SLIDER         100
#define ID_DEFAULTS             200

//
// The property set of the video processing amplifier and its properties
// (ksmedia.h), and what a property of it is set with: after the header of a
// property (a GUID, a number and flags: 24 bytes) the value, its flags and
// its capabilities.
//

static const GUID PropSetProcAmp = { 0xC6E13360, 0x30AC, 0x11d0, { 0xA1, 0x8C, 0x00, 0xA0, 0xC9, 0x11, 0x89, 0x56 } };

#define PROCAMP_BRIGHTNESS      0
#define PROCAMP_CONTRAST        1
#define PROCAMP_SATURATION      3
#define PROCAMP_MANUAL          2

typedef struct _PROCAMP {
    UCHAR Property[24];
    LONG Value;
    ULONG Flags;
    ULONG Capabilities;
    ULONG Padding;                      // the header is aligned to 8 bytes, and so is the whole
} PROCAMP;

typedef struct _SETTING {
    const char *Name;
    ULONG Property;
    LONG Minimum;
    LONG Maximum;
    LONG Default;
    HWND Slider;
    HWND Number;
} SETTING;

static SETTING Settings[] = {
    { "Saturation", PROCAMP_SATURATION, 0, 200, 100, NULL, NULL },
    { "Brightness", PROCAMP_BRIGHTNESS, -100, 100, 0, NULL, NULL },
    { "Contrast", PROCAMP_CONTRAST, 0, 200, 100, NULL, NULL }
};

#define SETTING_COUNT           (sizeof(Settings) / sizeof(Settings[0]))

static IGraphBuilder *Graph;
static IMediaControl *Control;
static IVideoWindow *Video;
static IBaseFilter *Camera;
static IKsPropertySet *Properties;
static HWND Picture;
static const char *Problem;
static const char *Arguments;

static BOOL
GetSetting(
    SETTING *Setting,
    LONG *Value
    )
{
    PROCAMP Data;
    DWORD Returned = 0;

    if (Properties == NULL) {
        return FALSE;
    }

    memset(&Data, 0, sizeof(Data));
    if (FAILED(IKsPropertySet_Get(Properties, &PropSetProcAmp, Setting->Property, &Data.Value,
                                  sizeof(Data) - 24, &Data, sizeof(Data), &Returned))) {

        return FALSE;
    }

    *Value = Data.Value;
    return TRUE;
}

static void
SetSetting(
    SETTING *Setting,
    LONG Value
    )
{
    PROCAMP Data;
    HRESULT Result;
    char Text[96];

    sprintf(Text, "%ld", Value);
    SetWindowText(Setting->Number, Text);
    if (Properties == NULL) {
        return;
    }

    memset(&Data, 0, sizeof(Data));
    Data.Value = Value;
    Data.Flags = PROCAMP_MANUAL;
    Result = IKsPropertySet_Set(Properties, &PropSetProcAmp, Setting->Property, &Data.Value, sizeof(Data) - 24, &Data,
                                sizeof(Data));

    if (FAILED(Result)) {
        sprintf(Text, "Camera Settings (the camera refused %s: 0x%08lX)", Setting->Name, (ULONG)Result);
        SetWindowText(GetParent(Setting->Slider), Text);
    }
}

static void
StartCamera(
    HWND Window
    )

/*++

Routine Description:

    Puts the first video capture device into a filter graph, renders its
    output pin into the picture window and runs the graph. What is wrong,
    if something is, is left in Problem.

--*/

{
    ICreateDevEnum *Devices = NULL;
    IEnumMoniker *Monikers = NULL;
    IMoniker *Moniker = NULL;
    IEnumPins *Pins = NULL;
    IPin *Pin;
    IPin *Output = NULL;
    PIN_DIRECTION Direction;
    ULONG Fetched;

    if (FAILED(CoCreateInstance(&CLSID_SystemDeviceEnum, NULL, CLSCTX_INPROC_SERVER, &IID_ICreateDevEnum,
                                (VOID **)&Devices)) ||
        ICreateDevEnum_CreateClassEnumerator(Devices, &CLSID_VideoInputDeviceCategory, &Monikers, 0) != S_OK ||
        Monikers == NULL || IEnumMoniker_Next(Monikers, 1, &Moniker, &Fetched) != S_OK) {

        Problem = "No camera was found.";
        return;
    }

    if (FAILED(IMoniker_BindToObject(Moniker, NULL, NULL, &IID_IBaseFilter, (VOID **)&Camera))) {
        Problem = "The camera does not open.";
        return;
    }

    IBaseFilter_QueryInterface(Camera, &IID_IKsPropertySet, (VOID **)&Properties);
    if (FAILED(CoCreateInstance(&CLSID_FilterGraph, NULL, CLSCTX_INPROC_SERVER, &IID_IGraphBuilder, (VOID **)&Graph)) ||
        FAILED(IGraphBuilder_AddFilter(Graph, Camera, L"Camera"))) {

        Problem = "DirectShow does not start.";
        return;
    }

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

    if (Output == NULL || FAILED(IGraphBuilder_Render(Graph, Output))) {
        Problem = "The camera's picture cannot be shown.";
        return;
    }

    //
    // The window of the renderer becomes a child of the picture window.
    //

    if (SUCCEEDED(IGraphBuilder_QueryInterface(Graph, &IID_IVideoWindow, (VOID **)&Video))) {
        IVideoWindow_put_Owner(Video, (OAHWND)Picture);
        IVideoWindow_put_WindowStyle(Video, WS_CHILD | WS_CLIPSIBLINGS);
        IVideoWindow_SetWindowPosition(Video, 0, 0, PICTURE_WIDTH, PICTURE_HEIGHT);
        IVideoWindow_put_Visible(Video, OATRUE);
    }

    IGraphBuilder_QueryInterface(Graph, &IID_IMediaControl, (VOID **)&Control);
    if (Control == NULL || FAILED(IMediaControl_Run(Control))) {
        Problem = "The camera does not start.";
    }
}

static void
StopCamera(
    void
    )
{
    if (Control != NULL) {
        IMediaControl_Stop(Control);
    }

    if (Video != NULL) {
        IVideoWindow_put_Visible(Video, OAFALSE);
        IVideoWindow_put_Owner(Video, 0);
        IVideoWindow_Release(Video);
        Video = NULL;
    }

    if (Control != NULL) {
        IMediaControl_Release(Control);
        Control = NULL;
    }

    if (Properties != NULL) {
        IKsPropertySet_Release(Properties);
        Properties = NULL;
    }

    if (Camera != NULL) {
        IBaseFilter_Release(Camera);
        Camera = NULL;
    }

    if (Graph != NULL) {
        IGraphBuilder_Release(Graph);
        Graph = NULL;
    }
}

static LRESULT CALLBACK
PictureProcedure(
    HWND Window,
    UINT Message,
    WPARAM First,
    LPARAM Second
    )
{
    PAINTSTRUCT Paint;
    RECT Area;
    HDC Context;

    if (Message == WM_PAINT) {
        Context = BeginPaint(Window, &Paint);
        GetClientRect(Window, &Area);
        FillRect(Context, &Area, (HBRUSH)GetStockObject(BLACK_BRUSH));
        if (Problem != NULL) {
            SetTextColor(Context, RGB(255, 255, 255));
            SetBkMode(Context, TRANSPARENT);
            DrawText(Context, Problem, -1, &Area, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }

        EndPaint(Window, &Paint);
        return 0;
    }

    return DefWindowProc(Window, Message, First, Second);
}

static LRESULT CALLBACK
WindowProcedure(
    HWND Window,
    UINT Message,
    WPARAM First,
    LPARAM Second
    )
{
    HINSTANCE Instance = (HINSTANCE)GetWindowLongPtr(Window, GWLP_HINSTANCE);
    HFONT Font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    HWND Child;
    ULONG Index;
    LONG Value;
    int Top;

    switch (Message) {
    case WM_CREATE:
        Picture = CreateWindowEx(WS_EX_CLIENTEDGE, "CamSetPicture", "", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, MARGIN,
                                 MARGIN, PICTURE_WIDTH + 4, PICTURE_HEIGHT + 4, Window, NULL, Instance, NULL);

        StartCamera(Window);
        Top = MARGIN + PICTURE_HEIGHT + 4 + MARGIN;
        for (Index = 0; Index < SETTING_COUNT; Index += 1) {
            Child = CreateWindow("STATIC", Settings[Index].Name, WS_CHILD | WS_VISIBLE, MARGIN, Top + 6, 80, 20, Window,
                                 NULL, Instance, NULL);

            SendMessage(Child, WM_SETFONT, (WPARAM)Font, TRUE);
            Settings[Index].Slider = CreateWindow(TRACKBAR_CLASS, "", WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBS_HORZ | TBS_AUTOTICKS,
                                                  MARGIN + 85, Top, 420, 28, Window,
                                                  (HMENU)(ULONG_PTR)(ID_FIRST_SLIDER + Index), Instance, NULL);

            Settings[Index].Number = CreateWindow("STATIC", "", WS_CHILD | WS_VISIBLE | SS_RIGHT, MARGIN + 510, Top + 6, 40,
                                                  20, Window, NULL, Instance, NULL);

            SendMessage(Settings[Index].Number, WM_SETFONT, (WPARAM)Font, TRUE);
            SendMessage(Settings[Index].Slider, TBM_SETRANGEMIN, FALSE, Settings[Index].Minimum);
            SendMessage(Settings[Index].Slider, TBM_SETRANGEMAX, FALSE, Settings[Index].Maximum);
            SendMessage(Settings[Index].Slider, TBM_SETTICFREQ, 25, 0);
            SendMessage(Settings[Index].Slider, TBM_SETPAGESIZE, 0, 10);
            Value = Settings[Index].Default;
            if (!GetSetting(&Settings[Index], &Value)) {
                EnableWindow(Settings[Index].Slider, FALSE);
            }

            //
            // A value named on the command line, as "saturation=85" (the name in small letters).
            //

            if (Arguments != NULL) {
                char Key[32];
                const char *Found;

                sprintf(Key, "%s=", Settings[Index].Name);
                Key[0] = (char)(Key[0] + 'a' - 'A');
                Found = strstr(Arguments, Key);
                if (Found != NULL) {
                    Value = atol(Found + strlen(Key));
                    if (Value < Settings[Index].Minimum) {
                        Value = Settings[Index].Minimum;
                    }

                    if (Value > Settings[Index].Maximum) {
                        Value = Settings[Index].Maximum;
                    }
                }
            }

            SendMessage(Settings[Index].Slider, TBM_SETPOS, TRUE, Value);
            SetSetting(&Settings[Index], Value);
            Top += ROW_HEIGHT;
        }

        Child = CreateWindow("BUTTON", "&Defaults", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                             MARGIN + PICTURE_WIDTH + 4 - 80, Top - ROW_HEIGHT * 2, 80, 26, Window, (HMENU)ID_DEFAULTS,
                             Instance, NULL);

        SendMessage(Child, WM_SETFONT, (WPARAM)Font, TRUE);
        return 0;

    case WM_HSCROLL:
        for (Index = 0; Index < SETTING_COUNT; Index += 1) {
            if ((HWND)Second == Settings[Index].Slider) {
                SetSetting(&Settings[Index], (LONG)SendMessage(Settings[Index].Slider, TBM_GETPOS, 0, 0));
            }
        }

        return 0;

    case WM_COMMAND:
        if (LOWORD(First) == ID_DEFAULTS) {
            for (Index = 0; Index < SETTING_COUNT; Index += 1) {
                SendMessage(Settings[Index].Slider, TBM_SETPOS, TRUE, Settings[Index].Default);
                SetSetting(&Settings[Index], Settings[Index].Default);
            }
        }

        return 0;

    case WM_DESTROY:
        StopCamera();
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProc(Window, Message, First, Second);
}

static int
MakeShortcut(
    void
    )

/*++

Routine Description:

    Makes the entry "Camera Settings" in the programs of the Start menu of
    all users: a link to this program.

--*/

{
    IShellLinkA *Link = NULL;
    IPersistFile *File = NULL;
    char Program[MAX_PATH];
    char Folder[MAX_PATH];
    WCHAR Path[MAX_PATH];
    HRESULT Result;

    GetModuleFileName(NULL, Program, sizeof(Program));
    if (!SHGetSpecialFolderPathA(NULL, Folder, CSIDL_COMMON_PROGRAMS, TRUE)) {
        return 1;
    }

    lstrcat(Folder, "\\Camera Settings.lnk");
    Result = CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkA, (VOID **)&Link);
    if (SUCCEEDED(Result)) {
        IShellLinkA_SetPath(Link, Program);
        IShellLinkA_SetDescription(Link, "The camera's picture, with its colour, brightness and contrast");
        IShellLinkA_SetIconLocation(Link, Program, 0);
        Result = IShellLinkA_QueryInterface(Link, &IID_IPersistFile, (VOID **)&File);
        if (SUCCEEDED(Result)) {
            MultiByteToWideChar(CP_ACP, 0, Folder, -1, Path, MAX_PATH);
            Result = IPersistFile_Save(File, Path, TRUE);
            IPersistFile_Release(File);
        }

        IShellLinkA_Release(Link);
    }

    return SUCCEEDED(Result) ? 0 : 1;
}

int WINAPI
WinMain(
    HINSTANCE Instance,
    HINSTANCE Previous,
    LPSTR CommandLine,
    int Show
    )
{
    INITCOMMONCONTROLSEX Controls;
    WNDCLASS Class;
    RECT Area;
    RECT Work;
    HWND Window;
    MSG Message;
    int Width;
    int Height;
    int Left;
    int Top;

    Arguments = CommandLine;
    CoInitialize(NULL);
    if (strstr(CommandLine, "/shortcut") != NULL) {
        return MakeShortcut();
    }

    Controls.dwSize = sizeof(Controls);
    Controls.dwICC = ICC_BAR_CLASSES;
    InitCommonControlsEx(&Controls);
    memset(&Class, 0, sizeof(Class));
    Class.lpfnWndProc = PictureProcedure;
    Class.hInstance = Instance;
    Class.hCursor = LoadCursor(NULL, IDC_ARROW);
    Class.lpszClassName = "CamSetPicture";
    RegisterClass(&Class);
    Class.lpfnWndProc = WindowProcedure;
    Class.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    Class.hIcon = LoadIcon(Instance, MAKEINTRESOURCE(1));
    Class.lpszClassName = "CamSetWindow";
    RegisterClass(&Class);
    Area.left = 0;
    Area.top = 0;
    Area.right = MARGIN + PICTURE_WIDTH + 4 + MARGIN;
    Area.bottom = MARGIN + PICTURE_HEIGHT + 4 + MARGIN + ROW_HEIGHT * SETTING_COUNT + MARGIN;
    AdjustWindowRect(&Area, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE);
    //
    // In the middle of the screen's work area, and with its top on it where it is too high for it.
    //

    Width = Area.right - Area.left;
    Height = Area.bottom - Area.top;
    SystemParametersInfo(SPI_GETWORKAREA, 0, &Work, 0);
    Left = Work.left + ((Work.right - Work.left) - Width) / 2;
    Top = Work.top + ((Work.bottom - Work.top) - Height) / 2;
    if (Left < Work.left) {
        Left = Work.left;
    }

    if (Top < Work.top) {
        Top = Work.top;
    }

    Window = CreateWindow("CamSetWindow", "Camera Settings", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                          Left, Top, Width, Height, NULL, NULL, Instance, NULL);

    if (Window == NULL) {
        return 1;
    }

    ShowWindow(Window, Show);
    SetFocus(Settings[0].Slider);
    while (GetMessage(&Message, NULL, 0, 0) > 0) {
        if (!IsDialogMessage(Window, &Message)) {
            TranslateMessage(&Message);
            DispatchMessage(&Message);
        }
    }

    CoUninitialize();
    return 0;
}
