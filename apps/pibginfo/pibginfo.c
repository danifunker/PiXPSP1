/*++

Module Name:

    pibginfo.c

Abstract:

    Desktop information: writes what the machine is (computer, user, system,
    processors, memory, addresses, disks, the time it started) on the desktop
    wallpaper, in the manner of the tools that do so on other systems.

    One C file on the Win32 of Windows NT 4.0 and nothing later (ANSI entry
    points, Windows Sockets 1.1, no C run-time beyond what the compiler
    inlines), so that it builds with the compilers of every machine NT ran
    on (MIPS, Alpha, PowerPC, x86) and of those it runs on today (ARM,
    ARM64).

    It draws a bitmap the size of the screen: the wallpaper of the user (a
    .bmp: stretched, tiled or centered as the desktop has it) or, with none,
    the colour of the desktop; then the text, in a corner. The bitmap is
    saved in the Windows directory of the user's profile (or the Windows
    directory) as pibginfo.bmp and made the wallpaper. The wallpaper it found
    is remembered under HKEY_CURRENT_USER\Software\PiBGInfo, so that a second
    run draws on the original and /restore puts it back.

    Usage:  pibginfo [/tl | /tr | /bl | /br] [/restore]

        /tl /tr /bl /br     the corner of the text (the top right by default)
        /restore            the wallpaper as it was, and nothing drawn

    What it shows is set in PiBGInfo.ini, beside the program or in the
    Windows directory (without one: every item, top right, Tahoma):

        [Options]
        Corner=tr               tl, tr, bl or br
        Font=Tahoma
        Size=9                  points
        Colour=FFFFFF           the text, RRGGBB
        Shadow=000000           behind it

        [Lines]                 the lines, in this order: Label=item
        Computer=computer       items: computer user machine system processors
        Owner=%USERNAME% at home    memory display address disks started; anything
        Disk=disks              else is text, its environment variables expanded

Environment:

    Win32, Windows NT 4.0 and later.

--*/

#include <windows.h>
#include <winsock.h>

#define KEY_NAME "Software\\PiBGInfo"
#define DESKTOP_KEY "Control Panel\\Desktop"
#define MAX_LINES 24
#define MARGIN 24

typedef struct _INFO_LINE {
    CHAR Label[32];
    CHAR Value[160];
} INFO_LINE;

static INFO_LINE Lines[MAX_LINES];
static int LineCount;

static
VOID
AddLine (
    LPCSTR Label,
    LPCSTR Value
    )
{
    if (LineCount < MAX_LINES && Value != NULL && Value[0] != 0) {
        lstrcpynA(Lines[LineCount].Label, Label, sizeof(Lines[0].Label));
        lstrcpynA(Lines[LineCount].Value, Value, sizeof(Lines[0].Value));
        LineCount += 1;
    }
}

static
BOOL
ReadString (
    HKEY Root,
    LPCSTR Key,
    LPCSTR Name,
    LPSTR Buffer,
    DWORD Size
    )
{
    HKEY Handle;
    DWORD Type;
    DWORD Length = Size;
    LONG Error;

    Buffer[0] = 0;
    if (RegOpenKeyExA(Root, Key, 0, KEY_READ, &Handle) != ERROR_SUCCESS) {
        return FALSE;
    }

    Error = RegQueryValueExA(Handle, Name, NULL, &Type, (LPBYTE)Buffer, &Length);
    RegCloseKey(Handle);
    if (Error != ERROR_SUCCESS || (Type != REG_SZ && Type != REG_EXPAND_SZ)) {
        Buffer[0] = 0;
        return FALSE;
    }

    Buffer[Size - 1] = 0;
    return TRUE;
}

static
BOOL
ReadDword (
    HKEY Root,
    LPCSTR Key,
    LPCSTR Name,
    DWORD *Value
    )
{
    HKEY Handle;
    DWORD Type;
    DWORD Length = sizeof(DWORD);
    LONG Error;

    if (RegOpenKeyExA(Root, Key, 0, KEY_READ, &Handle) != ERROR_SUCCESS) {
        return FALSE;
    }

    Error = RegQueryValueExA(Handle, Name, NULL, &Type, (LPBYTE)Value, &Length);
    RegCloseKey(Handle);
    return (BOOL)(Error == ERROR_SUCCESS && Type == REG_DWORD);
}

