//
// svcerr.cpp: the error reporting of COM+ (shared\util\svcerr.cpp of the COM+ tree, which no tree
// has). Written after the x86 XP SP1 binaries (the copies linked into colbact.dll and comsvcs.dll)
// and the names, types and locals of the published util.lib (public\internal\com\lib\i386,
// svcerr.obj, with its CodeView information).
//
// Deviations from the binary: the file names and lines of the entries are those of this tree
// (__FILE__, __LINE__), not d:\nt\com\com1x\src\...; the call stack is walked for the processor
// of the build (stackwalk.cpp).
//

#include <windows.h>
#include <objbase.h>
#include <stdio.h>
#include <malloc.h>
#include <io.h>
#include <time.h>
#include <comres.h>
#include <catalog.h>
#include <contxt.h>
#include "catqcs.h"
#include "svcerr.h"
#include "svcmem.h"
#include "utsem.h"
#include "debugflags.h"
#include "stackwalk.h"
#include "stackdlg.h"

//
// The property of the object context that holds the application of the context (ECABAEB7), whose
// IComApplInfo2 gives the dump settings of the application.
//

const GUID guidApplicationInfo = { 0xecabaeb7, 0x7f19, 0x11d2, { 0x97, 0x8e, 0x00, 0x00, 0xf8, 0x75, 0x7e, 0x2a } };

//
// The COM+ System Application, which is not dumped ({02D4B3F1-FD88-11D1-960D-00805FC79235}).
//

const GUID APPLID_SystemApplication = { 0x02d4b3f1, 0xfd88, 0x11d1, { 0x96, 0x0d, 0x00, 0x80, 0x5f, 0xc7, 0x92, 0x35 } };

WCHAR g_wszApplicationName[65];
Logger *g_logger;
GUID g_clsidApplicationId;
GUID g_clsidApplicationInstId;
BOOL g_fApplicationNameValid;
BOOL g_fApplicationIdValid;
IComApplInfo2 *g_pFailfastIComApplInfo2;

static CSemExclusive z_semAppendBuffers(0);
static WCHAR z_wszAppendBufferSmall[2][129];
static WCHAR z_wszAppendBufferBig[1025];

//
// The languages of the version resource, named in the file version line.
//

struct _LangTag {
    WORD wLang;
    LPCWSTR wszName;
};

static const _LangTag ltLang[] = {
    {0x0406, L"DAN"}, {0x0413, L"NLD"}, {0x0813, L"NLB"}, {0x0409, L"ENU"}, {0x0809, L"ENG"},
    {0x0c09, L"ENA"}, {0x1009, L"ENC"}, {0x1409, L"ENZ"}, {0x1809, L"ENI"}, {0x040b, L"FIN"},
    {0x040c, L"FRA"}, {0x080c, L"FRB"}, {0x0c0c, L"FRC"}, {0x100c, L"FRS"}, {0x0407, L"DEU"},
    {0x0807, L"DES"}, {0x0c07, L"DEA"}, {0x040f, L"ISL"}, {0x0410, L"ITA"}, {0x0810, L"ITS"},
    {0x0414, L"NOR"}, {0x0814, L"NON"}, {0x0416, L"PTB"}, {0x0816, L"PTG"}, {0x041d, L"SVE"},
    {0x040a, L"ESP"}, {0x080a, L"ESM"}, {0x0c0a, L"ESN"}, {0x041f, L"TRK"}, {0x0415, L"PLK"},
    {0x0405, L"CSY"}, {0x041b, L"SKY"}, {0x040e, L"HUN"}, {0x0419, L"RUS"}, {0x0408, L"ELL"},
    {0x0804, L"CHS"}, {0x0404, L"CHT"}, {0x0411, L"JPN"}, {0x0412, L"KOR"},
};

static const WCHAR hexDigits[] = L"0123456789ABCDEF";

//
// A format string of COMRes.dll (empty when it is not there).
//

void __stdcall GetFormatString(UINT uId, LPWSTR pwszFormat)
{
    pwszFormat[0] = 0;
    LoadStringW(COMResModuleInstance(), uId, pwszFormat, 0x80);
}

//
// Appends as much of a string as fits, then strips the line ends the string ends with; the space
// left is counted from 1024 characters, as the binary counts it whatever the buffer.
//

void __stdcall SafeAppend(LPWSTR i_wszSource, LPWSTR i_wszDest, UINT *i_puSpaceRemainingInDest)
{
    UINT cch = (UINT)wcslen(i_wszSource) + 1;

    if (cch >= *i_puSpaceRemainingInDest) {
        cch = *i_puSpaceRemainingInDest;
    }

    lstrcpynW(i_wszDest + wcslen(i_wszDest), i_wszSource, cch);

    LPWSTR pwch = i_wszDest + wcslen(i_wszDest) - 1;
    while (*pwch == L'\n' || *pwch == L'\r') {
        *pwch = 0;
        pwch--;
    }

    *i_puSpaceRemainingInDest = 0x400 - (UINT)wcslen(i_wszDest);
}

//
// The buffers the message is put together in: Small[0] the format, Small[1] a second string,
// Big the formatted line (all under z_semAppendBuffers).
//

