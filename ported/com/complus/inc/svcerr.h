//
// svcerr.h: the error reporting of COM+ (shared\util\svcerr.cpp and its header of the COM+ tree,
// which no tree has; written after the x86 XP SP1 binaries and the symbols and types of the
// published util.lib, public\internal\com\lib\i386). Entries go to the Application event log
// under the source "COM+" (messages in COMRes.dll), or to %windir%\COM+.log when the source cannot
// be registered; a fail fast logs, offers the call stack in a dialog when DebugBreakOnFailFast is
// set, dumps the process (rundll32 comsvcs.dll,MiniDump) when the application asks for it, and
// ends the process.
//

#ifndef _SVCERR_H_
#define _SVCERR_H_

#include <windows.h>
#include <objbase.h>

struct IComApplInfo2;

//
// The categories of the entries (the CategoryMessageFile of the source, COMRes.dll) that the
// shared code uses.
//

#define ID_CAT_UNKNOWN_SVCERR       0x62    // "Unknown"
#define ID_CAT_PROCESS_DUMP         0x75    // "Process Dump"

//
// The messages the shared code logs (their texts in COMRes.dll).
//

#define IDS_INTERNAL_INCONSISTENCY  0xC0021251  // inconsistency in the run-time environment's state
#define IDS_IMAGE_DUMPED            0x40000309  // application image succesfully dumped
#define IDS_IMAGE_DUMP_FAILED       0x4000030A  // application image dump failed
#define IDS_USER_CODE_EXCEPTION     0xC00212B2  // exception in a component's method

//
// The strings of COMRes.dll the messages are put together with.
//

#define IDS_FMT_APPLICATION_ID      0x39f
#define IDS_FMT_FAILFAST            0x3a1
#define IDS_FMT_HRESULT             0x3a2
#define IDS_FMT_INTERNALS           0x3a3
#define IDS_FMT_ERROR_IN            0x3a4
#define IDS_FMT_ERROR_IN_WIN32      0x3a6
#define IDS_FMT_APPLICATION_NAME    0x3a0
#define IDS_FMT_SERVER_APPLICATION  0x3ae
#define IDS_FMT_COMSVCS_VERSION     0x3af
#define IDS_FMT_APPLICATION_INST_ID 0x3b0

class CError
{
public:
    CError(HRESULT hr, WORD wCat, DWORD dwMsgId, LPCWSTR pszMsg, BOOL fFailFast, const void *pvData,
           UINT cbData, BOOL fHonorDebugBreakOnFailFast)
        : m_hr(hr), m_wCat(wCat), m_dwMsgId(dwMsgId), m_pszMsg(pszMsg), m_pvData(pvData),
          m_cbData(cbData), m_fFailFast(fFailFast), m_fHonorDebugBreakOnFailFast(fHonorDebugBreakOnFailFast) {}
    void SetFailFast(BOOL fFailFast)            { m_fFailFast = fFailFast; }
    void SetError(WORD wCat, DWORD dwMsgId)     { m_wCat = wCat; m_dwMsgId = dwMsgId; }
    void __cdecl WriteToLog(LPCWSTR szFileName, UINT uLine);
    void __cdecl WriteToLog(LPCWSTR szFileName, UINT uLine, LPCWSTR pszMsg, ...);

    HRESULT m_hr;
    WORD m_wCat;
    DWORD m_dwMsgId;
    LPCWSTR m_pszMsg;
    const void *m_pvData;
    UINT m_cbData;
    BOOL m_fFailFast;
    BOOL m_fHonorDebugBreakOnFailFast;
};

class CErrorHR : public CError
{
public:
    CErrorHR(HRESULT hr, WORD wCat, DWORD dwMsgId, LPCWSTR szMsg = NULL, const void *pvData = NULL,
             UINT cbData = 0, BOOL fFailFast = FALSE, BOOL fHonorDebugBreakOnFailFast = TRUE)
        : CError(hr, wCat, dwMsgId, szMsg, fFailFast, pvData, cbData, fHonorDebugBreakOnFailFast) {}
};

class CErrorSimple : public CError
{
public:
    CErrorSimple(WORD wCat, DWORD dwMsgId, LPCWSTR szMsg = NULL, const void *pvData = NULL,
                 UINT cbData = 0, BOOL fFailFast = FALSE, BOOL fHonorDebugBreakOnFailFast = TRUE)
        : CError(S_OK, wCat, dwMsgId, szMsg, fFailFast, pvData, cbData, fHonorDebugBreakOnFailFast) {}
};

class CErrorWin32 : public CError
{
public:
    CErrorWin32(DWORD dwErr, WORD wCat, DWORD dwMsgId, LPCWSTR szMsg = NULL, const void *pvData = NULL,
                UINT cbData = 0, BOOL fFailFast = FALSE, BOOL fHonorDebugBreakOnFailFast = TRUE)
        : CError(HRESULT_FROM_WIN32(dwErr), wCat, dwMsgId, szMsg, fFailFast, pvData, cbData, fHonorDebugBreakOnFailFast) {}
};

