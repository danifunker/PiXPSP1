// Compressed (zipped) Folders for the port: the shell's side. XP's zipfldr.dll has no source in any tree;
// this is written anew to the registration the CD's zipfldr.dll carries (its REGINST resource, which is
// linked here with the rest of its resources, PIXP_CD_RESOURCES of sources): the same classes under the
// same class ids, the same exports.
//
//   CLSID_ZIPFLD                  the folder a .zip file is in Explorer: its files and directories listed, opened
//                                 (taken out to a temporary directory, as XP does), copied and dragged out,
//                                 files dropped on it added
//   CLSID_ZIPCONTEXTMENU          "Extract All..." in the menu of a .zip file
//   CLSID_ZipFolderDropHandler    files dropped on a .zip file: added to it
//   CLSID_ZIPSENDTO               Send To > Compressed (zipped) Folder: a new archive beside the first file
//   RouteTheCall                  the open command of a .zip file; RegisterSendto, the Send To entry
//
// Not XP's (GAPS.md): Extract All asks for a directory with the shell's folder dialog where XP has a
// wizard; no progress dialog, an operation runs to its end under the wait pointer; nothing can be deleted
// or renamed inside an archive, and no password is asked for (an encrypted file is refused); the right
// drag handler (CLSID_ZIPDRAG) is not there; the texts are English and in the code.

#define INITGUID
#include <windows.h>
#include <shlobj.h>
#include <shlguid.h>
#include <shlwapi.h>
#include <shellapi.h>
#include <commctrl.h>
#include <ole2.h>
#include <servprov.h>
#include "zip.h"

// {E88DCCE0-B7B3-11d1-A9F0-00AA0060FA31}
DEFINE_GUID(CLSID_ZIPFLD, 0xE88DCCE0, 0xB7B3, 0x11d1, 0xA9, 0xF0, 0x00, 0xAA, 0x00, 0x60, 0xFA, 0x31);
// {888DCA60-FC0A-11CF-8F0F-00C04FD7D062}
DEFINE_GUID(CLSID_ZIPSENDTO, 0x888DCA60, 0xFC0A, 0x11CF, 0x8F, 0x0F, 0x00, 0xC0, 0x4F, 0xD7, 0xD0, 0x62);
// {b8cdcb65-b1bf-4b42-9428-1dfdb7ee92af}
DEFINE_GUID(CLSID_ZIPCONTEXTMENU, 0xb8cdcb65, 0xb1bf, 0x4b42, 0x94, 0x28, 0x1d, 0xfd, 0xb7, 0xee, 0x92, 0xaf);
// {ed9d80b9-d157-457b-9192-0e7280313bf0}
DEFINE_GUID(CLSID_ZipFolderDropHandler, 0xed9d80b9, 0xd157, 0x457b, 0x91, 0x92, 0x0e, 0x72, 0x80, 0x31, 0x3b, 0xf0);

static HINSTANCE g_hinst;
static LONG g_cLock;

static void DllAddRef() { InterlockedIncrement(&g_cLock); }
static void DllRelease() { InterlockedDecrement(&g_cLock); }

static void ReportError(HWND hwnd, HRESULT hr, LPCWSTR what)
{
    WCHAR msg[512], sys[300]; sys[0] = 0;
    FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, HRESULT_CODE(hr), 0, sys, 300, NULL);
    if (hr == HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED)) StrCpyW(sys, L"The file is protected by a password, or cannot be written.");
    if (hr == HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED)) StrCpyW(sys, L"The file is stored in a way Compressed (zipped) Folders cannot read.");
    wnsprintfW(msg, 512, L"%s\n\n%s", what, sys);
    MessageBoxW(hwnd, msg, L"Compressed (zipped) Folders Error", MB_OK | MB_ICONEXCLAMATION);
}

// ---------------------------------------------------------------------------------------------- item ids

#include <pshpack1.h>
struct ZITEM {
    USHORT cb;
    USHORT sig;             // 'ZF'
    DWORD  attr;            // FILE_ATTRIBUTE_DIRECTORY, or 0
    DWORD  size;
    WORD   dosdate, dostime;
    WCHAR  name[1];
};
#include <poppack.h>
#define ZSIG 0x465A
typedef const ZITEM UNALIGNED *PCZITEM;

static PCZITEM ZItem(LPCITEMIDLIST pidl)
{
    PCZITEM z = (PCZITEM)pidl;
    if (!pidl || z->cb < sizeof(ZITEM) || z->sig != ZSIG) return NULL;
    return z;
}

static void ZName(PCZITEM z, LPWSTR out, int cch)
{
    int n = (z->cb - FIELD_OFFSET(ZITEM, name)) / sizeof(WCHAR);
    if (n > cch) n = cch;
    CopyMemory(out, z->name, n * sizeof(WCHAR));
    out[n ? n - 1 : 0] = 0;
}

static LPITEMIDLIST ZCreate(LPCWSTR name, BOOL dir, DWORD size, WORD dosdate, WORD dostime)
{
    int len = lstrlenW(name);
    USHORT cb = (USHORT)(FIELD_OFFSET(ZITEM, name) + (len + 1) * sizeof(WCHAR));
    BYTE *p = (BYTE *)CoTaskMemAlloc(cb + sizeof(USHORT));
    if (!p) return NULL;
    ZITEM UNALIGNED *z = (ZITEM UNALIGNED *)p;
    z->cb = cb; z->sig = ZSIG; z->attr = dir ? FILE_ATTRIBUTE_DIRECTORY : 0; z->size = size; z->dosdate = dosdate; z->dostime = dostime;
    CopyMemory(z->name, name, (len + 1) * sizeof(WCHAR));
    p[cb] = p[cb + 1] = 0;
    return (LPITEMIDLIST)p;
}

static LPCITEMIDLIST Next(LPCITEMIDLIST pidl) { return (LPCITEMIDLIST)((const BYTE *)pidl + pidl->mkid.cb); }
static BOOL IsEnd(LPCITEMIDLIST pidl) { return !pidl || pidl->mkid.cb == 0; }

// The children of a directory of the archive (prefix: "" or "a/b/"), as item ids: its files, its directory
// entries, and the directories that are only named in the paths of files under them.
static HRESULT ListChildren(ZipFile *z, LPCWSTR prefix, LPITEMIDLIST **out, int *count)
{
    int pl = lstrlenW(prefix), n = 0, cap = 64, i, j;
    LPITEMIDLIST *a = (LPITEMIDLIST *)CoTaskMemAlloc(cap * sizeof(LPITEMIDLIST));
    WCHAR *seen = NULL;
    if (!a) return E_OUTOFMEMORY;
    for (i = 0; i < z->Count(); i++) {
        const ZIPENTRY *e = z->Entry(i);
        if (pl && StrCmpNIW(e->name, prefix, pl) != 0) continue;
        LPCWSTR rel = e->name + pl;
        if (!*rel) continue;
        WCHAR part[MAX_PATH];
        LPCWSTR slash = StrChrW(rel, L'/');
        int len = slash ? (int)(slash - rel) : lstrlenW(rel);
        if (len <= 0 || len >= MAX_PATH) continue;
        StrCpyNW(part, rel, len + 1);
        BOOL dir = slash ? TRUE : e->dir;
        for (j = 0; j < n; j++) {
            WCHAR have[MAX_PATH]; ZName(ZItem(a[j]), have, MAX_PATH);
            if (!lstrcmpiW(have, part)) break;
        }
        if (j < n) {
            // (a directory first met as its entry or under a file's path: the entry gives it its date)
            continue;
        }
        if (n == cap) {
            LPITEMIDLIST *na = (LPITEMIDLIST *)CoTaskMemRealloc(a, cap * 2 * sizeof(LPITEMIDLIST));
            if (!na) break;
            a = na; cap *= 2;
        }
        a[n] = ZCreate(part, dir, slash ? 0 : e->size, slash ? 0 : e->dosdate, slash ? 0 : e->dostime);
        if (!a[n]) break;
        n++;
    }
    (void)seen;
    *out = a; *count = n;
    return S_OK;
}

