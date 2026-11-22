//
// safegmap.h: CSafeGuidToInterfaceMap, a hash table from GUIDs to interface pointers under a
// critical section (svcutil\safegmap.cpp of the COM+ tree, which no tree has; written after the x86
// XP SP1 binaries and the symbols and types of the published svcutil.lib). The table holds no
// reference of its own: an object removes itself when its count falls to zero
// (DecrementRefCount).
//

#ifndef _SAFEGMAP_H_
#define _SAFEGMAP_H_

#include <objbase.h>
#include "utsem.h"

class CLinkable
{
public:
    CLinkable()             { m_pNext = this; m_pPrev = this; }
    ~CLinkable()            { Remove(); }
    void Remove()           { m_pPrev->m_pNext = m_pNext; m_pNext->m_pPrev = m_pPrev; m_pNext = this; m_pPrev = this; }
    void InsertAfter(CLinkable *p)
    {
        Remove();
        m_pNext = p->m_pNext;
        m_pPrev = p;
        p->m_pNext->m_pPrev = this;
        p->m_pNext = this;
    }
    void InsertBefore(CLinkable *p)
    {
        Remove();
        m_pPrev = p->m_pPrev;
        m_pNext = p;
        p->m_pPrev->m_pNext = this;
        p->m_pPrev = this;
    }
    CLinkable *Next()       { return m_pNext; }

    CLinkable *m_pNext;
    CLinkable *m_pPrev;
};

class CListHeader : public CLinkable
{
public:
    CLinkable *First()                  { return m_pNext; }
    BOOL IsEmpty()                      { return m_pNext == this; }
    void InsertFirst(CLinkable *p)      { p->InsertAfter(this); }
    void InsertLast(CLinkable *p)       { p->InsertBefore(this); }
};

class CSafeGuidToInterfaceMap
{
public:
    typedef IUnknown *(__stdcall *PFN_CREATE)(REFGUID guid, void *pv);

    CSafeGuidToInterfaceMap(ULONG cBuckets);
    virtual ~CSafeGuidToInterfaceMap();
    virtual void Add(REFGUID guid, IUnknown *punk);
    virtual IUnknown *Lookup(REFGUID guid);
    virtual IUnknown *LookupOrCreate(REFGUID guid, PFN_CREATE pfnCreate, void *pv);
    virtual ULONG DecrementRefCount(REFGUID guid, LONG *pcRef);

private:
    struct Assoc : public CLinkable
    {
        Assoc *m_pNext;
        ULONG m_dwFlags;            // the high bit: present in the table
        GUID m_key;
        IUnknown *m_value;
    };

    BOOL find(REFGUID key, Assoc ***pppassoc);
    BOOL map(REFGUID key, IUnknown **pvalue);
    HRESULT allocAssocIfNecessary();
    HRESULT add(REFGUID key, IUnknown *&value);
    HRESULT newAssoc(REFGUID key, IUnknown *&value, Assoc **ppassoc);
    void remove(REFGUID key);
    void freeAssoc(Assoc *passoc);
    HRESULT grow();

    Assoc **m_rgpassoc;
    ULONG m_cBuckets;
    ULONG m_cAssoc;
    Assoc *m_pAssocFree;
    CListHeader m_list;
    CSemExclusive m_sem;
};

#endif
