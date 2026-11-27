// The archive of Compressed (zipped) Folders: see zip.h.

#include <windows.h>
#include <shlobj.h>
#include <shlwapi.h>
#include "zip.h"
extern "C" {
#include "zlibinc.h"
}

#define CHUNK 0x8000

static WORD  rd16(const BYTE *p) { return (WORD)(p[0] | (p[1] << 8)); }
static DWORD rd32(const BYTE *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((DWORD)p[3] << 24); }
static void  wr16(BYTE *p, WORD v) { p[0] = (BYTE)v; p[1] = (BYTE)(v >> 8); }
static void  wr32(BYTE *p, DWORD v) { p[0] = (BYTE)v; p[1] = (BYTE)(v >> 8); p[2] = (BYTE)(v >> 16); p[3] = (BYTE)(v >> 24); }

static void *zalloc0(SIZE_T n) { return HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, n ? n : 1); }
static void  zfree0(void *p) { if (p) HeapFree(GetProcessHeap(), 0, p); }

static voidpf zip_alloc(voidpf, uInt items, uInt size) { return HeapAlloc(GetProcessHeap(), 0, (SIZE_T)items * size); }
static void   zip_free(voidpf, voidpf p) { if (p) HeapFree(GetProcessHeap(), 0, p); }

static BOOL ReadAt(HANDLE h, DWORD off, void *buf, DWORD n)
{
    DWORD got;
    if (SetFilePointer(h, off, NULL, FILE_BEGIN) == INVALID_SET_FILE_POINTER && GetLastError() != NO_ERROR) return FALSE;
    return ReadFile(h, buf, n, &got, NULL) && got == n;
}

static BOOL WriteAll(HANDLE h, const void *buf, DWORD n)
{
    DWORD put;
    return WriteFile(h, buf, n, &put, NULL) && put == n;
}

static HRESULT LastError()
{
    DWORD e = GetLastError();
    return e ? HRESULT_FROM_WIN32(e) : E_FAIL;
}

// ---------------------------------------------------------------------------------------------- reading

ZipFile::ZipFile() : _e(NULL), _n(0) { _path[0] = 0; }
ZipFile::~ZipFile() { Close(); }

void ZipFile::Close()
{
    for (int i = 0; i < _n; i++) zfree0(_e[i].name);
    zfree0(_e); _e = NULL; _n = 0;
}

HRESULT ZipFile::Open(LPCWSTR path)
{
    Close();
    StrCpyNW(_path, path, MAX_PATH);
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return LastError();
    HRESULT hr = S_OK;
    BYTE *tail = NULL, *cd = NULL;
    DWORD hi = 0, size = GetFileSize(h, &hi);
    if (hi) { hr = HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED); goto done; }      // Zip64
    if (size == 0) goto done;                                                  // an empty file: an empty folder
    {
        DWORD tn = size < 65557 ? size : 65557, i;
        tail = (BYTE *)zalloc0(tn);
        if (!tail) { hr = E_OUTOFMEMORY; goto done; }
        if (!ReadAt(h, size - tn, tail, tn)) { hr = LastError(); goto done; }
        if (tn < 22) { hr = HRESULT_FROM_WIN32(ERROR_FILE_CORRUPT); goto done; }
        for (i = tn - 22; ; i--) {
            if (tail[i] == 0x50 && tail[i + 1] == 0x4b && tail[i + 2] == 5 && tail[i + 3] == 6) break;
            if (i == 0) { hr = HRESULT_FROM_WIN32(ERROR_FILE_CORRUPT); goto done; }
        }
        DWORD total = rd16(tail + i + 10), cdsize = rd32(tail + i + 12), cdoff = rd32(tail + i + 16);
        if (total == 0) goto done;
        if (cdoff > size || cdsize > size - cdoff) { hr = HRESULT_FROM_WIN32(ERROR_FILE_CORRUPT); goto done; }
        cd = (BYTE *)zalloc0(cdsize);
        _e = (ZIPENTRY *)zalloc0(total * sizeof(ZIPENTRY));
        if (!cd || !_e) { hr = E_OUTOFMEMORY; goto done; }
        if (!ReadAt(h, cdoff, cd, cdsize)) { hr = LastError(); goto done; }
        DWORD p = 0;
        for (DWORD k = 0; k < total; k++) {
            if (p + 46 > cdsize || rd32(cd + p) != 0x02014b50) break;
            DWORD nlen = rd16(cd + p + 28), xlen = rd16(cd + p + 30), clen = rd16(cd + p + 32);
            if (p + 46 + nlen > cdsize) break;
            ZIPENTRY *e = &_e[_n];
            e->flags = rd16(cd + p + 8); e->method = rd16(cd + p + 10);
            e->dostime = rd16(cd + p + 12); e->dosdate = rd16(cd + p + 14);
            e->crc = rd32(cd + p + 16); e->csize = rd32(cd + p + 20); e->size = rd32(cd + p + 24);
            e->offset = rd32(cd + p + 42);
            UINT cp = (e->flags & 0x800) ? CP_UTF8 : CP_OEMCP;
            const char *nm = (const char *)cd + p + 46;
            while (nlen && (*nm == '/' || *nm == '\\')) { nm++; nlen--; }
            int wn = nlen ? MultiByteToWideChar(cp, 0, nm, nlen, NULL, 0) : 0;
            p += 46 + rd16(cd + p + 28) + xlen + clen;
            if (wn <= 0) continue;
            e->name = (WCHAR *)zalloc0((wn + 1) * sizeof(WCHAR));
            if (!e->name) { hr = E_OUTOFMEMORY; goto done; }
            MultiByteToWideChar(cp, 0, nm, nlen, e->name, wn);
            for (int j = 0; j < wn; j++) if (e->name[j] == L'\\') e->name[j] = L'/';
            while (wn && e->name[wn - 1] == L'/') { e->name[--wn] = 0; e->dir = TRUE; }
            if (!wn) { zfree0(e->name); e->name = NULL; continue; }
            _n++;
        }
    }
