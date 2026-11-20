/*++

Module Name:

    ftp.c

Abstract:

    This is the ftp command: the client of the file transfer protocol
    (RFC 959), with the commands of the ftp of BSD. No tree has its source;
    this one is written to the behaviour of the ftp.exe of XP SP1: its
    switches, its commands, what it sends (XPWD, XMKD, XRMD; PORT for each
    data connection) and its message texts (localmsg.mc).

    Not in this one: IPv6 (EPRT), the -T stress switches, and the expansion
    of wildcards in the local name of put, send and append (mput has it).

Environment:

    User mode, console.

--*/

#include <windows.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <ctype.h>
#include <io.h>
#include <direct.h>
#include "localmsg.h"

#define LINE_SIZE   1024
#define MAX_WORDS   32
#define HASH_BYTES  2048

static SOCKET Control = INVALID_SOCKET;
static BOOL Connected = FALSE;
static CHAR HostName[256];
static INT ReplyCode;
static CHAR ReplyLine[LINE_SIZE];
static UCHAR ControlBuffer[512];
static INT ControlHave;
static INT ControlAt;

static BOOL Verbose = TRUE;
static BOOL Debug = FALSE;
static BOOL Trace = FALSE;
static BOOL Bell = FALSE;
static BOOL Prompting = TRUE;
static BOOL Globbing = TRUE;
static BOOL Hash = FALSE;
static BOOL AutoLogin = TRUE;
static BOOL Anonymous = FALSE;
static BOOL AnyInterface = FALSE;
static BOOL Binary = FALSE;
static ULONG BufferSize = 4096;
static FILE *Input;
static BOOL FromScript = FALSE;
static volatile LONG Transferring;
static volatile LONG AbortTransfer;

typedef struct _ARGS {
    INT Count;
    PSTR Word[MAX_WORDS];
    CHAR Line[LINE_SIZE];
    CHAR More[2][LINE_SIZE];
    INT Asked;
} ARGS, *PARGS;

static
VOID
PutMsg (
    IN INT Handle,
    IN DWORD Message,
    ...
    )
{
    va_list Arguments;
    PSTR Text;
    DWORD Length;

    fflush(stdout);
    va_start(Arguments, Message);
    Length = FormatMessageA(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_HMODULE,
                            NULL,
                            Message,
                            0,
                            (PSTR)&Text,
                            0,
                            &Arguments);

    va_end(Arguments);
    if (Length == 0) {
        return;
    }

    CharToOemBuffA(Text, Text, Length);
    _write(Handle, Text, Length);
    LocalFree(Text);
}

static
PCSTR
OnOff (
    IN BOOL On
    )
{
    static CHAR Text[2][32];

    if (FormatMessageA(FORMAT_MESSAGE_FROM_HMODULE, NULL, On ? MSG_10093 : MSG_10094, 0, Text[On ? 1 : 0], 32, NULL) == 0) {
        return On ? "On" : "Off";
    }

    return Text[On ? 1 : 0];
}

static
VOID
SocketError (
    IN DWORD Message
    )
{
    DWORD Error = WSAGetLastError();
    CHAR Text[256];

    PutMsg(2, Message);
    if (FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, Error, 0, Text, sizeof(Text), NULL) != 0) {
        CharToOemBuffA(Text, Text, (DWORD)strlen(Text));
        fprintf(stderr, "%s", Text);

    } else {
        fprintf(stderr, "%lu\n", Error);
    }

    fflush(stderr);
}

static
BOOL
ReadLine (
    OUT PSTR Line,
    IN INT Size
    )

/*++

Routine Description:

    This function reads a line of what is typed, or of the script: the
    commands and the answers to what a command asks for alike.

--*/

{
    PSTR End;

    fflush(stdout);
    if (fgets(Line, Size, Input) == NULL) {
        Line[0] = 0;
        return FALSE;
    }

    End = Line + strlen(Line);
    while (End > Line && (End[-1] == '\n' || End[-1] == '\r')) {
        *--End = 0;
    }

    if (FromScript) {
        printf("%s\n", Line);
    }

    return TRUE;
}

static
VOID
Split (
    IN OUT PARGS Args,
    IN PSTR Text
    )

/*++

Routine Description:

    This function adds the words of a line to the arguments; a word in
    quotes may have blanks in it.

--*/

{
    while (Args->Count < MAX_WORDS) {
        while (*Text == ' ' || *Text == '\t') {
            Text += 1;
        }

        if (*Text == 0) {
            break;
        }

        if (*Text == '"') {
            Text += 1;
            Args->Word[Args->Count++] = Text;
            while (*Text != 0 && *Text != '"') {
                Text += 1;
            }

        } else {
            Args->Word[Args->Count++] = Text;
            while (*Text != 0 && *Text != ' ' && *Text != '\t') {
                Text += 1;
            }
        }

        if (*Text != 0) {
            *Text++ = 0;
        }
    }
}

static
BOOL
Need (
    IN OUT PARGS Args,
    IN INT Count,
    IN DWORD Ask
    )

/*++

Routine Description:

    This function asks for the arguments a command was not given.

--*/

{
    if (Args->Count >= Count) {
        return TRUE;
    }

    PutMsg(1, Ask);
    if (Args->Asked < 2 && ReadLine(Args->More[Args->Asked], LINE_SIZE)) {
        Args->Asked += 1;
        Split(Args, Args->More[Args->Asked - 1]);
    }

    return Args->Count >= Count;
}

static
INT
ControlChar (
    VOID
    )
{
    if (ControlAt >= ControlHave) {
        ControlHave = recv(Control, (PCHAR)ControlBuffer, sizeof(ControlBuffer), 0);
        ControlAt = 0;
        if (ControlHave <= 0) {
            ControlHave = 0;
            return -1;
        }
    }

    return ControlBuffer[ControlAt++];
}

