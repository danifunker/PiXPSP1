//
// mfcsubs.h: the classes of MfcSubs.dll, the subset of MFC that COM+ 1.5 shares among its DLLs
// (catsrvut.dll and comadmin.dll import it): CString, CStringArray, CMapStringToPtr, CPlex,
// CSyncObject and CCriticalSection, the CString helpers of the collection templates and a few
// global functions, Unicode only. Written after the x86 MfcSubs.dll of XP SP1 (2001.12.4414.42):
// its 166 exports give each declaration exactly (access, constness, the virtual functions), its
// code the inline bodies here and what differs from the MFC 4.2 source the DLL is built from
// (the edits of strcore.cpp, strex.cpp, array_s.cpp, map_sp.cpp and plex.cpp in this directory).
//
// What is MfcSubs's, not MFC's:
// - CObject has no run-time class, no serialization and no diagnostics: its only virtual function
//   is the destructor (so CStringArray and CMapStringToPtr have no Serialize, CSyncObject no name).
// - Nothing throws: a failed allocation leaves a CString as it was (AllocBuffer), raises
//   ERROR_OUTOFMEMORY as a structured exception (CStringArray::SetSize), or is ignored.
// - There are no resources: LoadString, AfxLoadString and AfxExtractSubString return 0.
// - Compare, CompareNoCase and the comparison operators are lstrcmpW / lstrcmpiW (the locale's
//   order), not wcscmp / _wcsicmp.
// - The CString of MFC 4.2 before Visual C++ 6: no Find with a start, no Replace, Remove, Insert,
//   Delete, no TrimLeft/TrimRight of other characters, FormatV without I64.
//
// Building MfcSubs.dll defines _MFCSUBS_IMPL: the classes are exported (with their inline members,
// the vftables and the compiler's helpers, as the x86 DLL exports them); for everyone else they
// are imported and the inline members stay inline.
//

#ifndef _MFCSUBS_H_
#define _MFCSUBS_H_

#if !defined(_UNICODE) || !defined(UNICODE)
#error MfcSubs.dll is Unicode: define _UNICODE and UNICODE
#endif

#include <windows.h>
#include <tchar.h>
#include <new.h>

#ifdef _MFCSUBS_IMPL
#define MFCSUBS_CLASS       __declspec(dllexport)
#define MFCSUBS_API         __declspec(dllexport)
#else
#define MFCSUBS_CLASS       __declspec(dllimport)
#define MFCSUBS_API         __declspec(dllimport)
#endif

#ifndef AFXAPI
#define AFXAPI              __stdcall
#endif
#ifndef AFX_CDECL
#define AFX_CDECL           __cdecl
#endif

struct __POSITION { };
typedef __POSITION* POSITION;
#define BEFORE_START_POSITION ((POSITION)-1L)

/////////////////////////////////////////////////////////////////////////////
// CObject: the root of the collections and the synchronization objects

class MFCSUBS_CLASS CObject
{
public:
    virtual ~CObject() { }
protected:
    CObject() { }
private:
    // (no copies of a CObject, as MFC's: declared, never defined; nor of what derives from it)
    CObject(const CObject& objectSrc);
    void operator=(const CObject& objectSrc);
};

/////////////////////////////////////////////////////////////////////////////
// CString

struct CStringData
{
    long nRefs;             // reference count (-1: locked)
    int nDataLength;        // length of the data (not counting the terminator)
    int nAllocLength;       // length of the allocation
    // TCHAR data[nAllocLength + 1]

    TCHAR* data() { return (TCHAR*)(this + 1); }
};

class MFCSUBS_CLASS CString
{
public:
    // Constructors
    CString();
    CString(const CString& stringSrc);
    CString(TCHAR ch, int nRepeat = 1);
    CString(LPCSTR lpsz);
    CString(LPCWSTR lpsz);
    CString(LPCTSTR lpch, int nLength);
    CString(const unsigned char* psz) { Init(); *this = (LPCSTR)psz; }

    // Attributes & Operations
    int GetLength() const { return GetData()->nDataLength; }
    BOOL IsEmpty() const { return GetData()->nDataLength == 0; }
    void Empty();
    TCHAR GetAt(int nIndex) const { return m_pchData[nIndex]; }
    TCHAR operator[](int nIndex) const { return m_pchData[nIndex]; }
    void SetAt(int nIndex, TCHAR ch);
    operator LPCTSTR() const { return m_pchData; }