static void FreeList(LPITEMIDLIST *a, int n)
{
    for (int i = 0; i < n; i++) CoTaskMemFree(a[i]);
    CoTaskMemFree(a);
}

// ---------------------------------------------------------------------------------------------- temporary directory

// "Temporary Directory N for name.zip" under the user's temporary directory, as XP names them.
static BOOL MakeTempDir(LPCWSTR zip, LPWSTR dir)
{
    WCHAR base[MAX_PATH];
    if (!GetTempPathW(MAX_PATH, base)) return FALSE;
    for (int i = 1; i < 1000; i++) {
        if (wnsprintfW(dir, MAX_PATH, L"%sTemporary Directory %d for %s", base, i, PathFindFileNameW(zip)) < 0) return FALSE;
        if (CreateDirectoryW(dir, NULL)) return TRUE;
        if (GetLastError() != ERROR_ALREADY_EXISTS) return FALSE;
    }
    return FALSE;
}

// One item of a directory of the archive taken out under dir; the path it has there.
static HRESULT ExtractItem(LPCWSTR zip, LPCWSTR prefix, LPCWSTR name, BOOL isdir, LPCWSTR dir, LPWSTR path)
{
    ZipFile z;
    HRESULT hr = z.Open(zip);
    if (FAILED(hr)) return hr;
    WCHAR full[MAX_PATH * 2];
    if (lstrlenW(prefix) + lstrlenW(name) + 2 >= MAX_PATH * 2 || lstrlenW(dir) + lstrlenW(name) + 2 >= MAX_PATH) return HRESULT_FROM_WIN32(ERROR_FILENAME_EXCED_RANGE);
    StrCpyW(full, prefix); StrCatW(full, name);
    StrCpyW(path, dir); PathAddBackslashW(path); StrCatW(path, name);
    if (isdir) { StrCatW(full, L"/"); return ZipExtractTree(&z, full, path); }
    int i = z.Find(full);
    if (i < 0) return HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
    return z.Extract(i, path);
}

// ---------------------------------------------------------------------------------------------- IUnknown helper

#define UNKNOWN_IMPL(cls) \
    STDMETHODIMP_(ULONG) AddRef() { return InterlockedIncrement(&_ref); } \
    STDMETHODIMP_(ULONG) Release() { LONG r = InterlockedDecrement(&_ref); if (!r) delete this; return r; }

// ---------------------------------------------------------------------------------------------- enumerator

class CEnumIDList : public IEnumIDList {
    LONG _ref; LPITEMIDLIST *_a; int _n, _i;
public:
    CEnumIDList(LPITEMIDLIST *a, int n) : _ref(1), _a(a), _n(n), _i(0) { DllAddRef(); }
    ~CEnumIDList() { FreeList(_a, _n); DllRelease(); }
    STDMETHODIMP QueryInterface(REFIID riid, void **ppv) {
        if (riid == IID_IUnknown || riid == IID_IEnumIDList) { *ppv = (IEnumIDList *)this; AddRef(); return S_OK; }
        *ppv = NULL; return E_NOINTERFACE;
    }
    UNKNOWN_IMPL(CEnumIDList)
    STDMETHODIMP Next(ULONG celt, LPITEMIDLIST *rgelt, ULONG *fetched) {
        ULONG got = 0;
        while (got < celt && _i < _n) { rgelt[got] = ILClone(_a[_i++]); if (!rgelt[got]) break; got++; }
        if (fetched) *fetched = got;
        return got == celt ? S_OK : S_FALSE;
    }
    STDMETHODIMP Skip(ULONG celt) { _i += celt; if (_i > _n) { _i = _n; return S_FALSE; } return S_OK; }
    STDMETHODIMP Reset() { _i = 0; return S_OK; }
    STDMETHODIMP Clone(IEnumIDList **ppenum) { *ppenum = NULL; return E_NOTIMPL; }
};

// ---------------------------------------------------------------------------------------------- icon

class CZipIcon : public IExtractIconW, public IExtractIconA {
    LONG _ref; WCHAR _name[MAX_PATH]; BOOL _dir;
    int Index(BOOL open) {
        SHFILEINFOW sfi; ZeroMemory(&sfi, sizeof(sfi));
        SHGetFileInfoW(_name, _dir ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL, &sfi, sizeof(sfi),
                       SHGFI_USEFILEATTRIBUTES | SHGFI_SYSICONINDEX | SHGFI_SMALLICON | (open ? SHGFI_OPENICON : 0));
        return sfi.iIcon;
    }
public:
    CZipIcon(LPCWSTR name, BOOL dir) : _ref(1), _dir(dir) { StrCpyNW(_name, name, MAX_PATH); DllAddRef(); }
    ~CZipIcon() { DllRelease(); }
    STDMETHODIMP QueryInterface(REFIID riid, void **ppv) {
        if (riid == IID_IUnknown || riid == IID_IExtractIconW) *ppv = (IExtractIconW *)this;
        else if (riid == IID_IExtractIconA) *ppv = (IExtractIconA *)this;
        else { *ppv = NULL; return E_NOINTERFACE; }
        AddRef(); return S_OK;
    }
    UNKNOWN_IMPL(CZipIcon)
    // (the icon the system has for a file of this name: its index in the system image list, which the
    // shell is told is no file name)
    STDMETHODIMP GetIconLocation(UINT uFlags, LPWSTR szFile, UINT cch, int *piIndex, UINT *pwFlags) {
        if (cch < 2) return E_INVALIDARG;
        szFile[0] = L'*'; szFile[1] = 0;
        *piIndex = Index(uFlags & GIL_OPENICON);
        *pwFlags = GIL_NOTFILENAME;
        return S_OK;
    }
    STDMETHODIMP Extract(LPCWSTR, UINT nIndex, HICON *phLarge, HICON *phSmall, UINT) {
        SHFILEINFOW sfi;
        HIMAGELIST big = (HIMAGELIST)SHGetFileInfoW(L"x", FILE_ATTRIBUTE_NORMAL, &sfi, sizeof(sfi), SHGFI_USEFILEATTRIBUTES | SHGFI_SYSICONINDEX | SHGFI_LARGEICON);
        HIMAGELIST himlSmall = (HIMAGELIST)SHGetFileInfoW(L"x", FILE_ATTRIBUTE_NORMAL, &sfi, sizeof(sfi), SHGFI_USEFILEATTRIBUTES | SHGFI_SYSICONINDEX | SHGFI_SMALLICON);
        if (phLarge) *phLarge = big ? ImageList_GetIcon(big, nIndex, ILD_NORMAL) : NULL;
        if (phSmall) *phSmall = himlSmall ? ImageList_GetIcon(himlSmall, nIndex, ILD_NORMAL) : NULL;
        return S_OK;
    }
    STDMETHODIMP GetIconLocation(UINT uFlags, LPSTR szFile, UINT cch, int *piIndex, UINT *pwFlags) {
        if (cch < 2) return E_INVALIDARG;
        szFile[0] = '*'; szFile[1] = 0;
        *piIndex = Index(uFlags & GIL_OPENICON);
        *pwFlags = GIL_NOTFILENAME;
        return S_OK;
    }
    STDMETHODIMP Extract(LPCSTR, UINT nIndex, HICON *phLarge, HICON *phSmall, UINT nSize) { return Extract((LPCWSTR)NULL, nIndex, phLarge, phSmall, nSize); }
};

// ---------------------------------------------------------------------------------------------- data object

