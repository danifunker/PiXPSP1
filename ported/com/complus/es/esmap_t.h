//
// esmap_t.h: the hash map of the collections of tier 1 of COM+ Events (enum.cpp): txf's Map and
// EnumMap (com\ole32\com\txf\inc\map_t.h, enum_t.h, linkable.h, clinkable.h of the XP tree) in the
// variant es.dll of XP SP1 has: the bucket array is allocated on first use and the operations that
// allocate return an HRESULT (E_OUTOFMEMORY) instead of throwing, and grow allocates the new array
// before it frees the old one.
//
// Reconstructed from the x86 es.dll of the SP1 CD (Map<LPCWSTR, IUnknown*, HashWSTR>: 76b82a43
// HashWSTR::Hash, 76b82a74 HashWSTR::Equals, 76b82e7a find, 76b82ecf initBuckets, 76b82f08 the
// Assoc constructor, 76b82f2c grow (its primes at 76b9f090), 76b82fc1 the constructor, 76b82ff1
// contains, 76b83020 the Assoc destructor, 76b8303c map(d, R**), 76b83067 newAssoc, 76b830d3
// freeAssoc, 76b83243 the destructor, 76b83288 map(d, R*), 76b832b0 add, 76b83305 remove; EnumMap:
// vtables 76b72924 (Enum) and 76b7292c, 76b838e5 the destructor, 76b83906 reset, 76b8392c next).
// The text follows txf's map_t.h where the binary does the same. CLinkable::InsertBefore and Remove
// are out of line in es.dll (76b978f3, 76b97913, in the COM+ utility code it links); here they are
// clinkable.h's inline functions.
//

#ifndef _ESMAP_T_H_
#define _ESMAP_T_H_

// ---- enum_t.h ------------------------------------------------------------------------------------
class Enum {
public:
    virtual void reset() = 0;
    virtual BOOL next() = 0;
};

// ---- linkable.h, clinkable.h ---------------------------------------------------------------------
class CLinkable
{
public:
    CLinkable() { m_pNext = m_pPrev = this; }
    ~CLinkable() { Remove(); }

    BOOL IsLinked() { return (m_pNext != this); }
    CLinkable* Next() { return m_pNext; }
    CLinkable* Previous() { return m_pPrev; }

    void InsertAfter(CLinkable* that)
    {
        CLinkable* prev = that->m_pPrev;
        CLinkable* next = that->m_pNext;

        prev->m_pNext = next;
        next->m_pPrev = prev;

        next = this->m_pNext;

        this->m_pNext = that;
        that->m_pPrev = this;
        that->m_pNext = next;
        next->m_pPrev = that;
    }

    void InsertBefore(CLinkable* that)                                  // 76b978f3
    {
        CLinkable* prev = that->m_pPrev;
        CLinkable* next = that->m_pNext;

        prev->m_pNext = next;
        next->m_pPrev = prev;

        prev = this->m_pPrev;

        prev->m_pNext = that;
        that->m_pPrev = prev;
        that->m_pNext = this;
        this->m_pPrev = that;
    }

    void Remove()                                                       // 76b97913
    {
        CLinkable* prev = m_pPrev;
        CLinkable* next = m_pNext;

        prev->m_pNext = next;
        next->m_pPrev = prev;

        m_pPrev = m_pNext = this;
    }

private:
    CLinkable* m_pNext;
    CLinkable* m_pPrev;
};

class CListHeader : public CLinkable
{
public:
    CListHeader() {}
    ~CListHeader() {}

    BOOL IsEmpty() { return !IsLinked(); }
    CLinkable* First() { return Next(); }
    CLinkable* Last() { return Previous(); }
    void InsertFirst(CLinkable* other) { InsertAfter(other); }
    void InsertLast(CLinkable* other) { InsertBefore(other); }
};

// ---- map_t.h -------------------------------------------------------------------------------------
typedef unsigned long HASH;

class HashWSTR {
public:
    static HASH Hash(const WCHAR* pwc)                                  // 76b82a43
    {
        unsigned long hash = 0x01234567;
        while (*pwc) hash = (hash << 5) + (hash >> 27) + *pwc++;
        return hash;
    }
    static BOOL Equals(const WCHAR* pwc1, const WCHAR* pwc2)            // 76b82a74
    {
        if (pwc1 == pwc2) return TRUE;
        if (!pwc1 || !pwc2) return FALSE;
        while (*pwc1 == *pwc2) {
            if (*pwc1 == 0) return TRUE;
            pwc1++, pwc2++;
        }
        return FALSE;
    }
};

template <class D, class R, class H> class EnumMap;

template <class D, class R, class H>
class Map {
public:
    Map(unsigned cBucketsInitial = 17);
    ~Map();

    BOOL map(const D& d, R* pr) const;
    BOOL map(const D& d, R** ppr) const;
    BOOL contains(const D& d, D* pd = NULL) const;
    HRESULT add(const D& d, const R& r);
    void remove(const D& d);
    unsigned count() const { return m_cPresent; }

private:
    class Assoc : private CLinkable {
    private:
        Assoc* m_pAssocNext;
        long m_lcUse;
        D m_d;
        R m_r;