    const CString& operator=(const CString& stringSrc);
    const CString& operator=(TCHAR ch);
    const CString& operator=(char ch) { *this = (TCHAR)ch; return *this; }
    const CString& operator=(LPCSTR lpsz);
    const CString& operator=(LPCWSTR lpsz);
    const CString& operator=(const unsigned char* psz) { *this = (LPCSTR)psz; return *this; }

    const CString& operator+=(const CString& string);
    const CString& operator+=(TCHAR ch);
    const CString& operator+=(char ch) { *this += (TCHAR)ch; return *this; }
    const CString& operator+=(LPCTSTR lpsz);

    friend MFCSUBS_API CString AFXAPI operator+(const CString& string1, const CString& string2);
    friend MFCSUBS_API CString AFXAPI operator+(const CString& string, TCHAR ch);
    friend MFCSUBS_API CString AFXAPI operator+(TCHAR ch, const CString& string);
    friend MFCSUBS_API CString AFXAPI operator+(const CString& string, char ch);
    friend MFCSUBS_API CString AFXAPI operator+(char ch, const CString& string);
    friend MFCSUBS_API CString AFXAPI operator+(const CString& string, LPCTSTR lpsz);
    friend MFCSUBS_API CString AFXAPI operator+(LPCTSTR lpsz, const CString& string);

    int Compare(LPCTSTR lpsz) const { return lstrcmpW(m_pchData, lpsz); }
    int CompareNoCase(LPCTSTR lpsz) const { return lstrcmpiW(m_pchData, lpsz); }
    int Collate(LPCTSTR lpsz) const { return wcscoll(m_pchData, lpsz); }

    CString Mid(int nFirst, int nCount) const;
    CString Mid(int nFirst) const;
    CString Left(int nCount) const;
    CString Right(int nCount) const;
    CString SpanIncluding(LPCTSTR lpszCharSet) const;
    CString SpanExcluding(LPCTSTR lpszCharSet) const;

    void MakeUpper();
    void MakeLower();
    void MakeReverse();
    void TrimRight();
    void TrimLeft();

    int Find(TCHAR ch) const;
    int ReverseFind(TCHAR ch) const;
    int FindOneOf(LPCTSTR lpszCharSet) const;
    int Find(LPCTSTR lpszSub) const;

    void AFX_CDECL Format(LPCTSTR lpszFormat, ...);
    void AFX_CDECL Format(UINT nFormatID, ...);
    void AFX_CDECL FormatMessage(LPCTSTR lpszFormat, ...);
    void AFX_CDECL FormatMessage(UINT nFormatID, ...);

    BOOL LoadString(UINT nID);

    LPTSTR GetBuffer(int nMinBufLength);
    void ReleaseBuffer(int nNewLength = -1);
    LPTSTR GetBufferSetLength(int nNewLength);
    void FreeExtra();
    LPTSTR LockBuffer();
    void UnlockBuffer();

    // Implementation
public:
    ~CString();
    int GetAllocLength() const { return GetData()->nAllocLength; }

protected:
    LPTSTR m_pchData;

    CStringData* GetData() const { return ((CStringData*)m_pchData) - 1; }
    void Init();
    void AllocCopy(CString& dest, int nCopyLen, int nCopyIndex, int nExtraLen) const;
    void AllocBuffer(int nLen);
    void AssignCopy(int nSrcLen, LPCTSTR lpszSrcData);
    void ConcatCopy(int nSrc1Len, LPCTSTR lpszSrc1Data, int nSrc2Len, LPCTSTR lpszSrc2Data);
    void ConcatInPlace(int nSrcLen, LPCTSTR lpszSrcData);
    void CopyBeforeWrite();
    void AllocBeforeWrite(int nLen);
    void Release();
    static void AFXAPI Release(CStringData* pData);
    static int AFXAPI SafeStrlen(LPCTSTR lpsz) { return (lpsz == NULL) ? 0 : lstrlenW(lpsz); }
    void FormatV(LPCTSTR lpszFormat, va_list argList);
};

// The empty string (shared by every empty CString)
MFCSUBS_API const CString& AFXAPI AfxGetEmptyString();
#define afxEmptyString AfxGetEmptyString()

inline void CString::Init() { m_pchData = afxEmptyString.m_pchData; }

// (the character ones are those of TCHAR)
MFCSUBS_API inline CString AFXAPI operator+(const CString& string, char ch) { return string + (TCHAR)ch; }
MFCSUBS_API inline CString AFXAPI operator+(char ch, const CString& string) { return (TCHAR)ch + string; }