static
VOID
Lost (
    VOID
    )
{
    if (Control != INVALID_SOCKET) {
        closesocket(Control);
        Control = INVALID_SOCKET;
    }

    Connected = FALSE;
    ControlHave = ControlAt = 0;
}

static
INT
GetReply (
    IN BOOL Show
    )

/*++

Routine Description:

    This function reads a reply of the server, all of its lines, and
    prints it.

Return Value:

    The first digit of the code of the reply; 4 if the connection is gone.

--*/

{
    INT Code = 0;
    BOOL Continues = FALSE;

    for (;;) {
        CHAR Line[LINE_SIZE];
        INT Length = 0;
        INT Char;

        while ((Char = ControlChar()) != -1 && Char != '\n') {
            if (Char != '\r' && Length < LINE_SIZE - 1) {
                Line[Length++] = (CHAR)Char;
            }
        }

        Line[Length] = 0;
        if (Char == -1) {
            Lost();
            PutMsg(1, MSG_10081);
            ReplyCode = 421;
            return 4;
        }

        if (Show) {
            printf("%s\n", Line);
        }

        if (Length >= 3 && isdigit((UCHAR)Line[0]) && isdigit((UCHAR)Line[1]) && isdigit((UCHAR)Line[2])) {
            INT This = atoi(Line);

            if (!Continues) {
                Code = This;
                if (Line[3] != '-') {
                    strcpy(ReplyLine, Line);
                    break;
                }

                Continues = TRUE;

            } else if (This == Code && Line[3] != '-') {
                strcpy(ReplyLine, Line);
                break;
            }

        } else if (!Continues) {
            continue;
        }
    }

    fflush(stdout);
    ReplyCode = Code;
    if (Code == 421) {
        Lost();
    }

    return Code / 100;
}

static
INT
Command (
    IN PCSTR Format,
    ...
    )

/*++

Routine Description:

    This function sends a command to the server and reads the reply.

--*/

{
    CHAR Line[LINE_SIZE + 8];
    va_list Arguments;
    INT Length;

    if (Control == INVALID_SOCKET) {
        PutMsg(1, MSG_10080);
        printf("\n");
        return 0;
    }

    va_start(Arguments, Format);
    Length = _vsnprintf(Line, LINE_SIZE, Format, Arguments);
    va_end(Arguments);
    if (Length < 0) {
        Length = LINE_SIZE;
    }

    Line[Length] = 0;
    if (Debug) {
        PutMsg(1, MSG_10079);
        printf("%s\n", strncmp(Line, "PASS ", 5) == 0 ? "PASS XXXX" : Line);
        fflush(stdout);
    }

    strcpy(Line + Length, "\r\n");
    if (send(Control, Line, Length + 2, 0) != Length + 2) {
        Lost();
        PutMsg(1, MSG_10081);
        return 4;
    }

    return GetReply(Verbose);
}

static
VOID
ReadPassword (
    OUT PSTR Line,
    IN INT Size
    )
{
    HANDLE Console = GetStdHandle(STD_INPUT_HANDLE);
    DWORD Mode;
    BOOL IsConsole = !FromScript && GetConsoleMode(Console, &Mode);

    if (IsConsole) {
        SetConsoleMode(Console, Mode & ~ENABLE_ECHO_INPUT);
    }

    if (!ReadLine(Line, Size) && !FromScript) {
        PutMsg(2, MSG_10070);
    }

    if (IsConsole) {
        SetConsoleMode(Console, Mode);
        printf("\n");
    }
}

static
BOOL
Login (
    IN PCSTR User,
    IN PCSTR Password,
    IN PCSTR Account
    )
{
    CHAR Line[LINE_SIZE];
    INT Reply;

    Reply = Command("USER %s", User);
    if (Reply == 3) {
        if (Password == NULL) {
            PutMsg(1, MSG_10092);
            ReadPassword(Line, sizeof(Line));
            Password = Line;
        }

        Reply = Command("PASS %s", Password);
    }

    if (Reply == 3) {
        if (Account == NULL) {
            PutMsg(1, MSG_10064);
            ReadPassword(Line, sizeof(Line));
            Account = Line;
        }

        Reply = Command("ACCT %s", Account);
    }

    if (Reply != 2) {
        PutMsg(1, MSG_10065);
        return FALSE;
    }

    return TRUE;
}

static
VOID
Open (
    IN PCSTR Host,
    IN PCSTR Port
    )
{
    struct addrinfo Hints;
    struct addrinfo *List;
    struct addrinfo *Each;
    CHAR Line[LINE_SIZE];
    BOOL On = TRUE;

    RtlZeroMemory(&Hints, sizeof(Hints));
    Hints.ai_family = AF_INET;
    Hints.ai_socktype = SOCK_STREAM;
    Hints.ai_flags = AI_CANONNAME;
    if (getaddrinfo(Host, Port != NULL ? Port : "21", &Hints, &List) != 0) {
        PutMsg(1, MSG_10071, Host);
        return;
    }

    for (Each = List; Each != NULL; Each = Each->ai_next) {
        Control = socket(Each->ai_family, Each->ai_socktype, Each->ai_protocol);
        if (Control == INVALID_SOCKET) {
            SocketError(MSG_10072);
            break;
        }

        if (connect(Control, Each->ai_addr, (INT)Each->ai_addrlen) == 0) {
            break;
        }

        if (Each->ai_next == NULL) {
            SocketError(MSG_10076);
        }

        closesocket(Control);
        Control = INVALID_SOCKET;
    }

    if (Control == INVALID_SOCKET) {
        freeaddrinfo(List);
        return;
    }

    strncpy(HostName, List->ai_canonname != NULL && List->ai_canonname[0] != 0 ? List->ai_canonname : Host, sizeof(HostName) - 1);
    freeaddrinfo(List);
    setsockopt(Control, SOL_SOCKET, SO_KEEPALIVE, (PCHAR)&On, sizeof(On));
    Connected = TRUE;
    ControlHave = ControlAt = 0;
    Binary = FALSE;
    PutMsg(1, MSG_10036, HostName);
    if (GetReply(Verbose) != 2) {
        Lost();
        return;
    }

    if (Anonymous) {
        CHAR User[256] = "";
        CHAR Local[256] = "";
        DWORD Size = sizeof(User);

        GetUserNameA(User, &Size);
        gethostname(Local, sizeof(Local));
        if (Command("USER anonymous") == 3 && Command("PASS %s@%s", User, Local) == 2 || ReplyCode / 100 == 2) {
            PutMsg(1, MSG_10144, User, Local);

        } else {
            PutMsg(1, MSG_10143);
        }

    } else if (AutoLogin) {
        PutMsg(1, MSG_10078, HostName, "(none)");
        ReadLine(Line, sizeof(Line));
        Login(Line, NULL, NULL);
    }
}

