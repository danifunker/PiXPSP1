//
// cstring.cpp: CString of COM+ Events (mfscstring.h): MFC's strcore.cpp (MFC 4.2) for Unicode only,
// the buffers on the COM task allocator, reference counts by InterlockedIncrement/Decrement, es.dll's
// assertions and fail fast on allocation failure. Written after es.dll of XP SP1 (shared\cstring.cpp
// of its tree: 76b8f34e ... 76b8f652); the functions es.dll inlines (mfscstring.h) are here too.
//

#include "es.h"

// the empty string: a CStringData with nRefs -1 (never freed) and a 0 length, then the L'\0'
static struct
{
    CStringData data;
    WCHAR ch;
} s_nil = { { -1, 0, 0 }, 0 };

CStringData* const afxDataNil = &s_nil.data;                    // 76b9fe98
const WCHAR* const afxPchNil = (const WCHAR*)(&s_nil.data + 1); // 76b9fe9c

// 76b8f34e
CStringData* CString::GetData() const
{
    ES_ASSERT(m_pchData != NULL, ES_CAT_TIER1);
    return ((CStringData*)m_pchData) - 1;
}

// 76b8f408
void CString::AllocBuffer(int nLen)
{
    ES_ASSERT(nLen >= 0, ES_CAT_TIER1);
    ES_ASSERT(nLen <= INT_MAX-1, ES_CAT_TIER1);   // the binary's text: "nLen <= 2147483647-1"

    if (nLen == 0)
        Init();
    else
    {
        CStringData* pData = (CStringData*)CoTaskMemAlloc(sizeof(CStringData) + (nLen + 1) * sizeof(WCHAR));
        ES_CHECK_ALLOC(pData, ES_CAT_TIER1);
        pData->nRefs = 1;
        pData->data()[nLen] = L'\0';
        pData->nDataLength = nLen;
        pData->nAllocLength = nLen;
        m_pchData = pData->data();
    }
}

// 76b8f48c
void CString::Release()
{
    if (GetData() != afxDataNil)
    {
        ES_ASSERT(GetData()->nRefs != 0, ES_CAT_TIER1);
        if (InterlockedDecrement(&GetData()->nRefs) <= 0)
            CoTaskMemFree(GetData());
        Init();
    }
}

void CString::Release(CStringData* pData)
{
    if (pData != afxDataNil)
    {
        ES_ASSERT(pData->nRefs != 0, ES_CAT_TIER1);
        if (InterlockedDecrement(&pData->nRefs) <= 0)
            CoTaskMemFree(pData);
    }
}

// 76b8f373 (the destructor)
CString::~CString()
{
    if (GetData() != afxDataNil)
    {
        if (InterlockedDecrement(&GetData()->nRefs) <= 0)
            CoTaskMemFree(GetData());
    }
}

void CString::Empty()
{
    if (GetData()->nDataLength == 0)
        return;
    if (GetData()->nRefs >= 0)
        Release();
    else
        *this = afxPchNil;
    ES_ASSERT(GetData()->nDataLength == 0, ES_CAT_TIER1);
}

void CString::CopyBeforeWrite()
{
    if (GetData()->nRefs > 1)
    {
        CStringData* pData = GetData();
        Release();
        AllocBuffer(pData->nDataLength);
        memcpy(m_pchData, pData->data(), (pData->nDataLength + 1) * sizeof(WCHAR));
    }
    ES_ASSERT(GetData()->nRefs <= 1, ES_CAT_TIER1);
}

// 76b8f4e4
void CString::AllocBeforeWrite(int nLen)
{
    if (GetData()->nRefs > 1 || nLen > GetData()->nAllocLength)
    {
        Release();
        AllocBuffer(nLen);
    }
    ES_ASSERT(GetData()->nRefs <= 1, ES_CAT_TIER1);
}

// 76b8f535
void CString::AssignCopy(int nSrcLen, LPCWSTR pszSrcData)
{
    AllocBeforeWrite(nSrcLen);
    memcpy(m_pchData, pszSrcData, nSrcLen * sizeof(WCHAR));
    GetData()->nDataLength = nSrcLen;
    m_pchData[nSrcLen] = L'\0';
}

void CString::AllocCopy(CString& dest, int nCopyLen, int nCopyIndex, int nExtraLen) const
{
    int nNewLen = nCopyLen + nExtraLen;
    if (nNewLen == 0)
        dest.Init();
    else
    {
        dest.AllocBuffer(nNewLen);
        memcpy(dest.m_pchData, m_pchData + nCopyIndex, nCopyLen * sizeof(WCHAR));
    }
}

CString::CString(const CString& stringSrc)
{
    ES_ASSERT(stringSrc.GetData()->nRefs != 0, ES_CAT_TIER1);
    if (stringSrc.GetData()->nRefs >= 0)
    {
        ES_ASSERT(stringSrc.GetData() != afxDataNil, ES_CAT_TIER1);
        m_pchData = stringSrc.m_pchData;
        InterlockedIncrement(&GetData()->nRefs);
    }
    else
    {
        Init();
        *this = stringSrc.m_pchData;
    }
}

