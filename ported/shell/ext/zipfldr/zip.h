// Compressed (zipped) Folders, written for the port: XP's zipfldr.dll has no source in any tree (XP SP1,
// Server 2003, Windows 2000, NT 4.0), and Wine has none. This is the archive itself: reading the directory
// of a .zip, taking a file out, and writing an archive (new, or an old one with files added). The deflate
// code is zlib's (third_party/wine/libs/zlib). Not done: Zip64 (archives and files over 4 GB), encrypted
// entries (they are listed and refused), archives in several parts.

#ifndef _PIXP_ZIP_H_
#define _PIXP_ZIP_H_

#include <windows.h>

struct ZIPENTRY {
    WCHAR  *name;           // path in the archive, '/' between its parts, none at the end
    BOOL    dir;            // an entry of a directory ("name/")
    DWORD   size, csize, crc, offset;   // offset: of its local header
    WORD    method, flags, dosdate, dostime;
};

class ZipFile {
public:
    ZipFile();
    ~ZipFile();
    HRESULT Open(LPCWSTR path);                 // reads the directory; the file is not kept open
    void    Close();
    LPCWSTR Path() const { return _path; }
    int     Count() const { return _n; }
    const ZIPENTRY *Entry(int i) const { return &_e[i]; }
    int     Find(LPCWSTR name) const;           // -1: none of that name
    HRESULT Extract(int i, LPCWSTR dest);       // the file of entry i written to dest (its directory exists)
private:
    WCHAR     _path[MAX_PATH];
    ZIPENTRY *_e;
    int       _n;
};

class ZipWriter {
public:
    ZipWriter();
    ~ZipWriter();
    HRESULT Create(LPCWSTR path);                           // a new file (an old one of the name is replaced)
    HRESULT AddFile(LPCWSTR disk, LPCWSTR name);            // a file of the disk under name ('/' between parts)
    HRESULT AddDir(LPCWSTR name);                           // an entry of a directory
    HRESULT CopyEntry(HANDLE src, const ZIPENTRY *e);       // an entry of another archive, as it is stored
    HRESULT Finish();                                       // the directory; the file is closed
    void    Abandon();                                      // the file is closed and deleted
    BOOL    Has(LPCWSTR name) const;
private:
    struct REC { char *name; int len; DWORD size, csize, crc, offset, attr; WORD method, flags, dosdate, dostime; };
    HRESULT Push(const REC &r);
    HANDLE  _h;
    WCHAR   _path[MAX_PATH];
    REC    *_r;
    int     _n, _cap;
};

// Adds the files and directories named (full paths; directories with all they hold) to the archive at zip,
// under the directory prefix of the archive ("" or "a/b/"); the archive is made if it is not there. An entry
// of a name that is added again is replaced.
HRESULT ZipAddPaths(LPCWSTR zip, LPCWSTR prefix, LPCWSTR *paths, int n);
// Takes everything out of the archive, or what is under prefix, into the directory dest.
HRESULT ZipExtractTree(ZipFile *z, LPCWSTR prefix, LPCWSTR dest);
// The directories of a path of the disk, made.
void    ZipMakeDirs(LPCWSTR dir);

#endif