static
SOCKET
Listen (
    VOID
    )

/*++

Routine Description:

    This function makes the socket the server is to connect to for the data
    of a transfer, and tells the server its address (PORT).

--*/

{
    struct sockaddr_in Address;
    INT Size = sizeof(Address);
    SOCKET Socket;
    PUCHAR A;
    PUCHAR P;

    if (getsockname(Control, (struct sockaddr *)&Address, &Size) != 0) {
        SocketError(MSG_10077);
        return INVALID_SOCKET;
    }

    Socket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (Socket == INVALID_SOCKET) {
        SocketError(MSG_10072);
        return INVALID_SOCKET;
    }

    Address.sin_port = 0;
    if (AnyInterface) {
        struct sockaddr_in Any = Address;

        Any.sin_addr.s_addr = INADDR_ANY;
        Size = bind(Socket, (struct sockaddr *)&Any, sizeof(Any));

    } else {
        Size = bind(Socket, (struct sockaddr *)&Address, sizeof(Address));
    }

    if (Size != 0) {
        SocketError(MSG_10074);
        closesocket(Socket);
        return INVALID_SOCKET;
    }

    if (listen(Socket, 1) != 0) {
        SocketError(MSG_10089);
        closesocket(Socket);
        return INVALID_SOCKET;
    }

    {
        struct sockaddr_in Bound;

        Size = sizeof(Bound);
        if (getsockname(Socket, (struct sockaddr *)&Bound, &Size) != 0) {
            SocketError(MSG_10077);
            closesocket(Socket);
            return INVALID_SOCKET;
        }

        Address.sin_port = Bound.sin_port;
    }

    A = (PUCHAR)&Address.sin_addr;
    P = (PUCHAR)&Address.sin_port;
    if (Command("PORT %d,%d,%d,%d,%d,%d", A[0], A[1], A[2], A[3], P[0], P[1]) != 2) {
        closesocket(Socket);
        return INVALID_SOCKET;
    }

    return Socket;
}

static
SOCKET
Accept (
    IN SOCKET Listener
    )
{
    SOCKET Data = accept(Listener, NULL, NULL);

    if (Data == INVALID_SOCKET) {
        SocketError(MSG_10090);
    }

    closesocket(Listener);
    return Data;
}

static
VOID
Statistics (
    IN DWORD Message,
    IN ULONG Bytes,
    IN DWORD Milliseconds
    )
{
    if (!Verbose) {
        return;
    }

    PutMsg(1, Message, Bytes);
    printf("%.2f", Milliseconds / 1000.0);
    PutMsg(1, MSG_10139);
    printf("%.2f", Milliseconds != 0 ? Bytes / (double)Milliseconds : Bytes * 1000.0);
    PutMsg(1, MSG_10140);
}

static
BOOL
SetType (
    VOID
    )
{
    return Command("TYPE %s", Binary ? "I" : "A") == 2;
}

static
BOOL
Receive (
    IN PCSTR Verb,
    IN PCSTR Remote,
    IN PCSTR Local,
    IN PCSTR Mode,
    IN BOOL Ascii
    )

/*++

Routine Description:

    This function takes what the server sends for a command (RETR, LIST,
    NLST) into a local file, or prints it ("-").

--*/