CString::CString(LPCWSTR psz)
{
    Init();
    int nLen = SafeStrlen(psz);
    if (nLen != 0)
    {
        AllocBuffer(nLen);
        memcpy(m_pchData, psz, nLen * sizeof(WCHAR));
    }
}

CString::CString(LPCWSTR pch, int nLength)
{
    Init();
    if (nLength != 0)
    {
        AllocBuffer(nLength);
        memcpy(m_pchData, pch, nLength * sizeof(WCHAR));
    }
}

// 76b8f57e
const CString& CString::operator=(const CString& stringSrc)
{
    if (m_pchData != stringSrc.m_pchData)
    {
        if ((GetData()->nRefs < 0 && GetData() != afxDataNil) || stringSrc.GetData()->nRefs < 0)
        {
            // actual copy necessary since one of the strings is locked
            AssignCopy(stringSrc.GetData()->nDataLength, stringSrc.m_pchData);
        }
        else
        {
            // can just copy references around
            Release();
            ES_ASSERT(stringSrc.GetData() != afxDataNil, ES_CAT_TIER1);
            m_pchData = stringSrc.m_pchData;
            InterlockedIncrement(&GetData()->nRefs);
        }
    }
    return *this;
}

// 76b8f60b (a NULL string leaves the string as it is)
const CString& CString::operator=(LPCWSTR psz)
{
    if (psz != NULL)
        AssignCopy(lstrlenW(psz), psz);
    return *this;
}

void CString::ConcatCopy(int nSrc1Len, LPCWSTR pszSrc1Data, int nSrc2Len, LPCWSTR pszSrc2Data)
{
    int nNewLen = nSrc1Len + nSrc2Len;
    if (nNewLen != 0)
    {
        AllocBuffer(nNewLen);
        memcpy(m_pchData, pszSrc1Data, nSrc1Len * sizeof(WCHAR));
        memcpy(m_pchData + nSrc1Len, pszSrc2Data, nSrc2Len * sizeof(WCHAR));
    }
}

CString operator+(const CString& string1, const CString& string2)
{
    CString s;
    s.ConcatCopy(string1.GetData()->nDataLength, string1.m_pchData,
                 string2.GetData()->nDataLength, string2.m_pchData);
    return s;
}

CString operator+(const CString& string, LPCWSTR psz)
{
    CString s;
    s.ConcatCopy(string.GetData()->nDataLength, string.m_pchData, CString::SafeStrlen(psz), psz);
    return s;
}

CString operator+(LPCWSTR psz, const CString& string)
{
    CString s;
    s.ConcatCopy(CString::SafeStrlen(psz), psz, string.GetData()->nDataLength, string.m_pchData);
    return s;
}

void CString::ConcatInPlace(int nSrcLen, LPCWSTR pszSrcData)
{
    if (nSrcLen == 0)
        return;
    if (GetData()->nRefs > 1 || GetData()->nDataLength + nSrcLen > GetData()->nAllocLength)
    {
        CStringData* pOldData = GetData();
        ConcatCopy(GetData()->nDataLength, m_pchData, nSrcLen, pszSrcData);
        ES_ASSERT(pOldData != NULL, ES_CAT_TIER1);
        CString::Release(pOldData);
    }
    else
    {
        memcpy(m_pchData + GetData()->nDataLength, pszSrcData, nSrcLen * sizeof(WCHAR));
        GetData()->nDataLength += nSrcLen;
        ES_ASSERT(GetData()->nDataLength <= GetData()->nAllocLength, ES_CAT_TIER1);
        m_pchData[GetData()->nDataLength] = L'\0';
    }
}

const CString& CString::operator+=(LPCWSTR psz)
{
    ConcatInPlace(SafeStrlen(psz), psz);
    return *this;
}

const CString& CString::operator+=(WCHAR ch)
{
    ConcatInPlace(1, &ch);
    return *this;
}

const CString& CString::operator+=(const CString& string)
{
    ConcatInPlace(string.GetData()->nDataLength, string.m_pchData);
    return *this;
}

WCHAR CString::GetAt(int nIndex) const
{
    ES_ASSERT(nIndex >= 0, ES_CAT_TIER1);
    ES_ASSERT(nIndex < GetData()->nDataLength, ES_CAT_TIER1);
    return m_pchData[nIndex];
}

