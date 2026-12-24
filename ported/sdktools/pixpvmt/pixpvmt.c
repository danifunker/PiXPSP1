/*++

Module Name:

    pixpvmt.c

Abstract:

    The guest service of the port for a VMware virtual machine (VMware
    Fusion on ARM64): what the tools of a guest do there, over the guest
    call of the hypervisor (halvmw.c of the HAL has the call's description).

    - The screen follows the window of the virtual machine: the host names
      a size ("Resolution_Set"), the service writes it where the frame
      buffer driver (efifb) reads its one mode of free size, has the list of
      modes read again and sets the mode.
    - The clock is set from the host's at the start and whenever the two
      are more than a second apart, looked at every half minute.
    - Shut Down and Restart of the virtual machine's menu end the system
      in order.
    - The text of the clipboard goes both ways.

    The service runs as LocalSystem and interacts with the desktop: the
    screen and the clipboard are those of the first session. It ends at
    once on a machine that is not VMware's.

    pixpvmt install | remove    registers the service (started at the
                                start of the system) or takes it away
    pixpvmt run                 runs in the foreground, for a test
    pixpvmt probe               says what the hypervisor answers
    pixpvmt size WIDTH HEIGHT   sets the screen to a size, as the host does
    pixpvmt hgfs list [PATH]    lists the folders the host shares, or one of
                                them (PATH: share/folder/...)
    pixpvmt hgfs get PATH FILE  copies a file of a shared folder to FILE
    pixpvmt hgfs name Z:        says what the system takes a drive to be connected to
    pixpvmt info                tells the host the guest's name, address and system, and prints its answers
    pixpvmt rpc TEXT            sends the host a command of the guest as it is, and prints the answer
    pixpvmt hgfs put FILE PATH  copies FILE into a shared folder

    The log is %SystemRoot%\pixpvmt.log. The port's own (GAPS.md).

--*/

#include <windows.h>
#include <winsock.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SERVICE_NAME            "pixpvmt"
#define SERVICE_DISPLAY         "PiXP guest service for VMware"

#define VMW_MAGIC               0x564D5868
#define VMW_PORT                0x5658
#define VMW_COMMAND_GET_SELECTION_LENGTH 6
#define VMW_COMMAND_GET_SELECTION_PIECE  7
#define VMW_COMMAND_SET_SELECTION_LENGTH 8
#define VMW_COMMAND_SET_SELECTION_PIECE  9
#define VMW_COMMAND_VERSION     10
#define VMW_COMMAND_TIME        23
#define VMW_COMMAND_MESSAGE     30

#define VMW_MESSAGE_OPEN        0
#define VMW_MESSAGE_SEND_SIZE   1
#define VMW_MESSAGE_SEND_DATA   2
#define VMW_MESSAGE_RECEIVE_SIZE 3
#define VMW_MESSAGE_RECEIVE_DATA 4
#define VMW_MESSAGE_RECEIVE_END 5
#define VMW_MESSAGE_CLOSE       6

#define VMW_PROTOCOL_RPCI       0x49435052
#define VMW_PROTOCOL_TCLO       0x4F4C4354
#define VMW_OPEN_COOKIE         0x80000000

#define VMW_STATUS_SUCCESS      0x0001
#define VMW_STATUS_RECEIVE      0x0002

#define CLIPBOARD_MAXIMUM       0x10000
#define DRIVER_PARAMETERS       "SYSTEM\\CurrentControlSet\\Services\\efifb\\Parameters"

//
// The guest call: six registers in (x0 to x5 for eax, ebx, ecx, edx, esi,
// edi of the call on an x86 machine), the same six out; x7 names a 32-bit
// port read, and the read of MDCCSR_EL0 into the zero register is what the
// hypervisor intercepts. On another machine the read does nothing.
//

#pragma section(".vmcall", read, execute)

__declspec(allocate(".vmcall")) static const ULONG GuestCallCode[] = {
    0xAA0003E8,                         // mov x8, x0
    0xA9400500,                         // ldp x0, x1, [x8]
    0xA9410D02,                         // ldp x2, x3, [x8, #16]
    0xA9421504,                         // ldp x4, x5, [x8, #32]
    0xD28001C7,                         // mov x7, #0xE
    0xF2C010C7,                         // movk x7, #0x86, lsl #32
    0xD533011F,                         // mrs xzr, mdccsr_el0
    0xA9000500,                         // stp x0, x1, [x8]
    0xA9010D02,                         // stp x2, x3, [x8, #16]
    0xA9021504,                         // stp x4, x5, [x8, #32]
    0xD65F03C0                          // ret
};

typedef void (*GUEST_CALL)(ULONG64 *Registers);

typedef struct _CHANNEL {
    ULONG Number;
    ULONG64 Cookie1;
    ULONG64 Cookie2;
    BOOL Open;
} CHANNEL;

static CRITICAL_SECTION CallLock;
static SERVICE_STATUS_HANDLE StatusHandle;
static SERVICE_STATUS Status;
static HANDLE StopEvent;
static BOOL Foreground;
static BOOL SyncTime;
static HWND ClipboardWindow;
static HWND NextViewer;
static DWORD OwnClipboardTick;
static char *HostText;

static void
Log(
    const char *Format,
    ...
    )
{
    static BOOL Started;
    char Path[MAX_PATH];
    char Line[600];
    SYSTEMTIME Now;
    va_list Arguments;
    FILE *File;
    int Length;

    GetLocalTime(&Now);
    Length = sprintf(Line, "%02u:%02u:%02u ", Now.wHour, Now.wMinute, Now.wSecond);
    va_start(Arguments, Format);
    _vsnprintf(Line + Length, sizeof(Line) - Length - 2, Format, Arguments);
    va_end(Arguments);
    Line[sizeof(Line) - 2] = 0;
    if (Foreground) {

        //
        // (A command of the program leaves the log of the service alone.)
        //

        printf("%s\n", Line);
        return;
    }

    //
    // A new log at each start of the service.
    //

    GetWindowsDirectory(Path, sizeof(Path) - 16);
    strcat(Path, "\\pixpvmt.log");
    File = fopen(Path, Started ? "a" : "w");
    Started = TRUE;
    if (File != NULL) {
        fprintf(File, "%s\n", Line);
        fclose(File);
    }
}