void __stdcall AppendApplicationInfo(LPWSTR i_wszMessageBuffer, UINT *i_puSpaceRemaining)
{
    WCHAR wszStringGuid[39];

    if (g_fApplicationIdValid) {
        wszStringGuid[0] = 0;
        StringFromGUID2(g_clsidApplicationId, wszStringGuid, 39);
        z_wszAppendBufferSmall[1][0] = 0;
        GetFormatString(IDS_FMT_APPLICATION_ID, z_wszAppendBufferSmall[1]);
        z_wszAppendBufferBig[0] = 0;
        wsprintfW(z_wszAppendBufferBig, z_wszAppendBufferSmall[1], wszStringGuid);
        SafeAppend(z_wszAppendBufferBig, i_wszMessageBuffer, i_puSpaceRemaining);

        wszStringGuid[0] = 0;
        StringFromGUID2(g_clsidApplicationInstId, wszStringGuid, 39);
        z_wszAppendBufferSmall[1][0] = 0;
        GetFormatString(IDS_FMT_APPLICATION_INST_ID, z_wszAppendBufferSmall[1]);
        z_wszAppendBufferBig[0] = 0;
        wsprintfW(z_wszAppendBufferBig, z_wszAppendBufferSmall[1], wszStringGuid);
        SafeAppend(z_wszAppendBufferBig, i_wszMessageBuffer, i_puSpaceRemaining);
    }

    if (g_fApplicationNameValid) {
        z_wszAppendBufferSmall[1][0] = 0;
        GetFormatString(IDS_FMT_APPLICATION_NAME, z_wszAppendBufferSmall[1]);
        z_wszAppendBufferBig[0] = 0;
        wsprintfW(z_wszAppendBufferBig, z_wszAppendBufferSmall[1], g_wszApplicationName);
        SafeAppend(z_wszAppendBufferBig, i_wszMessageBuffer, i_puSpaceRemaining);
    }

    //
    // Without an application, the name of the program (what follows the last backslash of its
    // path).
    //

    if (!g_fApplicationIdValid && !g_fApplicationNameValid &&
        GetModuleFileNameW(NULL, z_wszAppendBufferSmall[0], 0x80) != 0) {

        UINT uLast = (UINT)wcslen(z_wszAppendBufferSmall[0]);
        while (--uLast != 0) {
            if (z_wszAppendBufferSmall[0][uLast] == L'\\') {
                break;
            }
        }

        z_wszAppendBufferSmall[1][0] = 0;
        GetFormatString(IDS_FMT_SERVER_APPLICATION, z_wszAppendBufferSmall[1]);
        z_wszAppendBufferBig[0] = 0;
        wsprintfW(z_wszAppendBufferBig, z_wszAppendBufferSmall[1], &z_wszAppendBufferSmall[0][uLast + 1]);
        SafeAppend(z_wszAppendBufferBig, i_wszMessageBuffer, i_puSpaceRemaining);
    }
}

void __stdcall AppendFailfastMessage(LPWSTR i_wszMessageBuffer, UINT *i_puSpaceRemaining)
{
    wcscpy(z_wszAppendBufferSmall[0], L"\r\n*** The serious nature of this error has caused the process to terminate.");
    GetFormatString(IDS_FMT_FAILFAST, z_wszAppendBufferSmall[0]);
    SafeAppend(z_wszAppendBufferSmall[0], i_wszMessageBuffer, i_puSpaceRemaining);
}

void __stdcall AppendHResult(HRESULT i_hr, LPWSTR i_wszMessageBuffer, UINT *i_puSpaceRemaining)
{
    if (i_hr != S_OK) {
        wcscpy(z_wszAppendBufferSmall[0], L"\r\n*** Error Code = 0x%08x : %s");
        GetFormatString(IDS_FMT_HRESULT, z_wszAppendBufferSmall[0]);
        z_wszAppendBufferSmall[1][0] = 0;
        FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, i_hr, 0,
                       z_wszAppendBufferSmall[1], 0x80, NULL);
        wsprintfW(z_wszAppendBufferBig, z_wszAppendBufferSmall[0], i_hr, z_wszAppendBufferSmall[1]);
        SafeAppend(z_wszAppendBufferBig, i_wszMessageBuffer, i_puSpaceRemaining);
    }
}

void __stdcall AppendInternalsInfo(LPCWSTR i_wszFile, UINT i_uLine, LPWSTR i_wszMessageBuffer, UINT *i_puSpaceRemaining)
{
    wcscpy(z_wszAppendBufferSmall[0], L"\r\n*** Internals Information:\r\nFile: %s, Line: %d");
    GetFormatString(IDS_FMT_INTERNALS, z_wszAppendBufferSmall[0]);
    wsprintfW(z_wszAppendBufferBig, z_wszAppendBufferSmall[0], i_wszFile, i_uLine);
    SafeAppend(z_wszAppendBufferBig, i_wszMessageBuffer, i_puSpaceRemaining);
}

//
// The language, version and kind ("shp", "dbg") of a loaded DLL, from its version resource.
//