{
    FILE *File = stdout;
    SOCKET Listener;
    SOCKET Data;
    PCHAR Buffer;
    ULONG Bytes = 0;
    ULONG Hashes = 0;
    DWORD Start;
    INT Count;
    BOOL ToFile = Local != NULL && strcmp(Local, "-") != 0;
    BOOL Ok;

    if (!Ascii && !SetType()) {
        return FALSE;
    }

    if (Ascii && Binary && Command("TYPE A") != 2) {
        return FALSE;
    }

    Listener = Listen();
    if (Listener == INVALID_SOCKET) {
        return FALSE;
    }

    if ((Remote != NULL ? Command("%s %s", Verb, Remote) : Command("%s", Verb)) != 1) {
        closesocket(Listener);
        if (Ascii && Binary) {
            Command("TYPE I");
        }

        return FALSE;
    }

    if (ToFile) {
        File = fopen(Local, Mode);
        if (File == NULL) {
            PutMsg(1, MSG_10084, Local);
        }
    }

    Data = Accept(Listener);
    Buffer = (PCHAR)malloc(BufferSize);
    if (Data == INVALID_SOCKET || Buffer == NULL || File == NULL) {
        if (Buffer == NULL) {
            PutMsg(2, MSG_10095);
        }

        if (Data != INVALID_SOCKET) {
            closesocket(Data);
        }

        if (File != NULL && ToFile) {
            fclose(File);
        }

        free(Buffer);
        GetReply(Verbose);
        return FALSE;
    }

    Start = GetTickCount();
    InterlockedExchange((PLONG)&AbortTransfer, 0);
    InterlockedExchange((PLONG)&Transferring, 1);
    while (!AbortTransfer && (Count = recv(Data, Buffer, BufferSize, 0)) > 0) {
        Bytes += Count;
        if (!ToFile) {

            //
            // (printed: the stream puts the carriage returns back)
            //

            INT From;
            INT To = 0;

            for (From = 0; From < Count; From += 1) {
                if (Buffer[From] != '\r') {
                    Buffer[To++] = Buffer[From];
                }
            }

            Count = To;
        }

        if (fwrite(Buffer, 1, Count, File) != (size_t)Count) {
            PutMsg(2, MSG_10084, ToFile ? Local : "-");
            break;
        }

        if (Hash && ToFile) {
            while (Hashes < Bytes / HASH_BYTES) {
                putchar('#');
                Hashes += 1;
            }

            fflush(stdout);
        }
    }

    InterlockedExchange((PLONG)&Transferring, 0);
    if (Hash && ToFile && Hashes != 0) {
        printf("\n");
    }

    if (Count < 0 && !AbortTransfer) {
        SocketError(MSG_10086);
    }

    closesocket(Data);
    free(Buffer);
    if (ToFile) {
        fclose(File);

    } else {
        fflush(stdout);
    }

    if (AbortTransfer) {
        PutMsg(1, MSG_10142);
        Command("ABOR");
        if (ReplyCode / 100 == 4 && Connected) {
            GetReply(Verbose);
        }

        Ok = FALSE;

    } else {
        Ok = GetReply(Verbose) == 2;
        if (Ok) {
            Statistics(MSG_10137, Bytes, GetTickCount() - Start);
        }
    }

    if (Ascii && Binary && Connected) {
        Command("TYPE I");
    }

    if (Bell) {
        putchar('\a');
    }

    return Ok;
}

static
BOOL
Transmit (
    IN PCSTR Verb,
    IN PCSTR Local,
    IN PCSTR Remote
    )

/*++

Routine Description:

    This function sends a local file to the server (STOR, APPE).

--*/

{
    FILE *File;
    SOCKET Listener;
    SOCKET Data;
    PCHAR Buffer;
    PCHAR Out;
    ULONG Bytes = 0;
    ULONG Hashes = 0;
    DWORD Start;
    DWORD Attributes = GetFileAttributesA(Local);
    INT Count;
    CHAR Last = 0;
    BOOL Ok;

    if (Attributes == INVALID_FILE_ATTRIBUTES) {
        printf("%s: ", Local);
        PutMsg(1, MSG_10096);
        printf("\n");
        return FALSE;
    }

    if (Attributes & FILE_ATTRIBUTE_DIRECTORY) {
        PutMsg(1, MSG_10082, Local);
        printf("\n");
        return FALSE;
    }

    File = fopen(Local, "rb");
    if (File == NULL) {
        PutMsg(1, MSG_10084, Local);
        return FALSE;
    }

    Buffer = (PCHAR)malloc(BufferSize * 3);
    if (Buffer == NULL) {
        PutMsg(2, MSG_10095);
        fclose(File);
        return FALSE;
    }

    Out = Buffer + BufferSize;
    if (!SetType() || (Listener = Listen()) == INVALID_SOCKET) {
        fclose(File);
        free(Buffer);
        return FALSE;
    }

    if (Command("%s %s", Verb, Remote) != 1) {
        closesocket(Listener);
        fclose(File);
        free(Buffer);
        return FALSE;
    }

    Data = Accept(Listener);
    if (Data == INVALID_SOCKET) {
        fclose(File);
        free(Buffer);
        GetReply(Verbose);
        return FALSE;
    }

    Start = GetTickCount();
    InterlockedExchange((PLONG)&AbortTransfer, 0);
    InterlockedExchange((PLONG)&Transferring, 1);
    while (!AbortTransfer && (Count = (INT)fread(Buffer, 1, BufferSize, File)) > 0) {
        PCHAR Send = Buffer;
        INT Sent = 0;

        if (!Binary) {

            //
            // (as text: each line ends with a carriage return and a line
            // feed on the way)
            //

            INT From;
            INT To = 0;

            for (From = 0; From < Count; From += 1) {
                if (Buffer[From] == '\n' && Last != '\r') {
                    Out[To++] = '\r';
                }

                Last = Buffer[From];
                Out[To++] = Last;
            }

            Send = Out;
            Count = To;
        }

        while (Sent < Count) {
            INT Each = send(Data, Send + Sent, Count - Sent, 0);

            if (Each <= 0) {
                break;
            }

            Sent += Each;
        }

        if (Sent < Count) {
            SocketError(MSG_10083);
            break;
        }

        Bytes += Count;
        if (Hash) {
            while (Hashes < Bytes / HASH_BYTES) {
                putchar('#');
                Hashes += 1;
            }

            fflush(stdout);
        }
    }

    InterlockedExchange((PLONG)&Transferring, 0);
    if (Hash && Hashes != 0) {
        printf("\n");
    }

    fclose(File);
    free(Buffer);
    closesocket(Data);
    if (AbortTransfer) {
        PutMsg(1, MSG_10142);
    }

    Ok = GetReply(Verbose) == 2;
    if (Ok && !AbortTransfer) {
        Statistics(MSG_10138, Bytes, GetTickCount() - Start);
    }

    if (Bell) {
        putchar('\a');
    }

    return Ok;
}

static
INT
Confirm (
    IN PCSTR Verb,
    IN PCSTR Name
    )

/*++

Routine Description:

    This function asks about a file of a command for many files: y, n, or
    q for no more of them.

Return Value:

    1 for yes, 0 for no, -1 to stop.

--*/