static BOOL
GuestCall(
    ULONG64 *Registers
    )
{
    BOOL Done = TRUE;

    __try {
        ((GUEST_CALL)(ULONG_PTR)GuestCallCode)(Registers);

    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Done = FALSE;
    }

    return Done;
}

static BOOL
Command(
    ULONG Number,
    ULONG Value,
    ULONG64 *Registers
    )
{
    Registers[0] = VMW_MAGIC;
    Registers[1] = Value;
    Registers[2] = Number;
    Registers[3] = VMW_PORT;
    Registers[4] = 0;
    Registers[5] = 0;
    return GuestCall(Registers);
}

static BOOL
Message(
    CHANNEL *Channel,
    ULONG Kind,
    ULONG Value,
    ULONG64 *Registers
    )
{
    Registers[0] = VMW_MAGIC;
    Registers[1] = Value;
    Registers[2] = VMW_COMMAND_MESSAGE | (Kind << 16);
    Registers[3] = VMW_PORT | (Channel->Number << 16);
    Registers[4] = Channel->Cookie1;
    Registers[5] = Channel->Cookie2;
    if (!GuestCall(Registers)) {
        return FALSE;
    }

    return (((ULONG)Registers[2] >> 16) & VMW_STATUS_SUCCESS) != 0;
}

static BOOL
ChannelOpen(
    CHANNEL *Channel,
    ULONG Protocol
    )
{
    ULONG64 Registers[6];

    memset(Channel, 0, sizeof(CHANNEL));
    if (!Message(Channel, VMW_MESSAGE_OPEN, Protocol | VMW_OPEN_COOKIE, Registers)) {
        if (!Message(Channel, VMW_MESSAGE_OPEN, Protocol, Registers)) {
            return FALSE;
        }

        Registers[4] = 0;
        Registers[5] = 0;
    }

    Channel->Number = (ULONG)Registers[3] >> 16;
    Channel->Cookie1 = Registers[4];
    Channel->Cookie2 = Registers[5];
    Channel->Open = TRUE;
    return TRUE;
}

static void
ChannelClose(
    CHANNEL *Channel
    )
{
    ULONG64 Registers[6];

    if (Channel->Open) {
        Message(Channel, VMW_MESSAGE_CLOSE, 0, Registers);
        Channel->Open = FALSE;
    }
}

static BOOL
ChannelSend(
    CHANNEL *Channel,
    const char *Data,
    ULONG Length
    )
{
    ULONG64 Registers[6];
    ULONG Offset;
    ULONG Count;
    ULONG Word;

    if (!Message(Channel, VMW_MESSAGE_SEND_SIZE, Length, Registers)) {
        return FALSE;
    }

    for (Offset = 0; Offset < Length; Offset += 4) {
        Word = 0;
        for (Count = 0; Count < 4 && Offset + Count < Length; Count += 1) {
            Word |= (ULONG)(UCHAR)Data[Offset + Count] << (8 * Count);
        }

        if (!Message(Channel, VMW_MESSAGE_SEND_DATA, Word, Registers)) {
            return FALSE;
        }
    }

    return TRUE;
}

static BOOL
ChannelReceive(
    CHANNEL *Channel,
    char *Buffer,
    ULONG Size,
    ULONG *Length
    )

/*++

Routine Description:

    Takes the message that waits on a channel, if one does.

Arguments:

    Channel - Supplies the channel.

    Buffer, Size - Supply where the message goes; it is ended with a zero,
        and cut to the size.

    Length - Receives its length: 0 if none waits.

Return Value:

    FALSE if the channel failed (it is to be opened again).

--*/

{
    ULONG64 Registers[6];
    ULONG Total;
    ULONG Offset;
    ULONG Count;
    ULONG Word;

    *Length = 0;
    Buffer[0] = 0;
    if (!Message(Channel, VMW_MESSAGE_RECEIVE_SIZE, 0, Registers)) {
        return FALSE;
    }

    if ((((ULONG)Registers[2] >> 16) & VMW_STATUS_RECEIVE) == 0) {
        return TRUE;
    }

    Total = (ULONG)Registers[1];
    for (Offset = 0; Offset < Total; Offset += 4) {
        if (!Message(Channel, VMW_MESSAGE_RECEIVE_DATA, VMW_STATUS_SUCCESS, Registers)) {
            return FALSE;
        }

        Word = (ULONG)Registers[1];
        for (Count = 0; Count < 4 && Offset + Count < Total; Count += 1) {
            if (Offset + Count < Size - 1) {
                Buffer[Offset + Count] = (char)(Word >> (8 * Count));
            }
        }
    }

    if (!Message(Channel, VMW_MESSAGE_RECEIVE_END, VMW_STATUS_SUCCESS, Registers)) {
        return FALSE;
    }

    *Length = Total < Size - 1 ? Total : Size - 1;
    Buffer[*Length] = 0;
    return TRUE;
}

static BOOL
HostCommand(
    const char *Text,
    char *Answer,
    ULONG AnswerSize
    )

/*++

Routine Description:

    Sends the host a command of the guest (a channel of the protocol RPCI,
    opened for the one command) and takes the answer: "1 " and a result, or
    "0 " and an error.

Return Value:

    TRUE if the host answered with success.

--*/

{
    CHANNEL Channel;
    char Local[128];
    ULONG Length;
    BOOL Done = FALSE;

    if (Answer == NULL) {
        Answer = Local;
        AnswerSize = sizeof(Local);
    }

    Answer[0] = 0;
    EnterCriticalSection(&CallLock);
    if (ChannelOpen(&Channel, VMW_PROTOCOL_RPCI)) {
        if (ChannelSend(&Channel, Text, (ULONG)strlen(Text)) &&
            ChannelReceive(&Channel, Answer, AnswerSize, &Length)) {

            Done = Answer[0] == '1';
        }

        ChannelClose(&Channel);
    }

    LeaveCriticalSection(&CallLock);
    return Done;
}

