//
// mfscstring.h: the string class of COM+ Events, MFC's CString (afx.h, strcore.cpp) cut down to
// Unicode, with its buffer on the COM task allocator and es.dll's assertions.
//
// Reconstructed from es.dll (shared\mfscstring.h, shared\cstring.cpp of the original tree:
// 76b8f34e GetData, 76b8f373 Release, 76b8f408 AllocBuffer, 76b8f48c Release(), 76b8f4e4
// AllocBeforeWrite, 76b8f535 AssignCopy, 76b8f57e operator=; the empty string is the shared
// afxDataNil / afxPchNil pair at 76b9fe98 / 76b9fe9c). The layout is MFC's: a CStringData header
// (nRefs, nDataLength, nAllocLength) before the characters.
//

#ifndef _MFSCSTRING_H_
#define _MFSCSTRING_H_

struct CStringData
{
    long nRefs;
    int nDataLength;
    int nAllocLength;
    WCHAR* data() { return (WCHAR*)(this + 1); }
};

extern CStringData* const afxDataNil;
extern const WCHAR* const afxPchNil;

class CString
{
public:
    CString() { Init(); }
    CString(const CString& stringSrc);
    CString(LPCWSTR psz);
    CString(LPCWSTR pch, int nLength);
    ~CString();

    int GetLength() const { return GetData()->nDataLength; }
    BOOL IsEmpty() const { return GetData()->nDataLength == 0; }
    void Empty();
    WCHAR GetAt(int nIndex) const;
    WCHAR operator[](int nIndex) const { return GetAt(nIndex); }
    operator LPCWSTR() const { return m_pchData; }

    const CString& operator=(const CString& stringSrc);
    const CString& operator=(LPCWSTR psz);
    const CString& operator+=(const CString& string);
    const CString& operator+=(LPCWSTR psz);
    const CString& operator+=(WCHAR ch);
    friend CString operator+(const CString& string1, const CString& string2);
    friend CString operator+(const CString& string, LPCWSTR psz);
    friend CString operator+(LPCWSTR psz, const CString& string);

    int Compare(LPCWSTR psz) const { return wcscmp(m_pchData, psz); }
    int CompareNoCase(LPCWSTR psz) const { return _wcsicmp(m_pchData, psz); }

    CString Mid(int nFirst, int nCount) const;
    CString Mid(int nFirst) const;
    CString Left(int nCount) const;
    CString Right(int nCount) const;
    void MakeUpper();
    void MakeLower();
    int Find(WCHAR ch) const;
    int Find(LPCWSTR pszSub) const;
    void TrimLeft();
    void TrimRight();
    BSTR AllocSysString() const;

    LPWSTR GetBuffer(int nMinBufLength);
    void ReleaseBuffer(int nNewLength = -1);
    LPWSTR GetBufferSetLength(int nNewLength);

protected:
    LPWSTR m_pchData;

    CStringData* GetData() const;                                   // 76b8f34e (asserts m_pchData)
    void Init() { m_pchData = (LPWSTR)afxPchNil; }
    void AllocCopy(CString& dest, int nCopyLen, int nCopyIndex, int nExtraLen) const;
    void AllocBuffer(int nLen);                                     // 76b8f408
    void AssignCopy(int nSrcLen, LPCWSTR pszSrcData);               // 76b8f535
    void ConcatCopy(int nSrc1Len, LPCWSTR pszSrc1Data, int nSrc2Len, LPCWSTR pszSrc2Data);
    void ConcatInPlace(int nSrcLen, LPCWSTR pszSrcData);
    void CopyBeforeWrite();
    void AllocBeforeWrite(int nLen);                                // 76b8f4e4
    void Release();                                                 // 76b8f48c
    static void Release(CStringData* pData);
    static int SafeStrlen(LPCWSTR psz) { return psz == NULL ? 0 : lstrlenW(psz); }
};

inline bool operator==(const CString& s1, const CString& s2) { return s1.Compare(s2) == 0; }
inline bool operator==(const CString& s1, LPCWSTR s2) { return s1.Compare(s2) == 0; }
inline bool operator!=(const CString& s1, const CString& s2) { return s1.Compare(s2) != 0; }
inline bool operator!=(const CString& s1, LPCWSTR s2) { return s1.Compare(s2) != 0; }

#endif // _MFSCSTRING_H_
