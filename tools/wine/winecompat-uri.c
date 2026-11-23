/*
 * winecompat-uri.c: beside winecompat.c, in an object of its own so that only the modules that call
 * these routines take the imports they need (build/make-winelib.sh compiles every winecompat*.c).
 */

/*
 * The URI objects of urlmon (IUri: CreateUri, CoInternetCombineIUri, CoInternetCombineUrlEx,
 * CreateURLMonikerEx2, CreateIUriBuilder), which Internet Explorer 7 brought and the urlmon of XP SP1
 * lacks. Wine's msxml3 resolves every URL it loads through them (DOMDocument.load, XSL imports and
 * includes, XMLHTTP), so they are made here of what XP has: CoInternetCombineUrl and
 * CreateURLMonikerEx of urlmon, UrlCreateFromPathW, PathIsURLW and UrlGetPartW of shlwapi (by name:
 * its ParseURLW is exported by ordinal only, so the number of a scheme is looked up here by its name).
 *
 * An IUri here is its string as given (the raw URI) and its absolute form: the same string, or a file:
 * URL made of a path when Uri_CREATE_ALLOW_IMPLICIT_FILE_SCHEME allows it. The properties msxml3 reads
 * are answered: the raw, absolute and display URI (the absolute form, not canonicalized as IE 7 does),
 * the scheme and the host; the others return E_NOTIMPL. CreateIUriBuilder returns E_NOTIMPL: msxml3
 * uses a builder only to put a user name and password into the URL of an XMLHTTP request, and goes on
 * without them when it cannot. GAPS.md.
 */

#define COBJMACROS
#include <stdarg.h>
#include "windef.h"
#include "winbase.h"
#include "objbase.h"
#include "urlmon.h"
#include "shlwapi.h"

#define PX_MAX_URL 2084  /* INTERNET_MAX_URL_LENGTH of wininet.h */

const GUID IID_IUri = { 0xa39ee748, 0x6a27, 0x4817, { 0xa6, 0xf2, 0x13, 0x91, 0x4b, 0xef, 0x58, 0x90 } };
const GUID IID_IBindStatusCallbackEx = { 0xaaa74ef9, 0x8ee7, 0x4659, { 0x88, 0xd9, 0xf8, 0xc5, 0x04, 0xda, 0x73, 0xcc } };

typedef struct
{
    IUri IUri_iface;
    LONG ref;
    BSTR raw;       /* as given */
    BSTR absolute;  /* the raw string, or the file: URL of a path */
} pxuri;

static inline pxuri *impl_from_IUri(IUri *iface) { return CONTAINING_RECORD(iface, pxuri, IUri_iface); }

static HRESULT copy_bstr(const WCHAR *s, BSTR *out)
{
    if (!out) return E_POINTER;
    *out = SysAllocString(s ? s : L"");
    return *out ? S_OK : E_OUTOFMEMORY;
}