static void
EnablePrivilege(
    const char *Name
    )
{
    HANDLE Token;
    TOKEN_PRIVILEGES Privileges;

    if (OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &Token)) {
        Privileges.PrivilegeCount = 1;
        Privileges.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
        if (LookupPrivilegeValue(NULL, Name, &Privileges.Privileges[0].Luid)) {
            AdjustTokenPrivileges(Token, FALSE, &Privileges, 0, NULL, NULL);
        }

        CloseHandle(Token);
    }
}

static void
SetClock(
    void
    )

/*++

Routine Description:

    Sets the clock of the system from the host's (seconds since 1970 and
    microseconds, in universal time), if the two are more than a second
    apart.

--*/

{
    ULONG64 Registers[6];
    ULONGLONG Host;
    ULONGLONG Guest;
    FILETIME FileTime;
    SYSTEMTIME SystemTime;
    LONGLONG Difference;

    EnterCriticalSection(&CallLock);
    Command(VMW_COMMAND_TIME, 0, Registers);
    LeaveCriticalSection(&CallLock);
    if ((ULONG)Registers[0] == VMW_MAGIC || (ULONG)Registers[0] == 0 || (ULONG)Registers[0] == 0xFFFFFFFF) {
        return;
    }

    Host = ((ULONGLONG)(ULONG)Registers[0] + 11644473600ULL) * 10000000 + (ULONGLONG)(ULONG)Registers[1] * 10;
    GetSystemTimeAsFileTime(&FileTime);
    Guest = ((ULONGLONG)FileTime.dwHighDateTime << 32) | FileTime.dwLowDateTime;
    Difference = (LONGLONG)(Host - Guest);
    if (Difference > -10000000 && Difference < 10000000) {
        return;
    }

    FileTime.dwLowDateTime = (DWORD)Host;
    FileTime.dwHighDateTime = (DWORD)(Host >> 32);
    if (FileTimeToSystemTime(&FileTime, &SystemTime) && SetSystemTime(&SystemTime)) {
        Log("clock set from the host: it was %I64d seconds off", -Difference / 10000000);

    } else {
        Log("clock not set: error %lu", GetLastError());
    }
}

static void
SetResolution(
    ULONG Width,
    ULONG Height
    )

/*++

Routine Description:

    Sets the screen to the size the host names: written as the mode of free
    size of the frame buffer driver, which reads it when the list of modes
    is asked for again (the first of an enumeration), then set and kept as
    the setting.

--*/

{
    DEVMODE Mode;
    HKEY Key;
    LONG Result;
    DWORD Index;
    BOOL Listed = FALSE;

    //
    // Whole groups of eight pixels across, an even number of lines (as the
    // frame buffer driver takes them).
    //

    Width &= ~7UL;
    Height &= ~1UL;
    if (Width < 640 || Height < 480 || Width > 4096 || Height > 4096) {
        Log("size %lux%lu not taken", Width, Height);
        return;
    }

    memset(&Mode, 0, sizeof(Mode));
    Mode.dmSize = sizeof(Mode);
    if (EnumDisplaySettings(NULL, ENUM_CURRENT_SETTINGS, &Mode) && Mode.dmPelsWidth == Width &&
        Mode.dmPelsHeight == Height) {

        return;
    }

    if (RegCreateKeyEx(HKEY_LOCAL_MACHINE, DRIVER_PARAMETERS, 0, NULL, 0, KEY_SET_VALUE, NULL, &Key, NULL) ==
        ERROR_SUCCESS) {

        RegSetValueEx(Key, "CustomWidth", 0, REG_DWORD, (BYTE *)&Width, sizeof(DWORD));
        RegSetValueEx(Key, "CustomHeight", 0, REG_DWORD, (BYTE *)&Height, sizeof(DWORD));
        RegCloseKey(Key);
    }

    for (Index = 0; ; Index += 1) {
        memset(&Mode, 0, sizeof(Mode));
        Mode.dmSize = sizeof(Mode);
        if (!EnumDisplaySettings(NULL, Index, &Mode)) {
            break;
        }

        if (Mode.dmPelsWidth == Width && Mode.dmPelsHeight == Height && Mode.dmBitsPerPel == 32) {
            Listed = TRUE;
        }
    }

    memset(&Mode, 0, sizeof(Mode));
    Mode.dmSize = sizeof(Mode);
    Mode.dmPelsWidth = Width;
    Mode.dmPelsHeight = Height;
    Mode.dmBitsPerPel = 32;
    Mode.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL;
    Result = ChangeDisplaySettingsEx(NULL, &Mode, NULL, CDS_UPDATEREGISTRY, NULL);
    Log("size %lux%lu: %s among %lu modes, set with result %ld", Width, Height, Listed ? "listed" : "not listed",
        Index, Result);
}

static void
EndSystem(
    BOOL Restart
    )
{
    EnablePrivilege(SE_SHUTDOWN_NAME);
    if (!InitiateSystemShutdownEx(NULL, NULL, 0, TRUE, Restart, 0)) {
        Log("the system does not end: error %lu", GetLastError());
    }
}

//
// The clipboard: a hidden window in the chain of viewers sends the text
// of the guest to the host when it changes; a timer asks the host for
// text of its own.
//

static void
ClipboardToHost(
    HWND Window
    )
{
    ULONG64 Registers[6];
    HANDLE Data;
    WCHAR *Wide;
    char *Text;
    int Length;
    int Offset;
    ULONG Word;

    if (GetTickCount() - OwnClipboardTick < 1000 || !IsClipboardFormatAvailable(CF_UNICODETEXT) ||
        !OpenClipboard(Window)) {

        return;
    }

    Data = GetClipboardData(CF_UNICODETEXT);
    Wide = Data != NULL ? (WCHAR *)GlobalLock(Data) : NULL;
    if (Wide != NULL) {
        Length = WideCharToMultiByte(CP_UTF8, 0, Wide, -1, NULL, 0, NULL, NULL);
        if (Length > 1 && Length <= CLIPBOARD_MAXIMUM) {
            Text = (char *)calloc(Length + 4, 1);
            if (Text != NULL) {
                WideCharToMultiByte(CP_UTF8, 0, Wide, -1, Text, Length, NULL, NULL);
                Length -= 1;
                EnterCriticalSection(&CallLock);
                Command(VMW_COMMAND_SET_SELECTION_LENGTH, Length, Registers);
                for (Offset = 0; Offset < Length; Offset += 4) {
                    memcpy(&Word, Text + Offset, 4);
                    Command(VMW_COMMAND_SET_SELECTION_PIECE, Word, Registers);
                }

                LeaveCriticalSection(&CallLock);
                free(HostText);
                HostText = Text;
            }
        }

        GlobalUnlock(Data);
    }

    CloseClipboard();
}