// The items chosen in a directory of the archive, as the files they are once taken out: CF_HDROP, made when
// it is asked for (a copy, a drag), into one temporary directory an object.
class CZipData : public IDataObject {
    LONG _ref; WCHAR _zip[MAX_PATH], _prefix[MAX_PATH], _tmp[MAX_PATH];
    WCHAR **_names; BOOL *_dirs; int _n;
public:
    CZipData(LPCWSTR zip, LPCWSTR prefix) : _ref(1), _names(NULL), _dirs(NULL), _n(0) { StrCpyNW(_zip, zip, MAX_PATH); StrCpyNW(_prefix, prefix, MAX_PATH); _tmp[0] = 0; DllAddRef(); }
    ~CZipData() { for (int i = 0; i < _n; i++) LocalFree(_names[i]); LocalFree(_names); LocalFree(_dirs); DllRelease(); }
    HRESULT Init(UINT cidl, LPCITEMIDLIST *apidl) {
        _names = (WCHAR **)LocalAlloc(LPTR, (cidl + 1) * sizeof(WCHAR *)); _dirs = (BOOL *)LocalAlloc(LPTR, (cidl + 1) * sizeof(BOOL));
        if (!_names || !_dirs) return E_OUTOFMEMORY;
        for (UINT i = 0; i < cidl; i++) {
            PCZITEM z = ZItem(apidl[i]); if (!z) return E_INVALIDARG;
            WCHAR name[MAX_PATH]; ZName(z, name, MAX_PATH);
            _names[_n] = StrDupW(name); if (!_names[_n]) return E_OUTOFMEMORY;
            _dirs[_n++] = (z->attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
        }
        return S_OK;
    }
    int Count() const { return _n; }
    LPCWSTR Name(int i) const { return _names[i]; }
    BOOL IsDir(int i) const { return _dirs[i]; }
    STDMETHODIMP QueryInterface(REFIID riid, void **ppv) {
        if (riid == IID_IUnknown || riid == IID_IDataObject) { *ppv = (IDataObject *)this; AddRef(); return S_OK; }
        *ppv = NULL; return E_NOINTERFACE;
    }
    UNKNOWN_IMPL(CZipData)
    STDMETHODIMP GetData(FORMATETC *fe, STGMEDIUM *med) {
        if (fe->cfFormat != CF_HDROP || !(fe->tymed & TYMED_HGLOBAL)) return DV_E_FORMATETC;
        HCURSOR old = SetCursor(LoadCursor(NULL, IDC_WAIT));
        HRESULT hr = S_OK;
        if (!_tmp[0] && !MakeTempDir(_zip, _tmp)) hr = HRESULT_FROM_WIN32(GetLastError());
        SIZE_T cb = sizeof(DROPFILES) + sizeof(WCHAR);
        WCHAR path[MAX_PATH];
        int i;
        for (i = 0; i < _n && SUCCEEDED(hr); i++) {
            StrCpyW(path, _tmp); PathAddBackslashW(path); StrCatW(path, _names[i]);
            if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) hr = ExtractItem(_zip, _prefix, _names[i], _dirs[i], _tmp, path);
            cb += (lstrlenW(path) + 1) * sizeof(WCHAR);
        }
        SetCursor(old);
        if (FAILED(hr)) { ReportError(GetActiveWindow(), hr, L"A file could not be taken out of the Compressed (zipped) Folder."); return hr; }
        HGLOBAL h = GlobalAlloc(GHND, cb);
        if (!h) return E_OUTOFMEMORY;
        DROPFILES *df = (DROPFILES *)GlobalLock(h);
        df->pFiles = sizeof(DROPFILES); df->fWide = TRUE;
        WCHAR *p = (WCHAR *)((BYTE *)df + sizeof(DROPFILES));
        for (i = 0; i < _n; i++) {
            StrCpyW(path, _tmp); PathAddBackslashW(path); StrCatW(path, _names[i]);
            StrCpyW(p, path); p += lstrlenW(path) + 1;
        }
        *p = 0;
        GlobalUnlock(h);
        med->tymed = TYMED_HGLOBAL; med->hGlobal = h; med->pUnkForRelease = NULL;
        return S_OK;
    }
    STDMETHODIMP GetDataHere(FORMATETC *, STGMEDIUM *) { return E_NOTIMPL; }
    STDMETHODIMP QueryGetData(FORMATETC *fe) { return (fe->cfFormat == CF_HDROP && (fe->tymed & TYMED_HGLOBAL)) ? S_OK : DV_E_FORMATETC; }
    STDMETHODIMP GetCanonicalFormatEtc(FORMATETC *, FORMATETC *out) { out->ptd = NULL; return E_NOTIMPL; }
    STDMETHODIMP SetData(FORMATETC *, STGMEDIUM *, BOOL) { return E_NOTIMPL; }
    STDMETHODIMP EnumFormatEtc(DWORD dir, IEnumFORMATETC **ppenum) {
        if (dir != DATADIR_GET) { *ppenum = NULL; return E_NOTIMPL; }
        FORMATETC fe = { CF_HDROP, NULL, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
        return SHCreateStdEnumFmtEtc(1, &fe, ppenum);
    }
    STDMETHODIMP DAdvise(FORMATETC *, DWORD, IAdviseSink *, DWORD *) { return OLE_E_ADVISENOTSUPPORTED; }
    STDMETHODIMP DUnadvise(DWORD) { return OLE_E_ADVISENOTSUPPORTED; }
    STDMETHODIMP EnumDAdvise(IEnumSTATDATA **) { return OLE_E_ADVISENOTSUPPORTED; }
};

// ---------------------------------------------------------------------------------------------- drop target

// Files dropped: added to an archive (the folder of a .zip or one of its directories; a .zip file itself, the
// drop handler of its class), or made into a new archive beside the first of them (Send To).
class CZipDrop : public IDropTarget, public IPersistFile {
    LONG _ref; WCHAR _zip[MAX_PATH], _prefix[MAX_PATH]; BOOL _sendto, _ok; CLSID _clsid;
    static BOOL HasFiles(IDataObject *pdo) { FORMATETC fe = { CF_HDROP, NULL, DVASPECT_CONTENT, -1, TYMED_HGLOBAL }; return pdo && pdo->QueryGetData(&fe) == S_OK; }
public:
    CZipDrop(REFCLSID clsid, LPCWSTR zip, LPCWSTR prefix, BOOL sendto) : _ref(1), _sendto(sendto), _ok(FALSE), _clsid(clsid) {
        StrCpyNW(_zip, zip ? zip : L"", MAX_PATH); StrCpyNW(_prefix, prefix ? prefix : L"", MAX_PATH); DllAddRef();
    }
    ~CZipDrop() { DllRelease(); }
    STDMETHODIMP QueryInterface(REFIID riid, void **ppv) {
        if (riid == IID_IUnknown || riid == IID_IDropTarget) *ppv = (IDropTarget *)this;
        else if (riid == IID_IPersistFile || riid == IID_IPersist) *ppv = (IPersistFile *)this;
        else { *ppv = NULL; return E_NOINTERFACE; }
        AddRef(); return S_OK;
    }
    UNKNOWN_IMPL(CZipDrop)
    STDMETHODIMP DragEnter(IDataObject *pdo, DWORD, POINTL, DWORD *pdwEffect) { _ok = HasFiles(pdo); *pdwEffect = _ok ? DROPEFFECT_COPY : DROPEFFECT_NONE; return S_OK; }
    STDMETHODIMP DragOver(DWORD, POINTL, DWORD *pdwEffect) { *pdwEffect = _ok ? DROPEFFECT_COPY : DROPEFFECT_NONE; return S_OK; }
    STDMETHODIMP DragLeave() { return S_OK; }
    STDMETHODIMP Drop(IDataObject *pdo, DWORD, POINTL, DWORD *pdwEffect) {
        FORMATETC fe = { CF_HDROP, NULL, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
        STGMEDIUM med;
        *pdwEffect = DROPEFFECT_NONE;
        if (!pdo || FAILED(pdo->GetData(&fe, &med))) return E_FAIL;
        HDROP hd = (HDROP)med.hGlobal;
        UINT n = DragQueryFileW(hd, 0xFFFFFFFF, NULL, 0), i;
        HRESULT hr = S_OK;
        WCHAR **paths = (WCHAR **)LocalAlloc(LPTR, (n + 1) * sizeof(WCHAR *));
        if (paths && n) {
            for (i = 0; i < n; i++) { WCHAR p[MAX_PATH]; DragQueryFileW(hd, i, p, MAX_PATH); paths[i] = StrDupW(p); }
            WCHAR zip[MAX_PATH];
            if (_sendto) {
                // a new archive of the name of the first file, beside it (numbered when one is there)
                WCHAR base[MAX_PATH]; StrCpyW(base, paths[0]);
                if (!(GetFileAttributesW(base) & FILE_ATTRIBUTE_DIRECTORY)) PathRemoveExtensionW(base);
                StrCpyW(zip, base); if (lstrlenW(zip) + 12 < MAX_PATH) StrCatW(zip, L".zip");
                for (int k = 2; GetFileAttributesW(zip) != INVALID_FILE_ATTRIBUTES && k < 1000; k++) wnsprintfW(zip, MAX_PATH, L"%s (%d).zip", base, k);
            } else StrCpyW(zip, _zip);
            HCURSOR old = SetCursor(LoadCursor(NULL, IDC_WAIT));
            hr = ZipAddPaths(zip, _sendto ? L"" : _prefix, (LPCWSTR *)paths, n);
            SetCursor(old);
            if (FAILED(hr)) ReportError(GetActiveWindow(), hr, L"The files could not be added to the Compressed (zipped) Folder.");
            else {
                *pdwEffect = DROPEFFECT_COPY;
                SHChangeNotify(_sendto ? SHCNE_CREATE : SHCNE_UPDATEITEM, SHCNF_PATHW, zip, NULL);
                SHChangeNotify(SHCNE_UPDATEDIR, SHCNF_PATHW, zip, NULL);
            }
            for (i = 0; i < n; i++) LocalFree(paths[i]);
        }
        LocalFree(paths);
        ReleaseStgMedium(&med);
        return hr;
    }
    STDMETHODIMP GetClassID(CLSID *pclsid) { *pclsid = _clsid; return S_OK; }
    STDMETHODIMP IsDirty() { return S_FALSE; }
    STDMETHODIMP Load(LPCOLESTR file, DWORD) { if (!_sendto) StrCpyNW(_zip, file, MAX_PATH); return S_OK; }
    STDMETHODIMP Save(LPCOLESTR, BOOL) { return E_NOTIMPL; }
    STDMETHODIMP SaveCompleted(LPCOLESTR) { return E_NOTIMPL; }
    STDMETHODIMP GetCurFile(LPOLESTR *ppsz) { *ppsz = NULL; return E_NOTIMPL; }
};

// ---------------------------------------------------------------------------------------------- menu of items

#define IDM_OPEN    0
#define IDM_EXPLORE 1
#define IDM_COPY    2
#define IDM_COUNT   3

class CZipItemMenu : public IContextMenu, public IObjectWithSite {
    LONG _ref; CZipData *_data; LPITEMIDLIST _pidlFolder; LPITEMIDLIST _pidlFirst; IUnknown *_site; WCHAR _zip[MAX_PATH], _prefix[MAX_PATH];
public:
    CZipItemMenu(CZipData *data, LPCITEMIDLIST pidlFolder, LPCITEMIDLIST first, LPCWSTR zip, LPCWSTR prefix) : _ref(1), _data(data), _site(NULL) {
        _data->AddRef(); _pidlFolder = ILClone(pidlFolder); _pidlFirst = ILClone(first);
        StrCpyNW(_zip, zip, MAX_PATH); StrCpyNW(_prefix, prefix, MAX_PATH); DllAddRef();
    }
    ~CZipItemMenu() { _data->Release(); ILFree(_pidlFolder); ILFree(_pidlFirst); if (_site) _site->Release(); DllRelease(); }
    STDMETHODIMP QueryInterface(REFIID riid, void **ppv) {
        if (riid == IID_IUnknown || riid == IID_IContextMenu) *ppv = (IContextMenu *)this;
        else if (riid == IID_IObjectWithSite) *ppv = (IObjectWithSite *)this;
        else { *ppv = NULL; return E_NOINTERFACE; }
        AddRef(); return S_OK;
    }
    UNKNOWN_IMPL(CZipItemMenu)
    STDMETHODIMP QueryContextMenu(HMENU hmenu, UINT index, UINT idFirst, UINT, UINT uFlags) {
        BOOL dir = _data->Count() && _data->IsDir(0);
        InsertMenuW(hmenu, index++, MF_BYPOSITION | MF_STRING, idFirst + IDM_OPEN, L"&Open");
        if (dir && !(uFlags & CMF_DEFAULTONLY)) InsertMenuW(hmenu, index++, MF_BYPOSITION | MF_STRING, idFirst + IDM_EXPLORE, L"E&xplore");
        if (!(uFlags & CMF_DEFAULTONLY)) {
            InsertMenuW(hmenu, index++, MF_BYPOSITION | MF_SEPARATOR, 0, NULL);
            InsertMenuW(hmenu, index++, MF_BYPOSITION | MF_STRING, idFirst + IDM_COPY, L"&Copy");
        }
        SetMenuDefaultItem(hmenu, idFirst + IDM_OPEN, FALSE);
        return MAKE_HRESULT(SEVERITY_SUCCESS, 0, IDM_COUNT);
    }
    HRESULT Open(HWND hwnd, BOOL explore) {
        if (!_data->Count()) return E_FAIL;
        if (_data->IsDir(0)) {
            LPITEMIDLIST abs = ILCombine(_pidlFolder, _pidlFirst);
            if (!abs) return E_OUTOFMEMORY;
            HRESULT hr = E_FAIL;
            IShellBrowser *psb = NULL;
            // (in the window the view is in, as the shell's own folders open one of their directories)
            IServiceProvider *psp = NULL;
            if (!explore && _site && SUCCEEDED(_site->QueryInterface(IID_IServiceProvider, (void **)&psp))) { psp->QueryService(SID_STopLevelBrowser, IID_IShellBrowser, (void **)&psb); psp->Release(); }
            if (psb) {
                hr = psb->BrowseObject(abs, SBSP_ABSOLUTE | SBSP_DEFBROWSER | SBSP_DEFMODE);
                psb->Release();
            }
            if (FAILED(hr)) {
                SHELLEXECUTEINFOW sei; ZeroMemory(&sei, sizeof(sei));
                sei.cbSize = sizeof(sei); sei.fMask = SEE_MASK_IDLIST | SEE_MASK_CLASSNAME; sei.hwnd = hwnd; sei.lpClass = L"Folder";
                sei.lpVerb = explore ? L"explore" : L"open"; sei.lpIDList = abs; sei.nShow = SW_SHOWNORMAL;
                hr = ShellExecuteExW(&sei) ? S_OK : HRESULT_FROM_WIN32(GetLastError());
            }
            ILFree(abs);
            return hr;
        }
        // a file: taken out to a temporary directory and opened there, as XP does
        WCHAR dir[MAX_PATH], path[MAX_PATH];
        if (!MakeTempDir(_zip, dir)) return HRESULT_FROM_WIN32(GetLastError());
        HCURSOR old = SetCursor(LoadCursor(NULL, IDC_WAIT));
        HRESULT hr = ExtractItem(_zip, _prefix, _data->Name(0), FALSE, dir, path);
        SetCursor(old);
        if (FAILED(hr)) { RemoveDirectoryW(dir); ReportError(hwnd, hr, L"The file could not be opened."); return hr; }
        SHELLEXECUTEINFOW sei; ZeroMemory(&sei, sizeof(sei));
        sei.cbSize = sizeof(sei); sei.hwnd = hwnd; sei.lpFile = path; sei.lpDirectory = dir; sei.nShow = SW_SHOWNORMAL;
        return ShellExecuteExW(&sei) ? S_OK : HRESULT_FROM_WIN32(GetLastError());
    }
    STDMETHODIMP InvokeCommand(LPCMINVOKECOMMANDINFO pici) {
        UINT id;
        if (HIWORD(pici->lpVerb)) {
            if (!lstrcmpiA(pici->lpVerb, "open")) id = IDM_OPEN;
            else if (!lstrcmpiA(pici->lpVerb, "explore")) id = IDM_EXPLORE;
            else if (!lstrcmpiA(pici->lpVerb, "copy")) id = IDM_COPY;
            else return E_INVALIDARG;
        } else id = LOWORD(pici->lpVerb);
        switch (id) {
        case IDM_OPEN: return Open(pici->hwnd, FALSE);
        case IDM_EXPLORE: return Open(pici->hwnd, TRUE);
        case IDM_COPY: return OleSetClipboard(_data);
        }
        return E_INVALIDARG;
    }
    STDMETHODIMP GetCommandString(UINT_PTR id, UINT uType, UINT *, LPSTR pszName, UINT cch) {
        static const char *verbs[] = { "open", "explore", "copy" };
        if (id >= IDM_COUNT) return E_INVALIDARG;
        if (uType == GCS_VERBA) { lstrcpynA(pszName, verbs[id], cch); return S_OK; }
        if (uType == GCS_VERBW) { MultiByteToWideChar(CP_ACP, 0, verbs[id], -1, (LPWSTR)pszName, cch); return S_OK; }
        return E_NOTIMPL;
    }
    STDMETHODIMP SetSite(IUnknown *punk) { if (_site) _site->Release(); _site = punk; if (_site) _site->AddRef(); return S_OK; }
    STDMETHODIMP GetSite(REFIID riid, void **ppv) { *ppv = NULL; return _site ? _site->QueryInterface(riid, ppv) : E_FAIL; }
};

// ---------------------------------------------------------------------------------------------- the folder

class CZipFolder : public IShellFolder2, public IPersistFolder2 {
    LONG _ref; LPITEMIDLIST _pidl; WCHAR _zip[MAX_PATH], _prefix[MAX_PATH];
public:
    CZipFolder() : _ref(1), _pidl(NULL) { _zip[0] = 0; _prefix[0] = 0; DllAddRef(); }
    ~CZipFolder() { ILFree(_pidl); DllRelease(); }
    HRESULT InitSub(LPCWSTR zip, LPCWSTR prefix, LPITEMIDLIST pidl) { StrCpyNW(_zip, zip, MAX_PATH); StrCpyNW(_prefix, prefix, MAX_PATH); _pidl = pidl; return pidl ? S_OK : E_OUTOFMEMORY; }

