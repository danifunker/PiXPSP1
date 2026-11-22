//
// safegmap.cpp: CSafeGuidToInterfaceMap, the GUID to interface hash table of COM+
// (svcutil\safegmap.cpp of the COM+ tree, which no tree has). Written after the x86 XP SP1
// binaries (the copy in colbact.dll) and the symbols and types of the published svcutil.lib
// (Map<GUID, IUnknown *, HashGUID, CFailFastingAllocator>): the hash of a GUID is its first DWORD;
// the table grows through the primes of rgprime when it holds more entries than buckets.
//

#include <windows.h>
#include <objbase.h>
#include "svcmem.h"
#include <new.h>
#include "safegmap.h"

static const UINT rgprime[] = {
    17, 37, 79, 163, 331, 673, 1361, 2729, 5471, 10949, 21911, 43853, 87719, 175447, 350899, 701819,
    1403641, 2807303, 5614657, 11229331, 22458671, 44917381, 89834777, 179669557, 359339171, 718678369,
    1437356741, 2874713497U
};

#define ASSOC_PRESENT   0x80000000

CSafeGuidToInterfaceMap::CSafeGuidToInterfaceMap(ULONG cBuckets)
    : m_sem(500)
{
    m_rgpassoc = NULL;
    m_cBuckets = cBuckets != 0 ? cBuckets : 17;
    m_cAssoc = 0;
    m_pAssocFree = NULL;
    allocAssocIfNecessary();
}

CSafeGuidToInterfaceMap::~CSafeGuidToInterfaceMap()
{
    while (!m_list.IsEmpty()) {
        Assoc *passoc = (Assoc *)m_list.First();
        passoc->~Assoc();
        CoTaskMemFree(passoc);
    }

    while (m_pAssocFree != NULL) {
        Assoc *passoc = m_pAssocFree;
        m_pAssocFree = passoc->m_pNext;
        CoTaskMemFree(passoc);
    }

    CoTaskMemFree(m_rgpassoc);
}

HRESULT CSafeGuidToInterfaceMap::allocAssocIfNecessary()
{
    if (m_rgpassoc == NULL) {
        m_rgpassoc = (Assoc **)SafeMalloc(m_cBuckets * sizeof(Assoc *));
        if (m_rgpassoc == NULL) {
            return E_OUTOFMEMORY;
        }

        for (ULONG i = 0; i < m_cBuckets; i++) {
            m_rgpassoc[i] = NULL;
        }
    }

    return S_OK;
}

BOOL CSafeGuidToInterfaceMap::find(REFGUID key, Assoc ***pppassoc)
{
    if (m_rgpassoc == NULL) {
        return FALSE;
    }

    *pppassoc = &m_rgpassoc[key.Data1 % m_cBuckets];
    while (**pppassoc != NULL) {
        if (memcmp(&(**pppassoc)->m_key, &key, sizeof(GUID)) == 0) {
            return TRUE;
        }

        *pppassoc = &(**pppassoc)->m_pNext;
    }

    return FALSE;
}

BOOL CSafeGuidToInterfaceMap::map(REFGUID key, IUnknown **pvalue)
{
    Assoc **ppassoc;

    if (find(key, &ppassoc)) {
        *pvalue = (*ppassoc)->m_value;
        return TRUE;
    }

    return FALSE;
}

HRESULT CSafeGuidToInterfaceMap::grow()
{
    UINT i = 0;

    while (m_cAssoc >= rgprime[i]) {
        i++;
    }

    Assoc **rgpassoc = (Assoc **)SafeMalloc(rgprime[i] * sizeof(Assoc *));
    if (rgpassoc == NULL) {
        return E_OUTOFMEMORY;
    }

    CoTaskMemFree(m_rgpassoc);
    m_rgpassoc = rgpassoc;
    m_cBuckets = rgprime[i];
    for (ULONG j = 0; j < m_cBuckets; j++) {
        m_rgpassoc[j] = NULL;
    }

    for (CLinkable *p = m_list.First(); p != &m_list; p = p->Next()) {
        Assoc *passoc = (Assoc *)p;
        if (passoc->m_dwFlags & ASSOC_PRESENT) {
            Assoc **ppassoc;

            find(passoc->m_key, &ppassoc);
            passoc->m_pNext = *ppassoc;
            *ppassoc = passoc;
        }
    }

    return S_OK;
}

