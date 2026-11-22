//
// esdebug.h: the failure, assertion, exception and event log layer of es.dll (COM+ Events, XP SP1).
//
// Reconstructed from es.dll (errlog.cpp, its functions at 76b8b4ee-76b8c38a; the original source,
// with no __FILE__ of its own, is not in any tree). Every failure of es.dll, an internal error, a
// failed allocation, a failed Win32 call, a failed assertion, raises the exception ES_EXCEPTION_CODE
// (0xcbadf00d) with the id of a message of the COM+ message table (COMRes.dll) and its insertion
// strings; the __except of each COM method (ES_TRY / ES_CATCH) logs it to the event log and returns
// EVENT_E_INTERNALERROR. The checks are in the free build as well (the binary has them).
//

#ifndef _ESDEBUG_H_
#define _ESDEBUG_H_

#define ES_WIDEN2(x) L ## x
#define ES_WIDEN(x)  ES_WIDEN2(x)
#define ES_WFILE     ES_WIDEN(__FILE__)

// the exception of an es.dll failure
#define ES_EXCEPTION_CODE           0xcbadf00d

// message ids (COMRes.dll message table) of the failures and exceptions
#define ES_MSG_FAILED_HR            0xC0001201  // a call failed with an HRESULT
#define ES_MSG_FAILED_CLASS         0xC0001202  // ... with REGDB_E_CLASSNOTREG / REGDB_E_IIDNOTREG
#define ES_MSG_INTERNAL_ERROR       0xC0001203  // a pointer that cannot be NULL was
#define ES_MSG_OUT_OF_MEMORY        0xC0001204  // an allocation failed (... or E_OUTOFMEMORY)
#define ES_MSG_FAILED_WIN32         0xC0001205  // a Win32 call failed
#define ES_MSG_ASSERT               0xC0001206  // an assertion failed
#define ES_MSG_USER_EXCEPTION       0xC0001207  // an exception in user code (a subscriber, a filter)
#define ES_MSG_USER_ACCESS_VIOLATION 0xC0001208 // ... an access violation there
#define ES_MSG_EXCEPTION            0xC0001209  // an exception in es.dll
#define ES_MSG_ACCESS_VIOLATION     0xC000120A  // ... an access violation

// the event log category of a report (the second argument of every failure call in the binary;
// 0x32 in most of tier 1, 0x33 in tier 2 and around Win32 calls)
#define ES_CAT_TIER1                0x32
#define ES_CAT_TIER2                0x33
// ---- declared by group A for its use (owner: confirm or fix) ----
// 0x34: the category of every report of the firing agent (tier1\agent.cpp), of workpool.cpp and of
// sectools.cpp's session lookup (76b8d34a's assertions)
#define ES_CAT_AGENT                0x34
// ---- end of group A's block ----

// The failure functions: each raises ES_EXCEPTION_CODE (they return FALSE only to be usable in an
// expression; the raise does not come back). Their arguments are those of the binary.
BOOL EsFailFast(LPCWSTR pszFile, int nLine, DWORD dwMessage, WORD wCategory);        // 76b8bad2
BOOL EsFailHr(LPCWSTR pszFile, int nLine, WORD wCategory, HRESULT hr);               // 76b8bb1a
BOOL EsFailWin32(LPCWSTR pszFile, int nLine, WORD wCategory, LPCWSTR pszApi);        // 76b8bb9e
BOOL EsFailAssert(LPCWSTR pszFile, int nLine, WORD wCategory, LPCWSTR pszExpr);      // 76b8bc27
void EsRaisePointerException(void);                                                  // 76b8b56e

#define ES_FAILFAST(msg, cat)       EsFailFast(ES_WFILE, __LINE__, (msg), (cat))
#define ES_FAIL_HR(hr, cat)         EsFailHr(ES_WFILE, __LINE__, (cat), (hr))
#define ES_FAIL_WIN32(api, cat)     EsFailWin32(ES_WFILE, __LINE__, (cat), ES_WIDEN(api))
#define ES_ASSERT(expr, cat)        ((void)((expr) || EsFailAssert(ES_WFILE, __LINE__, (cat), ES_WIDEN(#expr))))
// the commonest forms: a pointer that must not be NULL, an allocation that must not fail
#define ES_CHECK_PTR(p, cat)        ((void)((p) != 0 || ES_FAILFAST(ES_MSG_INTERNAL_ERROR, (cat))))
#define ES_CHECK_ALLOC(p, cat)      ((void)((p) != 0 || ES_FAILFAST(ES_MSG_OUT_OF_MEMORY, (cat))))

// The exception filters. EsExceptionFilter: es.dll's own failures and exceptions (see the file
// comment); *phr gets the result the method returns. EsUserExceptionFilter: around a call into user
// code (pszWho, the interface and the method index are logged); *phr = EVENT_E_USER_EXCEPTION.
int EsExceptionFilter(EXCEPTION_POINTERS* pep, HRESULT* phr);                        // 76b8c0b6
// ---- corrected by group B (owner: confirm or fix) ----
// The order of the binary (76b8c1d5 reads [ebp+8] pep, [ebp+0xc] the category of the event (0x32 at
// every call of tier 1), [ebp+0x10] the IID it passes to StringFromIID, [ebp+0x14] the method name
// (L"Release" at the calls of subscription.cpp), [ebp+0x18] phr); it was declared as (pep, pszWho,
// riid, dwMethod, phr).
int EsUserExceptionFilter(EXCEPTION_POINTERS* pep, WORD wCategory, REFIID riid,
                          LPCWSTR pszMethod, HRESULT* phr);                          // 76b8c1d5
// ---- end of group B's correction ----

// The body of every COM method of es.dll: hr is the variable the method returns.
#define ES_TRY                      __try {
#define ES_CATCH(hr)                } __except (EsExceptionFilter(GetExceptionInformation(), &(hr))) { }

// Event log reports (to the "EventSystem" source of the Application log, and to the text log of the
// "Debug" setting). The strings are insertion strings of the message.
void EsReportEvent(DWORD dwMessage, WORD wCategory, LPCWSTR* ppszStrings, WORD cStrings); // 76b8bdca
void __cdecl EsLogEvent(WORD wCategory, DWORD dwMessage, int cStrings, ...);              // 76b8c072
void __cdecl EsLogEventHr(WORD wCategory, DWORD dwMessage, HRESULT hr, int cStrings, ...); // 76b8bf7f
void __cdecl EsLogEventWin32(WORD wCategory, DWORD dwMessage, DWORD dwError, int cStrings, ...); // 76b8bfe8

#endif // _ESDEBUG_H_