        Assoc(const D& d, const R& r) : m_pAssocNext(NULL), m_lcUse(0), m_d(d), m_r(r) {}  // 76b82f08
        BOOL isPresent() const { return m_lcUse < 0; }
        void setPresent() { m_lcUse |= 0x80000000; }
        void clearPresent() { m_lcUse &= 0x7FFFFFFF; }
        void* operator new(size_t n, Assoc* p) { return p; }
        void* operator new(size_t n) { return ::operator new(n); }
        void operator delete(void* p) { ::operator delete(p); }
        friend class Map<D,R,H>;
        friend class EnumMap<D,R,H>;
    };

    Assoc** m_rgpAssoc;
    unsigned m_cAssoc;
    unsigned m_cPresent;
    Assoc* m_pAssocFree;
    CListHeader m_listInUse;

    HRESULT initBuckets();
    BOOL find(const D& d, Assoc*** pppAssoc) const;
    HRESULT grow();
    HRESULT newAssoc(const D& d, const R& r, Assoc** ppAssoc);
    void addRefAssoc(Assoc* pAssoc) { pAssoc->m_lcUse++; }
    void releaseAssoc(Assoc* pAssoc) { if (--pAssoc->m_lcUse == 0) freeAssoc(pAssoc); }
    void freeAssoc(Assoc* pAssoc);

    friend class EnumMap<D,R,H>;
};

// 76b82fc1
template <class D, class R, class H> inline
Map<D,R,H>::Map(unsigned cBucketsInitial)
:
    m_rgpAssoc(NULL),
    m_cAssoc(cBucketsInitial > 0 ? cBucketsInitial : 17),
    m_cPresent(0),
    m_pAssocFree(NULL)
{
    initBuckets();
}

// 76b83243
template <class D, class R, class H> inline
Map<D,R,H>::~Map() {
    Assoc* pAssoc;

    while (!m_listInUse.IsEmpty()) {
        pAssoc = (Assoc*)m_listInUse.First();
        delete pAssoc;
    }

    while (m_pAssocFree != NULL) {
        pAssoc = m_pAssocFree;
        m_pAssocFree = pAssoc->m_pAssocNext;
        operator delete(pAssoc);
    }

    operator delete(m_rgpAssoc);
}

// 76b82ecf: the buckets, allocated on first use
template <class D, class R, class H> inline
HRESULT Map<D,R,H>::initBuckets() {
    if (m_rgpAssoc == NULL) {
        m_rgpAssoc = (Assoc**)operator new(sizeof(Assoc*) * m_cAssoc);
        if (m_rgpAssoc == NULL)
            return E_OUTOFMEMORY;
        for (unsigned i = 0; i < m_cAssoc; i++)
            m_rgpAssoc[i] = NULL;
    }
    return S_OK;
}

// 76b83288
template <class D, class R, class H> inline
BOOL Map<D,R,H>::map(const D& d, R* pr) const {
    R* pr2;
    if (map(d, &pr2)) {
        *pr = *pr2;
        return TRUE;
    }
    return FALSE;
}

// 76b8303c
template <class D, class R, class H> inline
BOOL Map<D,R,H>::map(const D& d, R** ppr) const {
    Assoc** ppAssoc;
    if (find(d, &ppAssoc)) {
        *ppr = &(*ppAssoc)->m_r;
        return TRUE;
    }
    return FALSE;
}

// 76b82ff1
template <class D, class R, class H> inline
BOOL Map<D,R,H>::contains(const D& d, D* pd) const {
    Assoc** ppAssoc;
    if (find(d, &ppAssoc)) {
        if (pd) *pd = (*ppAssoc)->m_d;
        return TRUE;
    }
    return FALSE;
}

// 76b832b0
template <class D, class R, class H> inline
HRESULT Map<D,R,H>::add(const D& d, const R& r) {
    Assoc** ppAssoc;
    HRESULT hr = initBuckets();
    if (FAILED(hr))
        return hr;
    if (find(d, &ppAssoc)) {
        // some mapping d->r2 already exists, replace with d->r
        (*ppAssoc)->m_d = d;
        (*ppAssoc)->m_r = r;
    } else {
        hr = newAssoc(d, r, ppAssoc);
    }
    return hr;
}

// 76b83305
template <class D, class R, class H> inline
void Map<D,R,H>::remove(const D& d) {
    Assoc** ppAssoc;
    Assoc* pAssoc;
    if (find(d, &ppAssoc)) {
        pAssoc = *ppAssoc;
        *ppAssoc = pAssoc->m_pAssocNext;

        pAssoc->clearPresent();
        if (pAssoc->m_lcUse == 0)
            freeAssoc(pAssoc);

        m_cPresent--;
    }
}

// 76b82e7a
template <class D, class R, class H> inline
BOOL Map<D,R,H>::find(const D& d, Assoc*** pppAssoc) const {
    if (m_rgpAssoc == NULL)
        return FALSE;

    unsigned h = H::Hash(d) % m_cAssoc;

    *pppAssoc = &m_rgpAssoc[h];
    for (;;) {
        if (**pppAssoc == NULL)
            return FALSE;
        else if (H::Equals((**pppAssoc)->m_d, d))
            return TRUE;
        else
            *pppAssoc = &(**pppAssoc)->m_pAssocNext;
    }
}