static
VOID
WriteString (
    LPCSTR Name,
    LPCSTR Value
    )
{
    HKEY Handle;
    DWORD Disposition;

    if (RegCreateKeyExA(HKEY_CURRENT_USER, KEY_NAME, 0, NULL, 0, KEY_WRITE, NULL, &Handle,
                        &Disposition) == ERROR_SUCCESS) {

        RegSetValueExA(Handle, Name, 0, REG_SZ, (CONST BYTE *)Value, lstrlenA(Value) + 1);
        RegCloseKey(Handle);
    }
}

static
LPCSTR
ProcessorArchitecture (
    WORD Architecture
    )
{
    switch (Architecture) {
    case 0:
        return "x86";

    case 1:
        return "MIPS";

    case 2:
        return "Alpha";

    case 3:
        return "PowerPC";

    case 5:
        return "ARM";

    case 6:
        return "Itanium";

    case 7:
        return "Alpha 64";

    case 9:
        return "x64";

    case 12:
        return "ARM64";
    }

    return "processor";
}

//
// The lines: what the machine is.
//

//
// One item: its value, by its name. FALSE where the machine has none.
//

static
BOOL
GetItem (
    LPCSTR Name,
    LPSTR Text
    )
{
    CHAR More[160];
    DWORD Size;
    DWORD Value;
    OSVERSIONINFOA Version;
    SYSTEM_INFO System;
    MEMORYSTATUS Memory;
    SYSTEMTIME Time;
    FILETIME FileTime;
    FILETIME LocalTime;
    ULARGE_INTEGER Now;
    WSADATA Wsa;
    struct hostent *Host;
    struct in_addr Address;
    HDC Screen;
    int Index;

    Text[0] = 0;
    if (lstrcmpiA(Name, "computer") == 0) {
        Size = 160;
        return GetComputerNameA(Text, &Size);
    }

    if (lstrcmpiA(Name, "user") == 0) {
        Size = 160;
        return GetUserNameA(Text, &Size);
    }

    //
    // The machine, as the firmware or the HAL names it.
    //

    if (lstrcmpiA(Name, "machine") == 0) {
        return ReadString(HKEY_LOCAL_MACHINE, "HARDWARE\\DESCRIPTION\\System", "Identifier", Text, 160);
    }

    //
    // The system: its name of the registry where there is one, its version
    // and build, its service pack.
    //

    if (lstrcmpiA(Name, "system") == 0) {
        Version.dwOSVersionInfoSize = sizeof(Version);
        if (!GetVersionExA(&Version)) {
            return FALSE;
        }

        if (!ReadString(HKEY_LOCAL_MACHINE, "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", "ProductName",
                        More, 80)) {

            lstrcpyA(More, "Windows NT");
        }

        Version.szCSDVersion[40] = 0;
        wsprintfA(Text, "%s %lu.%lu (build %lu) %s", More, Version.dwMajorVersion, Version.dwMinorVersion,
                  Version.dwBuildNumber & 0xFFFF, Version.szCSDVersion);

        return TRUE;
    }

    //
    // The processors: how many, of which machine, and the name and speed
    // the system description has of the first.
    //

    if (lstrcmpiA(Name, "processors") == 0) {
        GetSystemInfo(&System);
        More[0] = 0;
        if (!ReadString(HKEY_LOCAL_MACHINE, "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
                        "ProcessorNameString", More, 80)) {

            ReadString(HKEY_LOCAL_MACHINE, "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", "Identifier",
                       More, 80);
        }

        wsprintfA(Text, "%lu x %s %s", System.dwNumberOfProcessors,
                  ProcessorArchitecture(System.wProcessorArchitecture), More);

        if (ReadDword(HKEY_LOCAL_MACHINE, "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", "~MHz", &Value) &&
            Value != 0) {

            wsprintfA(Text + lstrlenA(Text), ", %lu MHz", Value);
        }

        return TRUE;
    }

    if (lstrcmpiA(Name, "memory") == 0) {
        Memory.dwLength = sizeof(Memory);
        GlobalMemoryStatus(&Memory);
        wsprintfA(Text, "%lu MB (%lu MB free)", (DWORD)((Memory.dwTotalPhys + 0x80000) >> 20),
                  (DWORD)(Memory.dwAvailPhys >> 20));

        return TRUE;
    }

    if (lstrcmpiA(Name, "display") == 0) {
        Screen = GetDC(NULL);
        if (Screen == NULL) {
            return FALSE;
        }

        wsprintfA(Text, "%d x %d, %d bits", GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN),
                  GetDeviceCaps(Screen, BITSPIXEL) * GetDeviceCaps(Screen, PLANES));

        ReleaseDC(NULL, Screen);
        return TRUE;
    }

    //
    // The addresses of the host name (Windows Sockets 1.1).
    //

    if (lstrcmpiA(Name, "address") == 0) {
        if (WSAStartup(MAKEWORD(1, 1), &Wsa) != 0) {
            return FALSE;
        }

        if (gethostname(More, sizeof(More)) == 0 && (Host = gethostbyname(More)) != NULL &&
            Host->h_addrtype == AF_INET) {

            for (Index = 0; Host->h_addr_list[Index] != NULL && Index < 6; Index += 1) {
                CopyMemory(&Address, Host->h_addr_list[Index], sizeof(Address));
                if (*(unsigned char *)&Address == 127 && Host->h_addr_list[1] != NULL) {
                    continue;
                }

                if (Text[0] != 0) {
                    lstrcatA(Text, ", ");
                }

                lstrcatA(Text, inet_ntoa(Address));
            }
        }

        WSACleanup();
        return (BOOL)(Text[0] != 0);
    }

    //
    // The time the system started: now, less the tick count.
    //

    if (lstrcmpiA(Name, "started") == 0) {
        GetSystemTimeAsFileTime(&FileTime);
        Now.LowPart = FileTime.dwLowDateTime;
        Now.HighPart = FileTime.dwHighDateTime;
        Value = GetTickCount();
        Now.QuadPart -= (ULONGLONG)Value * 10000;
        FileTime.dwLowDateTime = Now.LowPart;
        FileTime.dwHighDateTime = Now.HighPart;
        if (!FileTimeToLocalFileTime(&FileTime, &LocalTime) || !FileTimeToSystemTime(&LocalTime, &Time)) {
            return FALSE;
        }

        GetDateFormatA(LOCALE_USER_DEFAULT, DATE_SHORTDATE, &Time, NULL, Text, 60);
        lstrcatA(Text, " ");
        GetTimeFormatA(LOCALE_USER_DEFAULT, TIME_NOSECONDS, &Time, NULL, Text + lstrlenA(Text), 32);
        return TRUE;
    }

    return FALSE;
}