static void
ClipboardFromHost(
    HWND Window
    )
{
    ULONG64 Registers[6];
    HANDLE Data;
    WCHAR *Wide;
    char *Text;
    LONG Length;
    LONG Offset;
    ULONG Word;
    int Count;

    EnterCriticalSection(&CallLock);
    Command(VMW_COMMAND_GET_SELECTION_LENGTH, 0, Registers);
    Length = (LONG)(ULONG)Registers[0];
    Text = NULL;
    if (Length > 0 && Length <= CLIPBOARD_MAXIMUM && (ULONG)Length != VMW_MAGIC) {
        Text = (char *)calloc(Length + 8, 1);
        for (Offset = 0; Text != NULL && Offset < Length; Offset += 4) {
            Command(VMW_COMMAND_GET_SELECTION_PIECE, 0, Registers);
            Word = (ULONG)Registers[0];
            memcpy(Text + Offset, &Word, 4);
        }
    }

    LeaveCriticalSection(&CallLock);
    if (Text == NULL) {
        return;
    }

    Text[Length] = 0;

    //
    // The host gives its text again and again: what the guest has is not
    // set again.
    //

    if (HostText != NULL && strcmp(HostText, Text) == 0) {
        free(Text);
        return;
    }

    Count = MultiByteToWideChar(CP_UTF8, 0, Text, -1, NULL, 0);
    Data = Count > 0 ? GlobalAlloc(GMEM_MOVEABLE, Count * sizeof(WCHAR)) : NULL;
    if (Data != NULL) {
        Wide = (WCHAR *)GlobalLock(Data);
        MultiByteToWideChar(CP_UTF8, 0, Text, -1, Wide, Count);
        GlobalUnlock(Data);
        if (OpenClipboard(Window)) {
            OwnClipboardTick = GetTickCount();
            EmptyClipboard();
            if (SetClipboardData(CF_UNICODETEXT, Data) == NULL) {
                GlobalFree(Data);
            }

            CloseClipboard();
            Log("clipboard: %ld bytes of text from the host", Length);

        } else {
            GlobalFree(Data);
        }
    }

    free(HostText);
    HostText = Text;
}