// Comparison (lstrcmpW, as CString::Compare)
MFCSUBS_API inline bool AFXAPI operator==(const CString& s1, const CString& s2) { return s1.Compare(s2) == 0; }
MFCSUBS_API inline bool AFXAPI operator==(const CString& s1, LPCTSTR s2) { return s1.Compare(s2) == 0; }
MFCSUBS_API inline bool AFXAPI operator==(LPCTSTR s1, const CString& s2) { return s2.Compare(s1) == 0; }
MFCSUBS_API inline bool AFXAPI operator!=(const CString& s1, const CString& s2) { return s1.Compare(s2) != 0; }
MFCSUBS_API inline bool AFXAPI operator!=(const CString& s1, LPCTSTR s2) { return s1.Compare(s2) != 0; }
MFCSUBS_API inline bool AFXAPI operator!=(LPCTSTR s1, const CString& s2) { return s2.Compare(s1) != 0; }
MFCSUBS_API inline bool AFXAPI operator<(const CString& s1, const CString& s2) { return s1.Compare(s2) < 0; }
MFCSUBS_API inline bool AFXAPI operator<(const CString& s1, LPCTSTR s2) { return s1.Compare(s2) < 0; }
MFCSUBS_API inline bool AFXAPI operator<(LPCTSTR s1, const CString& s2) { return s2.Compare(s1) > 0; }
MFCSUBS_API inline bool AFXAPI operator>(const CString& s1, const CString& s2) { return s1.Compare(s2) > 0; }
MFCSUBS_API inline bool AFXAPI operator>(const CString& s1, LPCTSTR s2) { return s1.Compare(s2) > 0; }
MFCSUBS_API inline bool AFXAPI operator>(LPCTSTR s1, const CString& s2) { return s2.Compare(s1) < 0; }
MFCSUBS_API inline bool AFXAPI operator<=(const CString& s1, const CString& s2) { return s1.Compare(s2) <= 0; }
MFCSUBS_API inline bool AFXAPI operator<=(const CString& s1, LPCTSTR s2) { return s1.Compare(s2) <= 0; }
MFCSUBS_API inline bool AFXAPI operator<=(LPCTSTR s1, const CString& s2) { return s2.Compare(s1) >= 0; }
MFCSUBS_API inline bool AFXAPI operator>=(const CString& s1, const CString& s2) { return s1.Compare(s2) >= 0; }
MFCSUBS_API inline bool AFXAPI operator>=(const CString& s1, LPCTSTR s2) { return s1.Compare(s2) >= 0; }
MFCSUBS_API inline bool AFXAPI operator>=(LPCTSTR s1, const CString& s2) { return s2.Compare(s1) <= 0; }

// The CString helpers of the collection templates (plain functions, not specializations: a
// template calls them without template arguments, ConstructElements(p, n))
MFCSUBS_API void AFXAPI ConstructElements(CString* pElements, int nCount);
MFCSUBS_API void AFXAPI DestructElements(CString* pElements, int nCount);
MFCSUBS_API void AFXAPI CopyElements(CString* pDest, const CString* pSrc, int nCount);
MFCSUBS_API UINT AFXAPI HashKey(LPCWSTR key);
MFCSUBS_API UINT AFXAPI HashKey(LPCSTR key);
MFCSUBS_API UINT AFXAPI HashKey(REFGUID key);       // MfcSubs's own: the GUID's Data1

// Global functions (the resource ones return 0: MfcSubs.dll has no resources)
MFCSUBS_API int AFXAPI AfxLoadString(UINT nIDS, LPTSTR lpszBuf, UINT nMaxBuf);
MFCSUBS_API BOOL AFXAPI AfxExtractSubString(CString& rString, LPCTSTR lpszFullString, int iSubString, TCHAR chSep);
MFCSUBS_API LPWSTR AFXAPI AfxA2WHelper(LPWSTR lpw, LPCSTR lpa, int nChars);
MFCSUBS_API LPSTR AFXAPI AfxW2AHelper(LPSTR lpa, LPCWSTR lpw, int nChars);

/////////////////////////////////////////////////////////////////////////////
// CPlex: the blocks the collections allocate their elements in

struct MFCSUBS_CLASS CPlex
{
    CPlex* pNext;
    DWORD dwReserved[1];    // (the data that follows is 8-aligned)

    void* data() { return this + 1; }

    static CPlex* AFXAPI Create(CPlex*& head, UINT nMax, UINT cbElement);
    void FreeDataChain();   // free this one and the ones linked to it

    // (the copy assignment the compiler makes, which the x86 DLL exports; declared so that there
    // is no moving one beside it)
    CPlex& operator=(const CPlex&) = default;
};

/////////////////////////////////////////////////////////////////////////////
// CStringArray

