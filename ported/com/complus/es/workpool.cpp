//
// workpool.cpp: the work pool of tier 1 of COM+ Events (tier1\workpool.cpp of the original tree;
// see workpool.h).
//
// Reconstructed from es.dll of XP SP1 (76b896df; no tree has the source).
//

#include "es.h"
#include "utilities.h"
#include "workpool.h"

// txf's WORK_QUEUE_TYPE (com\ole32\com\txf\inc\threadpool.h)
#define ES_DELAYED_WORK_QUEUE   1

// 76b896df. The binary does not look at whether the item was queued.
HRESULT QueueToWorkPool(IUnknown* punk)
{
    if (punk == NULL)
        return E_INVALIDARG;

    CUnknownWorker* pWorker = new CUnknownWorker(punk);
    ES_CHECK_ALLOC(pWorker, ES_CAT_AGENT);
    EsQueueToWorkerQueue(pWorker, ES_DELAYED_WORK_QUEUE);
    return S_OK;
}