done:
    zfree0(tail); zfree0(cd);
    CloseHandle(h);
    if (FAILED(hr)) Close();
    return hr;
}

int ZipFile::Find(LPCWSTR name) const
{
    for (int i = 0; i < _n; i++) if (!lstrcmpiW(_e[i].name, name)) return i;
    return -1;
}

HRESULT ZipFile::Extract(int i, LPCWSTR dest)
{
    if (i < 0 || i >= _n) return E_INVALIDARG;
    const ZIPENTRY *e = &_e[i];
    if (e->flags & 1) return HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED);           // encrypted
    if (e->method != 0 && e->method != 8) return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
    HANDLE in = CreateFileW(_path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (in == INVALID_HANDLE_VALUE) return LastError();
    HRESULT hr = S_OK;
    HANDLE out = INVALID_HANDLE_VALUE;
    BYTE *ib = (BYTE *)zalloc0(CHUNK), *ob = (BYTE *)zalloc0(CHUNK);
    BYTE lh[30];
    DWORD crc = crc32(0, NULL, 0), left = e->csize, got;
    if (!ib || !ob) { hr = E_OUTOFMEMORY; goto done; }
    if (!ReadAt(in, e->offset, lh, 30) || rd32(lh) != 0x04034b50) { hr = HRESULT_FROM_WIN32(ERROR_FILE_CORRUPT); goto done; }
    if (SetFilePointer(in, e->offset + 30 + rd16(lh + 26) + rd16(lh + 28), NULL, FILE_BEGIN) == INVALID_SET_FILE_POINTER && GetLastError() != NO_ERROR) { hr = LastError(); goto done; }
    out = CreateFileW(dest, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (out == INVALID_HANDLE_VALUE) { hr = LastError(); goto done; }
    if (e->method == 0) {
        while (left) {
            DWORD n = left < CHUNK ? left : CHUNK;
            if (!ReadFile(in, ib, n, &got, NULL) || got != n) { hr = HRESULT_FROM_WIN32(ERROR_FILE_CORRUPT); goto done; }
            crc = crc32(crc, ib, n);
            if (!WriteAll(out, ib, n)) { hr = LastError(); goto done; }
            left -= n;
        }
    } else {
        z_stream zs; ZeroMemory(&zs, sizeof(zs)); zs.zalloc = zip_alloc; zs.zfree = zip_free;
        if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) { hr = E_OUTOFMEMORY; goto done; }
        int zr = Z_OK;
        while (zr != Z_STREAM_END) {
            if (zs.avail_in == 0 && left) {
                DWORD n = left < CHUNK ? left : CHUNK;
                if (!ReadFile(in, ib, n, &got, NULL) || got != n) { hr = HRESULT_FROM_WIN32(ERROR_FILE_CORRUPT); break; }
                left -= n; zs.next_in = ib; zs.avail_in = n;
            }
            zs.next_out = ob; zs.avail_out = CHUNK;
            zr = inflate(&zs, Z_NO_FLUSH);
            if (zr != Z_OK && zr != Z_STREAM_END) { hr = HRESULT_FROM_WIN32(ERROR_FILE_CORRUPT); break; }
            DWORD n = CHUNK - zs.avail_out;
            if (n) { crc = crc32(crc, ob, n); if (!WriteAll(out, ob, n)) { hr = LastError(); break; } }
            if (zr == Z_OK && n == 0 && zs.avail_in == 0 && left == 0) { hr = HRESULT_FROM_WIN32(ERROR_FILE_CORRUPT); break; }
        }
        inflateEnd(&zs);
        if (FAILED(hr)) goto done;
    }
    if (crc != e->crc) { hr = HRESULT_FROM_WIN32(ERROR_CRC); goto done; }
    {
        FILETIME lt, ft;
        if (DosDateTimeToFileTime(e->dosdate, e->dostime, &lt) && LocalFileTimeToFileTime(&lt, &ft)) SetFileTime(out, NULL, NULL, &ft);
    }
done:
    if (out != INVALID_HANDLE_VALUE) { CloseHandle(out); if (FAILED(hr)) DeleteFileW(dest); }
    CloseHandle(in);
    zfree0(ib); zfree0(ob);
    return hr;
}