class MFCSUBS_CLASS CStringArray : public CObject
{
public:
    CStringArray();

    int GetSize() const { return m_nSize; }
    int GetUpperBound() const { return m_nSize - 1; }
    void SetSize(int nNewSize, int nGrowBy = -1);

    void FreeExtra();
    void RemoveAll() { SetSize(0); }

    CString GetAt(int nIndex) const { return m_pData[nIndex]; }
    void SetAt(int nIndex, LPCTSTR newElement) { m_pData[nIndex] = newElement; }
    CString& ElementAt(int nIndex) { return m_pData[nIndex]; }

    const CString* GetData() const { return (const CString*)m_pData; }
    CString* GetData() { return (CString*)m_pData; }

    void SetAtGrow(int nIndex, LPCTSTR newElement);
    int Add(LPCTSTR newElement) { int nIndex = m_nSize; SetAtGrow(nIndex, newElement); return nIndex; }
    int Append(const CStringArray& src);
    void Copy(const CStringArray& src);

    CString operator[](int nIndex) const { return GetAt(nIndex); }
    CString& operator[](int nIndex) { return ElementAt(nIndex); }

    void InsertAt(int nIndex, LPCTSTR newElement, int nCount = 1);
    void RemoveAt(int nIndex, int nCount = 1);
    void InsertAt(int nStartIndex, CStringArray* pNewArray);

    // Implementation
protected:
    CString* m_pData;
    int m_nSize;
    int m_nMaxSize;
    int m_nGrowBy;

public:
    ~CStringArray();
};

/////////////////////////////////////////////////////////////////////////////
// CMapStringToPtr

class MFCSUBS_CLASS CMapStringToPtr : public CObject
{
protected:
    struct CAssoc
    {
        CAssoc* pNext;
        UINT nHashValue;
        CString key;
        void* value;
    };

public:
    CMapStringToPtr(int nBlockSize = 10);

    int GetCount() const { return m_nCount; }
    BOOL IsEmpty() const { return m_nCount == 0; }

    BOOL Lookup(LPCTSTR key, void*& rValue) const;
    BOOL LookupKey(LPCTSTR key, LPCTSTR& rKey) const;

    void*& operator[](LPCTSTR key);
    void SetAt(LPCTSTR key, void* newValue) { (*this)[key] = newValue; }

    BOOL RemoveKey(LPCTSTR key);
    void RemoveAll();

    POSITION GetStartPosition() const { return (m_nCount == 0) ? NULL : BEFORE_START_POSITION; }
    void GetNextAssoc(POSITION& rNextPosition, CString& rKey, void*& rValue) const;

    UINT GetHashTableSize() const { return m_nHashTableSize; }
    void InitHashTable(UINT hashSize, BOOL bAllocNow = TRUE);

    UINT HashKey(LPCTSTR key) const;

    // Implementation
protected:
    CAssoc** m_pHashTable;
    UINT m_nHashTableSize;
    int m_nCount;
    CAssoc* m_pFreeList;
    struct CPlex* m_pBlocks;
    int m_nBlockSize;

    CAssoc* NewAssoc();
    void FreeAssoc(CAssoc*);
    CAssoc* GetAssocAt(LPCTSTR, UINT&) const;

public:
    ~CMapStringToPtr();
};

/////////////////////////////////////////////////////////////////////////////
// CSyncObject, CCriticalSection

class MFCSUBS_CLASS CSyncObject : public CObject
{
public:
    CSyncObject(LPCTSTR pstrName);

    operator HANDLE() const { return m_hObject; }
    HANDLE m_hObject;

    virtual BOOL Lock(DWORD dwTimeout = INFINITE);
    virtual BOOL Unlock() = 0;
    virtual BOOL Unlock(LONG /* lCount */, LPLONG /* lpPrevCount = NULL */) { return TRUE; }

    virtual ~CSyncObject();
};

class MFCSUBS_CLASS CCriticalSection : public CSyncObject
{
public:
    CCriticalSection() : CSyncObject(NULL) { ::InitializeCriticalSection(&m_sect); }

    operator CRITICAL_SECTION*() { return (CRITICAL_SECTION*)&m_sect; }
    CRITICAL_SECTION m_sect;

    BOOL Unlock() { ::LeaveCriticalSection(&m_sect); return TRUE; }
    BOOL Lock() { ::EnterCriticalSection(&m_sect); return TRUE; }
    BOOL Lock(DWORD /* dwTimeout */) { return Lock(); }

    virtual ~CCriticalSection() { ::DeleteCriticalSection(&m_sect); }
};

#endif // _MFCSUBS_H_