// 76b82f2c
template <class D, class R, class H> inline
HRESULT Map<D,R,H>::grow() {
    CLinkable* pLinkable;
    Assoc* pAssoc;
    Assoc** ppAssoc;
    Assoc** rgpAssocNew;
    unsigned i;

    static unsigned int rgprime[] = { 17, 37, 79, 163, 331, 673, 1361, 2729, 5471, 10949,
        21911, 43853, 87719, 175447, 350899, 701819, 1403641, 2807303, 5614657, 11229331,
        22458671, 44917381, 89834777, 179669557, 359339171, 718678369, 1437356741, 2874713497 };

    for (i = 0; m_cPresent >= rgprime[i]; i++) /*nothing*/ ;
    rgpAssocNew = (Assoc**)operator new(sizeof(Assoc*) * rgprime[i]);
    if (rgpAssocNew == NULL)
        return E_OUTOFMEMORY;

    operator delete(m_rgpAssoc);
    m_rgpAssoc = rgpAssocNew;
    m_cAssoc = rgprime[i];
    for (i = 0; i < m_cAssoc; i++)
        m_rgpAssoc[i] = NULL;

    pLinkable = m_listInUse.First();
    while (pLinkable != &m_listInUse) {
        pAssoc = (Assoc*)pLinkable;
        if (pAssoc->isPresent()) {
            find(pAssoc->m_d, &ppAssoc);
            pAssoc->m_pAssocNext = *ppAssoc;
            *ppAssoc = pAssoc;
        }
        pLinkable = pLinkable->Next();
    }
    return S_OK;
}

// 76b83067
template <class D, class R, class H> inline
HRESULT Map<D,R,H>::newAssoc(const D& d, const R& r, Assoc** ppAssoc) {
    Assoc* pAssoc;
    HRESULT hr = S_OK;

    if (m_pAssocFree == NULL) {
        pAssoc = (Assoc*)operator new(sizeof(Assoc));
        if (pAssoc == NULL)
            return E_OUTOFMEMORY;
    } else {
        pAssoc = m_pAssocFree;
        m_pAssocFree = pAssoc->m_pAssocNext;
    }

    new(pAssoc) Assoc(d, r);
    pAssoc->setPresent();
    pAssoc->m_pAssocNext = *ppAssoc;
    *ppAssoc = pAssoc;
    m_listInUse.InsertLast(pAssoc);
    if (++m_cPresent > m_cAssoc)
        hr = grow();
    return hr;
}

// 76b830d3
template <class D, class R, class H> inline
void Map<D,R,H>::freeAssoc(Assoc* pAssoc) {
    pAssoc->~Assoc();
    pAssoc->m_pAssocNext = m_pAssocFree;
    m_pAssocFree = pAssoc;
}

// ---- EnumMap ---------------------------------------------------------------------------------------
template <class D, class R, class H>
class EnumMap : public Enum {
public:
    EnumMap(const Map<D,R,H>& map) {
        m_pmap = const_cast<Map<D,R,H>*>(&map);
        m_pLinkable = &m_pmap->m_listInUse;
    }
    ~EnumMap();                                                         // 76b838e5

    void reset();                                                       // 76b83906
    BOOL next();                                                        // 76b8392c
    void get(D* pd, R* pr) const {
        Assoc* pAssoc = (Assoc*)m_pLinkable;
        *pd = pAssoc->m_d;
        *pr = pAssoc->m_r;
    }

private:
    typedef typename Map<D,R,H>::Assoc Assoc;

    Map<D,R,H>* m_pmap;
    CLinkable* m_pLinkable;
};

template <class D, class R, class H> inline
EnumMap<D,R,H>::~EnumMap() {
    if (m_pLinkable != &m_pmap->m_listInUse)
        m_pmap->releaseAssoc((Assoc*)m_pLinkable);
}

template <class D, class R, class H> inline
void EnumMap<D,R,H>::reset() {
    if (m_pLinkable != &m_pmap->m_listInUse)
        m_pmap->releaseAssoc((Assoc*)m_pLinkable);
    m_pLinkable = &m_pmap->m_listInUse;
}

template <class D, class R, class H> inline
BOOL EnumMap<D,R,H>::next() {
    CLinkable* pLink2 = m_pLinkable->Next();
    Assoc* pAssoc;

    if (m_pLinkable != &m_pmap->m_listInUse)
        m_pmap->releaseAssoc((Assoc*)m_pLinkable);

    for (;;) {
        if (pLink2 == &m_pmap->m_listInUse) {
            m_pLinkable = pLink2;
            return FALSE;
        }
        pAssoc = (Assoc*)pLink2;
        if (pAssoc->isPresent()) {
            m_pmap->addRefAssoc(pAssoc);
            m_pLinkable = pLink2;
            return TRUE;
        }
        pLink2 = pLink2->Next();
    }
}

#endif // _ESMAP_T_H_
