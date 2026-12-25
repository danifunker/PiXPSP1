/*++

Module Name:

    pixptemp.c

Abstract:

    Sensors: the temperatures of the board and the speed of its fan, as the
    sensor driver of the port reads them (drivers\pixptherm, \\.\PixpTherm),
    each with its present value and a graph of its own.

    A reading is taken every two seconds while the program runs and kept in
    memory, up to a week of them for each sensor (the oldest go first); none
    is written to disk, so the graphs begin when the program is started. A
    graph always shows all that has been kept: its time axis grows from the
    first minutes to the week, and its value axis fits what was read, so an
    hour of small changes fills the height as a week of large ones does.

    The system menu of the window has "Log readings to a file": off until
    chosen, remembered for the user; the file is Sensors.csv in My Documents.

    pixptemp /shortcut      makes its entry in the Start menu of all users
                            (All Programs, "Sensors") and ends: setup has it
                            run at the first logon of an administrator

    The port's own.

--*/

#define COBJMACROS
#include <windows.h>
#include <winioctl.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include "pixptherm.h"

#define SAMPLE_MILLISECONDS     2000
#define MAXIMUM_SAMPLES         (7 * 24 * 60 * 60 * 1000 / SAMPLE_MILLISECONDS)
#define NO_READING              0x7FFFFFFF
#define TIMER_ID                1

//
// What is kept of one sensor: a ring of its readings.
//

typedef struct _HISTORY {
    ULONG Kind;
    WCHAR Name[PIXPTHERM_NAME_LENGTH];
    LONG *Sample;
    ULONG First;
    ULONG Count;
    LONG Last;
} HISTORY;

static HANDLE Driver = INVALID_HANDLE_VALUE;
static HISTORY History[PIXPTHERM_MAXIMUM_SENSORS];
static ULONG SensorCount;
static HFONT TextFont;
static HFONT ValueFont;

//
// Logging to a file: off unless the user turns it on (the system menu of the
// window, "Log readings to a file"), and remembered for the user. The file
// is Sensors.csv in My Documents: a line for each reading, the time and
// then each sensor (degrees Celsius, or revolutions a minute), which a
// spreadsheet opens. Lines are added to what the file holds.
//

#define IDM_LOG                 0x1010
#define SETTINGS_KEY            L"Software\\PiXP\\Sensors"
#define SETTINGS_LOG            L"LogToFile"

static BOOL Logging;
static HANDLE LogFile = INVALID_HANDLE_VALUE;
static WCHAR LogPath[MAX_PATH];

static VOID
LogText (
    const CHAR *Text
    )
{
    DWORD Written;

    if (LogFile != INVALID_HANDLE_VALUE) {
        WriteFile(LogFile, Text, lstrlenA(Text), &Written, NULL);
    }
}

static VOID
StopLog (
    VOID
    )
{
    if (LogFile != INVALID_HANDLE_VALUE) {
        CloseHandle(LogFile);
        LogFile = INVALID_HANDLE_VALUE;
    }
}