HRESULT CSafeGuidToInterfaceMap::newAssoc(REFGUID key, IUnknown *&value, Assoc **ppassoc)
{
    Assoc *passoc = m_pAssocFree;

    if (passoc == NULL) {
        passoc = (Assoc *)SafeMalloc(sizeof(Assoc));
        if (passoc == NULL) {
            return E_OUTOFMEMORY;
        }

    } else {
        m_pAssocFree = passoc->m_pNext;
    }

    new (passoc) CLinkable();
    passoc->m_pNext = NULL;
    passoc->m_dwFlags = 0;
    passoc->m_key = key;
    passoc->m_value = value;
    passoc->m_dwFlags |= ASSOC_PRESENT;
    passoc->m_pNext = *ppassoc;
    *ppassoc = passoc;
    m_list.InsertLast(passoc);
    m_cAssoc++;
    if (m_cAssoc > m_cBuckets) {
        return grow();
    }

    return S_OK;
}

HRESULT CSafeGuidToInterfaceMap::add(REFGUID key, IUnknown *&value)
{
    Assoc **ppassoc;
    HRESULT hr = allocAssocIfNecessary();

    if (FAILED(hr)) {
        return hr;
    }

    if (find(key, &ppassoc)) {
        (*ppassoc)->m_key = key;
        (*ppassoc)->m_value = value;
        return hr;
    }

    return newAssoc(key, value, ppassoc);
}

void CSafeGuidToInterfaceMap::freeAssoc(Assoc *passoc)
{
    passoc->Remove();
    passoc->m_pNext = m_pAssocFree;
    m_pAssocFree = passoc;
}

void CSafeGuidToInterfaceMap::remove(REFGUID key)
{
    Assoc **ppassoc;

    if (find(key, &ppassoc)) {
        Assoc *passoc = *ppassoc;

        *ppassoc = passoc->m_pNext;
        passoc->m_dwFlags &= ~ASSOC_PRESENT;
        if (passoc->m_dwFlags == 0) {
            freeAssoc(passoc);
        }

        m_cAssoc--;
    }
}

void CSafeGuidToInterfaceMap::Add(REFGUID guid, IUnknown *punk)
{
    CLock lock(&m_sem);

    add(guid, punk);
}

IUnknown *CSafeGuidToInterfaceMap::Lookup(REFGUID guid)
{
    CLock lock(&m_sem);
    IUnknown *punk;

    if (map(guid, &punk)) {
        punk->AddRef();
        return punk;
    }

    return NULL;
}

IUnknown *CSafeGuidToInterfaceMap::LookupOrCreate(REFGUID guid, PFN_CREATE pfnCreate, void *pv)
{
    CLock lock(&m_sem);
    IUnknown *punk;

    if (map(guid, &punk)) {
        punk->AddRef();
        return punk;
    }

    punk = pfnCreate(guid, pv);
    if (punk != NULL) {
        add(guid, punk);
    }

    return punk;
}

//
// The release of an object of the table: down to one without the lock; the last reference under
// the lock, which takes the object out of the table.
//

ULONG CSafeGuidToInterfaceMap::DecrementRefCount(REFGUID guid, LONG *pcRef)
{
    for (;;) {
        LONG cRef = *pcRef;

        if (cRef <= 1) {
            break;
        }

        if (InterlockedCompareExchange(pcRef, cRef - 1, cRef) == cRef) {
            return cRef - 1;
        }
    }

    CLock lock(&m_sem);
    LONG cRef = InterlockedDecrement(pcRef);
    if (cRef == 0) {
        remove(guid);
    }

    return cRef;
}