// ---------------------------------------------------------------------------------------------- writing

ZipWriter::ZipWriter() : _h(INVALID_HANDLE_VALUE), _r(NULL), _n(0), _cap(0) { _path[0] = 0; }
ZipWriter::~ZipWriter() { Abandon(); }

HRESULT ZipWriter::Create(LPCWSTR path)
{
    StrCpyNW(_path, path, MAX_PATH);
    _h = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    return _h == INVALID_HANDLE_VALUE ? LastError() : S_OK;
}

void ZipWriter::Abandon()
{
    if (_h != INVALID_HANDLE_VALUE) { CloseHandle(_h); _h = INVALID_HANDLE_VALUE; DeleteFileW(_path); }
    for (int i = 0; i < _n; i++) zfree0(_r[i].name);
    zfree0(_r); _r = NULL; _n = _cap = 0;
}

HRESULT ZipWriter::Push(const REC &r)
{
    if (_n == _cap) {
        int cap = _cap ? _cap * 2 : 64;
        REC *nr = (REC *)zalloc0(cap * sizeof(REC));
        if (!nr) return E_OUTOFMEMORY;
        if (_r) { CopyMemory(nr, _r, _n * sizeof(REC)); zfree0(_r); }
        _r = nr; _cap = cap;
    }
    _r[_n++] = r;
    return S_OK;
}

// The name as the archive stores it: in the OEM code page where that loses nothing (what XP's own
// Compressed Folders and the tools of its time read), in UTF-8 with its flag otherwise.
static char *EncodeName(LPCWSTR name, BOOL dir, int *len, WORD *flag)
{
    BOOL lost = FALSE;
    UINT cp = CP_OEMCP;
    int n = WideCharToMultiByte(CP_OEMCP, 0, name, -1, NULL, 0, NULL, &lost);
    *flag = 0;
    if (n <= 0 || lost) { cp = CP_UTF8; *flag = 0x800; n = WideCharToMultiByte(CP_UTF8, 0, name, -1, NULL, 0, NULL, NULL); }
    if (n <= 0) return NULL;
    char *s = (char *)zalloc0(n + 2);
    if (!s) return NULL;
    WideCharToMultiByte(cp, 0, name, -1, s, n, NULL, NULL);
    n--;
    for (int i = 0; i < n; i++) if (s[i] == '\\') s[i] = '/';
    if (dir && n && s[n - 1] != '/') s[n++] = '/';
    *len = n;
    return s;
}