static BOOL
StartLog (
    VOID
    )
{
    CHAR Line[64 + PIXPTHERM_MAXIMUM_SENSORS * (PIXPTHERM_NAME_LENGTH + 8)];
    CHAR Name[PIXPTHERM_NAME_LENGTH * 2];
    ULONG Index;
    BOOL Fresh;

    StopLog();
    if (FAILED(SHGetFolderPathW(NULL, CSIDL_PERSONAL | CSIDL_FLAG_CREATE, NULL, SHGFP_TYPE_CURRENT, LogPath)) ||
        lstrlenW(LogPath) > MAX_PATH - 16) {
        return FALSE;
    }

    lstrcatW(LogPath, L"\\Sensors.csv");
    LogFile = CreateFileW(LogPath, GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (LogFile == INVALID_HANDLE_VALUE) {
        return FALSE;
    }

    Fresh = (BOOL)(GetLastError() != ERROR_ALREADY_EXISTS || GetFileSize(LogFile, NULL) == 0);
    SetFilePointer(LogFile, 0, NULL, FILE_END);
    if (Fresh) {
        lstrcpyA(Line, "Time");
        for (Index = 0; Index < SensorCount; Index += 1) {
            Name[0] = 0;
            WideCharToMultiByte(CP_ACP, 0, History[Index].Name, -1, Name, sizeof(Name), NULL, NULL);
            lstrcatA(Line, ",\"");
            lstrcatA(Line, Name);
            lstrcatA(Line, History[Index].Kind == PIXPTHERM_FAN_SPEED ? " (RPM)\"" : " (C)\"");
        }
        lstrcatA(Line, "\r\n");
        LogText(Line);
    }

    return TRUE;
}

static VOID
LogReading (
    VOID
    )
{
    CHAR Line[64 + PIXPTHERM_MAXIMUM_SENSORS * 16];
    CHAR Value[16];
    SYSTEMTIME Now;
    ULONG Index;

    if (LogFile == INVALID_HANDLE_VALUE) {
        return;
    }

    GetLocalTime(&Now);
    sprintf(Line, "%04u-%02u-%02u %02u:%02u:%02u", Now.wYear, Now.wMonth, Now.wDay, Now.wHour, Now.wMinute, Now.wSecond);
    for (Index = 0; Index < SensorCount; Index += 1) {
        LONG Last = History[Index].Last;

        if (Last == NO_READING) {
            lstrcpyA(Value, ",");
        } else if (History[Index].Kind == PIXPTHERM_FAN_SPEED) {
            sprintf(Value, ",%ld", Last);
        } else {
            sprintf(Value, ",%s%ld.%ld", Last < 0 ? "-" : "", labs(Last) / 1000, (labs(Last) % 1000) / 100);
        }
        lstrcatA(Line, Value);
    }
    lstrcatA(Line, "\r\n");
    LogText(Line);
}

static BOOL
ReadLogSetting (
    VOID
    )
{
    HKEY Key;
    DWORD Value = 0, Size = sizeof(Value), Type;

    if (RegOpenKeyExW(HKEY_CURRENT_USER, SETTINGS_KEY, 0, KEY_READ, &Key) != ERROR_SUCCESS) {
        return FALSE;
    }

    if (RegQueryValueExW(Key, SETTINGS_LOG, NULL, &Type, (BYTE *)&Value, &Size) != ERROR_SUCCESS || Type != REG_DWORD) {
        Value = 0;
    }

    RegCloseKey(Key);
    return (BOOL)(Value != 0);
}

static VOID
SetLogging (
    HWND Window,
    BOOL On,
    BOOL Remember
    )
{
    WCHAR Title[MAX_PATH + 40];
    HKEY Key;
    DWORD Value;

    Logging = (BOOL)(On && StartLog());
    if (!Logging) {
        StopLog();
        if (On) {
            MessageBoxW(Window, L"The file Sensors.csv in My Documents could not be opened. Readings are not logged.",
                        L"Sensors", MB_OK | MB_ICONWARNING);
        }
    }

    CheckMenuItem(GetSystemMenu(Window, FALSE), IDM_LOG, MF_BYCOMMAND | (Logging ? MF_CHECKED : MF_UNCHECKED));
    if (Logging) {
        _snwprintf(Title, sizeof(Title) / sizeof(Title[0]), L"Sensors - logging to %s", LogPath);
        Title[sizeof(Title) / sizeof(Title[0]) - 1] = 0;
        SetWindowTextW(Window, Title);
    } else {
        SetWindowTextW(Window, L"Sensors");
    }

    if (Remember &&
        RegCreateKeyExW(HKEY_CURRENT_USER, SETTINGS_KEY, 0, NULL, 0, KEY_WRITE, NULL, &Key, NULL) == ERROR_SUCCESS) {
        Value = Logging ? 1 : 0;
        RegSetValueExW(Key, SETTINGS_LOG, 0, REG_DWORD, (const BYTE *)&Value, sizeof(Value));
        RegCloseKey(Key);
    }
}

static LONG
SampleAt (
    HISTORY *Sensor,
    ULONG Index
    )
{
    return Sensor->Sample[(Sensor->First + Index) % MAXIMUM_SAMPLES];
}

static VOID
TakeReading (
    VOID
    )
{
    PIXPTHERM_READING Reading;
    DWORD Returned;
    ULONG Index;

    if (Driver == INVALID_HANDLE_VALUE ||
        !DeviceIoControl(Driver, IOCTL_PIXPTHERM_READ, NULL, 0, &Reading, sizeof(Reading), &Returned, NULL) ||
        Returned < sizeof(Reading)) {
        return;
    }

    if (Reading.Count > PIXPTHERM_MAXIMUM_SENSORS) {
        Reading.Count = PIXPTHERM_MAXIMUM_SENSORS;
    }

    for (Index = 0; Index < Reading.Count; Index += 1) {
        HISTORY *Sensor = &History[Index];
        LONG Value = Reading.Sensor[Index].Valid ? Reading.Sensor[Index].Value : NO_READING;

        if (Sensor->Sample == NULL) {

            //
            // (the pages of the ring are taken as they are written)
            //

            Sensor->Sample = VirtualAlloc(NULL, MAXIMUM_SAMPLES * sizeof(LONG), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (Sensor->Sample == NULL) {
                continue;
            }

            Sensor->Kind = Reading.Sensor[Index].Kind;
            lstrcpynW(Sensor->Name, Reading.Sensor[Index].Name, PIXPTHERM_NAME_LENGTH);
        }

        if (Sensor->Count < MAXIMUM_SAMPLES) {
            Sensor->Sample[(Sensor->First + Sensor->Count) % MAXIMUM_SAMPLES] = Value;
            Sensor->Count += 1;
        } else {
            Sensor->Sample[Sensor->First] = Value;
            Sensor->First = (Sensor->First + 1) % MAXIMUM_SAMPLES;
        }

        Sensor->Last = Value;
    }

    SensorCount = Reading.Count;
}

static VOID
FormatValue (
    ULONG Kind,
    LONG Value,
    WCHAR *Text,
    int Length
    )
{
    if (Value == NO_READING) {
        lstrcpynW(Text, L"no reading", Length);
    } else if (Kind == PIXPTHERM_FAN_SPEED) {
        _snwprintf(Text, Length, L"%ld RPM", Value);
    } else {
        _snwprintf(Text, Length, L"%ld.%ld \x00B0""C", Value / 1000, (labs(Value) % 1000) / 100);
    }

    Text[Length - 1] = 0;
}

static VOID
FormatSpan (
    ULONG Seconds,
    WCHAR *Text,
    int Length
    )
{
    if (Seconds < 120) {
        _snwprintf(Text, Length, L"%lu s ago", Seconds);
    } else if (Seconds < 2 * 60 * 60) {
        _snwprintf(Text, Length, L"%lu min ago", Seconds / 60);
    } else if (Seconds < 2 * 24 * 60 * 60) {
        _snwprintf(Text, Length, L"%lu.%lu h ago", Seconds / 3600, (Seconds % 3600) / 360);
    } else {
        _snwprintf(Text, Length, L"%lu.%lu days ago", Seconds / 86400, (Seconds % 86400) / 8640);
    }

    Text[Length - 1] = 0;
}

static LONG
NiceStep (
    LONG Range
    )

/*++

Routine Description:

    The distance between the lines of a value axis that is to show Range
    with about four of them: 1, 2 or 5 times a power of ten.

--*/

{
    LONG Step = 1;

    while (Step * 10 < Range / 4) {
        Step *= 10;
    }

    if (Step * 5 < Range / 4) {
        return Step * 5;
    }

    if (Step * 2 < Range / 4) {
        return Step * 2;
    }

    return Step;
}

static VOID
DrawSensor (
    HDC Dc,
    HISTORY *Sensor,
    RECT *Area
    )
{
    RECT Graph;
    WCHAR Text[64];
    WCHAR Value[32];
    LONG Low = 0x7FFFFFFF;
    LONG High = (LONG)0x80000000;
    LONG Step;
    LONG Line;
    LONG Unit = Sensor->Kind == PIXPTHERM_FAN_SPEED ? 1 : 1000;
    ULONG Index;
    int Width;
    int Height;
    int X;
    HPEN GridPen = CreatePen(PS_SOLID, 1, RGB(214, 223, 247));
    HPEN LinePen = CreatePen(PS_SOLID, 2, Sensor->Kind == PIXPTHERM_FAN_SPEED ? RGB(0, 128, 64) : RGB(200, 60, 20));
    HPEN OldPen;
    HFONT OldFont;
    BOOL Started = FALSE;

    //
    // The heading: the name, and the present value large at the right.
    //

    SetBkMode(Dc, TRANSPARENT);
    OldFont = SelectObject(Dc, TextFont);
    SetTextColor(Dc, RGB(0, 0, 0));
    TextOutW(Dc, Area->left + 8, Area->top + 6, Sensor->Name, lstrlenW(Sensor->Name));
    FormatValue(Sensor->Kind, Sensor->Last, Value, 32);
    SelectObject(Dc, ValueFont);
    SetTextAlign(Dc, TA_RIGHT | TA_TOP);
    TextOutW(Dc, Area->right - 8, Area->top + 2, Value, lstrlenW(Value));
    SetTextAlign(Dc, TA_LEFT | TA_TOP);
    SelectObject(Dc, TextFont);

    Graph.left = Area->left + 56;
    Graph.right = Area->right - 8;
    Graph.top = Area->top + 30;
    Graph.bottom = Area->bottom - 22;
    Width = Graph.right - Graph.left;
    Height = Graph.bottom - Graph.top;
    if (Width < 20 || Height < 20) {
        goto Done;
    }

    FillRect(Dc, &Graph, GetStockObject(WHITE_BRUSH));

    //
    // The value axis: what was read, a little room above and below, lines
    // at round values.
    //

    for (Index = 0; Index < Sensor->Count; Index += 1) {
        LONG Sample = SampleAt(Sensor, Index);

        if (Sample == NO_READING) {
            continue;
        }

        if (Sample < Low) {
            Low = Sample;
        }

        if (Sample > High) {
            High = Sample;
        }
    }

    if (Low > High) {
        SetTextColor(Dc, RGB(128, 128, 128));
        TextOutW(Dc, Graph.left + 8, Graph.top + 8, L"No reading yet", 14);
        goto Frame;
    }

    if (High - Low < 4 * Unit) {
        LONG Middle = (High + Low) / 2;

        Low = Middle - 2 * Unit;
        High = Middle + 2 * Unit;
    }

    Step = NiceStep(High - Low);
    if (Step < Unit) {
        Step = Unit;
    }

    Low = (Low >= 0 ? Low / Step : -((-Low + Step - 1) / Step)) * Step;
    High = ((High + Step - 1) / Step) * Step;
    if (Sensor->Kind == PIXPTHERM_FAN_SPEED && Low < 0) {
        Low = 0;
    }

    OldPen = SelectObject(Dc, GridPen);
    SetTextColor(Dc, RGB(96, 96, 96));
    SetTextAlign(Dc, TA_RIGHT | TA_TOP);
    for (Line = Low; Line <= High; Line += Step) {
        int Y = Graph.bottom - (int)(((LONGLONG)(Line - Low) * Height) / (High - Low));

        MoveToEx(Dc, Graph.left, Y, NULL);
        LineTo(Dc, Graph.right, Y);
        _snwprintf(Text, 64, L"%ld", Line / Unit);
        TextOutW(Dc, Graph.left - 6, Y - 7, Text, lstrlenW(Text));
    }

    SetTextAlign(Dc, TA_LEFT | TA_TOP);

    //
    // The readings, all of them across the width: where several fall on
    // one column, its line runs from the lowest to the highest of them.
    //

    SelectObject(Dc, LinePen);
    for (X = 0; X < Width; X += 1) {
        ULONG From = (ULONG)(((ULONGLONG)X * Sensor->Count) / Width);
        ULONG To = (ULONG)(((ULONGLONG)(X + 1) * Sensor->Count) / Width);
        LONG ColumnLow = 0x7FFFFFFF;
        LONG ColumnHigh = (LONG)0x80000000;
        int YLow;
        int YHigh;

        if (To == From) {
            if (Sensor->Count >= (ULONG)Width || From >= Sensor->Count) {
                continue;
            }

            //
            // (fewer readings than columns: a reading at the first column
            // of its share of the width, joined by lines)
            //

            if (X != 0 && (ULONG)(((ULONGLONG)(X - 1) * Sensor->Count) / Width) == From) {
                continue;
            }

            To = From + 1;
        }

        for (Index = From; Index < To && Index < Sensor->Count; Index += 1) {
            LONG Sample = SampleAt(Sensor, Index);

            if (Sample == NO_READING) {
                continue;
            }

            if (Sample < ColumnLow) {
                ColumnLow = Sample;
            }

            if (Sample > ColumnHigh) {
                ColumnHigh = Sample;
            }
        }

        if (ColumnLow > ColumnHigh) {
            Started = FALSE;
            continue;
        }

        YLow = Graph.bottom - (int)(((LONGLONG)(ColumnLow - Low) * Height) / (High - Low));
        YHigh = Graph.bottom - (int)(((LONGLONG)(ColumnHigh - Low) * Height) / (High - Low));
        if (!Started) {
            MoveToEx(Dc, Graph.left + X, YLow, NULL);
            Started = TRUE;
        } else {
            LineTo(Dc, Graph.left + X, YLow);
        }

        if (YHigh != YLow) {
            LineTo(Dc, Graph.left + X, YHigh);
        }
    }

    SelectObject(Dc, OldPen);

    //
    // The time axis: from the first reading kept to now.
    //

    SetTextColor(Dc, RGB(96, 96, 96));
    FormatSpan((ULONG)(((ULONGLONG)Sensor->Count * SAMPLE_MILLISECONDS) / 1000), Text, 64);
    TextOutW(Dc, Graph.left, Graph.bottom + 3, Text, lstrlenW(Text));
    SetTextAlign(Dc, TA_RIGHT | TA_TOP);
    TextOutW(Dc, Graph.right, Graph.bottom + 3, L"now", 3);
    SetTextAlign(Dc, TA_LEFT | TA_TOP);

Frame:
    FrameRect(Dc, &Graph, GetStockObject(GRAY_BRUSH));

Done:
    SelectObject(Dc, OldFont);
    DeleteObject(GridPen);
    DeleteObject(LinePen);
}

static VOID
Paint (
    HWND Window
    )
{
    PAINTSTRUCT Ps;
    HDC WindowDc = BeginPaint(Window, &Ps);
    RECT Client;
    HDC Dc;
    HBITMAP Bitmap;
    HBITMAP OldBitmap;
    ULONG Index;

    GetClientRect(Window, &Client);
    Dc = CreateCompatibleDC(WindowDc);
    Bitmap = CreateCompatibleBitmap(WindowDc, Client.right, Client.bottom);
    OldBitmap = SelectObject(Dc, Bitmap);
    FillRect(Dc, &Client, GetSysColorBrush(COLOR_BTNFACE));

    if (SensorCount == 0) {
        const WCHAR *Message = Driver == INVALID_HANDLE_VALUE ?
            L"The sensor driver (pixptherm) is not running." :
            L"This machine has no temperature sensor or fan the driver can read.";

        SelectObject(Dc, TextFont);
        SetBkMode(Dc, TRANSPARENT);
        TextOutW(Dc, 12, 12, Message, lstrlenW(Message));
    } else {
        for (Index = 0; Index < SensorCount; Index += 1) {
            RECT Area;

            Area.left = 0;
            Area.right = Client.right;
            Area.top = (LONG)((Client.bottom * Index) / SensorCount);
            Area.bottom = (LONG)((Client.bottom * (Index + 1)) / SensorCount);
            if (History[Index].Sample != NULL) {
                DrawSensor(Dc, &History[Index], &Area);
            }
        }
    }

    BitBlt(WindowDc, 0, 0, Client.right, Client.bottom, Dc, 0, 0, SRCCOPY);
    SelectObject(Dc, OldBitmap);
    DeleteObject(Bitmap);
    DeleteDC(Dc);
    EndPaint(Window, &Ps);
}

static LRESULT CALLBACK
WindowProc (
    HWND Window,
    UINT Message,
    WPARAM WParam,
    LPARAM LParam
    )
{
    switch (Message) {
    case WM_CREATE:
        AppendMenuW(GetSystemMenu(Window, FALSE), MF_SEPARATOR, 0, NULL);
        AppendMenuW(GetSystemMenu(Window, FALSE), MF_STRING, IDM_LOG, L"&Log readings to a file");
        if (ReadLogSetting()) {
            SetLogging(Window, TRUE, FALSE);
        }
        SetTimer(Window, TIMER_ID, SAMPLE_MILLISECONDS, NULL);
        return 0;

    case WM_SYSCOMMAND:
        if ((WParam & 0xFFF0) == IDM_LOG) {
            SetLogging(Window, !Logging, TRUE);
            return 0;
        }
        break;

    case WM_TIMER:
        TakeReading();
        LogReading();
        InvalidateRect(Window, NULL, FALSE);
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT:
        Paint(Window);
        return 0;

    case WM_GETMINMAXINFO:
        ((MINMAXINFO *)LParam)->ptMinTrackSize.x = 320;
        ((MINMAXINFO *)LParam)->ptMinTrackSize.y = 200;
        return 0;

    case WM_DESTROY:
        KillTimer(Window, TIMER_ID);
        StopLog();
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcW(Window, Message, WParam, LParam);
}

static int
MakeShortcut (
    VOID
    )

/*++

Routine Description:

    Makes the entry "Sensors" in the programs of the Start menu of all
    users: a link to this program (as camset.exe makes its own).

--*/

{
    IShellLinkW *Link = NULL;
    IPersistFile *File = NULL;
    WCHAR Program[MAX_PATH];
    WCHAR Folder[MAX_PATH];
    HRESULT Result;

    GetModuleFileNameW(NULL, Program, MAX_PATH);
    if (!SHGetSpecialFolderPathW(NULL, Folder, CSIDL_COMMON_PROGRAMS, TRUE)) {
        return 1;
    }

    lstrcatW(Folder, L"\\Sensors.lnk");
    CoInitialize(NULL);
    Result = CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (VOID **)&Link);
    if (SUCCEEDED(Result)) {
        IShellLinkW_SetPath(Link, Program);
        IShellLinkW_SetDescription(Link, L"The temperatures of the board and the speed of its fan");
        Result = IShellLinkW_QueryInterface(Link, &IID_IPersistFile, (VOID **)&File);
        if (SUCCEEDED(Result)) {
            Result = IPersistFile_Save(File, Folder, TRUE);
            IPersistFile_Release(File);
        }

        IShellLinkW_Release(Link);
    }

    CoUninitialize();
    return SUCCEEDED(Result) ? 0 : 1;
}

int WINAPI
WinMain (
    HINSTANCE Instance,
    HINSTANCE Previous,
    LPSTR CommandLine,
    int Show
    )
{
    WNDCLASSW Class;
    HWND Window;
    MSG Message;
    RECT Work;
    NONCLIENTMETRICSW Metrics;
    int Width = 560;
    int Height;

    UNREFERENCED_PARAMETER(Previous);

    if (strstr(CommandLine, "/shortcut") != NULL) {
        return MakeShortcut();
    }

    Driver = CreateFileA(PIXPTHERM_WIN32_NAME, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                         0, NULL);
    TakeReading();

    Metrics.cbSize = sizeof(Metrics);
    SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(Metrics), &Metrics, 0);
    TextFont = CreateFontIndirectW(&Metrics.lfMessageFont);
    Metrics.lfMessageFont.lfHeight = Metrics.lfMessageFont.lfHeight * 3 / 2;
    Metrics.lfMessageFont.lfWeight = FW_BOLD;
    ValueFont = CreateFontIndirectW(&Metrics.lfMessageFont);

    ZeroMemory(&Class, sizeof(Class));
    Class.lpfnWndProc = WindowProc;
    Class.hInstance = Instance;
    Class.hIcon = LoadIconW(Instance, MAKEINTRESOURCEW(1));
    Class.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    Class.lpszClassName = L"PixpSensors";
    RegisterClassW(&Class);

    //
    // A panel of 170 pixels for each sensor, in the middle of the work area.
    //

    Height = 40 + 170 * (int)(SensorCount == 0 ? 1 : SensorCount);
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &Work, 0);
    if (Height > Work.bottom - Work.top) {
        Height = Work.bottom - Work.top;
    }

    Window = CreateWindowW(L"PixpSensors", L"Sensors", WS_OVERLAPPEDWINDOW,
                           Work.left + (Work.right - Work.left - Width) / 2,
                           Work.top + (Work.bottom - Work.top - Height) / 2, Width, Height, NULL, NULL, Instance, NULL);
    if (Window == NULL) {
        return 1;
    }

    ShowWindow(Window, Show);
    UpdateWindow(Window);
    while (GetMessageW(&Message, NULL, 0, 0) > 0) {
        TranslateMessage(&Message);
        DispatchMessageW(&Message);
    }

    return 0;
}