void __stdcall GetLoadedDllFileVersion(LPWSTR pwszDll, LPWSTR wszLang, LPWSTR wszVersion, LPWSTR wszType)
{
    UINT uiSize;
    VS_FIXEDFILEINFO *pFileInfo;
    DWORD *pdwTranslation;

    wszLang[0] = 0;
    wcscpy(wszVersion, L"not loaded");
    wszType[0] = 0;

    HMODULE hModule = GetModuleHandleW(pwszDll);
    if (hModule == NULL) {
        return;
    }

    HRSRC hRsrc = FindResourceW(hModule, MAKEINTRESOURCEW(1), RT_VERSION);
    if (hRsrc == NULL) {
        return;
    }

    HGLOBAL hGlobal = LoadResource(hModule, hRsrc);
    if (hGlobal == NULL) {
        return;
    }

    void *pvResource = LockResource(hGlobal);
    if (pvResource == NULL) {
        return;
    }

    //
    // A copy of the resource on the stack, with room for the ANSI copy VerQueryValue makes (half
    // the size again).
    //

    WORD cb = *(WORD *)pvResource;
    void *pvVersionInfo = _alloca((cb + cb / 2 + 3) & ~3);
    memcpy(pvVersionInfo, pvResource, cb);

    if (VerQueryValueW(pvVersionInfo, L"\\VarFileInfo\\Translation", (void **)&pdwTranslation, &uiSize)) {
        for (UINT i = 0; i < sizeof(ltLang) / sizeof(ltLang[0]); i++) {
            if (ltLang[i].wLang == (WORD)*pdwTranslation) {
                wcscpy(wszLang, ltLang[i].wszName);
                break;
            }
        }
    }

    if (VerQueryValueW(pvVersionInfo, L"\\", (void **)&pFileInfo, &uiSize)) {
        if (pFileInfo->dwFileVersionMS != 0xffffffff) {
            wsprintfW(wszVersion, L"%u.%u.%u.%u", HIWORD(pFileInfo->dwFileVersionMS), LOWORD(pFileInfo->dwFileVersionMS),
                      HIWORD(pFileInfo->dwFileVersionLS), LOWORD(pFileInfo->dwFileVersionLS));
        }

        wcscpy(wszType, (pFileInfo->dwFileFlags & VS_FF_DEBUG) ? L"dbg" : L"shp");
    }
}

void __stdcall AppendComsvcsFileVersion(LPWSTR i_wszMessageBuffer, UINT *i_puSpaceRemaining)
{
    WCHAR wszLang[5];
    WCHAR wszType[5];
    WCHAR wszVersion[50];

    wcscpy(z_wszAppendBufferSmall[0], L"\r\nComsvcs.dll file version info: %s %s %s");
    GetFormatString(IDS_FMT_COMSVCS_VERSION, z_wszAppendBufferSmall[0]);
    GetLoadedDllFileVersion(L"comsvcs.dll", wszLang, wszVersion, wszType);
    wsprintfW(z_wszAppendBufferBig, z_wszAppendBufferSmall[0], wszLang, wszVersion, wszType);
    SafeAppend(z_wszAppendBufferBig, i_wszMessageBuffer, i_puSpaceRemaining);
}

//
// The loggers.
//

EventLogLogger::~EventLogLogger()
{
    DeregisterEventSource(_hEventSource);
}

void EventLogLogger::Report(WORD wType, WORD wCategory, DWORD dwEventID, WORD wNumStrings, UINT dwDataSize,
                            LPCWSTR *lpStrings, void *lpRawData)
{
    ReportEventW(_hEventSource, wType, wCategory, dwEventID, NULL, wNumStrings, dwDataSize, lpStrings, lpRawData);
}

TextFileLogger::TextFileLogger(LPCWSTR wszEventSource)
{
    WCHAR path[MAX_PATH];

    _hFile = INVALID_HANDLE_VALUE;
    _hMutex = NULL;
    _hModule = NULL;
    _wszEventSource = wszEventSource;

    _hMutex = CreateMutexW(NULL, FALSE, L"fba30532-d5bb-11d2-a40b-3078302c2030");
    if (_hMutex == NULL) {
        return;
    }

    if (GetWindowsDirectoryW(path, MAX_PATH) == 0) {
        return;
    }

    wcscat(path, L"\\");
    wcscat(path, _wszEventSource);
    wcscat(path, L".log");

    _hFile = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS,
                         FILE_FLAG_WRITE_THROUGH | FILE_ATTRIBUTE_NORMAL, NULL);
    if (_hFile != INVALID_HANDLE_VALUE) {
        _hModule = LoadLibraryExW(L"comsvcs.dll", NULL, LOAD_LIBRARY_AS_DATAFILE);
    }
}

TextFileLogger::~TextFileLogger()
{
    if (_hMutex != NULL) {
        CloseHandle(_hMutex);
    }

    if (_hFile != INVALID_HANDLE_VALUE) {
        CloseHandle(_hFile);
    }

    if (_hModule != NULL) {
        FreeLibrary(_hModule);
    }
}