static void LocalHeader(BYTE *h, const char *name, int len, WORD flags, WORD method, WORD dostime, WORD dosdate, DWORD crc, DWORD csize, DWORD size)
{
    ZeroMemory(h, 30);
    wr32(h, 0x04034b50); wr16(h + 4, 20); wr16(h + 6, flags); wr16(h + 8, method);
    wr16(h + 10, dostime); wr16(h + 12, dosdate); wr32(h + 14, crc); wr32(h + 18, csize); wr32(h + 22, size);
    wr16(h + 26, (WORD)len);
}

HRESULT ZipWriter::AddDir(LPCWSTR name)
{
    REC r; ZeroMemory(&r, sizeof(r));
    r.name = EncodeName(name, TRUE, &r.len, &r.flags);
    if (!r.name) return E_OUTOFMEMORY;
    SYSTEMTIME st; FILETIME ft; GetLocalTime(&st); SystemTimeToFileTime(&st, &ft); FileTimeToDosDateTime(&ft, &r.dosdate, &r.dostime);
    r.attr = FILE_ATTRIBUTE_DIRECTORY;
    r.offset = SetFilePointer(_h, 0, NULL, FILE_CURRENT);
    BYTE h[30]; LocalHeader(h, r.name, r.len, r.flags, 0, r.dostime, r.dosdate, 0, 0, 0);
    if (!WriteAll(_h, h, 30) || !WriteAll(_h, r.name, r.len)) { zfree0(r.name); return LastError(); }
    return Push(r);
}