//
// The fixed disks, a line each: size and free space.
//

static
VOID
AddDisks (
    LPCSTR Label
    )
{
    CHAR Text[200];
    CHAR More[80];
    CHAR Root[4];
    DWORD Drives;
    DWORD SectorsPerCluster;
    DWORD BytesPerSector;
    DWORD FreeClusters;
    DWORD Clusters;
    DWORD Unit;
    DWORD TotalMb;
    DWORD FreeMb;
    int Index;

    Drives = GetLogicalDrives();
    lstrcpyA(Root, "A:\\");
    for (Index = 2; Index < 26 && LineCount < MAX_LINES; Index += 1) {
        if ((Drives & (1 << Index)) == 0) {
            continue;
        }

        Root[0] = (CHAR)('A' + Index);
        if (GetDriveTypeA(Root) != DRIVE_FIXED ||
            !GetDiskFreeSpaceA(Root, &SectorsPerCluster, &BytesPerSector, &FreeClusters, &Clusters)) {

            continue;
        }

        //
        // (megabytes of clusters, without 64-bit arithmetic: the cluster in
        // units of 512 bytes, 2048 of which make a megabyte)
        //

        Unit = SectorsPerCluster * (BytesPerSector / 512);
        if (Unit == 0) {
            continue;
        }

        TotalMb = Unit >= 2048 ? Clusters * (Unit / 2048) : Clusters / (2048 / Unit);
        FreeMb = Unit >= 2048 ? FreeClusters * (Unit / 2048) : FreeClusters / (2048 / Unit);
        More[0] = 0;
        if (GetVolumeInformationA(Root, More, sizeof(More), NULL, NULL, NULL, NULL, 0) && More[0] != 0) {
            wsprintfA(Text, "%lu MB, %lu MB free (%s)", TotalMb, FreeMb, More);

        } else {
            wsprintfA(Text, "%lu MB, %lu MB free", TotalMb, FreeMb);
        }

        lstrcpynA(More, Label, 24);
        wsprintfA(More + lstrlenA(More), " %c:", Root[0]);
        AddLine(More, Text);
    }
}