void TextFileLogger::Report(WORD wType, WORD wCategory, DWORD dwEventID, WORD wNumStrings, UINT dwDataSize,
                            LPCWSTR *lpStrings, void *lpRawData)
{
    SYSTEMTIME st;
    DWORD written;
    WCHAR szCat[80];
    WCHAR szBuf[1024];
    LPCWSTR pwszType;
    int cch;

    if (_hMutex == NULL || _hFile == INVALID_HANDLE_VALUE) {
        return;
    }

    Lock();
    SetFilePointer(_hFile, 0, NULL, FILE_END);

    cch = wsprintfW(szBuf, L"===================== %s =====================\r\n", _wszEventSource);
    WriteFile(_hFile, szBuf, cch * sizeof(WCHAR), &written, NULL);

    GetLocalTime(&st);
    cch = wsprintfW(szBuf, L"Time:  %d/%d/%d  %02d:%02d:%02d.%03d\r\n", st.wMonth, st.wDay, st.wYear,
                    st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    WriteFile(_hFile, szBuf, cch * sizeof(WCHAR), &written, NULL);

    switch (wType) {
    case EVENTLOG_ERROR_TYPE:
        pwszType = L"Error";
        break;
    case EVENTLOG_WARNING_TYPE:
        pwszType = L"Warning";
        break;
    case EVENTLOG_INFORMATION_TYPE:
        pwszType = L"Information";
        break;
    default:
        pwszType = L"Unknown Type";
        break;
    }

    cch = wsprintfW(szBuf, L"Type: %s\r\n", pwszType);
    WriteFile(_hFile, szBuf, cch * sizeof(WCHAR), &written, NULL);

    if (FormatMessageW(FORMAT_MESSAGE_FROM_HMODULE | FORMAT_MESSAGE_ARGUMENT_ARRAY | 0xff, _hModule, wCategory, 0,
                       szCat, 80, (va_list *)lpStrings) == 0) {

        cch = wsprintfW(szBuf, L"Category: %hd\r\n", wCategory);

    } else {
        cch = wsprintfW(szBuf, L"Category: %s\r\n", szCat);
    }

    WriteFile(_hFile, szBuf, cch * sizeof(WCHAR), &written, NULL);

    cch = wsprintfW(szBuf, L"Event ID: %d\r\n", dwEventID & 0xffff);
    WriteFile(_hFile, szBuf, cch * sizeof(WCHAR), &written, NULL);

    cch = FormatMessageW(FORMAT_MESSAGE_FROM_HMODULE | FORMAT_MESSAGE_ARGUMENT_ARRAY | 0xff, _hModule, dwEventID, 0,
                         szBuf, 1024, (va_list *)lpStrings);
    if (cch == 0) {
        cch = wsprintfW(szBuf, L"The description for this event could not be found. It contains the following insertion string(s):\r\n");
        WriteFile(_hFile, szBuf, cch * sizeof(WCHAR), &written, NULL);

        for (DWORD dw = 0; dw < wNumStrings; dw++) {
            WriteFile(_hFile, lpStrings[dw], (DWORD)wcslen(lpStrings[dw]) * sizeof(WCHAR), &written, NULL);
            WriteFile(_hFile, L"\r\n", 2 * sizeof(WCHAR), &written, NULL);
        }

    } else {
        WriteFile(_hFile, szBuf, cch * sizeof(WCHAR), &written, NULL);
        WriteFile(_hFile, L"\r\n", 2 * sizeof(WCHAR), &written, NULL);
    }

    if (dwDataSize != 0) {
        WriteFile(_hFile, L"Raw data: ", 10 * sizeof(WCHAR), &written, NULL);
        for (DWORD dw = 0; dw < dwDataSize; dw++) {
            cch = wsprintfW(szBuf, L"%02x ", ((BYTE *)lpRawData)[dw]);
            WriteFile(_hFile, szBuf, cch * sizeof(WCHAR), &written, NULL);
        }

        WriteFile(_hFile, L"\r\n", 2 * sizeof(WCHAR), &written, NULL);
    }

    Unlock();
}

void __stdcall CleanupLoggingFacility()
{
    if (g_logger != NULL) {
        delete g_logger;
    }

    g_logger = NULL;
}

//
// The entry: its type from the severity of the message; the logger made at the first entry, the
// event log if the source "COM+" can be registered, else the text file.
//

static void LogIt(WORD wCategory, DWORD dwEventID, void *pvData, UINT cbData, WORD numStrings, LPCWSTR *strings)
{
    WORD wEventType;
    Logger *pLogger = NULL;

    switch (dwEventID >> 30) {
    case 0:
    case 1:
        wEventType = EVENTLOG_INFORMATION_TYPE;
        break;
    case 2:
        wEventType = EVENTLOG_WARNING_TYPE;
        break;
    default:
        wEventType = EVENTLOG_ERROR_TYPE;
        break;
    }

    if (g_logger == NULL) {
        HANDLE hEventSource = RegisterEventSourceW(NULL, L"COM+");
        if (hEventSource != NULL) {
            pLogger = new EventLogLogger(hEventSource);

        } else {
            pLogger = new TextFileLogger(L"COM+");
        }

        InterlockedCompareExchangePointer((PVOID *)&g_logger, pLogger, NULL);
        if (g_logger == NULL) {
            goto Done;
        }
    }

    g_logger->Report(wEventType, wCategory, dwEventID, numStrings, cbData, strings, pvData);

Done:
    if (g_logger != pLogger && pLogger != NULL) {
        delete pLogger;
    }
}

void __cdecl LogData(WORD wCategory, DWORD dwEventID, void *pvData, UINT cbData, LPCWSTR szPattern, ...)
{
    WCHAR szMsgBuf[4096];
    LPCWSTR strings[1];
    va_list args;

    va_start(args, szPattern);
    _vsnwprintf(szMsgBuf, 4096, szPattern, args);
    va_end(args);

    strings[0] = szMsgBuf;
    LogIt(wCategory, dwEventID, pvData, cbData, 1, strings);
}

void __cdecl Log(WORD wCategory, DWORD dwEventID, LPCWSTR szPattern, ...)
{
    WCHAR szMsgBuf[4096];
    LPCWSTR strings[1];
    va_list args;

    va_start(args, szPattern);
    _vsnwprintf(szMsgBuf, 4096, szPattern, args);
    va_end(args);

    strings[0] = szMsgBuf;
    LogIt(wCategory, dwEventID, NULL, 0, 1, strings);
}

//
// The entry of an error: the message, the application, the fail fast, the HRESULT, where in the
// code (for an error or a fail fast), the version of comsvcs.dll. A message of error severity
// dumps the process when it fails fast.
//

void __cdecl CError::WriteToLog(LPCWSTR szFileName, UINT uLine)
{
    WriteToLog(szFileName, uLine, m_pszMsg);
}

void __cdecl CError::WriteToLog(LPCWSTR szFileName, UINT uLine, LPCWSTR pszMsg, ...)
{
    static WCHAR szErrorMsg[4096];
    UINT uSpaceRemaining;
    BOOL fDump = FALSE;

    z_semAppendBuffers.Lock();

    __try {
        szErrorMsg[0] = 0;
        if (pszMsg != NULL) {
            va_list args;
            va_start(args, pszMsg);
            _vsnwprintf(szErrorMsg, 4096, pszMsg, args);
            va_end(args);
        }

        if (szErrorMsg[0] != 0) {
            wcscat(szErrorMsg, L"\r\n");
        }

        uSpaceRemaining = 0x400 - (UINT)wcslen(szErrorMsg);
        AppendApplicationInfo(szErrorMsg, &uSpaceRemaining);
        if (m_fFailFast) {
            AppendFailfastMessage(szErrorMsg, &uSpaceRemaining);
        }

        AppendHResult(m_hr, szErrorMsg, &uSpaceRemaining);
        if (m_hr != S_OK || m_fFailFast) {
            AppendInternalsInfo(szFileName, uLine, szErrorMsg, &uSpaceRemaining);
        }

        AppendComsvcsFileVersion(szErrorMsg, &uSpaceRemaining);

        //
        // (The message is the pattern of the entry, as the binary passes it.)
        //

        LogData(m_wCat, m_dwMsgId, (void *)m_pvData, m_cbData, szErrorMsg);
        if ((m_dwMsgId & 0xc0000000) == 0xc0000000) {
            fDump = TRUE;
        }

    } __finally {
        z_semAppendBuffers.UnLock();
    }

    if (m_fFailFast) {
        FailFastStr(szErrorMsg, szFileName, uLine, fDump, m_fHonorDebugBreakOnFailFast);
    }
}

//
// The dump of the process at a fail fast: when the application asks for it (its IComApplInfo2,
// from the application property of the object context), "RunDll32 comsvcs.dll,MiniDump <pid>
// <file>" into the directory of the application, keeping at most the number of dumps it sets.
//

void __stdcall FF_RemoveLegacyDump(LPCWSTR tszGUID, LPCWSTR tszDirectory, DWORD dwMaxDumps)
{
    WIN32_FIND_DATAW fd;
    WCHAR tszOldestFile[MAX_PATH + 1] = { 0 };
    WCHAR tszDelFile[MAX_PATH + 1] = { 0 };
    WCHAR tszPattern[MAX_PATH] = { 0 };
    HANDLE hFindFile;
    DWORD dwCount = 0;

    memset(&fd, 0, sizeof(fd));
    wsprintfW(tszPattern, L"%s\\%s*.dmp", tszDirectory, tszGUID);
    hFindFile = FindFirstFileW(tszPattern, &fd);
    if (hFindFile != INVALID_HANDLE_VALUE) {
        do {
            dwCount++;
            if (tszOldestFile[0] == 0 || lstrcmpiW(tszOldestFile, fd.cFileName) > 0) {
                wcscpy(tszOldestFile, fd.cFileName);
            }
        } while (FindNextFileW(hFindFile, &fd));
    }

    if (dwCount >= dwMaxDumps) {
        wsprintfW(tszDelFile, L"%s\\%s", tszDirectory, tszOldestFile);
        SetFileAttributesW(tszDelFile, FILE_ATTRIBUTE_NORMAL);
        DeleteFileW(tszDelFile);

        LPWSTR pwszDot = wcsrchr(tszDelFile, L'.');
        if (pwszDot != NULL) {
            *pwszDot = 0;
            wcscat(tszDelFile, L".txt");
            SetFileAttributesW(tszDelFile, FILE_ATTRIBUTE_NORMAL);
            DeleteFileW(tszDelFile);
        }
    }

    if (hFindFile != INVALID_HANDLE_VALUE) {
        FindClose(hFindFile);
    }
}

HRESULT __cdecl FF_RunCmd(LPCWSTR tszFormatString, ...)
{
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    WCHAR tszCmdLine[520];
    DWORD dwExitCode;
    va_list args;

    tszCmdLine[0] = 0;
    va_start(args, tszFormatString);
    _vsnwprintf(tszCmdLine, 520, tszFormatString, args);
    va_end(args);

    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW | STARTF_FORCEOFFFEEDBACK;
    si.wShowWindow = SW_MINIMIZE;

    if (!CreateProcessW(NULL, tszCmdLine, NULL, NULL, FALSE, CREATE_NEW_CONSOLE, NULL, NULL, &si, &pi)) {
        DWORD dwError = GetLastError();
        return (int)dwError > 0 ? HRESULT_FROM_WIN32(GetLastError()) : (HRESULT)GetLastError();
    }

    WaitForSingleObject(pi.hProcess, INFINITE);
    GetExitCodeProcess(pi.hProcess, &dwExitCode);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);

    return (int)dwExitCode > 0 ? HRESULT_FROM_WIN32(dwExitCode) : (HRESULT)dwExitCode;
}

