//
// row.h: a row of a table of the registry store of COM+ Events (tier3\regdb\row.cpp of the original
// tree): one subkey of the table's key, one registry value per field.
//
// Reconstructed from es.dll of XP SP1 (76b9b004-76b9bf52, vtable 76b7cea0; no tree has the source).
//

#ifndef _ROW_H_
#define _ROW_H_

#include "table.h"

class CRow : public IRegRow
{
public:
    CRow(CTable* pTable, HKEY hkey, LPWSTR pszKey, BOOL fCreated, BOOL fVolatile);  // 76b9b979
    ~CRow();                                                                        // 76b9ba1f
    // a row of the key hkey (named pszKey) of the table; the row takes hkey
    static HRESULT Create(CTable* pTable, HKEY hkey, LPCWSTR pszKey, BOOL fCreated,
                          BOOL fVolatile, CRow** ppRow);                            // 76b9ba64
    // the row of an existing subkey / of a subkey created when missing
    static HRESULT OpenKey(CTable* pTable, LPCWSTR pszKey, CRow** ppRow);           // 76b9bab9
    static HRESULT CreateKey(CTable* pTable, LPCWSTR pszKey, BOOL fVolatile,
                             CRow** ppRow);                                         // 76b9bb1f

    STDMETHOD(QueryInterface)(REFIID riid, void** ppv);                              // 76b9b168
    STDMETHOD_(ULONG, AddRef)();                                                     // 76b9b1bb
    STDMETHOD_(ULONG, Release)();                                                    // 76b9be4e
    STDMETHOD(GetValue)(ULONG iField, PROPVARIANT* pvar);                            // 76b9bbbc
    STDMETHOD(SetValue)(ULONG iField, PROPVARIANT* pvar);                            // 76b9bbfa
    STDMETHOD(GetPropertyBag)(LPCWSTR pszSubKey, PROPVARIANT* pvarNames,
                              PROPVARIANT* pvarValues);                             // 76b9bc31
    STDMETHOD(SetPropertyBag)(LPCWSTR pszSubKey, PROPVARIANT* pvarNames,
                              PROPVARIANT* pvarValues);                             // 76b9bd78
    STDMETHOD(Match)(LPCWSTR pszCriteria, int* pErrorIndex);                         // 76b9bec7
    STDMETHOD(GetKey)(LPWSTR* ppszKey);                                              // 76b9b211
    STDMETHOD(Activate)();                                                           // 76b9b241
    STDMETHOD(Deactivate)();                                                         // 76b9b27e
    STDMETHOD(MarkDeleted)();                                                        // 76b9b2b5
    STDMETHOD(LockRead)();                                                           // 76b9b2c8
    STDMETHOD(UnlockRead)();                                                         // 76b9b2d9
    STDMETHOD(LockWrite)();                                                          // 76b9b2ea
    STDMETHOD(UnlockWrite)();                                                        // 76b9b2fb
    STDMETHOD(Clear)(BOOL fSubKeys);                                                 // 76b9b30c
    STDMETHOD_(BOOL, IsActivated)();                                                 // 76b9b3c8

    // for the table and the query engine
    BOOL IsDeleted() { return m_cDeleted > 0; }                                     // 76b9affb
    void Undelete() { InterlockedDecrement(&m_cDeleted); }                          // 76b9aff0
    // S_OK when the row satisfies all the terms (field op value), S_FALSE when not
    HRESULT EvaluateTerms(ULONG cTerms, QUERY_TERM* pTerms);                        // 76b9b004
    LPCWSTR GetKeyName() { return m_pszKey; }
    HKEY GetHKey() { return m_hkey; }

private:
    HKEY m_hkey;                            // +04
    CTable* m_pTable;                       // +08 (a reference)
    LPWSTR m_pszKey;                        // +0c
    LONG m_cRef;                            // +10 (under the table's lock)
    LONG m_cDeleted;                        // +14 MarkDeleted calls (the key goes with the row)
    UTSemReadWrite m_rwlock;                // +18
    BYTE m_fCreated;                        // +28 created by CreateRow, not activated since
    BYTE m_fVolatile;                       // +29 its key is volatile (a transient subscription)
};

// The field values in the registry (a field's type decides the value's)
HRESULT RegDBReadValue(HKEY hkey, const ES_FIELD* pField, PROPVARIANT* pvar);       // 76b9b50b
HRESULT RegDBWriteValue(HKEY hkey, const ES_FIELD* pField, PROPVARIANT* pvar);      // 76b9b3d7

#endif // _ROW_H_