{
    CHAR Line[LINE_SIZE];

    if (!Prompting) {
        return 1;
    }

    printf("%s %s? ", Verb, Name);
    if (!ReadLine(Line, sizeof(Line))) {
        return -1;
    }

    switch (tolower((UCHAR)Line[0])) {
    case 'n': return 0;
    case 'q': return -1;
    default: return 1;
    }
}

static
FILE *
RemoteList (
    IN PCSTR Pattern,
    OUT PSTR TempName
    )

/*++

Routine Description:

    This function has the server name the files a pattern stands for, into
    a temporary file.

--*/

{
    BOOL WasVerbose = Verbose;
    PSTR Name = _tempnam(NULL, "ftp");
    FILE *File = NULL;

    if (Name == NULL) {
        PutMsg(2, MSG_10095);
        return NULL;
    }

    strcpy(TempName, Name);
    free(Name);
    Verbose = FALSE;
    if (Receive("NLST", Pattern, TempName, "wb", TRUE)) {
        File = fopen(TempName, "rt");
    }

    Verbose = WasVerbose;
    if (File == NULL) {
        PutMsg(1, MSG_10034);
        _unlink(TempName);
    }

    return File;
}

typedef VOID (*HANDLER)(PARGS Args);

static VOID CmdHelp(PARGS Args);

static
VOID
Toggle (
    IN OUT PBOOL Flag,
    IN DWORD Message
    )
{
    *Flag = !*Flag;
    PutMsg(1, Message, OnOff(*Flag));
}

static VOID CmdBell(PARGS Args) { Toggle(&Bell, MSG_10041); }
static VOID CmdTrace(PARGS Args) { Toggle(&Trace, MSG_10042); }
static VOID CmdVerbose(PARGS Args) { Toggle(&Verbose, MSG_10046); }
static VOID CmdPrompt(PARGS Args) { Toggle(&Prompting, MSG_10048); }
static VOID CmdGlob(PARGS Args) { Toggle(&Globbing, MSG_10049); }
static VOID CmdDebug(PARGS Args) { Toggle(&Debug, MSG_10050); }

static
VOID
CmdHash (
    PARGS Args
    )
{
    Hash = !Hash;
    PutMsg(1, MSG_10043, OnOff(Hash));
    if (Hash) {
        PutMsg(1, MSG_10044, HASH_BYTES);
    }

    printf("\n");
}

static
VOID
CmdType (
    PARGS Args
    )
{
    PCSTR Name = Args->Count > 1 ? Args->Word[1] : Args->Word[0];

    if (_stricmp(Args->Word[0], "type") == 0 && Args->Count < 2) {
        PutMsg(1, MSG_10021, Binary ? "binary" : "ascii");
        return;
    }

    if (Args->Count > 2) {
        PutMsg(1, MSG_10018, Args->Word[0]);
        PutMsg(1, MSG_10019, " ascii |", " binary | image");
        PutMsg(1, MSG_10020);
        return;
    }

    if (_stricmp(Name, "ascii") == 0) {
        Binary = FALSE;

    } else if (_stricmp(Name, "binary") == 0 || _stricmp(Name, "image") == 0) {
        Binary = TRUE;

    } else {
        PutMsg(1, MSG_10022, Name);
        return;
    }

    SetType();
}

static
VOID
CmdOpen (
    PARGS Args
    )
{
    if (Connected) {
        PutMsg(1, MSG_10014, HostName);
        return;
    }

    if (!Need(Args, 2, MSG_10015) || Args->Count > 3) {
        PutMsg(1, MSG_10016, Args->Word[0]);
        return;
    }

    if (Args->Count == 3 && atoi(Args->Word[2]) <= 0) {
        PutMsg(1, MSG_10017, Args->Word[0], Args->Word[2]);
        return;
    }

    Open(Args->Word[1], Args->Count == 3 ? Args->Word[2] : NULL);
}

static
VOID
CmdClose (
    PARGS Args
    )
{
    if (Connected) {
        Command("QUIT");
    }

    Lost();
}

static
VOID
CmdQuit (
    PARGS Args
    )
{
    CmdClose(Args);
    exit(0);
}

static
VOID
CmdUser (
    PARGS Args
    )
{
    if (!Need(Args, 2, MSG_10062) || Args->Count > 4) {
        PutMsg(1, MSG_10063, Args->Word[0]);
        return;
    }

    Login(Args->Word[1], Args->Count > 2 ? Args->Word[2] : NULL, Args->Count > 3 ? Args->Word[3] : NULL);
}

static
VOID
CmdCd (
    PARGS Args
    )
{
    if (!Need(Args, 2, MSG_10051)) {
        PutMsg(1, MSG_10052, Args->Word[0]);
        return;
    }

    Command("CWD %s", Args->Word[1]);
}

static
VOID
CmdLcd (
    PARGS Args
    )
{
    CHAR Directory[MAX_PATH];

    if (Args->Count > 2) {
        PutMsg(1, MSG_10053, Args->Word[0]);
        return;
    }

    if (Args->Count == 2 && !SetCurrentDirectoryA(Args->Word[1])) {
        printf("%s: ", Args->Word[1]);
        PutMsg(1, MSG_10096);
        printf("\n");
        return;
    }

    GetCurrentDirectoryA(sizeof(Directory), Directory);
    PutMsg(1, MSG_10054, Directory);
}

static
VOID
CmdDelete (
    PARGS Args
    )
{
    if (!Need(Args, 2, MSG_10028)) {
        PutMsg(1, MSG_10055, Args->Word[0]);
        return;
    }

    Command("DELE %s", Args->Word[1]);
}