HRESULT __stdcall FF_GetDumpProperties(GUID **ppGuidID, BOOL *pfDumpOnFailfast, LPWSTR *pszDirBuf, DWORD *pdwDumpCount)
{
    HRESULT hr = E_FAIL;
    IUnknown *pUnkApp = NULL;
    IObjContext *pContext = NULL;
    IComApplInfo2 *pIComApplInfo2 = NULL;
    CPFLAGS junk = 0;

    __try {
        hr = CoGetObjectContext(IID_IObjContext, (void **)&pContext);
        if (SUCCEEDED(hr)) {
            hr = pContext->GetProperty(guidApplicationInfo, &junk, &pUnkApp);
            if (SUCCEEDED(hr) && pUnkApp != NULL) {
                hr = pUnkApp->QueryInterface(IID_IComApplInfo2, (void **)&pIComApplInfo2);
                if (FAILED(hr)) {
                    pIComApplInfo2 = NULL;
                }
            }
        }

    } __finally {

        //
        // Without an object context, the application the process started with.
        //

        if (FAILED(hr)) {
            pIComApplInfo2 = g_pFailfastIComApplInfo2;
        }
    }

    if (pIComApplInfo2 == NULL) {
        return E_FAIL;
    }

    __try {
        hr = pIComApplInfo2->GetApplId(ppGuidID);
        if (SUCCEEDED(hr)) {
            hr = pIComApplInfo2->GetDumpOnFailfast(pfDumpOnFailfast);
        }

        if (SUCCEEDED(hr)) {
            hr = pIComApplInfo2->GetDumpPath(pszDirBuf);
        }

        if (SUCCEEDED(hr)) {
            hr = pIComApplInfo2->GetMaxDumpCount(pdwDumpCount);
        }

    } __finally {
        if (SUCCEEDED(hr) && *pszDirBuf == NULL) {
            hr = E_FAIL;
        }
    }

    return hr;
}