static LRESULT CALLBACK
ClipboardProcedure(
    HWND Window,
    UINT MessageNumber,
    WPARAM First,
    LPARAM Second
    )
{
    switch (MessageNumber) {
    case WM_CREATE:
        NextViewer = SetClipboardViewer(Window);
        SetTimer(Window, 1, 500, NULL);
        return 0;

    case WM_CHANGECBCHAIN:
        if ((HWND)First == NextViewer) {
            NextViewer = (HWND)Second;

        } else if (NextViewer != NULL) {
            SendMessage(NextViewer, MessageNumber, First, Second);
        }

        return 0;

    case WM_DRAWCLIPBOARD:
        ClipboardToHost(Window);
        if (NextViewer != NULL) {
            SendMessage(NextViewer, MessageNumber, First, Second);
        }

        return 0;

    case WM_TIMER:
        ClipboardFromHost(Window);
        return 0;

    case WM_DESTROY:
        ChangeClipboardChain(Window, NextViewer);
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProc(Window, MessageNumber, First, Second);
}

static DWORD WINAPI
ClipboardThread(
    void *Context
    )
{
    WNDCLASS Class;
    MSG MessageData;

    memset(&Class, 0, sizeof(Class));
    Class.lpfnWndProc = ClipboardProcedure;
    Class.hInstance = GetModuleHandle(NULL);
    Class.lpszClassName = "PixpVmtClipboard";
    RegisterClass(&Class);
    ClipboardWindow = CreateWindow(Class.lpszClassName, "", 0, 0, 0, 0, 0, NULL, NULL, Class.hInstance, NULL);
    if (ClipboardWindow == NULL) {
        Log("clipboard: no window, error %lu", GetLastError());
        return 0;
    }

    while (GetMessage(&MessageData, NULL, 0, 0) > 0) {
        DispatchMessage(&MessageData);
    }

    return 0;
}

static void
Capabilities(
    void
    )
{
    HostCommand("tools.set.version 2147483647", NULL, 0);
    HostCommand("tools.capability.statechange ", NULL, 0);
    HostCommand("tools.capability.resolution_set 1", NULL, 0);
    HostCommand("tools.capability.resolution_server toolbox 1", NULL, 0);
    HostCommand("tools.capability.display_topology_set 1", NULL, 0);
    HostCommand("tools.capability.display_global_offset 1", NULL, 0);
    HostCommand("tools.capability.resolution_min 640 480", NULL, 0);
    HostCommand("tools.capability.copypaste_version 1", NULL, 0);
}

static const char *
Handle(
    char *Text
    )

/*++

Routine Description:

    Does what the host asks for in a message.

Return Value:

    The answer for the host.

--*/

{
    static char Answer[64];
    ULONG Width;
    ULONG Height;
    ULONG Count;
    int X;
    int Y;

    if (strcmp(Text, "reset") == 0) {
        return "OK ATR toolbox";
    }

    if (strcmp(Text, "ping") == 0) {
        return "OK ";
    }

    Log("host: %s", Text);
    if (strncmp(Text, "Capabilities_Register", 21) == 0) {
        Capabilities();
        return "OK ";
    }

    if (sscanf(Text, "Resolution_Set %lu %lu", &Width, &Height) == 2) {
        SetResolution(Width, Height);
        return "OK ";
    }

    //
    // One screen of a topology: its position, then its size.
    //

    if (sscanf(Text, "DisplayTopology_Set %lu , %d %d %lu %lu", &Count, &X, &Y, &Width, &Height) == 5) {
        SetResolution(Width, Height);
        return "OK ";
    }

    if (strncmp(Text, "Set_Option synctime ", 20) == 0) {
        SyncTime = Text[20] == '1';
        if (SyncTime) {
            SetClock();
        }

        return "OK ";
    }

    if (strncmp(Text, "Set_Option ", 11) == 0) {
        return "OK ";
    }

    if (strncmp(Text, "Time_Synchronize", 16) == 0) {
        SetClock();
        return "OK ";
    }

    if (strcmp(Text, "OS_Halt") == 0) {
        HostCommand("tools.os.statechange.status 1 1", NULL, 0);
        EndSystem(FALSE);
        return "OK ";
    }

    if (strcmp(Text, "OS_Reboot") == 0) {
        HostCommand("tools.os.statechange.status 1 2", NULL, 0);
        EndSystem(TRUE);
        return "OK ";
    }

    if (strcmp(Text, "OS_PowerOn") == 0) {
        HostCommand("tools.os.statechange.status 1 3", NULL, 0);
        return "OK ";
    }

    if (strcmp(Text, "OS_Resume") == 0) {
        HostCommand("tools.os.statechange.status 1 4", NULL, 0);
        SetClock();
        return "OK ";
    }

    if (strcmp(Text, "OS_Suspend") == 0) {
        HostCommand("tools.os.statechange.status 1 5", NULL, 0);
        return "OK ";
    }

    sprintf(Answer, "ERROR Unknown command");
    return Answer;
}

static void
GuestInformation(
    BOOL Print
    )

/*++

Routine Description:

    Tells the host about the guest, as the tools of other systems do: its
    name, its first address, what system it is and how long it has run.
    The host shows these for the machine and gives the address to who asks
    for it. Each is one command, "SetGuestInfo", with the number of the
    item (1 the DNS name, 2 an address as text, 5 the full name of the
    system, 6 its short name, 7 the uptime in hundredths of a second); the
    address is also set as the variable guestinfo.ip.

Arguments:

    Print - TRUE to print each command and the host's answer (the "info"
        command of this program); the service sends them in silence.

--*/

{
    static const struct { int Item; const char *What; } Items[] = {
        { 1, "name" }, { 2, "address" }, { 5, "system" }, { 6, "system id" }, { 7, "uptime" }
    };

    char Name[256];
    char Address[64];
    char Value[300];
    char Text[400];
    char Answer[128];
    DWORD Size = sizeof(Name);
    struct hostent *Host;
    WSADATA Data;
    BOOL Done;
    int i;

    Name[0] = 0;
    Address[0] = 0;
    GetComputerName(Name, &Size);
    if (WSAStartup(MAKEWORD(1, 1), &Data) == 0) {
        char Full[256];

        if (gethostname(Full, sizeof(Full)) == 0) {
            Host = gethostbyname(Full);
            if (Host != NULL && Host->h_addrtype == AF_INET) {
                for (i = 0; Host->h_addr_list[i] != NULL; i++) {
                    struct in_addr In;

                    memcpy(&In, Host->h_addr_list[i], sizeof(In));
                    if ((ntohl(In.s_addr) >> 24) != 127) {
                        strncpy(Address, inet_ntoa(In), sizeof(Address) - 1);
                        Address[sizeof(Address) - 1] = 0;
                        break;
                    }
                }
            }
        }

        WSACleanup();
    }

    for (i = 0; i < (int)(sizeof(Items) / sizeof(Items[0])); i++) {
        switch (Items[i].Item) {
        case 1:
            strcpy(Value, Name);
            break;

        case 2:
            strcpy(Value, Address);
            break;

        case 5:
            strcpy(Value, "Windows XP Professional (PiXP, ARM64)");
            break;

        case 6:
            strcpy(Value, "winXPPro-64");
            break;

        default:
            sprintf(Value, "%lu", GetTickCount() / 10);
            break;
        }

        if (Value[0] == 0) {
            continue;
        }

        sprintf(Text, "SetGuestInfo  %d %s", Items[i].Item, Value);
        Done = HostCommand(Text, Answer, sizeof(Answer));
        if (Print) {
            printf("info: %s: \"%s\" -> %s (%s)\n", Items[i].What, Text, Done ? "taken" : "refused", Answer);
        }
    }

    if (Address[0] != 0) {
        sprintf(Text, "info-set guestinfo.ip %s", Address);
        Done = HostCommand(Text, Answer, sizeof(Answer));
        if (Print) {
            printf("info: \"%s\" -> %s (%s)\n", Text, Done ? "taken" : "refused", Answer);
        }
    }
}

static BOOL
Probe(
    void
    )
{
    ULONG64 Registers[6];

    if (!Command(VMW_COMMAND_VERSION, 0xFFFFFFFF, Registers)) {
        Log("the guest call is not allowed to a program on this machine");
        return FALSE;
    }

    Log("guest call: x0 %08lX x1 %08lX x2 %08lX", (ULONG)Registers[0], (ULONG)Registers[1], (ULONG)Registers[2]);
    return (ULONG)Registers[1] == VMW_MAGIC;
}

static void
Run(
    void
    )

/*++

Routine Description:

    The work of the service: the channel on which the host sends its
    requests (protocol TCLO) is asked for a message, each is answered with
    the next asking, and the clock is set each minute where the host wants
    it. Until the service is stopped.

--*/

{
    CHANNEL Channel;
    char Text[1024];
    const char *Answer = "";
    ULONG Length;
    DWORD Wait = 100;
    DWORD LastClock = GetTickCount();
    DWORD Thread;

    InitializeCriticalSection(&CallLock);
    if (!Probe()) {
        Log("not a VMware machine: nothing to do");
        return;
    }

    EnablePrivilege(SE_SYSTEMTIME_NAME);
    SetClock();
    Capabilities();
    CloseHandle(CreateThread(NULL, 0, ClipboardThread, NULL, 0, &Thread));
    memset(&Channel, 0, sizeof(Channel));
    while (WaitForSingleObject(StopEvent, Wait) == WAIT_TIMEOUT) {
        EnterCriticalSection(&CallLock);
        if (!Channel.Open && !ChannelOpen(&Channel, VMW_PROTOCOL_TCLO)) {
            LeaveCriticalSection(&CallLock);
            Wait = 1000;
            continue;
        }

        Length = 0;
        if (!ChannelSend(&Channel, Answer, (ULONG)strlen(Answer)) ||
            !ChannelReceive(&Channel, Text, sizeof(Text), &Length)) {

            ChannelClose(&Channel);
            LeaveCriticalSection(&CallLock);
            Answer = "";
            Wait = 1000;
            continue;
        }

        LeaveCriticalSection(&CallLock);
        if (Length != 0) {
            Answer = Handle(Text);
            Wait = 0;

        } else {
            Answer = "";
            Wait = 200;
        }

        //
        // The clock is compared with the host's every half minute, asked
        // for or not: a host that slept leaves the guest behind and says
        // nothing (a Mac's sleep cost 12 minutes: Fusion, 2026-12-23).
        //

        if (GetTickCount() - LastClock > 30000) {
            LastClock = GetTickCount();
            SetClock();
            GuestInformation(FALSE);
        }
    }

    if (ClipboardWindow != NULL) {
        PostMessage(ClipboardWindow, WM_CLOSE, 0, 0);
    }

    EnterCriticalSection(&CallLock);
    ChannelClose(&Channel);
    LeaveCriticalSection(&CallLock);
}

//
// The shared folders of the host, asked for over the guest call: a request
// of the host-guest file system is the command "f " and a packet, the
// answer "1 " and a packet. A packet starts with a number of the request
// and its operation (the answer: the number and a status); a name in it is
// its length and its parts in UTF-8 with a zero between them, the name of
// the share first. These are the operations of the first version of the
// protocol, which every host answers.
//

#define HGFS_OPEN               0
#define HGFS_READ               1
#define HGFS_WRITE              2
#define HGFS_CLOSE              3
#define HGFS_SEARCH_OPEN        4
#define HGFS_SEARCH_READ        5
#define HGFS_SEARCH_CLOSE       6
#define HGFS_PACKET             6144
#define HGFS_CHUNK              4096
#define HGFS_ATTRIBUTES         45              // type, size, four times, permissions

static ULONG HgfsNumber;
static UCHAR HgfsOut[HGFS_PACKET + 16];
static UCHAR HgfsIn[HGFS_PACKET + 16];
static ULONG HgfsInLength;

static void
Put32(
    UCHAR *To,
    ULONG Value
    )
{
    memcpy(To, &Value, 4);
}

static ULONG
Get32(
    const UCHAR *From
    )
{
    ULONG Value;

    memcpy(&Value, From, 4);
    return Value;
}

static ULONG
HgfsName(
    UCHAR *To,
    const char *Path
    )

/*++

Routine Description:

    Writes a name into a packet: its length, then its parts with a zero
    between them and one at the end, which the length does not count.

Return Value:

    The bytes written.

--*/

{
    ULONG Length = 0;

    while (*Path == '/' || *Path == '\\') {
        Path += 1;
    }

    for (; *Path != 0 && Length < 1024; Path += 1) {
        To[4 + Length] = (*Path == '/' || *Path == '\\') ? 0 : (UCHAR)*Path;
        Length += 1;
    }

    while (Length != 0 && To[4 + Length - 1] == 0) {
        Length -= 1;
    }

    To[4 + Length] = 0;
    Put32(To, Length);
    return 4 + Length + 1;
}

static LONG
Hgfs(
    ULONG Operation,
    ULONG Length
    )

/*++

Routine Description:

    Sends the request in HgfsOut (its body, from offset 8 of the packet,
    which is at offset 2) and takes the answer into HgfsIn.

Arguments:

    Operation - Supplies the operation.

    Length - Supplies the length of the packet, with its 8 bytes of header.

Return Value:

    The status of the answer: 0 for success; -1 if the host did not answer
    as a host-guest file system does.

--*/

{
    CHANNEL Channel;
    LONG Result = -1;

    HgfsNumber += 1;
    HgfsOut[0] = 'f';
    HgfsOut[1] = ' ';
    Put32(HgfsOut + 2, HgfsNumber);
    Put32(HgfsOut + 6, Operation);
    HgfsInLength = 0;
    EnterCriticalSection(&CallLock);
    if (ChannelOpen(&Channel, VMW_PROTOCOL_RPCI)) {
        if (ChannelSend(&Channel, (char *)HgfsOut, Length + 2) &&
            ChannelReceive(&Channel, (char *)HgfsIn, sizeof(HgfsIn), &HgfsInLength)) {

            if (HgfsInLength >= 10 && HgfsIn[0] == '1') {
                Result = (LONG)Get32(HgfsIn + 6);
            }
        }

        ChannelClose(&Channel);
    }

    LeaveCriticalSection(&CallLock);
    if (Result == -1) {
        printf("hgfs: operation %lu: the host answered %lu bytes: %.40s\n", Operation, HgfsInLength,
               HgfsInLength != 0 ? (char *)HgfsIn : "");
    }

    return Result;
}

static int
HgfsList(
    const char *Path
    )
{
    ULONG Length;
    ULONG Search;
    ULONG Index;
    ULONG NameLength;
    ULONGLONG Size;
    LONG Status;

    Length = 8 + HgfsName(HgfsOut + 2 + 8, Path);
    Status = Hgfs(HGFS_SEARCH_OPEN, Length);
    if (Status != 0 || HgfsInLength < 14) {
        printf("hgfs: \"%s\" does not open as a folder: status %ld\n", Path, Status);
        return 1;
    }

    Search = Get32(HgfsIn + 10);
    for (Index = 0; ; Index += 1) {
        Put32(HgfsOut + 2 + 8, Search);
        Put32(HgfsOut + 2 + 12, Index);
        Status = Hgfs(HGFS_SEARCH_READ, 16);
        if (Status != 0 || HgfsInLength < 10 + HGFS_ATTRIBUTES + 4) {
            if (Status != 0) {
                printf("hgfs: entry %lu: status %ld\n", Index, Status);
            }

            break;
        }

        NameLength = Get32(HgfsIn + 10 + HGFS_ATTRIBUTES);
        if (NameLength == 0 || 10 + HGFS_ATTRIBUTES + 4 + NameLength > HgfsInLength) {
            break;
        }

        memcpy(&Size, HgfsIn + 10 + 4, 8);
        printf("%s %12I64u  %.*s\n", Get32(HgfsIn + 10) == 1 ? "<DIR>" : "     ", Size, (int)NameLength,
               (char *)HgfsIn + 10 + HGFS_ATTRIBUTES + 4);
    }

    printf("hgfs: %lu entries in \"%s\"\n", Index, Path);
    Put32(HgfsOut + 2 + 8, Search);
    Hgfs(HGFS_SEARCH_CLOSE, 12);
    return 0;
}

static int
HgfsCopy(
    const char *Path,
    const char *File,
    BOOL Put
    )

/*++

Routine Description:

    Copies a file of a shared folder to a file here, or one from here into
    a shared folder (made, or made empty if it is there).

--*/

{
    FILE *Local;
    ULONG Length;
    ULONG Handle;
    ULONG Count;
    ULONGLONG Offset = 0;
    LONG Status;

    Local = fopen(File, Put ? "rb" : "wb");
    if (Local == NULL) {
        printf("hgfs: \"%s\" does not open\n", File);
        return 1;
    }

    //
    // Open: the mode (reading; writing), what to do with a file that is or is not there (open
    // it; make it, empty), the permissions of a new one, the name.
    //

    Put32(HgfsOut + 2 + 8, Put ? 1 : 0);
    Put32(HgfsOut + 2 + 12, Put ? 4 : 0);
    HgfsOut[2 + 16] = 6;
    Length = 17 + HgfsName(HgfsOut + 2 + 17, Path);
    Status = Hgfs(HGFS_OPEN, Length);
    if (Status != 0 || HgfsInLength < 14) {
        printf("hgfs: \"%s\" does not open: status %ld\n", Path, Status);
        fclose(Local);
        return 1;
    }

    Handle = Get32(HgfsIn + 10);
    for (;;) {
        if (Put) {
            Count = (ULONG)fread(HgfsOut + 2 + 25, 1, HGFS_CHUNK, Local);
            if (Count == 0) {
                break;
            }

            Put32(HgfsOut + 2 + 8, Handle);
            HgfsOut[2 + 12] = 0;
            memcpy(HgfsOut + 2 + 13, &Offset, 8);
            Put32(HgfsOut + 2 + 21, Count);
            Status = Hgfs(HGFS_WRITE, 25 + Count);
            if (Status != 0 || HgfsInLength < 14 || Get32(HgfsIn + 10) != Count) {
                printf("hgfs: writing at %I64u: status %ld\n", Offset, Status);
                break;
            }

        } else {
            Put32(HgfsOut + 2 + 8, Handle);
            memcpy(HgfsOut + 2 + 12, &Offset, 8);
            Put32(HgfsOut + 2 + 20, HGFS_CHUNK);
            Status = Hgfs(HGFS_READ, 24);
            if (Status != 0 || HgfsInLength < 14) {
                printf("hgfs: reading at %I64u: status %ld\n", Offset, Status);
                break;
            }

            Count = Get32(HgfsIn + 10);
            if (Count == 0 || 14 + Count > HgfsInLength) {
                break;
            }

            fwrite(HgfsIn + 14, 1, Count, Local);
        }

        Offset += Count;
    }

    Put32(HgfsOut + 2 + 8, Handle);
    Hgfs(HGFS_CLOSE, 12);
    fclose(Local);
    printf("hgfs: %I64u bytes %s \"%s\"\n", Offset, Put ? "written to" : "read from", Path);
    return 0;
}

static void
Report(
    DWORD State
    )
{
    Status.dwServiceType = SERVICE_WIN32_OWN_PROCESS | SERVICE_INTERACTIVE_PROCESS;
    Status.dwCurrentState = State;
    Status.dwControlsAccepted = State == SERVICE_RUNNING ? SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_SHUTDOWN : 0;
    SetServiceStatus(StatusHandle, &Status);
}

static void WINAPI
Control(
    DWORD Code
    )
{
    if (Code == SERVICE_CONTROL_STOP || Code == SERVICE_CONTROL_SHUTDOWN) {
        Report(SERVICE_STOP_PENDING);
        SetEvent(StopEvent);
    }
}

static void
ListProvider(
    void
    )

/*++

Routine Description:

    Sees to it that the network provider of the shared-folders drive
    (pixphgnp.dll: it names the drive for Explorer) is in the system's list
    of providers, if it is installed. Network setup writes that list anew,
    so it is looked at each time the service starts.

--*/

{
    static const char OrderKey[] = "SYSTEM\\CurrentControlSet\\Control\\NetworkProvider\\Order";
    char Order[1024];
    DWORD Size = sizeof(Order) - 16;
    DWORD Type;
    HKEY Key;

    if (RegOpenKeyEx(HKEY_LOCAL_MACHINE, "SYSTEM\\CurrentControlSet\\Services\\pixphgfs\\NetworkProvider", 0, KEY_READ,
                     &Key) != ERROR_SUCCESS) {
        return;
    }

    RegCloseKey(Key);
    if (RegOpenKeyEx(HKEY_LOCAL_MACHINE, OrderKey, 0, KEY_READ | KEY_WRITE, &Key) != ERROR_SUCCESS) {
        return;
    }

    Order[0] = 0;
    if (RegQueryValueEx(Key, "ProviderOrder", NULL, &Type, (BYTE *)Order, &Size) != ERROR_SUCCESS) {
        Order[0] = 0;
    }

    Order[sizeof(Order) - 16] = 0;
    if (strstr(Order, "pixphgfs") == NULL) {
        if (Order[0] != 0) {
            strcat(Order, ",");
        }

        strcat(Order, "pixphgfs");
        RegSetValueEx(Key, "ProviderOrder", 0, REG_SZ, (BYTE *)Order, (DWORD)strlen(Order) + 1);
    }

    RegCloseKey(Key);
}

static void WINAPI
ServiceMain(
    DWORD Count,
    char **Arguments
    )
{
    StatusHandle = RegisterServiceCtrlHandler(SERVICE_NAME, Control);
    if (StatusHandle == NULL) {
        return;
    }

    Report(SERVICE_RUNNING);
    ListProvider();
    Run();
    Report(SERVICE_STOPPED);
}

static int
Install(
    BOOL Remove
    )
{
    SC_HANDLE Manager;
    SC_HANDLE Service;
    SERVICE_STATUS Stopped;
    char Path[MAX_PATH + 2];
    int Result = 1;

    Manager = OpenSCManager(NULL, NULL, SC_MANAGER_ALL_ACCESS);
    if (Manager == NULL) {
        printf("pixpvmt: the service manager does not open: error %lu\n", GetLastError());
        return 1;
    }

    if (Remove) {
        Service = OpenService(Manager, SERVICE_NAME, SERVICE_ALL_ACCESS);
        if (Service != NULL) {
            ControlService(Service, SERVICE_CONTROL_STOP, &Stopped);
            Result = DeleteService(Service) ? 0 : 1;
            CloseServiceHandle(Service);
        }

    } else {
        Path[0] = '"';
        GetModuleFileName(NULL, Path + 1, MAX_PATH - 1);
        strcat(Path, "\"");
        Service = CreateService(Manager, SERVICE_NAME, SERVICE_DISPLAY, SERVICE_ALL_ACCESS,
                                SERVICE_WIN32_OWN_PROCESS | SERVICE_INTERACTIVE_PROCESS, SERVICE_AUTO_START,
                                SERVICE_ERROR_NORMAL, Path, NULL, NULL, NULL, NULL, NULL);

        if (Service == NULL && GetLastError() == ERROR_SERVICE_EXISTS) {
            Service = OpenService(Manager, SERVICE_NAME, SERVICE_ALL_ACCESS);
        }

        if (Service != NULL) {
            Result = (StartService(Service, 0, NULL) || GetLastError() == ERROR_SERVICE_ALREADY_RUNNING) ? 0 : 1;
            CloseServiceHandle(Service);
        }
    }

    printf("pixpvmt: %s: %s (error %lu)\n", Remove ? "remove" : "install", Result == 0 ? "done" : "failed",
           Result == 0 ? 0 : GetLastError());

    CloseServiceHandle(Manager);
    return Result;
}

int __cdecl
main(
    int Count,
    char **Arguments
    )
{
    static SERVICE_TABLE_ENTRY Table[] = {
        { SERVICE_NAME, ServiceMain },
        { NULL, NULL }
    };

    StopEvent = CreateEvent(NULL, TRUE, FALSE, NULL);
    if (Count > 1 && _stricmp(Arguments[1], "install") == 0) {
        return Install(FALSE);
    }

    if (Count > 1 && _stricmp(Arguments[1], "remove") == 0) {
        return Install(TRUE);
    }

    if (Count > 1 && _stricmp(Arguments[1], "probe") == 0) {
        Foreground = TRUE;
        printf("pixpvmt: %s\n", Probe() ? "a VMware machine" : "not a VMware machine");
        return 0;
    }

    if (Count > 1 && _stricmp(Arguments[1], "info") == 0) {
        Foreground = TRUE;
        InitializeCriticalSection(&CallLock);
        GuestInformation(TRUE);
        return 0;
    }

    if (Count > 2 && _stricmp(Arguments[1], "rpc") == 0) {
        char Text[1024];
        char Answer[1024];
        int i;

        //
        // A command of the guest sent to the host as it is, and the host's answer.
        //

        Foreground = TRUE;
        InitializeCriticalSection(&CallLock);
        Text[0] = 0;
        for (i = 2; i < Count && strlen(Text) + strlen(Arguments[i]) + 2 < sizeof(Text); i++) {
            if (i > 2) {
                strcat(Text, " ");
            }

            strcat(Text, Arguments[i]);
        }

        printf("rpc: \"%s\" -> %s (%s)\n", Text, HostCommand(Text, Answer, sizeof(Answer)) ? "taken" : "refused", Answer);
        return 0;
    }

    if (Count > 3 && _stricmp(Arguments[1], "size") == 0) {
        Foreground = TRUE;
        SetResolution(strtoul(Arguments[2], NULL, 10), strtoul(Arguments[3], NULL, 10));
        return 0;
    }

    if (Count > 2 && _stricmp(Arguments[1], "hgfs") == 0) {
        Foreground = TRUE;
        InitializeCriticalSection(&CallLock);
        if (!Probe()) {
            printf("pixpvmt: not a VMware machine\n");
            return 1;
        }

        if (Count > 3 && _stricmp(Arguments[2], "name") == 0) {
            char Remote[MAX_PATH];
            DWORD Length = sizeof(Remote);
            DWORD Result = WNetGetConnection(Arguments[3], Remote, &Length);

            printf("hgfs: %s is %s (result %lu)\n", Arguments[3], Result == NO_ERROR ? Remote : "not connected", Result);
            return Result != NO_ERROR;
        }

        if (_stricmp(Arguments[2], "list") == 0) {
            return HgfsList(Count > 3 ? Arguments[3] : "");
        }

        if (Count > 4 && _stricmp(Arguments[2], "get") == 0) {
            return HgfsCopy(Arguments[3], Arguments[4], FALSE);
        }

        if (Count > 4 && _stricmp(Arguments[2], "put") == 0) {
            return HgfsCopy(Arguments[4], Arguments[3], TRUE);
        }
    }

    if (Count > 1 && _stricmp(Arguments[1], "run") == 0) {
        Foreground = TRUE;
        Run();
        return 0;
    }

    if (!StartServiceCtrlDispatcher(Table)) {
        printf("pixpvmt install | remove | run | probe | size WIDTH HEIGHT | hgfs list [PATH] | hgfs get PATH FILE | hgfs put FILE PATH\n");
        return 1;
    }

    return 0;
}
