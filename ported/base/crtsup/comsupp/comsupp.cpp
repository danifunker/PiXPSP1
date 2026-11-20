/*++

Module Name:

    comsupp.cpp

Abstract:

    The COM support library of the compiler for ARM (comsupp.lib): the
    functions that comdef.h and comutil.h declare and leave to a library,
    written to their documented behaviour.

      _com_raise_error       throws a _com_error of a result and its error
                             information;
      _com_issue_error       raises the error of a result;
      _com_issue_errorex     raises it with the error information of the
                             object that failed, if the object says its
                             interface gives any (ISupportErrorInfo);
      _com_util::ConvertStringToBSTR, ConvertBSTRToString
                             between a string of the ANSI code page and a
                             BSTR; the string returned is of new[].

    Not here yet: the IDispatch helpers of #import (_com_dispatch_method,
    _com_dispatch_propget, _com_dispatch_propput and their raw forms).

--*/

#include <windows.h>
#include <comdef.h>

void __stdcall
_com_raise_error (
    HRESULT hr,
    IErrorInfo* perrinfo
    ) throw(_com_error)
{
    throw _com_error(hr, perrinfo);
}

void __stdcall
_com_issue_error (
    HRESULT hr
    ) throw(_com_error)
{
    _com_raise_error(hr, NULL);
}

void __stdcall
_com_issue_errorex (
    HRESULT hr,
    IUnknown* punk,
    REFIID riid
    ) throw(_com_error)
{
    IErrorInfo* perrinfo = NULL;

    if (punk != NULL) {
        ISupportErrorInfo* psei;

        if (SUCCEEDED(punk->QueryInterface(__uuidof(ISupportErrorInfo), (void**)&psei))) {
            if (psei->InterfaceSupportsErrorInfo(riid) == S_OK) {
                if (GetErrorInfo(0, &perrinfo) != S_OK) {
                    perrinfo = NULL;
                }
            }

            psei->Release();
        }
    }

    _com_raise_error(hr, perrinfo);
}

namespace _com_util {

BSTR __stdcall
ConvertStringToBSTR (
    const char* pSrc
    ) throw(_com_error)
{
    int cwch;
    BSTR wsOut;

    if (pSrc == NULL) {
        return NULL;
    }

    cwch = ::MultiByteToWideChar(CP_ACP, 0, pSrc, -1, NULL, 0);
    if (cwch == 0) {
        _com_issue_error(HRESULT_FROM_WIN32(::GetLastError()));
    }

    wsOut = ::SysAllocStringLen(NULL, cwch - 1);
    if (wsOut == NULL) {
        _com_issue_error(E_OUTOFMEMORY);
    }

    if (::MultiByteToWideChar(CP_ACP, 0, pSrc, -1, wsOut, cwch) == 0) {
        DWORD dwError = ::GetLastError();

        ::SysFreeString(wsOut);
        _com_issue_error(HRESULT_FROM_WIN32(dwError));
    }

    return wsOut;
}

char* __stdcall
ConvertBSTRToString (
    BSTR pSrc
    ) throw(_com_error)
{
    int cb;
    char* szOut;

    if (pSrc == NULL) {
        return NULL;
    }

    cb = ::WideCharToMultiByte(CP_ACP, 0, pSrc, -1, NULL, 0, NULL, NULL);
    if (cb == 0) {
        _com_issue_error(HRESULT_FROM_WIN32(::GetLastError()));
    }

    szOut = new char[cb];
    if (szOut == NULL) {
        _com_issue_error(E_OUTOFMEMORY);
    }

    if (::WideCharToMultiByte(CP_ACP, 0, pSrc, -1, szOut, cb, NULL, NULL) == 0) {
        DWORD dwError = ::GetLastError();

        delete [] szOut;
        _com_issue_error(HRESULT_FROM_WIN32(dwError));
    }

    return szOut;
}

} // namespace _com_util