//
// The file of the settings: PiBGInfo.ini beside the program, else in the
// Windows directory (where GetPrivateProfile looks for a bare name).
//

static CHAR IniPath[MAX_PATH];

static
VOID
FindSettings (
    VOID
    )
{
    DWORD Length;

    Length = GetModuleFileNameA(NULL, IniPath, MAX_PATH - 16);
    while (Length != 0 && IniPath[Length - 1] != '\\') {
        Length -= 1;
    }

    IniPath[Length] = 0;
    lstrcatA(IniPath, "PiBGInfo.ini");
    if (GetFileAttributesA(IniPath) == 0xFFFFFFFF) {
        lstrcpyA(IniPath, "PiBGInfo.ini");
    }
}

//
// The lines: those the [Lines] section of the settings lists, in its order
// (Label=item; an item that is not one of the names is text, with the
// environment variables in it expanded), or all of them.
//

static
VOID
CollectInformation (
    VOID
    )
{
    static CHAR Section[4096];
    static LPCSTR Default = "Computer=computer\0User=user\0Machine=machine\0System=system\0"
                            "Processors=processors\0Memory=memory\0Display=display\0Address=address\0"
                            "Disk=disks\0Started=started\0";
    CHAR Text[512];
    CHAR Label[32];
    LPCSTR Entry;
    LPCSTR Item;
    int Length;

    Entry = Default;
    if (GetPrivateProfileSectionA("Lines", Section, sizeof(Section), IniPath) != 0) {
        Entry = Section;
    }

    for (; *Entry != 0; Entry += lstrlenA(Entry) + 1) {
        if (*Entry == ';') {
            continue;
        }

        for (Item = Entry; *Item != 0 && *Item != '='; Item += 1) {
        }

        Length = (int)(Item - Entry);
        if (*Item != '=' || Length == 0) {
            continue;
        }

        if (Length > (int)sizeof(Label) - 1) {
            Length = sizeof(Label) - 1;
        }

        lstrcpynA(Label, Entry, Length + 1);
        Item += 1;
        if (lstrcmpiA(Item, "disks") == 0) {
            AddDisks(Label);

        } else if (GetItem(Item, Text)) {
            AddLine(Label, Text);

        } else if (lstrcmpiA(Item, "computer") != 0 && lstrcmpiA(Item, "user") != 0 &&
                   lstrcmpiA(Item, "machine") != 0 && lstrcmpiA(Item, "system") != 0 &&
                   lstrcmpiA(Item, "processors") != 0 && lstrcmpiA(Item, "memory") != 0 &&
                   lstrcmpiA(Item, "display") != 0 && lstrcmpiA(Item, "address") != 0 &&
                   lstrcmpiA(Item, "started") != 0) {

            if (ExpandEnvironmentStringsA(Item, Text, 160) != 0) {
                Text[159] = 0;
                AddLine(Label, Text);
            }
        }
    }
}

//
// The file of the bitmap: in the directory of the profile where there is one
// (USERPROFILE), else in the Windows directory.
//

static
VOID
OutputPath (
    LPSTR Path
    )
{
    DWORD Length;

    Length = GetEnvironmentVariableA("USERPROFILE", Path, MAX_PATH - 16);
    if (Length == 0 || Length >= MAX_PATH - 16 || GetFileAttributesA(Path) == 0xFFFFFFFF) {
        GetWindowsDirectoryA(Path, MAX_PATH - 16);
    }

    Length = lstrlenA(Path);
    if (Length != 0 && Path[Length - 1] != '\\') {
        lstrcatA(Path, "\\");
    }

    lstrcatA(Path, "pibginfo.bmp");
}

//
// Save a 24-bit DIB section as a .bmp file.
//

