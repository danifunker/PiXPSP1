//
// workpool.h: the work pool of tier 1 of COM+ Events (tier1\workpool.cpp of the original tree): the
// firing agent's parallel firing runs each subscription as a work item on txf's delayed worker
// queue (workerqueue.cpp).
//
// Reconstructed from es.dll of XP SP1 (76b896df; no tree has the source).
//

#ifndef _WORKPOOL_H_
#define _WORKPOOL_H_

// Queues the work of punk: on a worker thread, its first method after IUnknown's (utilities.h's
// CUnknownWorker calls it, then releases punk). E_INVALIDARG for NULL; else S_OK.
HRESULT QueueToWorkPool(IUnknown* punk);                                            // 76b896df

#endif // _WORKPOOL_H_