static HRESULT WINAPI uri_QueryInterface(IUri *iface, REFIID riid, void **ppv)
{
    if (!ppv) return E_POINTER;
    if (IsEqualGUID(riid, &IID_IUnknown) || IsEqualGUID(riid, &IID_IUri))
    {
        *ppv = iface;
        IUri_AddRef(iface);
        return S_OK;
    }
    *ppv = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI uri_AddRef(IUri *iface) { return InterlockedIncrement(&impl_from_IUri(iface)->ref); }

static ULONG WINAPI uri_Release(IUri *iface)
{
    pxuri *uri = impl_from_IUri(iface);
    LONG ref = InterlockedDecrement(&uri->ref);
    if (!ref)
    {
        SysFreeString(uri->raw);
        SysFreeString(uri->absolute);
        HeapFree(GetProcessHeap(), 0, uri);
    }
    return ref;
}

/* a part of the absolute URI by shlwapi: URL_PART_HOSTNAME, URL_PART_SCHEME */
static HRESULT url_part(pxuri *uri, DWORD part, BSTR *out)
{
    WCHAR buf[PX_MAX_URL];
    DWORD len = ARRAY_SIZE(buf);
    if (!out) return E_POINTER;
    *out = NULL;
    if (UrlGetPartW(uri->absolute, buf, &len, part, 0) != S_OK) buf[0] = 0;
    return copy_bstr(buf, out);
}

static HRESULT WINAPI uri_GetPropertyBSTR(IUri *iface, Uri_PROPERTY prop, BSTR *out, DWORD flags)
{
    pxuri *uri = impl_from_IUri(iface);
    switch (prop)
    {
    case Uri_PROPERTY_ABSOLUTE_URI:
    case Uri_PROPERTY_DISPLAY_URI: return copy_bstr(uri->absolute, out);
    case Uri_PROPERTY_RAW_URI: return copy_bstr(uri->raw, out);
    case Uri_PROPERTY_HOST: return url_part(uri, URL_PART_HOSTNAME, out);
    case Uri_PROPERTY_SCHEME_NAME: return url_part(uri, URL_PART_SCHEME, out);
    default:
        if (out) *out = NULL;
        return E_NOTIMPL;
    }
}

static HRESULT WINAPI uri_GetPropertyLength(IUri *iface, Uri_PROPERTY prop, DWORD *len, DWORD flags)
{
    BSTR s;
    HRESULT hr = uri_GetPropertyBSTR(iface, prop, &s, flags);
    if (hr != S_OK) return hr;
    if (len) *len = SysStringLen(s);
    SysFreeString(s);
    return S_OK;
}

/* the URL_SCHEME of a scheme name, as ParseURLW numbers them */
static const struct { const WCHAR *name; DWORD scheme; } schemes[] =
{
    { L"ftp", URL_SCHEME_FTP }, { L"http", URL_SCHEME_HTTP }, { L"gopher", URL_SCHEME_GOPHER },
    { L"mailto", URL_SCHEME_MAILTO }, { L"news", URL_SCHEME_NEWS }, { L"nntp", URL_SCHEME_NNTP },
    { L"telnet", URL_SCHEME_TELNET }, { L"wais", URL_SCHEME_WAIS }, { L"file", URL_SCHEME_FILE },
    { L"mk", URL_SCHEME_MK }, { L"https", URL_SCHEME_HTTPS }, { L"shell", URL_SCHEME_SHELL },
    { L"snews", URL_SCHEME_SNEWS }, { L"local", URL_SCHEME_LOCAL }, { L"javascript", URL_SCHEME_JAVASCRIPT },
    { L"vbscript", URL_SCHEME_VBSCRIPT }, { L"about", URL_SCHEME_ABOUT }, { L"res", URL_SCHEME_RES },
    { L"ms-shell-rooted", URL_SCHEME_MSSHELLROOTED }, { L"ms-shell-idlist", URL_SCHEME_MSSHELLIDLIST },
    { L"hcp", URL_SCHEME_MSHELP }
};

static HRESULT WINAPI uri_GetScheme(IUri *iface, DWORD *scheme)
{
    WCHAR name[32];
    DWORD len = ARRAY_SIZE(name), i;
    if (!scheme) return E_INVALIDARG;
    *scheme = URL_SCHEME_UNKNOWN;
    if (UrlGetPartW(impl_from_IUri(iface)->absolute, name, &len, URL_PART_SCHEME, 0) != S_OK) return S_OK;
    for (i = 0; i < ARRAY_SIZE(schemes); i++)
        if (!lstrcmpiW(name, schemes[i].name)) { *scheme = schemes[i].scheme; break; }
    return S_OK;
}

static HRESULT WINAPI uri_GetPropertyDWORD(IUri *iface, Uri_PROPERTY prop, DWORD *value, DWORD flags)
{
    if (prop == Uri_PROPERTY_SCHEME) return uri_GetScheme(iface, value);
    if (value) *value = 0;
    return E_NOTIMPL;
}

static HRESULT WINAPI uri_HasProperty(IUri *iface, Uri_PROPERTY prop, BOOL *has)
{
    if (!has) return E_INVALIDARG;
    *has = prop == Uri_PROPERTY_ABSOLUTE_URI || prop == Uri_PROPERTY_DISPLAY_URI || prop == Uri_PROPERTY_RAW_URI;
    return S_OK;
}

static HRESULT WINAPI uri_GetAbsoluteUri(IUri *iface, BSTR *out) { return copy_bstr(impl_from_IUri(iface)->absolute, out); }
static HRESULT WINAPI uri_GetDisplayUri(IUri *iface, BSTR *out) { return copy_bstr(impl_from_IUri(iface)->absolute, out); }
static HRESULT WINAPI uri_GetRawUri(IUri *iface, BSTR *out) { return copy_bstr(impl_from_IUri(iface)->raw, out); }
static HRESULT WINAPI uri_GetHost(IUri *iface, BSTR *out) { return url_part(impl_from_IUri(iface), URL_PART_HOSTNAME, out); }
static HRESULT WINAPI uri_GetSchemeName(IUri *iface, BSTR *out) { return url_part(impl_from_IUri(iface), URL_PART_SCHEME, out); }

static HRESULT notimpl_bstr(BSTR *out) { if (out) *out = NULL; return E_NOTIMPL; }
static HRESULT WINAPI uri_GetAuthority(IUri *iface, BSTR *out) { return notimpl_bstr(out); }
static HRESULT WINAPI uri_GetDomain(IUri *iface, BSTR *out) { return notimpl_bstr(out); }
static HRESULT WINAPI uri_GetExtension(IUri *iface, BSTR *out) { return notimpl_bstr(out); }
static HRESULT WINAPI uri_GetFragment(IUri *iface, BSTR *out) { return notimpl_bstr(out); }
static HRESULT WINAPI uri_GetPassword(IUri *iface, BSTR *out) { return notimpl_bstr(out); }
static HRESULT WINAPI uri_GetPath(IUri *iface, BSTR *out) { return notimpl_bstr(out); }
static HRESULT WINAPI uri_GetPathAndQuery(IUri *iface, BSTR *out) { return notimpl_bstr(out); }
static HRESULT WINAPI uri_GetQuery(IUri *iface, BSTR *out) { return notimpl_bstr(out); }
static HRESULT WINAPI uri_GetUserInfo(IUri *iface, BSTR *out) { return notimpl_bstr(out); }
static HRESULT WINAPI uri_GetUserName(IUri *iface, BSTR *out) { return notimpl_bstr(out); }
static HRESULT WINAPI uri_GetHostType(IUri *iface, DWORD *out) { if (out) *out = 0; return E_NOTIMPL; }
static HRESULT WINAPI uri_GetPort(IUri *iface, DWORD *out) { if (out) *out = 0; return E_NOTIMPL; }
static HRESULT WINAPI uri_GetZone(IUri *iface, DWORD *out) { if (out) *out = 0; return E_NOTIMPL; }
static HRESULT WINAPI uri_GetProperties(IUri *iface, DWORD *out) { if (out) *out = 0; return E_NOTIMPL; }

static HRESULT WINAPI uri_IsEqual(IUri *iface, IUri *other, BOOL *equal)
{
    BSTR s;
    if (!equal) return E_POINTER;
    *equal = FALSE;
    if (!other) return S_OK;
    if (IUri_GetAbsoluteUri(other, &s) != S_OK) return S_OK;
    *equal = !lstrcmpW(impl_from_IUri(iface)->absolute, s);
    SysFreeString(s);
    return S_OK;
}

static const IUriVtbl uri_vtbl =
{
    uri_QueryInterface, uri_AddRef, uri_Release,
    uri_GetPropertyBSTR, uri_GetPropertyLength, uri_GetPropertyDWORD, uri_HasProperty,
    uri_GetAbsoluteUri, uri_GetAuthority, uri_GetDisplayUri, uri_GetDomain, uri_GetExtension,
    uri_GetFragment, uri_GetHost, uri_GetPassword, uri_GetPath, uri_GetPathAndQuery, uri_GetQuery,
    uri_GetRawUri, uri_GetSchemeName, uri_GetUserInfo, uri_GetUserName, uri_GetHostType, uri_GetPort,
    uri_GetScheme, uri_GetZone, uri_GetProperties, uri_IsEqual
};

/* a path that is not a URL: a drive (C:\, C:/) or a share (\\server) */
static BOOL is_dos_path(const WCHAR *s)
{
    if (((s[0] >= 'A' && s[0] <= 'Z') || (s[0] >= 'a' && s[0] <= 'z')) && s[1] == ':' && (s[2] == '\\' || s[2] == '/')) return TRUE;
    return s[0] == '\\' && s[1] == '\\';
}

HRESULT WINAPI CreateUri(LPCWSTR text, DWORD flags, DWORD_PTR reserved, IUri **out)
{
    WCHAR buf[PX_MAX_URL];
    const WCHAR *absolute = text;
    pxuri *uri;

    if (!out) return E_INVALIDARG;
    *out = NULL;
    if (!text) return E_INVALIDARG;
    if ((flags & Uri_CREATE_ALLOW_IMPLICIT_FILE_SCHEME) && is_dos_path(text))
    {
        DWORD len = ARRAY_SIZE(buf);
        if (UrlCreateFromPathW(text, buf, &len, 0) == S_OK) absolute = buf;
    }
    /* without a scheme the URI is relative: allowed only by Uri_CREATE_ALLOW_RELATIVE */
    if (!(flags & Uri_CREATE_ALLOW_RELATIVE) && !PathIsURLW(absolute)) return E_INVALIDARG;

    if (!(uri = HeapAlloc(GetProcessHeap(), 0, sizeof(*uri)))) return E_OUTOFMEMORY;
    uri->IUri_iface.lpVtbl = &uri_vtbl;
    uri->ref = 1;
    uri->raw = SysAllocString(text);
    uri->absolute = SysAllocString(absolute);
    if (!uri->raw || !uri->absolute)
    {
        IUri_Release(&uri->IUri_iface);
        return E_OUTOFMEMORY;
    }
    *out = &uri->IUri_iface;
    return S_OK;
}

/* the relative URL against the base by urlmon (CoInternetCombineUrl: its flags are the ICU_ of the IUri routines) */
static HRESULT combine(IUri *base, const WCHAR *relative, DWORD flags, IUri **out)
{
    WCHAR buf[PX_MAX_URL];
    DWORD len = 0;
    BSTR b;
    HRESULT hr;

    if (!out) return E_INVALIDARG;
    *out = NULL;
    if (!base || !relative) return E_INVALIDARG;
    if ((hr = IUri_GetAbsoluteUri(base, &b)) != S_OK) return hr;
    hr = CoInternetCombineUrl(b, relative, flags & 0xffff, buf, ARRAY_SIZE(buf), &len, 0);
    SysFreeString(b);
    if (hr != S_OK) return hr;
    return CreateUri(buf, Uri_CREATE_ALLOW_RELATIVE | Uri_CREATE_ALLOW_IMPLICIT_FILE_SCHEME, 0, out);
}

HRESULT WINAPI CoInternetCombineIUri(IUri *base, IUri *relative, DWORD flags, IUri **out, DWORD_PTR reserved)
{
    BSTR r;
    HRESULT hr;
    if (!relative) { if (out) *out = NULL; return E_INVALIDARG; }
    if ((hr = IUri_GetRawUri(relative, &r)) != S_OK) return hr;
    hr = combine(base, r, flags, out);
    SysFreeString(r);
    return hr;
}

HRESULT WINAPI CoInternetCombineUrlEx(IUri *base, LPCWSTR relative, DWORD flags, IUri **out, DWORD_PTR reserved)
{
    return combine(base, relative, flags, out);
}

HRESULT WINAPI CreateURLMonikerEx2(IMoniker *context, IUri *uri, IMoniker **out, DWORD flags)
{
    BSTR s;
    HRESULT hr;
    if (!out) return E_INVALIDARG;
    *out = NULL;
    if (!uri) return E_INVALIDARG;
    if ((hr = IUri_GetAbsoluteUri(uri, &s)) != S_OK) return hr;
    hr = CreateURLMonikerEx(context, s, out, flags);
    SysFreeString(s);
    return hr;
}

HRESULT WINAPI CreateIUriBuilder(IUri *uri, DWORD flags, DWORD_PTR reserved, IUriBuilder **out)
{
    if (out) *out = NULL;
    return E_NOTIMPL;
}

void *__imp_CreateUri = (void *)CreateUri;
void *__imp_CoInternetCombineIUri = (void *)CoInternetCombineIUri;
void *__imp_CoInternetCombineUrlEx = (void *)CoInternetCombineUrlEx;
void *__imp_CreateURLMonikerEx2 = (void *)CreateURLMonikerEx2;
void *__imp_CreateIUriBuilder = (void *)CreateIUriBuilder;