static
VOID
CmdList (
    PARGS Args
    )
{
    if (Args->Count > 3) {
        PutMsg(1, MSG_10059, Args->Word[0]);
        return;
    }

    Receive(_stricmp(Args->Word[0], "ls") == 0 ? "NLST" : "LIST",
            Args->Count > 1 ? Args->Word[1] : NULL,
            Args->Count > 2 ? Args->Word[2] : "-",
            "wb",
            TRUE);
}

static
VOID
CmdMultiList (
    PARGS Args
    )

/*++

Routine Description:

    mdir, mls: the listings of several remote directories into one local
    file, the last argument.

--*/

{
    INT Index;
    PCSTR Local;

    if (!Need(Args, 2, MSG_10032) || !Need(Args, 3, MSG_10026)) {
        PutMsg(1, MSG_10060, Args->Word[0]);
        return;
    }

    Local = Args->Word[Args->Count - 1];
    for (Index = 1; Index < Args->Count - 1; Index += 1) {
        if (!Receive(_stricmp(Args->Word[0], "mls") == 0 ? "NLST" : "LIST", Args->Word[Index], Local, Index == 1 ? "wb" : "ab", TRUE) &&
            !Connected) {

            break;
        }
    }
}

static
PCSTR
LastPart (
    IN PCSTR Name
    )
{
    PCSTR Slash = strrchr(Name, '/');
    PCSTR Back = strrchr(Name, '\\');

    if (Back != NULL && (Slash == NULL || Back > Slash)) {
        Slash = Back;
    }

    return Slash != NULL ? Slash + 1 : Name;
}

static
VOID
CmdGet (
    PARGS Args
    )
{
    if (!Need(Args, 2, MSG_10028)) {
        PutMsg(1, MSG_10031, Args->Word[0]);
        return;
    }

    if (Args->Count == 2 && Args->Asked != 0) {
        Need(Args, 3, MSG_10026);
    }

    if (Args->Count > 3) {
        PutMsg(1, MSG_10031, Args->Word[0]);
        return;
    }

    Receive("RETR", Args->Word[1], Args->Count > 2 ? Args->Word[2] : Args->Word[1], "wb", FALSE);
}

static
VOID
CmdPut (
    PARGS Args
    )
{
    if (!Need(Args, 2, MSG_10026)) {
        PutMsg(1, MSG_10027, Args->Word[0]);
        return;
    }

    if (Args->Count == 2 && Args->Asked != 0) {
        Need(Args, 3, MSG_10028);
    }

    if (Args->Count > 3) {
        PutMsg(1, MSG_10027, Args->Word[0]);
        return;
    }

    Transmit(_stricmp(Args->Word[0], "append") == 0 ? "APPE" : "STOR",
             Args->Word[1],
             Args->Count > 2 ? Args->Word[2] : Args->Word[1]);
}

static
VOID
CmdMget (
    PARGS Args
    )

/*++

Routine Description:

    mget, mdelete: each of the remote files the arguments stand for, asked
    about one by one.

--*/

{
    BOOL Delete = _stricmp(Args->Word[0], "mdelete") == 0;
    INT Index;

    if (!Need(Args, 2, MSG_10032)) {
        PutMsg(1, MSG_10033, Args->Word[0]);
        return;
    }

    for (Index = 1; Index < Args->Count && Connected; Index += 1) {
        CHAR TempName[MAX_PATH];
        CHAR Name[LINE_SIZE];
        FILE *List = RemoteList(Args->Word[Index], TempName);
        INT Answer = 1;

        if (List == NULL) {
            continue;
        }

        while (Answer >= 0 && Connected && fgets(Name, sizeof(Name), List) != NULL) {
            Name[strcspn(Name, "\r\n")] = 0;
            if (Name[0] == 0) {
                continue;
            }

            Answer = Confirm(Args->Word[0], Name);
            if (Answer > 0) {
                if (Delete) {
                    Command("DELE %s", Name);

                } else {
                    Receive("RETR", Name, LastPart(Name), "wb", FALSE);
                }
            }
        }

        fclose(List);
        if (_unlink(TempName) != 0) {
            PutMsg(1, MSG_10035);
        }

        if (Answer < 0) {
            break;
        }
    }
}

static
VOID
CmdMput (
    PARGS Args
    )
{
    INT Index;
    INT Answer = 1;

    if (!Need(Args, 2, MSG_10029)) {
        PutMsg(1, MSG_10030, Args->Word[0]);
        return;
    }

    for (Index = 1; Index < Args->Count && Answer >= 0 && Connected; Index += 1) {
        WIN32_FIND_DATAA Find;
        HANDLE Handle;
        CHAR Path[MAX_PATH * 2];
        size_t Directory = LastPart(Args->Word[Index]) - Args->Word[Index];

        if (!Globbing) {
            Answer = Confirm(Args->Word[0], Args->Word[Index]);
            if (Answer > 0) {
                Transmit("STOR", Args->Word[Index], LastPart(Args->Word[Index]));
            }

            continue;
        }

        Handle = FindFirstFileA(Args->Word[Index], &Find);
        if (Handle == INVALID_HANDLE_VALUE) {
            printf("%s: ", Args->Word[Index]);
            PutMsg(1, MSG_10096);
            printf("\n");
            continue;
        }

        do {
            if (Find.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                continue;
            }

            if (Directory + strlen(Find.cFileName) >= sizeof(Path)) {
                continue;
            }

            memcpy(Path, Args->Word[Index], Directory);
            strcpy(Path + Directory, Find.cFileName);
            Answer = Confirm(Args->Word[0], Path);
            if (Answer > 0) {
                Transmit("STOR", Path, Find.cFileName);
            }

        } while (Answer >= 0 && Connected && FindNextFileA(Handle, &Find));

        FindClose(Handle);
    }
}