LPWSTR CString::GetBuffer(int nMinBufLength)
{
    ES_ASSERT(nMinBufLength >= 0, ES_CAT_TIER1);
    if (GetData()->nRefs > 1 || nMinBufLength > GetData()->nAllocLength)
    {
        CStringData* pOldData = GetData();
        int nOldLen = GetData()->nDataLength;
        if (nMinBufLength < nOldLen)
            nMinBufLength = nOldLen;
        AllocBuffer(nMinBufLength);
        memcpy(m_pchData, pOldData->data(), (nOldLen + 1) * sizeof(WCHAR));
        GetData()->nDataLength = nOldLen;
        CString::Release(pOldData);
    }
    ES_ASSERT(GetData()->nRefs <= 1, ES_CAT_TIER1);
    ES_ASSERT(m_pchData != NULL, ES_CAT_TIER1);
    return m_pchData;
}

void CString::ReleaseBuffer(int nNewLength)
{
    CopyBeforeWrite();
    if (nNewLength == -1)
        nNewLength = lstrlenW(m_pchData);
    ES_ASSERT(nNewLength <= GetData()->nAllocLength, ES_CAT_TIER1);
    GetData()->nDataLength = nNewLength;
    m_pchData[nNewLength] = L'\0';
}

LPWSTR CString::GetBufferSetLength(int nNewLength)
{
    ES_ASSERT(nNewLength >= 0, ES_CAT_TIER1);
    GetBuffer(nNewLength);
    GetData()->nDataLength = nNewLength;
    m_pchData[nNewLength] = L'\0';
    return m_pchData;
}

CString CString::Mid(int nFirst) const
{
    return Mid(nFirst, GetData()->nDataLength - nFirst);
}

CString CString::Mid(int nFirst, int nCount) const
{
    if (nFirst < 0)
        nFirst = 0;
    if (nCount < 0)
        nCount = 0;
    if (nFirst + nCount > GetData()->nDataLength)
        nCount = GetData()->nDataLength - nFirst;
    if (nFirst > GetData()->nDataLength)
        nCount = 0;
    if (nFirst == 0 && nFirst + nCount == GetData()->nDataLength)
        return *this;
    CString dest;
    AllocCopy(dest, nCount, nFirst, 0);
    return dest;
}

CString CString::Right(int nCount) const
{
    if (nCount < 0)
        nCount = 0;
    if (nCount >= GetData()->nDataLength)
        return *this;
    CString dest;
    AllocCopy(dest, nCount, GetData()->nDataLength - nCount, 0);
    return dest;
}

CString CString::Left(int nCount) const
{
    if (nCount < 0)
        nCount = 0;
    if (nCount >= GetData()->nDataLength)
        return *this;
    CString dest;
    AllocCopy(dest, nCount, 0, 0);
    return dest;
}

void CString::MakeUpper()
{
    CopyBeforeWrite();
    _wcsupr(m_pchData);
}

void CString::MakeLower()
{
    CopyBeforeWrite();
    _wcslwr(m_pchData);
}

int CString::Find(WCHAR ch) const
{
    LPCWSTR psz = wcschr(m_pchData, ch);
    return psz == NULL ? -1 : (int)(psz - m_pchData);
}

int CString::Find(LPCWSTR pszSub) const
{
    LPCWSTR psz = wcsstr(m_pchData, pszSub);
    return psz == NULL ? -1 : (int)(psz - m_pchData);
}

void CString::TrimRight()
{
    CopyBeforeWrite();
    LPWSTR psz = m_pchData;
    LPWSTR pszLast = NULL;
    while (*psz != L'\0')
    {
        if (iswspace(*psz))
        {
            if (pszLast == NULL)
                pszLast = psz;
        }
        else
            pszLast = NULL;
        psz++;
    }
    if (pszLast != NULL)
    {
        *pszLast = L'\0';
        GetData()->nDataLength = (int)(pszLast - m_pchData);
    }
}

void CString::TrimLeft()
{
    CopyBeforeWrite();
    LPCWSTR psz = m_pchData;
    while (iswspace(*psz))
        psz++;
    int nDataLength = GetData()->nDataLength - (int)(psz - m_pchData);
    memmove(m_pchData, psz, (nDataLength + 1) * sizeof(WCHAR));
    GetData()->nDataLength = nDataLength;
}

BSTR CString::AllocSysString() const
{
    BSTR bstr = SysAllocStringLen(m_pchData, GetData()->nDataLength);
    ES_CHECK_ALLOC(bstr, ES_CAT_TIER1);
    return bstr;
}

// 76b8f3de: MFC's hash of a string (key * 33 + character)
template<> UINT HashKey<LPCWSTR>(LPCWSTR key)
{
    UINT nHash = 0;
    while (*key)
        nHash = (nHash << 5) + nHash + *key++;
    return nHash;
}

// 76b8f3a5
template<> void ConstructElements<CString>(CString* pElements, INT_PTR nCount)
{
    for (; nCount--; ++pElements)
        memcpy(pElements, &afxPchNil, sizeof(*pElements));
}

// 76b8f632
template<> void DestructElements<CString>(CString* pElements, INT_PTR nCount)
{
    for (; nCount--; ++pElements)
        pElements->~CString();
}