HRESULT ZipWriter::AddFile(LPCWSTR disk, LPCWSTR name)
{
    HANDLE in = CreateFileW(disk, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (in == INVALID_HANDLE_VALUE) return LastError();
    HRESULT hr = S_OK;
    REC r; ZeroMemory(&r, sizeof(r));
    BYTE *ib = (BYTE *)zalloc0(CHUNK), *ob = (BYTE *)zalloc0(CHUNK);
    BYTE h[30];
    DWORD hi = 0, got;
    FILETIME ft, lt;
    r.size = GetFileSize(in, &hi);
    r.name = EncodeName(name, FALSE, &r.len, &r.flags);
    if (!ib || !ob || !r.name) { hr = E_OUTOFMEMORY; goto done; }
    if (hi) { hr = HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED); goto done; }      // Zip64
    r.attr = GetFileAttributesW(disk); if (r.attr == INVALID_FILE_ATTRIBUTES) r.attr = FILE_ATTRIBUTE_ARCHIVE;
    if (GetFileTime(in, NULL, NULL, &ft) && FileTimeToLocalFileTime(&ft, &lt)) FileTimeToDosDateTime(&lt, &r.dosdate, &r.dostime);
    r.method = r.size ? 8 : 0;
    r.crc = crc32(0, NULL, 0);
    r.offset = SetFilePointer(_h, 0, NULL, FILE_CURRENT);
    LocalHeader(h, r.name, r.len, r.flags, r.method, r.dostime, r.dosdate, 0, 0, 0);
    if (!WriteAll(_h, h, 30) || !WriteAll(_h, r.name, r.len)) { hr = LastError(); goto done; }
    if (r.size) {
        z_stream zs; ZeroMemory(&zs, sizeof(zs)); zs.zalloc = zip_alloc; zs.zfree = zip_free;
        if (deflateInit2(&zs, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK) { hr = E_OUTOFMEMORY; goto done; }
        DWORD total = 0;
        int zr = Z_OK, flush = Z_NO_FLUSH;
        while (zr != Z_STREAM_END) {
            if (zs.avail_in == 0 && flush == Z_NO_FLUSH) {
                if (!ReadFile(in, ib, CHUNK, &got, NULL)) { hr = LastError(); break; }
                if (got == 0) flush = Z_FINISH;
                else { r.crc = crc32(r.crc, ib, got); total += got; zs.next_in = ib; zs.avail_in = got; }
            }
            zs.next_out = ob; zs.avail_out = CHUNK;
            zr = deflate(&zs, flush);
            if (zr != Z_OK && zr != Z_STREAM_END && zr != Z_BUF_ERROR) { hr = E_FAIL; break; }
            DWORD n = CHUNK - zs.avail_out;
            if (n) { if (!WriteAll(_h, ob, n)) { hr = LastError(); break; } r.csize += n; }
        }
        deflateEnd(&zs);
        if (FAILED(hr)) goto done;
        r.size = total;         // (what was read, should the file have changed under us)
    }
    // the sizes and the check, back in the header
    wr32(h + 14, r.crc); wr32(h + 18, r.csize); wr32(h + 22, r.size);
    if (SetFilePointer(_h, r.offset, NULL, FILE_BEGIN) == INVALID_SET_FILE_POINTER && GetLastError() != NO_ERROR) { hr = LastError(); goto done; }
    if (!WriteAll(_h, h, 30)) { hr = LastError(); goto done; }
    SetFilePointer(_h, 0, NULL, FILE_END);
    hr = Push(r);
    if (SUCCEEDED(hr)) r.name = NULL;
done:
    zfree0(r.name); zfree0(ib); zfree0(ob);
    CloseHandle(in);
    return hr;
}

HRESULT ZipWriter::CopyEntry(HANDLE src, const ZIPENTRY *e)
{
    BYTE lh[30];
    if (!ReadAt(src, e->offset, lh, 30) || rd32(lh) != 0x04034b50) return HRESULT_FROM_WIN32(ERROR_FILE_CORRUPT);
    REC r; ZeroMemory(&r, sizeof(r));
    DWORD nlen = rd16(lh + 26), xlen = rd16(lh + 28), left, got;
    r.len = nlen; r.name = (char *)zalloc0(nlen + 1);
    BYTE *b = (BYTE *)zalloc0(CHUNK);
    HRESULT hr = S_OK;
    if (!r.name || !b) { hr = E_OUTOFMEMORY; goto done; }
    if (!ReadFile(src, r.name, nlen, &got, NULL) || got != nlen) { hr = HRESULT_FROM_WIN32(ERROR_FILE_CORRUPT); goto done; }
    r.size = e->size; r.csize = e->csize; r.crc = e->crc; r.method = e->method; r.flags = e->flags;
    r.dosdate = e->dosdate; r.dostime = e->dostime; r.attr = e->dir ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_ARCHIVE;
    r.offset = SetFilePointer(_h, 0, NULL, FILE_CURRENT);
    // (the header is written with what the directory says: an entry stored with its sizes after the data,
    // flag 8, gets them in the header and loses the flag, so nothing follows its data here)
    r.flags &= ~8;
    LocalHeader(lh, r.name, r.len, r.flags, r.method, r.dostime, r.dosdate, r.crc, r.csize, r.size);
    wr16(lh + 28, 0);
    if (!WriteAll(_h, lh, 30) || !WriteAll(_h, r.name, nlen)) { hr = LastError(); goto done; }
    if (SetFilePointer(src, e->offset + 30 + nlen + xlen, NULL, FILE_BEGIN) == INVALID_SET_FILE_POINTER && GetLastError() != NO_ERROR) { hr = LastError(); goto done; }
    for (left = e->csize; left; ) {
        DWORD n = left < CHUNK ? left : CHUNK;
        if (!ReadFile(src, b, n, &got, NULL) || got != n) { hr = HRESULT_FROM_WIN32(ERROR_FILE_CORRUPT); goto done; }
        if (!WriteAll(_h, b, n)) { hr = LastError(); goto done; }
        left -= n;
    }
    hr = Push(r);
    if (SUCCEEDED(hr)) r.name = NULL;
done:
    zfree0(r.name); zfree0(b);
    return hr;
}

BOOL ZipWriter::Has(LPCWSTR) const { return FALSE; }

HRESULT ZipWriter::Finish()
{
    if (_h == INVALID_HANDLE_VALUE) return E_UNEXPECTED;
    DWORD start = SetFilePointer(_h, 0, NULL, FILE_END), size = 0;
    for (int i = 0; i < _n; i++) {
        BYTE c[46]; ZeroMemory(c, sizeof(c));
        const REC &r = _r[i];
        wr32(c, 0x02014b50); wr16(c + 4, 20); wr16(c + 6, 20); wr16(c + 8, r.flags); wr16(c + 10, r.method);
        wr16(c + 12, r.dostime); wr16(c + 14, r.dosdate); wr32(c + 16, r.crc); wr32(c + 20, r.csize); wr32(c + 24, r.size);
        wr16(c + 28, (WORD)r.len); wr32(c + 38, r.attr & 0xff); wr32(c + 42, r.offset);
        if (!WriteAll(_h, c, 46) || !WriteAll(_h, r.name, r.len)) { HRESULT hr = LastError(); Abandon(); return hr; }
        size += 46 + r.len;
    }
    BYTE e[22]; ZeroMemory(e, sizeof(e));
    wr32(e, 0x06054b50); wr16(e + 8, (WORD)_n); wr16(e + 10, (WORD)_n); wr32(e + 12, size); wr32(e + 16, start);
    if (!WriteAll(_h, e, 22)) { HRESULT hr = LastError(); Abandon(); return hr; }
    CloseHandle(_h); _h = INVALID_HANDLE_VALUE;
    for (int i = 0; i < _n; i++) zfree0(_r[i].name);
    zfree0(_r); _r = NULL; _n = _cap = 0;
    return S_OK;
}

// ---------------------------------------------------------------------------------------------- whole operations

void ZipMakeDirs(LPCWSTR dir)
{
    if (GetFileAttributesW(dir) == INVALID_FILE_ATTRIBUTES) SHCreateDirectoryExW(NULL, dir, NULL);
}

// A name of an archive that may be written under a directory of the disk: no part "..", no drive, no root.
static BOOL SafeName(LPCWSTR n)
{
    if (!*n || *n == L'/' || StrChrW(n, L':')) return FALSE;
    for (LPCWSTR p = n; *p; ) {
        LPCWSTR q = StrChrW(p, L'/'); int len = q ? (int)(q - p) : lstrlenW(p);
        if (len == 2 && p[0] == L'.' && p[1] == L'.') return FALSE;
        if (!q) break;
        p = q + 1;
    }
    return TRUE;
}

HRESULT ZipExtractTree(ZipFile *z, LPCWSTR prefix, LPCWSTR dest)
{
    int pl = lstrlenW(prefix);
    HRESULT first = S_OK;
    ZipMakeDirs(dest);
    for (int i = 0; i < z->Count(); i++) {
        const ZIPENTRY *e = z->Entry(i);
        if (pl && (StrCmpNIW(e->name, prefix, pl) != 0)) continue;
        LPCWSTR rel = e->name + pl;
        if (!SafeName(rel)) continue;
        WCHAR path[MAX_PATH];
        if (lstrlenW(dest) + 1 + lstrlenW(rel) >= MAX_PATH) { if (SUCCEEDED(first)) first = HRESULT_FROM_WIN32(ERROR_FILENAME_EXCED_RANGE); continue; }
        StrCpyW(path, dest); PathAddBackslashW(path); StrCatW(path, rel);
        for (WCHAR *p = path; *p; p++) if (*p == L'/') *p = L'\\';
        if (e->dir) { ZipMakeDirs(path); continue; }
        WCHAR parent[MAX_PATH]; StrCpyW(parent, path); PathRemoveFileSpecW(parent); ZipMakeDirs(parent);
        HRESULT hr = z->Extract(i, path);
        if (FAILED(hr) && SUCCEEDED(first)) first = hr;
    }
    return first;
}

struct ADDITEM { WCHAR *disk; WCHAR *name; BOOL dir; };
struct ADDLIST { ADDITEM *a; int n, cap; };

static HRESULT AddItem(ADDLIST *l, LPCWSTR disk, LPCWSTR name, BOOL dir)
{
    if (l->n == l->cap) {
        int cap = l->cap ? l->cap * 2 : 64;
        ADDITEM *na = (ADDITEM *)zalloc0(cap * sizeof(ADDITEM));
        if (!na) return E_OUTOFMEMORY;
        if (l->a) { CopyMemory(na, l->a, l->n * sizeof(ADDITEM)); zfree0(l->a); }
        l->a = na; l->cap = cap;
    }
    ADDITEM *it = &l->a[l->n];
    it->disk = StrDupW(disk); it->name = StrDupW(name); it->dir = dir;
    if (!it->disk || !it->name) return E_OUTOFMEMORY;
    l->n++;
    return S_OK;
}

// A file or directory of the disk and all under it, under the name it gets in the archive.
static HRESULT Walk(ADDLIST *l, LPCWSTR disk, LPCWSTR name)
{
    DWORD a = GetFileAttributesW(disk);
    if (a == INVALID_FILE_ATTRIBUTES) return LastError();
    if (!(a & FILE_ATTRIBUTE_DIRECTORY)) return AddItem(l, disk, name, FALSE);
    HRESULT hr = AddItem(l, disk, name, TRUE);
    WCHAR pat[MAX_PATH], sub[MAX_PATH], sname[MAX_PATH * 2];
    if (lstrlenW(disk) + 3 >= MAX_PATH) return hr;
    StrCpyW(pat, disk); PathAddBackslashW(pat); StrCatW(pat, L"*");
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileW(pat, &fd);
    if (f == INVALID_HANDLE_VALUE) return hr;
    do {
        if (!lstrcmpW(fd.cFileName, L".") || !lstrcmpW(fd.cFileName, L"..")) continue;
        if (lstrlenW(disk) + 1 + lstrlenW(fd.cFileName) >= MAX_PATH || lstrlenW(name) + 1 + lstrlenW(fd.cFileName) >= MAX_PATH * 2) continue;
        StrCpyW(sub, disk); PathAddBackslashW(sub); StrCatW(sub, fd.cFileName);
        StrCpyW(sname, name); StrCatW(sname, L"/"); StrCatW(sname, fd.cFileName);
        hr = Walk(l, sub, sname);
    } while (SUCCEEDED(hr) && FindNextFileW(f, &fd));
    FindClose(f);
    return hr;
}

HRESULT ZipAddPaths(LPCWSTR zip, LPCWSTR prefix, LPCWSTR *paths, int n)
{
    ADDLIST l = { NULL, 0, 0 };
    HRESULT hr = S_OK;
    WCHAR tmp[MAX_PATH], name[MAX_PATH * 2];
    ZipFile old;
    ZipWriter w;
    HANDLE src = INVALID_HANDLE_VALUE;
    int i, j;
    for (i = 0; i < n && SUCCEEDED(hr); i++) {
        if (!lstrcmpiW(paths[i], zip)) continue;                               // the archive into itself
        if (lstrlenW(prefix) + lstrlenW(PathFindFileNameW(paths[i])) >= MAX_PATH * 2) continue;
        StrCpyW(name, prefix); StrCatW(name, PathFindFileNameW(paths[i]));
        hr = Walk(&l, paths[i], name);
    }
    if (FAILED(hr) || l.n == 0) goto done;
    if (GetFileAttributesW(zip) != INVALID_FILE_ATTRIBUTES) {
        hr = old.Open(zip);
        if (FAILED(hr)) goto done;
    }
    if (lstrlenW(zip) + 5 >= MAX_PATH) { hr = HRESULT_FROM_WIN32(ERROR_FILENAME_EXCED_RANGE); goto done; }
    StrCpyW(tmp, zip); StrCatW(tmp, L".tmp");
    hr = w.Create(tmp);
    if (FAILED(hr)) goto done;
    if (old.Count()) {
        src = CreateFileW(zip, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
        if (src == INVALID_HANDLE_VALUE) { hr = LastError(); goto done; }
        for (i = 0; i < old.Count() && SUCCEEDED(hr); i++) {
            const ZIPENTRY *e = old.Entry(i);
            for (j = 0; j < l.n; j++) if (!lstrcmpiW(l.a[j].name, e->name)) break;
            if (j < l.n) continue;                                             // replaced by what is added
            hr = w.CopyEntry(src, e);
        }
        CloseHandle(src); src = INVALID_HANDLE_VALUE;
    }
    for (i = 0; i < l.n && SUCCEEDED(hr); i++)
        hr = l.a[i].dir ? w.AddDir(l.a[i].name) : w.AddFile(l.a[i].disk, l.a[i].name);
    if (SUCCEEDED(hr)) hr = w.Finish();
    if (SUCCEEDED(hr) && !MoveFileExW(tmp, zip, MOVEFILE_REPLACE_EXISTING)) { hr = LastError(); DeleteFileW(tmp); }
done:
    if (src != INVALID_HANDLE_VALUE) CloseHandle(src);
    if (FAILED(hr)) w.Abandon();
    for (i = 0; i < l.n; i++) { LocalFree(l.a[i].disk); LocalFree(l.a[i].name); }
    zfree0(l.a);
    return hr;
}