HRESULT __stdcall FF_DumpProcess_MD(LPWSTR tszDumpFile)
{
    HRESULT hr = S_OK;
    WCHAR tszGUID[40] = { 0 };
    WCHAR tszDirectory[MAX_PATH + 1] = { 0 };
    LPWSTR tszDirBuf = NULL;
    SYSTEMTIME st = { 0 };
    DWORD dwMaxDumps = 10;
    BOOL fDumpOnFailfast = TRUE;
    GUID *pguidID = NULL;

    if (tszDumpFile == NULL) {
        return E_INVALIDARG;
    }

    __try {
        hr = FF_GetDumpProperties(&pguidID, &fDumpOnFailfast, &tszDirBuf, &dwMaxDumps);
        if (hr != S_OK) {
            __leave;
        }

        if (!fDumpOnFailfast) {
            hr = S_FALSE;
            __leave;
        }

        if (pguidID != NULL && IsEqualGUID(*pguidID, APPLID_SystemApplication)) {
            hr = S_FALSE;
            __leave;
        }

        StringFromGUID2(*pguidID, tszGUID, 40);
        ExpandEnvironmentStringsW(tszDirBuf, tszDirectory, MAX_PATH);
        FF_RemoveLegacyDump(tszGUID, tszDirectory, dwMaxDumps);
        GetLocalTime(&st);
        wsprintfW(tszDumpFile, L"%s\\%s_%04d_%02d_%02d_%02d_%02d_%02d.dmp", tszDirectory, tszGUID,
                  st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
        CreateDirectoryW(tszDirectory, NULL);
        hr = FF_RunCmd(L"%s %d %s", L"RunDll32 comsvcs.dll,MiniDump", GetCurrentProcessId(), tszDumpFile);
        if (_waccess(tszDumpFile, 0) != 0) {
            hr = E_FAIL;
        }

    } __finally {
    }

    return hr;
}

void __stdcall FF_DumpProcess()
{
    WCHAR tszDumpFile[MAX_PATH + 1];

    memset(tszDumpFile, 0, sizeof(tszDumpFile));
    HRESULT hr = FF_DumpProcess_MD(tszDumpFile);
    if (hr == S_OK) {
        CErrorHR _e_(S_OK, ID_CAT_PROCESS_DUMP, IDS_IMAGE_DUMPED, tszDumpFile);
        _e_.WriteToLog(SVC_WIDEN(__FILE__), __LINE__, tszDumpFile);

    } else if (FAILED(hr)) {
        CErrorHR _e_(hr, ID_CAT_PROCESS_DUMP, IDS_IMAGE_DUMP_FAILED);
        _e_.WriteToLog(SVC_WIDEN(__FILE__), __LINE__, (LPCWSTR)NULL);
    }
}

//
// The end of the process at an inconsistency: with DebugBreakOnFailFast, a debugger breaks in, or
// the dialog of comsvcs.dll shows the call stack (Debug breaks in, Ignore goes on); then the dump
// if asked, and the process ends with the exit code 0x7f0ea553.
//

#define IDC_STACKDLG_DEBUG      603
#define IDC_STACKDLG_IGNORE     604

extern "C" BOOL __stdcall IsKernelDebuggerPresent();

void __stdcall FailFastStr(LPCWSTR szString, LPCWSTR szFile, int nLine, BOOL bDump, BOOL bHonorDBOnFF)
{
    if (DebugFlags::sm_fDebugBreakOnFailFast && bHonorDBOnFF) {
        if (IsDebuggerPresent() || IsKernelDebuggerPresent()) {
            DebugBreak();
            return;
        }

        LRESULT mbRet = 0;
        StackWalker resolver(GetCurrentProcess());
        CONTEXT ctx;

        memset(&ctx, 0, sizeof(ctx));
        ctx.ContextFlags = CONTEXT_CONTROL;
        GetThreadContext(GetCurrentThread(), &ctx);

        Symbol *symbol = resolver.CreateStackTrace(&ctx, NULL);
        int cch = resolver.GetCallStackSize(symbol);
        LPWSTR szStack = (LPWSTR)UnsafeMalloc(cch * sizeof(WCHAR));
        if (szStack != NULL) {
            WCHAR szExeName[MAX_PATH];
            WCHAR szDate[16];
            WCHAR szTime[16];

            szStack[0] = 0;
            resolver.GetCallStack(symbol, cch, szStack);
            UINT cchAll = (UINT)wcslen(szStack);
            if (szString != NULL) {
                cchAll += (UINT)wcslen(szString);
            }

            szExeName[0] = 0;
            cchAll += GetModuleFileNameW(NULL, szExeName, MAX_PATH);
            LPWSTR szMsg = (LPWSTR)UnsafeMalloc(cchAll * sizeof(WCHAR) + 0x400);
            if (szMsg != NULL) {
                DWORD pid = GetCurrentProcessId();
                DWORD tid = GetCurrentThreadId();

                wsprintfW(szMsg,
                          L"File:\t\t\t%s\r\nLine:\t\t\t%d\r\nEXE Name:\t\t%s\r\nThreadId:\t\t\t0x%08X (%u)\r\n"
                          L"ProcessId:\t\t0x%08X (%u)\r\nTime:\t\t\t%s\r\nDate:\t\t\t%s\r\nMessage:\t\t\t%s\r\n\r\nCallstack:\r\n",
                          szFile, nLine, szExeName, tid, tid, pid, pid, _wstrtime(szTime), _wstrdate(szDate),
                          szString != NULL ? szString : L"");
                wcscat(szMsg, szStack);

                CStackDlg dlg(szMsg);
                mbRet = dlg.DoModal();
                UnsafeFree(szMsg);
            }

            UnsafeFree(szStack);
            if (mbRet == IDC_STACKDLG_DEBUG) {
                DebugBreak();
                return;
            }

            if (mbRet == IDC_STACKDLG_IGNORE) {
                return;
            }
        }
    }

    if (bDump) {
        FF_DumpProcess();
    }

    TerminateProcess(GetCurrentProcess(), 0x7f0ea553);
}

void __stdcall FailFast(BOOL bDump)
{
    if (DebugFlags::sm_fDebugBreakOnFailFast) {
        if (IsDebuggerPresent() ||
            MessageBoxW(NULL, L"An assertion has occurred.\nRETRY == _asm int 3\nCancel == TerminateProcess",
                        L"Assertion Failed", MB_RETRYCANCEL | MB_ICONHAND | MB_SETFOREGROUND | MB_TOPMOST) == IDRETRY) {

            DebugBreak();
            return;
        }
    }

    if (bDump) {
        FF_DumpProcess();
    }

    TerminateProcess(GetCurrentProcess(), 0x7f0ea553);
}

void __cdecl Trace(LPCWSTR szPattern, ...)
{
    WCHAR szMsgBuf[500];
    WCHAR szOutBuf[550];
    va_list args;

    va_start(args, szPattern);
    _vsnwprintf(szMsgBuf, 500, szPattern, args);
    va_end(args);

    size_t cch = wcslen(szMsgBuf);
    wsprintfW(szOutBuf, L"%d.%d> COM+: %s%s", GetCurrentProcessId(), GetCurrentThreadId(), szMsgBuf,
              (cch != 0 && szMsgBuf[cch - 1] == L'\n') ? L"" : L"\r\n");
    OutputDebugStringW(szOutBuf);
}

//
// An address as 0x and 16 hexadecimal digits of the low 32 bits sign-extended (the binary shifts
// the 64-bit value), a DWORD as 8 hexadecimal digits.
//

static void AddressToString(const void *ptrAddress, LPWSTR wszAddress)
{
    LONGLONG address = (LONGLONG)(LONG_PTR)ptrAddress;

    wszAddress[0] = L'0';
    wszAddress[1] = L'x';
    for (int i = 0; i < 8; i++) {
        wszAddress[2 + i] = hexDigits[(ULONG)((address >> (28 - 4 * i)) & 0xf)];
    }

    wszAddress[10] = 0;
}

static void DwordToHexString(DWORD dword, LPWSTR wszHexDword)
{
    for (int i = 0; i < 8; i++) {
        wszHexDword[i] = hexDigits[(dword >> (28 - 4 * i)) & 0xf];
    }

    wszHexDword[8] = 0;
}

void __stdcall LogGetException(EXCEPTION_POINTERS *xp, void **addr, DWORD *code, DWORD dwBufLen, LPWSTR Buf)
{
    *addr = xp->ExceptionRecord->ExceptionAddress;
    *code = xp->ExceptionRecord->ExceptionCode;

    StackWalker resolver(GetCurrentProcess());
    Symbol *symbol = resolver.CreateStackTrace(xp->ContextRecord, NULL);
    int cch = resolver.GetCallStackSize(symbol);
    LPWSTR wszStack = (LPWSTR)_alloca((cch * sizeof(WCHAR) + 3) & ~3);
    resolver.GetCallStack(symbol, cch, wszStack);
    if ((DWORD)cch > dwBufLen - 1) {
        cch = dwBufLen - 1;
    }

    lstrcpynW(Buf, wszStack, cch);
}

void __stdcall LogException(EXCEPTION_POINTERS *xp, WORD wCategory, DWORD dwEventID, WORD numArgs,
                            LPCWSTR *szArgs, BOOL bFailFasting)
{
    static WCHAR wszFormat[128];
    static WCHAR wszTemp[1024];
    static WCHAR wszMessage[1024];
    WCHAR wszExceptionAddress[19];
    WCHAR wszExceptionCode[9];
    LPCWSTR args[2];
    UINT uSpaceRemaining;

    AddressToString(xp->ExceptionRecord->ExceptionAddress, wszExceptionAddress);
    DwordToHexString(xp->ExceptionRecord->ExceptionCode, wszExceptionCode);

    StackWalker resolver(GetCurrentProcess());
    Symbol *symbol = resolver.CreateStackTrace(xp->ContextRecord, NULL);
    int cch = resolver.GetCallStackSize(symbol);
    LPWSTR wszStack = (LPWSTR)_alloca((cch * sizeof(WCHAR) + 3) & ~3);
    wszStack[0] = 0;
    resolver.GetCallStack(symbol, cch, wszStack);

    z_semAppendBuffers.Lock();
    wszFormat[0] = 0;
    wszMessage[0] = 0;
    uSpaceRemaining = 0x400;

    if (dwEventID == IDS_USER_CODE_EXCEPTION && szArgs != NULL) {
        if (numArgs > 0 && szArgs[0] != NULL) {
            GetFormatString(0x3ac, wszFormat);
            wsprintfW(wszTemp, wszFormat, szArgs[0]);
            SafeAppend(wszTemp, wszMessage, &uSpaceRemaining);
        }

        if (numArgs > 1 && szArgs[1] != NULL) {
            GetFormatString(0x3ad, wszFormat);
            wsprintfW(wszTemp, wszFormat, szArgs[1]);
            SafeAppend(wszTemp, wszMessage, &uSpaceRemaining);
        }
    }

    AppendApplicationInfo(wszMessage, &uSpaceRemaining);
    if (bFailFasting) {
        AppendFailfastMessage(wszMessage, &uSpaceRemaining);
    }

    GetFormatString(0x3a8, wszFormat);
    wsprintfW(wszTemp, wszFormat, wszExceptionCode);
    SafeAppend(wszTemp, wszMessage, &uSpaceRemaining);

    GetFormatString(0x3a9, wszFormat);
    wsprintfW(wszTemp, wszFormat, wszExceptionAddress);
    SafeAppend(wszTemp, wszMessage, &uSpaceRemaining);

    if (wszStack[0] != 0) {
        GetFormatString(0x3aa, wszFormat);
        SafeAppend(wszFormat, wszMessage, &uSpaceRemaining);
    }

    args[0] = wszMessage;
    args[1] = wszStack;
    LogIt(wCategory, dwEventID, NULL, 0, 2, args);
    z_semAppendBuffers.UnLock();
}

DWORD __stdcall UserCodeExceptionFilter(EXCEPTION_POINTERS *xp, LPCWSTR wszMethodName, LPCWSTR objectName,
                                        BOOL bFailFasting)
{
    LPCWSTR args[2];

    if (xp->ExceptionRecord->ExceptionCode == STATUS_BREAKPOINT) {
        return EXCEPTION_CONTINUE_SEARCH;
    }

    args[0] = objectName != NULL ? objectName : L"";
    args[1] = wszMethodName;
    LogException(xp, 8, IDS_USER_CODE_EXCEPTION, 2, args, bFailFasting);
    return EXCEPTION_EXECUTE_HANDLER;
}

//
// The traces of the checks: a string, an HRESULT or a Win32 error, with where in the code.
//

void __stdcall LogString(LPCWSTR szMsg, LPCWSTR szFile, int iLine)
{
    WCHAR wszFormat[128];

    wcscpy(wszFormat, L"*** Error in %s(%d): %s");
    GetFormatString(IDS_FMT_ERROR_IN, wszFormat);
    Log(8, IDS_INTERNAL_INCONSISTENCY, wszFormat, szFile, iLine, szMsg);
}

void __stdcall LogHResult(LPCWSTR szMsg, HRESULT hr, LPCWSTR szFile, int iLine)
{
    WCHAR wszFormat[128];

    wcscpy(wszFormat, L"*** Error in %s(%d), hr = %x: %s");
    GetFormatString(0x3a5, wszFormat);
    Log(8, IDS_INTERNAL_INCONSISTENCY, wszFormat, szFile, iLine, hr, szMsg);
}

void __stdcall LogWinError(LPCWSTR szMsg, int rc, LPCWSTR szFile, int iLine)
{
    LPWSTR szSysMsg = NULL;
    WCHAR wszFormat[128];

    FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                   NULL, rc, 0, (LPWSTR)&szSysMsg, 0, NULL);
    wcscpy(wszFormat, L"*** Error in %s(%d), %s: %s");
    GetFormatString(IDS_FMT_ERROR_IN_WIN32, wszFormat);
    Log(8, IDS_INTERNAL_INCONSISTENCY, wszFormat, szFile, iLine, szSysMsg, szMsg);
    LocalFree(szSysMsg);
}