    STDMETHODIMP QueryInterface(REFIID riid, void **ppv) {
        if (riid == IID_IUnknown || riid == IID_IShellFolder || riid == IID_IShellFolder2) *ppv = (IShellFolder2 *)this;
        else if (riid == IID_IPersist || riid == IID_IPersistFolder || riid == IID_IPersistFolder2) *ppv = (IPersistFolder2 *)this;
        else { *ppv = NULL; return E_NOINTERFACE; }
        AddRef(); return S_OK;
    }
    UNKNOWN_IMPL(CZipFolder)

    // IPersistFolder2
    STDMETHODIMP GetClassID(CLSID *pclsid) { *pclsid = CLSID_ZIPFLD; return S_OK; }
    STDMETHODIMP Initialize(LPCITEMIDLIST pidl) {
        ILFree(_pidl); _pidl = ILClone(pidl); _prefix[0] = 0;
        if (!_pidl) return E_OUTOFMEMORY;
        return SHGetPathFromIDListW(pidl, _zip) ? S_OK : E_FAIL;
    }
    STDMETHODIMP GetCurFolder(LPITEMIDLIST *ppidl) { *ppidl = ILClone(_pidl); return *ppidl ? S_OK : E_OUTOFMEMORY; }

    // IShellFolder
    STDMETHODIMP ParseDisplayName(HWND, LPBC, LPOLESTR name, ULONG *eaten, LPITEMIDLIST *ppidl, ULONG *attrs) {
        *ppidl = NULL;
        ZipFile z; HRESULT hr = z.Open(_zip);
        if (FAILED(hr)) return hr;
        WCHAR pre[MAX_PATH * 2]; StrCpyW(pre, _prefix);
        LPITEMIDLIST all = NULL;
        LPCWSTR p = name;
        BOOL lastdir = FALSE;
        while (*p) {
            LPCWSTR q = p; while (*q && *q != L'\\' && *q != L'/') q++;
            WCHAR part[MAX_PATH]; int len = (int)(q - p);
            if (len <= 0 || len >= MAX_PATH || lstrlenW(pre) + len + 2 >= MAX_PATH * 2) { hr = E_INVALIDARG; break; }
            StrCpyNW(part, p, len + 1);
            LPITEMIDLIST *kids; int n, i; LPITEMIDLIST one = NULL;
            ListChildren(&z, pre, &kids, &n);
            for (i = 0; i < n; i++) { WCHAR have[MAX_PATH]; ZName(ZItem(kids[i]), have, MAX_PATH); if (!lstrcmpiW(have, part)) { one = ILClone(kids[i]); break; } }
            FreeList(kids, n);
            if (!one) { hr = HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND); break; }
            lastdir = (ZItem(one)->attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
            LPITEMIDLIST joined = all ? ILCombine(all, one) : ILClone(one);
            ILFree(all); ILFree(one); all = joined;
            if (!all) { hr = E_OUTOFMEMORY; break; }
            StrCatW(pre, part); StrCatW(pre, L"/");
            p = *q ? q + 1 : q;
        }
        if (FAILED(hr) || !all) { ILFree(all); return FAILED(hr) ? hr : E_INVALIDARG; }
        if (eaten) *eaten = lstrlenW(name);
        if (attrs) *attrs &= lastdir ? (SFGAO_FOLDER | SFGAO_BROWSABLE | SFGAO_HASSUBFOLDER | SFGAO_CANCOPY | SFGAO_DROPTARGET) : SFGAO_CANCOPY;
        *ppidl = all;
        return S_OK;
    }
    STDMETHODIMP EnumObjects(HWND, DWORD grf, IEnumIDList **ppenum) {
        *ppenum = NULL;
        ZipFile z; HRESULT hr = z.Open(_zip);
        if (FAILED(hr)) return hr;
        LPITEMIDLIST *kids; int n, i, k = 0;
        hr = ListChildren(&z, _prefix, &kids, &n);
        if (FAILED(hr)) return hr;
        for (i = 0; i < n; i++) {
            BOOL dir = (ZItem(kids[i])->attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
            if ((dir && (grf & SHCONTF_FOLDERS)) || (!dir && (grf & SHCONTF_NONFOLDERS))) kids[k++] = kids[i]; else CoTaskMemFree(kids[i]);
        }
        *ppenum = new CEnumIDList(kids, k);
        return *ppenum ? S_OK : E_OUTOFMEMORY;
    }
    STDMETHODIMP BindToObject(LPCITEMIDLIST pidl, LPBC, REFIID riid, void **ppv) {
        *ppv = NULL;
        WCHAR pre[MAX_PATH]; StrCpyW(pre, _prefix);
        LPCITEMIDLIST p;
        for (p = pidl; !IsEnd(p); p = Next(p)) {
            PCZITEM z = ZItem(p);
            WCHAR name[MAX_PATH];
            if (!z || !(z->attr & FILE_ATTRIBUTE_DIRECTORY)) return E_INVALIDARG;
            ZName(z, name, MAX_PATH);
            if (lstrlenW(pre) + lstrlenW(name) + 2 >= MAX_PATH) return HRESULT_FROM_WIN32(ERROR_FILENAME_EXCED_RANGE);
            StrCatW(pre, name); StrCatW(pre, L"/");
        }
        CZipFolder *f = new CZipFolder();
        if (!f) return E_OUTOFMEMORY;
        HRESULT hr = f->InitSub(_zip, pre, ILCombine(_pidl, pidl));
        if (SUCCEEDED(hr)) hr = f->QueryInterface(riid, ppv);
        f->Release();
        return hr;
    }
    STDMETHODIMP BindToStorage(LPCITEMIDLIST, LPBC, REFIID, void **ppv) { *ppv = NULL; return E_NOTIMPL; }
    STDMETHODIMP CompareIDs(LPARAM lParam, LPCITEMIDLIST p1, LPCITEMIDLIST p2) {
        int r = 0;
        for (;;) {
            if (IsEnd(p1) || IsEnd(p2)) { r = IsEnd(p1) ? (IsEnd(p2) ? 0 : -1) : 1; break; }
            PCZITEM a = ZItem(p1), b = ZItem(p2);
            if (!a || !b) return E_INVALIDARG;
            WCHAR na[MAX_PATH], nb[MAX_PATH]; ZName(a, na, MAX_PATH); ZName(b, nb, MAX_PATH);
            BOOL da = (a->attr & FILE_ATTRIBUTE_DIRECTORY) != 0, db = (b->attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
            if (da != db) { r = da ? -1 : 1; break; }
            switch (lParam & SHCIDS_COLUMNMASK) {
            case 1: r = a->size < b->size ? -1 : a->size > b->size ? 1 : 0; break;
            case 2: r = lstrcmpiW(PathFindExtensionW(na), PathFindExtensionW(nb)); break;
            case 3: { DWORD ta = ((DWORD)a->dosdate << 16) | a->dostime, tb = ((DWORD)b->dosdate << 16) | b->dostime; r = ta < tb ? -1 : ta > tb ? 1 : 0; } break;
            }
            if (!r) r = lstrcmpiW(na, nb);
            if (r) break;
            p1 = Next(p1); p2 = Next(p2);
        }
        return MAKE_HRESULT(SEVERITY_SUCCESS, 0, (USHORT)(short)(r < 0 ? -1 : r > 0 ? 1 : 0));
    }
    STDMETHODIMP CreateViewObject(HWND, REFIID riid, void **ppv) {
        *ppv = NULL;
        if (riid == IID_IShellView) {
            SFV_CREATE c; ZeroMemory(&c, sizeof(c));
            c.cbSize = sizeof(c); c.pshf = (IShellFolder *)(IShellFolder2 *)this;
            return SHCreateShellFolderView(&c, (IShellView **)ppv);
        }
        if (riid == IID_IDropTarget) {
            CZipDrop *d = new CZipDrop(CLSID_ZipFolderDropHandler, _zip, _prefix, FALSE);
            if (!d) return E_OUTOFMEMORY;
            *ppv = (IDropTarget *)d; return S_OK;
        }
        return E_NOINTERFACE;
    }
    STDMETHODIMP GetAttributesOf(UINT cidl, LPCITEMIDLIST *apidl, SFGAOF *rgf) {
        SFGAOF mask = cidl ? (SFGAO_FOLDER | SFGAO_BROWSABLE | SFGAO_HASSUBFOLDER | SFGAO_CANCOPY | SFGAO_DROPTARGET) : (SFGAO_FOLDER | SFGAO_BROWSABLE | SFGAO_HASSUBFOLDER | SFGAO_DROPTARGET);
        for (UINT i = 0; i < cidl; i++) {
            PCZITEM z = ZItem(apidl[i]); if (!z) return E_INVALIDARG;
            if (!(z->attr & FILE_ATTRIBUTE_DIRECTORY)) mask &= SFGAO_CANCOPY;
        }
        *rgf &= mask;
        return S_OK;
    }
    STDMETHODIMP GetUIObjectOf(HWND, UINT cidl, LPCITEMIDLIST *apidl, REFIID riid, UINT *, void **ppv) {
        *ppv = NULL;
        if (!cidl) return E_INVALIDARG;
        PCZITEM z = ZItem(apidl[0]); if (!z) return E_INVALIDARG;
        WCHAR name[MAX_PATH]; ZName(z, name, MAX_PATH);
        BOOL dir = (z->attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
        if (riid == IID_IExtractIconW || riid == IID_IExtractIconA) {
            CZipIcon *ic = new CZipIcon(name, dir);
            if (!ic) return E_OUTOFMEMORY;
            HRESULT hr = ic->QueryInterface(riid, ppv); ic->Release(); return hr;
        }
        if (riid == IID_IDataObject || riid == IID_IContextMenu) {
            CZipData *d = new CZipData(_zip, _prefix);
            if (!d) return E_OUTOFMEMORY;
            HRESULT hr = d->Init(cidl, apidl);
            if (SUCCEEDED(hr)) {
                if (riid == IID_IDataObject) { *ppv = (IDataObject *)d; return S_OK; }
                CZipItemMenu *m = new CZipItemMenu(d, _pidl, apidl[0], _zip, _prefix);
                d->Release();
                if (!m) return E_OUTOFMEMORY;
                *ppv = (IContextMenu *)m; return S_OK;
            }
            d->Release(); return hr;
        }
        if (riid == IID_IDropTarget && cidl == 1 && dir) {
            WCHAR pre[MAX_PATH];
            if (lstrlenW(_prefix) + lstrlenW(name) + 2 >= MAX_PATH) return E_FAIL;
            StrCpyW(pre, _prefix); StrCatW(pre, name); StrCatW(pre, L"/");
            CZipDrop *t = new CZipDrop(CLSID_ZipFolderDropHandler, _zip, pre, FALSE);
            if (!t) return E_OUTOFMEMORY;
            *ppv = (IDropTarget *)t; return S_OK;
        }
        return E_NOINTERFACE;
    }
    STDMETHODIMP GetDisplayNameOf(LPCITEMIDLIST pidl, SHGDNF flags, STRRET *sr) {
        WCHAR out[MAX_PATH * 2], name[MAX_PATH];
        out[0] = 0;
        if ((flags & SHGDN_FORPARSING) && !(flags & SHGDN_INFOLDER)) {
            StrCpyW(out, _zip); StrCatW(out, L"\\"); StrCatW(out, _prefix);
            for (WCHAR *p = out; *p; p++) if (*p == L'/') *p = L'\\';
        }
        for (LPCITEMIDLIST p = pidl; !IsEnd(p); p = Next(p)) {
            PCZITEM z = ZItem(p); if (!z) return E_INVALIDARG;
            ZName(z, name, MAX_PATH);
            if (lstrlenW(out) + lstrlenW(name) + 2 >= MAX_PATH * 2) return E_FAIL;
            if (!((flags & SHGDN_FORPARSING) && !(flags & SHGDN_INFOLDER)) && !IsEnd(Next(p))) continue;   // only the last
            StrCatW(out, name);
            if (!IsEnd(Next(p))) StrCatW(out, L"\\");
        }
        sr->uType = STRRET_WSTR;
        return SHStrDupW(out, &sr->pOleStr);
    }
    STDMETHODIMP SetNameOf(HWND, LPCITEMIDLIST, LPCOLESTR, SHGDNF, LPITEMIDLIST *) { return E_NOTIMPL; }

    // IShellFolder2
    STDMETHODIMP GetDefaultSearchGUID(GUID *) { return E_NOTIMPL; }
    STDMETHODIMP EnumSearches(IEnumExtraSearch **pp) { *pp = NULL; return E_NOTIMPL; }
    STDMETHODIMP GetDefaultColumn(DWORD, ULONG *pSort, ULONG *pDisplay) { if (pSort) *pSort = 0; if (pDisplay) *pDisplay = 0; return S_OK; }
    STDMETHODIMP GetDefaultColumnState(UINT i, SHCOLSTATEF *pf) {
        static const SHCOLSTATEF st[] = { SHCOLSTATE_TYPE_STR, SHCOLSTATE_TYPE_INT, SHCOLSTATE_TYPE_STR, SHCOLSTATE_TYPE_DATE };
        if (i >= 4) return E_INVALIDARG;
        *pf = st[i] | SHCOLSTATE_ONBYDEFAULT;
        return S_OK;
    }
    STDMETHODIMP GetDetailsEx(LPCITEMIDLIST, const SHCOLUMNID *, VARIANT *) { return E_NOTIMPL; }
    STDMETHODIMP GetDetailsOf(LPCITEMIDLIST pidl, UINT i, SHELLDETAILS *sd) {
        static const struct { LPCWSTR title; int fmt, cx; } col[] = {
            { L"Name", LVCFMT_LEFT, 30 }, { L"Size", LVCFMT_RIGHT, 12 }, { L"Type", LVCFMT_LEFT, 22 }, { L"Date", LVCFMT_LEFT, 20 } };
        WCHAR out[MAX_PATH]; out[0] = 0;
        if (i >= 4) return E_FAIL;
        if (!pidl) { sd->fmt = col[i].fmt; sd->cxChar = col[i].cx; StrCpyW(out, col[i].title); }
        else {
            PCZITEM z = ZItem(pidl); if (!z) return E_INVALIDARG;
            WCHAR name[MAX_PATH]; ZName(z, name, MAX_PATH);
            BOOL dir = (z->attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
            switch (i) {
            case 0: StrCpyW(out, name); break;
            case 1: if (!dir) StrFormatKBSizeW(z->size, out, MAX_PATH); break;
            case 2: { SHFILEINFOW sfi; ZeroMemory(&sfi, sizeof(sfi));
                      SHGetFileInfoW(name, dir ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL, &sfi, sizeof(sfi), SHGFI_USEFILEATTRIBUTES | SHGFI_TYPENAME);
                      StrCpyNW(out, sfi.szTypeName, MAX_PATH); } break;
            case 3: { FILETIME ft; SYSTEMTIME st;
                      if (z->dosdate && DosDateTimeToFileTime(z->dosdate, z->dostime, &ft) && FileTimeToSystemTime(&ft, &st)) {
                          int n = GetDateFormatW(LOCALE_USER_DEFAULT, DATE_SHORTDATE, &st, NULL, out, MAX_PATH);
                          if (n > 0 && n < MAX_PATH - 20) { out[n - 1] = L' '; GetTimeFormatW(LOCALE_USER_DEFAULT, TIME_NOSECONDS, &st, NULL, out + n, MAX_PATH - n); }
                      } } break;
            }
        }
        sd->str.uType = STRRET_WSTR;
        return SHStrDupW(out, &sd->str.pOleStr);
    }
    STDMETHODIMP MapColumnToSCID(UINT, SHCOLUMNID *) { return E_NOTIMPL; }
};

// ---------------------------------------------------------------------------------------------- menu of a .zip file

// "Extract All...": everything taken out into a directory of the archive's name under the directory chosen,
// which is then opened. (XP has a wizard here.)
class CZipFileMenu : public IShellExtInit, public IContextMenu {
    LONG _ref; WCHAR _zip[MAX_PATH];
    static int CALLBACK BrowseProc(HWND hwnd, UINT msg, LPARAM, LPARAM data) { if (msg == BFFM_INITIALIZED) SendMessageW(hwnd, BFFM_SETSELECTIONW, TRUE, data); return 0; }
public:
    CZipFileMenu() : _ref(1) { _zip[0] = 0; DllAddRef(); }
    ~CZipFileMenu() { DllRelease(); }
    STDMETHODIMP QueryInterface(REFIID riid, void **ppv) {
        if (riid == IID_IUnknown || riid == IID_IContextMenu) *ppv = (IContextMenu *)this;
        else if (riid == IID_IShellExtInit) *ppv = (IShellExtInit *)this;
        else { *ppv = NULL; return E_NOINTERFACE; }
        AddRef(); return S_OK;
    }
    UNKNOWN_IMPL(CZipFileMenu)
    STDMETHODIMP Initialize(LPCITEMIDLIST, IDataObject *pdo, HKEY) {
        FORMATETC fe = { CF_HDROP, NULL, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
        STGMEDIUM med;
        if (!pdo || FAILED(pdo->GetData(&fe, &med))) return E_FAIL;
        UINT n = DragQueryFileW((HDROP)med.hGlobal, 0xFFFFFFFF, NULL, 0);
        if (n == 1) DragQueryFileW((HDROP)med.hGlobal, 0, _zip, MAX_PATH);
        ReleaseStgMedium(&med);
        return n == 1 ? S_OK : E_FAIL;
    }
    STDMETHODIMP QueryContextMenu(HMENU hmenu, UINT index, UINT idFirst, UINT, UINT uFlags) {
        if (uFlags & CMF_DEFAULTONLY) return MAKE_HRESULT(SEVERITY_SUCCESS, 0, 0);
        InsertMenuW(hmenu, index, MF_BYPOSITION | MF_STRING, idFirst, L"Extract &All...");
        return MAKE_HRESULT(SEVERITY_SUCCESS, 0, 1);
    }
    STDMETHODIMP InvokeCommand(LPCMINVOKECOMMANDINFO pici) {
        if (HIWORD(pici->lpVerb)) { if (lstrcmpiA(pici->lpVerb, "extract")) return E_INVALIDARG; }
        else if (LOWORD(pici->lpVerb) != 0) return E_INVALIDARG;
        WCHAR start[MAX_PATH], dest[MAX_PATH], name[MAX_PATH];
        StrCpyW(start, _zip); PathRemoveFileSpecW(start);
        BROWSEINFOW bi; ZeroMemory(&bi, sizeof(bi));
        bi.hwndOwner = pici->hwnd; bi.lpszTitle = L"Select a destination. The files of the Compressed (zipped) Folder are extracted into a folder of its name there.";
        bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE; bi.lpfn = BrowseProc; bi.lParam = (LPARAM)start;
        LPITEMIDLIST pidl = SHBrowseForFolderW(&bi);
        if (!pidl) return S_OK;
        BOOL ok = SHGetPathFromIDListW(pidl, dest);
        ILFree(pidl);
        if (!ok) return E_FAIL;
        StrCpyW(name, PathFindFileNameW(_zip)); PathRemoveExtensionW(name);
        if (lstrlenW(dest) + lstrlenW(name) + 2 >= MAX_PATH) return HRESULT_FROM_WIN32(ERROR_FILENAME_EXCED_RANGE);
        PathAddBackslashW(dest); StrCatW(dest, name);
        HCURSOR old = SetCursor(LoadCursor(NULL, IDC_WAIT));
        ZipFile z; HRESULT hr = z.Open(_zip);
        if (SUCCEEDED(hr)) hr = ZipExtractTree(&z, L"", dest);
        SetCursor(old);
        if (FAILED(hr)) { ReportError(pici->hwnd, hr, L"Not all files of the Compressed (zipped) Folder could be extracted."); return hr; }
        SHChangeNotify(SHCNE_MKDIR, SHCNF_PATHW, dest, NULL);
        ShellExecuteW(pici->hwnd, L"open", dest, NULL, NULL, SW_SHOWNORMAL);
        return S_OK;
    }
    STDMETHODIMP GetCommandString(UINT_PTR id, UINT uType, UINT *, LPSTR pszName, UINT cch) {
        if (id != 0) return E_INVALIDARG;
        if (uType == GCS_VERBA) { lstrcpynA(pszName, "extract", cch); return S_OK; }
        if (uType == GCS_VERBW) { StrCpyNW((LPWSTR)pszName, L"extract", cch); return S_OK; }
        if (uType == GCS_HELPTEXTW) { StrCpyNW((LPWSTR)pszName, L"Extracts the folder contents", cch); return S_OK; }
        return E_NOTIMPL;
    }
};

// ---------------------------------------------------------------------------------------------- class factory

class CFactory : public IClassFactory {
    CLSID _clsid;
public:
    CFactory(REFCLSID clsid) : _clsid(clsid) {}
    STDMETHODIMP QueryInterface(REFIID riid, void **ppv) {
        if (riid == IID_IUnknown || riid == IID_IClassFactory) { *ppv = (IClassFactory *)this; AddRef(); return S_OK; }
        *ppv = NULL; return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() { DllAddRef(); return 2; }
    STDMETHODIMP_(ULONG) Release() { DllRelease(); return 1; }
    STDMETHODIMP CreateInstance(IUnknown *outer, REFIID riid, void **ppv) {
        *ppv = NULL;
        if (outer) return CLASS_E_NOAGGREGATION;
        IUnknown *unk = NULL;
        if (_clsid == CLSID_ZIPFLD) { CZipFolder *f = new CZipFolder(); unk = f ? (IShellFolder2 *)f : NULL; }
        else if (_clsid == CLSID_ZIPCONTEXTMENU) { CZipFileMenu *m = new CZipFileMenu(); unk = m ? (IContextMenu *)m : NULL; }
        else if (_clsid == CLSID_ZIPSENDTO) { CZipDrop *d = new CZipDrop(_clsid, NULL, NULL, TRUE); unk = d ? (IDropTarget *)d : NULL; }
        else if (_clsid == CLSID_ZipFolderDropHandler) { CZipDrop *d = new CZipDrop(_clsid, NULL, NULL, FALSE); unk = d ? (IDropTarget *)d : NULL; }
        if (!unk) return E_OUTOFMEMORY;
        HRESULT hr = unk->QueryInterface(riid, ppv);
        unk->Release();
        return hr;
    }
    STDMETHODIMP LockServer(BOOL lock) { if (lock) DllAddRef(); else DllRelease(); return S_OK; }
};

static CFactory g_fFolder(CLSID_ZIPFLD), g_fMenu(CLSID_ZIPCONTEXTMENU), g_fSendTo(CLSID_ZIPSENDTO), g_fDrop(CLSID_ZipFolderDropHandler);

STDAPI DllGetClassObject(REFCLSID rclsid, REFIID riid, void **ppv)
{
    *ppv = NULL;
    if (rclsid == CLSID_ZIPFLD) return g_fFolder.QueryInterface(riid, ppv);
    if (rclsid == CLSID_ZIPCONTEXTMENU) return g_fMenu.QueryInterface(riid, ppv);
    if (rclsid == CLSID_ZIPSENDTO) return g_fSendTo.QueryInterface(riid, ppv);
    if (rclsid == CLSID_ZipFolderDropHandler) return g_fDrop.QueryInterface(riid, ppv);
    return CLASS_E_CLASSNOTAVAILABLE;
}

STDAPI DllCanUnloadNow(void) { return g_cLock ? S_FALSE : S_OK; }

// ---------------------------------------------------------------------------------------------- registration

typedef struct { LPSTR pszName; LPSTR pszValue; } STRENTRYA_;
typedef struct { DWORD cEntries; STRENTRYA_ *pse; } STRTABLEA_;
typedef HRESULT (WINAPI *REGINSTALL)(HMODULE, LPCSTR, const STRTABLEA_ *);

// A section of the registration script in the resources (REGINST, the CD's own), by advpack, as the shell's
// DLLs install theirs.
static HRESULT CallRegInstall(LPCSTR section)
{
    HRESULT hr = E_FAIL;
    HINSTANCE adv = LoadLibraryW(L"advpack.dll");
    if (adv) {
        REGINSTALL ri = (REGINSTALL)GetProcAddress(adv, "RegInstall");
        if (ri) {
            STRENTRYA_ se[] = { { (LPSTR)"25", (LPSTR)"%SystemRoot%" }, { (LPSTR)"11", (LPSTR)"%SystemRoot%\\system32" } };
            STRTABLEA_ st = { 2, se };
            hr = ri(g_hinst, section, &st);
        }
        FreeLibrary(adv);
    }
    return hr;
}

// The entry of the Send To menu: an empty file of the type the Send To class is registered for.
STDAPI_(void) RegisterSendto(void)
{
    WCHAR path[MAX_PATH];
    if (!SHGetSpecialFolderPathW(NULL, path, CSIDL_SENDTO, TRUE)) return;
    if (lstrlenW(path) + 48 >= MAX_PATH) return;
    PathAddBackslashW(path); StrCatW(path, L"Compressed (zipped) Folder.ZFSendToTarget");
    HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
}

STDAPI DllRegisterServer(void)
{
    HRESULT hr = CallRegInstall("RegAlways");
    if (SUCCEEDED(hr)) hr = CallRegInstall("RegTakeDefault");
    // The category of browsable shell extensions, which the script does not carry (the CD's DLL registers
    // it in code): by it the file system folder takes a .zip file for a junction to this class
    // (SHCF_IS_SHELLEXT, shell32 filefldr.cpp); without it the file is a document and Explorer offers to
    // download it.
    if (SUCCEEDED(hr)) {
        HKEY key;
        if (RegCreateKeyExW(HKEY_CLASSES_ROOT,
                            L"CLSID\\{E88DCCE0-B7B3-11d1-A9F0-00AA0060FA31}\\Implemented Categories\\{00021490-0000-0000-C000-000000000046}",
                            0, NULL, 0, KEY_WRITE, NULL, &key, NULL) == ERROR_SUCCESS) RegCloseKey(key);
        else hr = E_FAIL;
    }
    RegisterSendto();
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);
    return hr;
}

STDAPI DllUnregisterServer(void) { return CallRegInstall("Unreg"); }

// The open command of a .zip file, "rundll32 zipfldr.dll,RouteTheCall %L": the archive opened as a folder.
STDAPI_(void) RouteTheCall(HWND hwnd, HINSTANCE, LPSTR cmd, int show)
{
    char path[MAX_PATH];
    lstrcpynA(path, cmd ? cmd : "", MAX_PATH);
    PathUnquoteSpacesA(path);
    LPITEMIDLIST pidl = ILCreateFromPathA(path);
    if (!pidl) return;
    SHELLEXECUTEINFOA sei; ZeroMemory(&sei, sizeof(sei));
    sei.cbSize = sizeof(sei); sei.fMask = SEE_MASK_IDLIST | SEE_MASK_CLASSNAME; sei.hwnd = hwnd; sei.lpClass = "Folder";
    sei.lpVerb = "open"; sei.lpIDList = pidl; sei.nShow = show ? show : SW_SHOWNORMAL;
    ShellExecuteExA(&sei);
    ILFree(pidl);
}

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH) { g_hinst = hinst; DisableThreadLibraryCalls(hinst); }
    return TRUE;
}