class CErrorString : public CError
{
public:
    CErrorString(LPCWSTR szMsg, WORD wCat, DWORD dwMsgId, const void *pvData = NULL, UINT cbData = 0,
                 BOOL fFailFast = FALSE, BOOL fHonorDebugBreakOnFailFast = TRUE)
        : CError(S_OK, wCat, dwMsgId, szMsg, fFailFast, pvData, cbData, fHonorDebugBreakOnFailFast) {}
};

//
// Where an entry is written: the event log, or the text file.
//

class Logger
{
public:
    Logger() {}
    virtual ~Logger() {}
    virtual void Report(WORD wType, WORD wCategory, DWORD dwEventID, WORD wNumStrings, UINT dwDataSize,
                        LPCWSTR *lpStrings, void *lpRawData) = 0;
};

class EventLogLogger : public Logger
{
public:
    EventLogLogger(HANDLE hEventSource) : _hEventSource(hEventSource) {}
    virtual ~EventLogLogger();
    virtual void Report(WORD wType, WORD wCategory, DWORD dwEventID, WORD wNumStrings, UINT dwDataSize,
                        LPCWSTR *lpStrings, void *lpRawData);
private:
    HANDLE _hEventSource;
};

class TextFileLogger : public Logger
{
public:
    TextFileLogger(LPCWSTR wszEventSource);
    virtual ~TextFileLogger();
    virtual void Report(WORD wType, WORD wCategory, DWORD dwEventID, WORD wNumStrings, UINT dwDataSize,
                        LPCWSTR *lpStrings, void *lpRawData);
private:
    void Lock()     { WaitForSingleObject(_hMutex, INFINITE); }
    void Unlock()   { ReleaseMutex(_hMutex); }

    HANDLE _hFile;
    HANDLE _hMutex;
    HMODULE _hModule;
    LPCWSTR _wszEventSource;
};

//
// The application the process runs, which the entries name (set by comsvcs when it starts the
// application).
//

extern WCHAR g_wszApplicationName[65];
extern Logger *g_logger;
extern GUID g_clsidApplicationId;
extern GUID g_clsidApplicationInstId;
extern BOOL g_fApplicationNameValid;
extern BOOL g_fApplicationIdValid;
extern IComApplInfo2 *g_pFailfastIComApplInfo2;
extern const GUID guidApplicationInfo;

void __stdcall CleanupLoggingFacility();
void __stdcall FF_DumpProcess();
HRESULT __stdcall FF_DumpProcess_MD(LPWSTR tszDumpFile);
void __stdcall FailFastStr(LPCWSTR szString, LPCWSTR szFile, int nLine, BOOL bDump, BOOL bHonorDBOnFF);
void __stdcall FailFast(BOOL bDump);
void __cdecl Trace(LPCWSTR szPattern, ...);
void __stdcall LogGetException(EXCEPTION_POINTERS *xp, void **addr, DWORD *code, DWORD dwBufLen, LPWSTR Buf);
void __cdecl LogData(WORD wCategory, DWORD dwEventID, void *pvData, UINT cbData, LPCWSTR szPattern, ...);
void __cdecl Log(WORD wCategory, DWORD dwEventID, LPCWSTR szPattern, ...);
void __stdcall LogException(EXCEPTION_POINTERS *xp, WORD wCategory, DWORD dwEventID, WORD numArgs,
                            LPCWSTR *szArgs, BOOL bFailFasting);
DWORD __stdcall UserCodeExceptionFilter(EXCEPTION_POINTERS *xp, LPCWSTR wszMethodName, LPCWSTR objectName,
                                        BOOL bFailFasting);
void __stdcall LogString(LPCWSTR szMsg, LPCWSTR szFile, int iLine);
void __stdcall LogHResult(LPCWSTR szMsg, HRESULT hr, LPCWSTR szFile, int iLine);
void __stdcall LogWinError(LPCWSTR szMsg, int rc, LPCWSTR szFile, int iLine);

//
// The checks of the code, as the binaries make them: an inconsistency is logged, then the process
// fails fast.
//

#define SVC_WIDEN2(x)   L ## x
#define SVC_WIDEN(x)    SVC_WIDEN2(x)

#define FAILFAST_STRING(msg) \
    (LogString(msg, SVC_WIDEN(__FILE__), __LINE__), FailFastStr(msg, SVC_WIDEN(__FILE__), __LINE__, TRUE, TRUE))
#define FAILFAST_WIN32(msg, rc) \
    (LogWinError(msg, rc, SVC_WIDEN(__FILE__), __LINE__), FailFastStr(msg, SVC_WIDEN(__FILE__), __LINE__, TRUE, TRUE))
#define FAILFAST_LASTERROR(msg) FAILFAST_WIN32(msg, GetLastError())
#define FAILFAST_HRESULT(msg, hr) \
    (LogHResult(msg, hr, SVC_WIDEN(__FILE__), __LINE__), FailFastStr(msg, SVC_WIDEN(__FILE__), __LINE__, TRUE, TRUE))

#endif
