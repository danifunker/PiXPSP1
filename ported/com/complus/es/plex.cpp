//
// plex.cpp: the blocks of the collection templates (mfstempl.h), MFC's CPlex (plex.cpp of MFC 4.2) on
// the COM task allocator with es.dll's checks (shared\plex.cpp of es.dll's tree: 76b8cc4c Create,
// 76b8cca6 FreeDataChain).
//

#include "es.h"

// 76b8cc4c
CPlex* PASCAL CPlex::Create(CPlex*& pHead, UINT nMax, UINT cbElement)
{
    ES_ASSERT(nMax > 0 && cbElement > 0, ES_CAT_TIER1);
    CPlex* p = (CPlex*)CoTaskMemAlloc(sizeof(CPlex) + nMax * cbElement);
    ES_CHECK_ALLOC(p, ES_CAT_TIER1);
    p->pNext = pHead;
    pHead = p;  // change head (adds in reverse order for simplicity)
    return p;
}

// 76b8cca6
void CPlex::FreeDataChain()     // free this one and links
{
    CPlex* p = this;
    while (p != NULL)
    {
        CPlex* pNext = p->pNext;
        CoTaskMemFree(p);
        p = pNext;
    }
}
