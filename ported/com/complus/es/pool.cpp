//
// pool.cpp: the memory pool of the query engine of COM+ Events (queryengine\pool.cpp of the
// original tree; see pool.h).
//
// Reconstructed from es.dll of XP SP1 (76b8b363-76b8b4ce; no tree has the source).
//

#include "es.h"
#include "pool.h"

// 76b8b363
CPoolBlock::CPoolBlock(ULONG cb, CPoolBlock* pNext)
{
    m_pbBase = (BYTE*)malloc(cb);
    m_pbNext = m_pbBase;
    m_cbLeft = cb;
    m_pNext = pNext;
    ES_CHECK_ALLOC(m_pbBase, ES_CAT_TIER1);
}

// 76b8b3a0
void* CPoolBlock::Alloc(ULONG cb)
{
    if (cb > m_cbLeft)
        return NULL;
    m_cbLeft -= cb;
    BYTE* pb = m_pbNext;
    m_pbNext = pb + cb;
    return pb;
}

// 76b8b3bf
CPool::CPool(ULONG cbBlock)
{
    m_cbBlock = cbBlock;
    m_pBlock = new CPoolBlock(cbBlock, NULL);
    ES_CHECK_ALLOC(m_pBlock, ES_CAT_TIER1);
}

// 76b8b4aa
CPool::~CPool()
{
    while (m_pBlock != NULL)
    {
        CPoolBlock* pNext = m_pBlock->m_pNext;
        delete m_pBlock;
        m_pBlock = pNext;
    }
}

// 76b8b424
void* CPool::Alloc(ULONG cb)
{
    cb = (cb + 7) & ~7;

    void* pv = m_pBlock->Alloc(cb);
    if (pv == NULL)
    {
        if (cb > m_cbBlock)
            m_cbBlock = cb * 2;
        m_pBlock = new CPoolBlock(m_cbBlock, m_pBlock);
        ES_CHECK_ALLOC(m_pBlock, ES_CAT_TIER1);
        pv = m_pBlock->Alloc(cb);
        ES_CHECK_ALLOC(pv, ES_CAT_TIER1);
    }
    return pv;
}