static
VOID
CmdMkdir (
    PARGS Args
    )
{
    if (!Need(Args, 2, MSG_10066)) {
        PutMsg(1, MSG_10067, Args->Word[0]);
        return;
    }

    Command("%s %s", _stricmp(Args->Word[0], "rmdir") == 0 ? "XRMD" : "XMKD", Args->Word[1]);
}

static VOID CmdPwd(PARGS Args) { Command("XPWD"); }

static
VOID
CmdRename (
    PARGS Args
    )
{
    if (!Need(Args, 2, MSG_10056) || !Need(Args, 3, MSG_10058)) {
        PutMsg(1, MSG_10057, Args->Word[0]);
        return;
    }

    if (Command("RNFR %s", Args->Word[1]) == 3) {
        Command("RNTO %s", Args->Word[2]);
    }
}

static
VOID
CmdQuote (
    PARGS Args
    )
{
    CHAR Line[LINE_SIZE];
    INT Index;

    if (!Need(Args, 2, MSG_10068)) {
        PutMsg(1, MSG_10069, Args->Word[0]);
        return;
    }

    Line[0] = 0;
    for (Index = 1; Index < Args->Count; Index += 1) {
        if (strlen(Line) + strlen(Args->Word[Index]) + 2 > sizeof(Line)) {
            break;
        }

        if (Index > 1) {
            strcat(Line, " ");
        }

        strcat(Line, Args->Word[Index]);
    }

    if (Command("%s", Line) == 1) {
        GetReply(Verbose);
    }
}

static
VOID
CmdRemoteHelp (
    PARGS Args
    )
{
    BOOL WasVerbose = Verbose;

    Verbose = TRUE;
    if (Args->Count > 1) {
        Command("HELP %s", Args->Word[1]);

    } else {
        Command("HELP");
    }

    Verbose = WasVerbose;
}

static
VOID
CmdStatus (
    PARGS Args
    )
{
    if (Connected) {
        PutMsg(1, MSG_10036, HostName);

    } else {
        PutMsg(1, MSG_10007);
    }

    PutMsg(1, MSG_10037, Binary ? "binary" : "ascii");
    PutMsg(1, MSG_10038, OnOff(Verbose), OnOff(Bell), OnOff(Prompting), OnOff(Globbing));
    PutMsg(1, MSG_10039, OnOff(Debug), OnOff(Hash));
}

static
VOID
CmdShell (
    PARGS Args
    )
{
    CHAR Line[LINE_SIZE + MAX_PATH];
    CHAR Shell[MAX_PATH];
    STARTUPINFOA Startup;
    PROCESS_INFORMATION Process;

    if (GetEnvironmentVariableA("COMSPEC", Shell, sizeof(Shell)) == 0) {
        strcpy(Shell, "cmd.exe");
    }

    if (Args->More[0][0] != 0) {
        sprintf(Line, "%s /C %s", Shell, Args->More[0]);

    } else {
        strcpy(Line, Shell);
    }

    RtlZeroMemory(&Startup, sizeof(Startup));
    Startup.cb = sizeof(Startup);
    if (CreateProcessA(NULL, Line, NULL, NULL, TRUE, 0, NULL, NULL, &Startup, &Process)) {
        WaitForSingleObject(Process.hProcess, INFINITE);
        CloseHandle(Process.hProcess);
        CloseHandle(Process.hThread);
    }
}

//
// The commands, in the order of the help; NeedsConnection: "Not connected."
// without one.
//

static const struct {
    PCSTR Name;
    DWORD Help;
    BOOL NeedsConnection;
    HANDLER Handler;
} Commands[] = {
    { "!", MSG_10130, FALSE, CmdShell },
    { "?", MSG_10111, FALSE, CmdHelp },
    { "append", MSG_10099, TRUE, CmdPut },
    { "ascii", MSG_10100, TRUE, CmdType },
    { "bell", MSG_10101, FALSE, CmdBell },
    { "binary", MSG_10102, TRUE, CmdType },
    { "bye", MSG_10108, FALSE, CmdQuit },
    { "cd", MSG_10103, TRUE, CmdCd },
    { "close", MSG_10108, TRUE, CmdClose },
    { "delete", MSG_10105, TRUE, CmdDelete },
    { "debug", MSG_10106, FALSE, CmdDebug },
    { "dir", MSG_10107, TRUE, CmdList },
    { "disconnect", MSG_10108, TRUE, CmdClose },
    { "get", MSG_10125, TRUE, CmdGet },
    { "glob", MSG_10109, FALSE, CmdGlob },
    { "hash", MSG_10110, FALSE, CmdHash },
    { "help", MSG_10111, FALSE, CmdHelp },
    { "lcd", MSG_10112, FALSE, CmdLcd },
    { "literal", MSG_10124, TRUE, CmdQuote },
    { "ls", MSG_10113, TRUE, CmdList },
    { "mdelete", MSG_10114, TRUE, CmdMget },
    { "mdir", MSG_10115, TRUE, CmdMultiList },
    { "mget", MSG_10116, TRUE, CmdMget },
    { "mkdir", MSG_10117, TRUE, CmdMkdir },
    { "mls", MSG_10118, TRUE, CmdMultiList },
    { "mput", MSG_10119, TRUE, CmdMput },
    { "open", MSG_10104, FALSE, CmdOpen },
    { "prompt", MSG_10121, FALSE, CmdPrompt },
    { "put", MSG_10129, TRUE, CmdPut },
    { "pwd", MSG_10122, TRUE, CmdPwd },
    { "quit", MSG_10123, FALSE, CmdQuit },
    { "quote", MSG_10124, TRUE, CmdQuote },
    { "recv", MSG_10125, TRUE, CmdGet },
    { "remotehelp", MSG_10126, TRUE, CmdRemoteHelp },
    { "rename", MSG_10127, TRUE, CmdRename },
    { "rmdir", MSG_10128, TRUE, CmdMkdir },
    { "send", MSG_10129, TRUE, CmdPut },
    { "status", MSG_10131, FALSE, CmdStatus },
    { "trace", MSG_10132, FALSE, CmdTrace },
    { "type", MSG_10133, TRUE, CmdType },
    { "user", MSG_10134, TRUE, CmdUser },
    { "verbose", MSG_10135, FALSE, CmdVerbose }
};