static
BOOL
SaveBitmap (
    LPCSTR Path,
    BITMAPINFOHEADER *Header,
    VOID *Bits
    )
{
    BITMAPFILEHEADER File;
    HANDLE Handle;
    DWORD Written;
    BOOL Result;

    Handle = CreateFileA(Path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (Handle == INVALID_HANDLE_VALUE) {
        return FALSE;
    }

    ZeroMemory(&File, sizeof(File));
    File.bfType = 0x4D42;
    File.bfOffBits = sizeof(File) + sizeof(BITMAPINFOHEADER);
    File.bfSize = File.bfOffBits + Header->biSizeImage;
    Result = WriteFile(Handle, &File, sizeof(File), &Written, NULL) &&
             WriteFile(Handle, Header, sizeof(BITMAPINFOHEADER), &Written, NULL) &&
             WriteFile(Handle, Bits, Header->biSizeImage, &Written, NULL);

    CloseHandle(Handle);
    return Result;
}

static
VOID
SetWallpaper (
    LPCSTR Path,
    LPCSTR Tile,
    LPCSTR Style
    )
{
    HKEY Handle;

    if (RegOpenKeyExA(HKEY_CURRENT_USER, DESKTOP_KEY, 0, KEY_WRITE, &Handle) == ERROR_SUCCESS) {
        RegSetValueExA(Handle, "TileWallpaper", 0, REG_SZ, (CONST BYTE *)Tile, lstrlenA(Tile) + 1);
        RegSetValueExA(Handle, "WallpaperStyle", 0, REG_SZ, (CONST BYTE *)Style, lstrlenA(Style) + 1);
        RegCloseKey(Handle);
    }

    SystemParametersInfoA(SPI_SETDESKWALLPAPER, 0, (PVOID)Path, SPIF_UPDATEINIFILE | SPIF_SENDWININICHANGE);
}

//
// A colour of the settings: RRGGBB in hexadecimal.
//

static
COLORREF
ReadColour (
    LPCSTR Name,
    LPCSTR Default
    )
{
    CHAR Text[16];
    DWORD Value = 0;
    int Index;

    GetPrivateProfileStringA("Options", Name, Default, Text, sizeof(Text), IniPath);
    for (Index = 0; Index < 6 && Text[Index] != 0; Index += 1) {
        Value <<= 4;
        if (Text[Index] >= '0' && Text[Index] <= '9') {
            Value |= Text[Index] - '0';

        } else if ((Text[Index] | 0x20) >= 'a' && (Text[Index] | 0x20) <= 'f') {
            Value |= (Text[Index] | 0x20) - 'a' + 10;
        }
    }

    return RGB((Value >> 16) & 0xFF, (Value >> 8) & 0xFF, Value & 0xFF);
}

int
WINAPI
WinMain (
    HINSTANCE Instance,
    HINSTANCE Previous,
    LPSTR CommandLine,
    int Show
    )
{
    CHAR Output[MAX_PATH];
    CHAR Original[MAX_PATH];
    CHAR Current[MAX_PATH];
    CHAR Tile[8];
    CHAR Style[8];
    CHAR Option[40];
    COLORREF TextColour;
    COLORREF ShadowColour;
    int PointSize;
    BITMAPINFO Info;
    BITMAP Source;
    VOID *Bits;
    HDC Screen;
    HDC Memory;
    HDC SourceDc;
    HBITMAP Bitmap;
    HBITMAP Wallpaper;
    HGDIOBJ OldBitmap;
    HGDIOBJ OldSource;
    HGDIOBJ OldFont;
    HFONT Font;
    HFONT Bold;
    HBRUSH Brush;
    LOGFONTA LogFont;
    RECT Rect;
    SIZE Size;
    BOOL Restore = FALSE;
    BOOL Right = TRUE;
    BOOL Bottom = FALSE;
    int Width;
    int Height;
    int LabelWidth = 0;
    int ValueWidth = 0;
    int LineHeight;
    int Left;
    int Top;
    int X;
    int Y;
    int Index;
    LPSTR Argument;

    UNREFERENCED_PARAMETER(Instance);
    UNREFERENCED_PARAMETER(Previous);
    UNREFERENCED_PARAMETER(Show);

    //
    // The settings ([Options] of PiBGInfo.ini), then the command line.
    //

    FindSettings();
    GetPrivateProfileStringA("Options", "Corner", "tr", Option, sizeof(Option), IniPath);
    Bottom = (BOOL)(Option[0] == 'b' || Option[0] == 'B');
    Right = (BOOL)(Option[1] != 'l' && Option[1] != 'L');
    TextColour = ReadColour("Colour", "FFFFFF");
    ShadowColour = ReadColour("Shadow", "000000");
    PointSize = (int)GetPrivateProfileIntA("Options", "Size", 0, IniPath);

    for (Argument = CommandLine; Argument != NULL && *Argument != 0; Argument += 1) {
        if (*Argument != '/' && *Argument != '-') {
            continue;
        }

        if ((Argument[1] == 'r' || Argument[1] == 'R') && (Argument[2] == 'e' || Argument[2] == 'E')) {
            Restore = TRUE;

        } else if (Argument[1] == 't' || Argument[1] == 'T' || Argument[1] == 'b' || Argument[1] == 'B') {
            Bottom = (BOOL)(Argument[1] == 'b' || Argument[1] == 'B');
            Right = (BOOL)(Argument[2] != 'l' && Argument[2] != 'L');
        }
    }

    OutputPath(Output);

    //
    // The wallpaper of the user, unless it is the one drawn here before:
    // then the one remembered.
    //

    ReadString(HKEY_CURRENT_USER, DESKTOP_KEY, "Wallpaper", Current, sizeof(Current));
    if (!ReadString(HKEY_CURRENT_USER, DESKTOP_KEY, "TileWallpaper", Tile, sizeof(Tile))) {
        lstrcpyA(Tile, "0");
    }

    if (!ReadString(HKEY_CURRENT_USER, DESKTOP_KEY, "WallpaperStyle", Style, sizeof(Style))) {
        lstrcpyA(Style, "0");
    }

    if (lstrcmpiA(Current, Output) == 0) {
        ReadString(HKEY_CURRENT_USER, KEY_NAME, "Wallpaper", Original, sizeof(Original));
        ReadString(HKEY_CURRENT_USER, KEY_NAME, "TileWallpaper", Tile, sizeof(Tile));
        ReadString(HKEY_CURRENT_USER, KEY_NAME, "WallpaperStyle", Style, sizeof(Style));

    } else {
        lstrcpyA(Original, Current);
        WriteString("Wallpaper", Original);
        WriteString("TileWallpaper", Tile);
        WriteString("WallpaperStyle", Style);
    }

    if (Restore) {
        SetWallpaper(Original, Tile, Style);
        return 0;
    }

    CollectInformation();

    //
    // The bitmap: the size of the screen, 24 bits.
    //

    Width = GetSystemMetrics(SM_CXSCREEN);
    Height = GetSystemMetrics(SM_CYSCREEN);
    ZeroMemory(&Info, sizeof(Info));
    Info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    Info.bmiHeader.biWidth = Width;
    Info.bmiHeader.biHeight = Height;
    Info.bmiHeader.biPlanes = 1;
    Info.bmiHeader.biBitCount = 24;
    Info.bmiHeader.biCompression = BI_RGB;
    Info.bmiHeader.biSizeImage = ((Width * 3 + 3) & ~3) * Height;
    Screen = GetDC(NULL);
    Memory = CreateCompatibleDC(Screen);
    Bitmap = CreateDIBSection(Screen, &Info, DIB_RGB_COLORS, &Bits, NULL, 0);
    if (Memory == NULL || Bitmap == NULL) {
        if (Screen != NULL) {
            ReleaseDC(NULL, Screen);
        }

        return 1;
    }

    OldBitmap = SelectObject(Memory, Bitmap);

    //
    // The colour of the desktop, then the wallpaper: tiled, stretched or
    // centered.
    //

    Rect.left = 0;
    Rect.top = 0;
    Rect.right = Width;
    Rect.bottom = Height;
    Brush = CreateSolidBrush(GetSysColor(COLOR_BACKGROUND));
    FillRect(Memory, &Rect, Brush);
    DeleteObject(Brush);
    Wallpaper = NULL;
    if (Original[0] != 0) {
        Wallpaper = (HBITMAP)LoadImageA(NULL, Original, IMAGE_BITMAP, 0, 0, LR_LOADFROMFILE | LR_CREATEDIBSECTION);
    }

    if (Wallpaper != NULL && GetObjectA(Wallpaper, sizeof(Source), &Source) != 0 &&
        Source.bmWidth > 0 && Source.bmHeight > 0) {

        SourceDc = CreateCompatibleDC(Screen);
        OldSource = SelectObject(SourceDc, Wallpaper);
        SetStretchBltMode(Memory, COLORONCOLOR);
        if (Tile[0] == '1') {
            for (Y = 0; Y < Height; Y += Source.bmHeight) {
                for (X = 0; X < Width; X += Source.bmWidth) {
                    BitBlt(Memory, X, Y, Source.bmWidth, Source.bmHeight, SourceDc, 0, 0, SRCCOPY);
                }
            }

        } else if (Style[0] == '2') {
            StretchBlt(Memory, 0, 0, Width, Height, SourceDc, 0, 0, Source.bmWidth, Source.bmHeight, SRCCOPY);

        } else {
            BitBlt(Memory, (Width - Source.bmWidth) / 2, (Height - Source.bmHeight) / 2, Source.bmWidth,
                   Source.bmHeight, SourceDc, 0, 0, SRCCOPY);
        }

        SelectObject(SourceDc, OldSource);
        DeleteDC(SourceDc);
    }

    if (Wallpaper != NULL) {
        DeleteObject(Wallpaper);
    }

    //
    // The text: the labels in bold, the values beside them; dark behind,
    // white on top.
    //

    ZeroMemory(&LogFont, sizeof(LogFont));
    LogFont.lfHeight = -MulDiv(PointSize >= 6 && PointSize <= 48 ? PointSize : (Height >= 900 ? 10 : 9), GetDeviceCaps(Screen, LOGPIXELSY), 72);
    LogFont.lfWeight = FW_NORMAL;
    LogFont.lfCharSet = DEFAULT_CHARSET;
    GetPrivateProfileStringA("Options", "Font", "Tahoma", LogFont.lfFaceName, LF_FACESIZE, IniPath);
    Font = CreateFontIndirectA(&LogFont);
    LogFont.lfWeight = FW_BOLD;
    Bold = CreateFontIndirectA(&LogFont);
    ReleaseDC(NULL, Screen);
    if (Font == NULL || Bold == NULL) {
        Font = Bold = (HFONT)GetStockObject(ANSI_VAR_FONT);
    }

    OldFont = SelectObject(Memory, Bold);
    LineHeight = 16;
    for (Index = 0; Index < LineCount; Index += 1) {
        if (GetTextExtentPoint32A(Memory, Lines[Index].Label, lstrlenA(Lines[Index].Label), &Size)) {
            if (Size.cx > LabelWidth) {
                LabelWidth = Size.cx;
            }

            LineHeight = Size.cy + 3;
        }
    }

    SelectObject(Memory, Font);
    for (Index = 0; Index < LineCount; Index += 1) {
        if (GetTextExtentPoint32A(Memory, Lines[Index].Value, lstrlenA(Lines[Index].Value), &Size) &&
            Size.cx > ValueWidth) {

            ValueWidth = Size.cx;
        }
    }

    LabelWidth += 12;
    Left = Right ? Width - MARGIN - LabelWidth - ValueWidth : MARGIN;
    if (Left < MARGIN) {
        Left = MARGIN;
    }

    Top = Bottom ? Height - MARGIN - 40 - LineCount * LineHeight : MARGIN;
    if (Top < MARGIN) {
        Top = MARGIN;
    }

    SetBkMode(Memory, TRANSPARENT);
    for (Index = 0; Index < LineCount; Index += 1) {
        Y = Top + Index * LineHeight;
        SelectObject(Memory, Bold);
        SetTextColor(Memory, ShadowColour);
        TextOutA(Memory, Left + 1, Y + 1, Lines[Index].Label, lstrlenA(Lines[Index].Label));
        SetTextColor(Memory, TextColour);
        TextOutA(Memory, Left, Y, Lines[Index].Label, lstrlenA(Lines[Index].Label));
        SelectObject(Memory, Font);
        SetTextColor(Memory, ShadowColour);
        TextOutA(Memory, Left + LabelWidth + 1, Y + 1, Lines[Index].Value, lstrlenA(Lines[Index].Value));
        SetTextColor(Memory, TextColour);
        TextOutA(Memory, Left + LabelWidth, Y, Lines[Index].Value, lstrlenA(Lines[Index].Value));
    }

    GdiFlush();
    SelectObject(Memory, OldFont);
    SelectObject(Memory, OldBitmap);
    DeleteDC(Memory);
    if (Font != GetStockObject(ANSI_VAR_FONT)) {
        DeleteObject(Font);
        DeleteObject(Bold);
    }

    //
    // Saved, and made the wallpaper (centered: it is the size of the screen).
    //

    if (!SaveBitmap(Output, &Info.bmiHeader, Bits)) {
        DeleteObject(Bitmap);
        return 2;
    }

    DeleteObject(Bitmap);
    SetWallpaper(Output, "0", "0");
    return 0;
}