#define COMMAND_COUNT (sizeof(Commands) / sizeof(Commands[0]))

static
INT
FindCommand (
    IN PCSTR Name
    )

/*++

Return Value:

    The index of the command a name, or the start of one, stands for; -1
    for none, -2 for more than one.

--*/

{
    size_t Length = strlen(Name);
    INT Found = -1;
    INT Index;

    for (Index = 0; Index < (INT)COMMAND_COUNT; Index += 1) {
        if (_strnicmp(Name, Commands[Index].Name, Length) == 0) {
            if (Commands[Index].Name[Length] == 0) {
                return Index;
            }

            Found = Found == -1 ? Index : -2;
        }
    }

    return Found;
}

static
VOID
CmdHelp (
    PARGS Args
    )
{
    INT Index;

    if (Args->Count < 2) {
        INT Rows = (COMMAND_COUNT + 4) / 5;
        INT Row;
        INT Column;

        PutMsg(1, MSG_10008);
        for (Row = 0; Row < Rows; Row += 1) {
            for (Column = 0; Column < 5; Column += 1) {
                Index = Column * Rows + Row;
                if (Index < (INT)COMMAND_COUNT) {
                    printf("%-16s", Commands[Index].Name);
                }
            }

            printf("\n");
        }

        fflush(stdout);
        return;
    }

    for (Index = 1; Index < Args->Count; Index += 1) {
        INT Which = FindCommand(Args->Word[Index]);

        if (Which == -2) {
            PutMsg(1, MSG_10009, Args->Word[Index]);

        } else if (Which < 0) {
            PutMsg(1, MSG_10010, Args->Word[Index]);

        } else {
            printf("%-*s\t", 14, Commands[Which].Name);
            PutMsg(1, Commands[Which].Help);
            printf("\n");
        }
    }
}

static
BOOL
WINAPI
ControlHandler (
    DWORD Type
    )
{
    if ((Type == CTRL_C_EVENT || Type == CTRL_BREAK_EVENT) && Transferring) {
        InterlockedExchange((PLONG)&AbortTransfer, 1);
        return TRUE;
    }

    return FALSE;
}

int
__cdecl
main (
    int argc,
    char **argv
    )
{
    static ARGS Args;
    WSADATA WsaData;
    PSTR Host = NULL;
    INT Index;

    Input = stdin;
    for (Index = 1; Index < argc; Index += 1) {
        PSTR Argument = argv[Index];

        if (Argument[0] != '-' && Argument[0] != '/') {
            if (Host != NULL) {
                PutMsg(1, MSG_10002);
                return 1;
            }

            Host = Argument;
            continue;
        }

        switch (Argument[1]) {
        case 'v': Verbose = FALSE; break;
        case 'd': Debug = TRUE; break;
        case 'i': Prompting = FALSE; break;
        case 'n': AutoLogin = FALSE; break;
        case 'g': Globbing = FALSE; break;
        case 'a': AnyInterface = TRUE; break;
        case 'A': Anonymous = TRUE; break;
        case 't': Trace = TRUE; break;
        case 'w':
            if (Argument[2] != ':' || atoi(Argument + 3) <= 0) {
                PutMsg(1, MSG_10002);
                return 1;
            }

            BufferSize = atoi(Argument + 3);
            break;

        case 's':
            if (Argument[2] != ':' || Argument[3] == 0) {
                PutMsg(1, MSG_10002);
                return 1;
            }

            Input = fopen(Argument + 3, "r");
            if (Input == NULL) {
                PutMsg(1, MSG_10003, Argument + 3);
                return 1;
            }

            FromScript = TRUE;
            break;

        default:
            PutMsg(1, MSG_10002);
            return 1;
        }
    }

    if (WSAStartup(MAKEWORD(1, 1), &WsaData) != 0) {
        SocketError(MSG_10098);
        return 1;
    }

    SetConsoleCtrlHandler(ControlHandler, TRUE);
    if (Host != NULL) {
        Open(Host, NULL);
    }

    for (;;) {
        PSTR Rest;
        INT Which;

        PutMsg(1, MSG_10004);
        RtlZeroMemory(&Args, sizeof(Args));
        if (!ReadLine(Args.Line, sizeof(Args.Line))) {
            Args.Count = 1;
            Args.Word[0] = "quit";
            CmdQuit(&Args);
        }

        //
        // (what follows "!" goes to the shell as it is)
        //

        Rest = Args.Line;
        while (*Rest == ' ' || *Rest == '\t') {
            Rest += 1;
        }

        if (*Rest == '!') {
            strcpy(Args.More[0], Rest + 1);
            Args.Count = 1;
            Args.Word[0] = "!";
            CmdShell(&Args);
            continue;
        }

        Split(&Args, Args.Line);
        if (Args.Count == 0) {
            continue;
        }

        Which = FindCommand(Args.Word[0]);
        if (Which == -2) {
            PutMsg(1, MSG_10005);

        } else if (Which < 0) {
            PutMsg(1, MSG_10006);

        } else if (Commands[Which].NeedsConnection && !Connected) {
            PutMsg(1, MSG_10007);

        } else {
            Args.Word[0] = (PSTR)Commands[Which].Name;
            Commands[Which].Handler(&Args);
        }
    }
}
