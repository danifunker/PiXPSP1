//
// utilities.h: the helpers of the tier 1 objects of COM+ Events (tier1\utilities.cpp of the original
// tree, es.dll of XP SP1 76b894b5-76b896df): the BSTR and PROPVARIANT field helpers the event class
// and subscription objects use, the out-parameter guard every method calls first, and the work item
// the work pool of tier 1 (workpool.cpp) queues to txf's worker queue.
//
// Reconstructed from the x86 es.dll of the SP1 CD; no tree has the source.
//

#ifndef _UTILITIES_H_
#define _UTILITIES_H_

// 76b89654: the guard of an out parameter: *p = 0, and an exception of a bad pointer becomes es.dll's
// own (EsRaisePointerException, which the method's ES_CATCH turns into E_POINTER). One function in
// the binary for every type (the linker folded the instances).
template <class T>
void InitOutParam(T* p)
{
    __try {
        *p = 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        EsRaisePointerException();
    }
}

// 76b894b5: *pbstr = a copy of psz (S_OK), or NULL when psz is NULL (S_FALSE); fails fast when out of
// memory. The getters return the field this way; the setters store their argument with it.
HRESULT AllocBstr(BSTR* pbstr, LPCWSTR psz);

// 76b894f4: the field (VT_BSTR) gets a new GUID, as a string ("{...}")
void InitFieldNewGuid(PROPVARIANT* pvar);
// 76b8956c: the field (VT_BSTR) gets GUID_NULL, as a string
void InitFieldNullGuid(PROPVARIANT* pvar);
// 76b895d7: the field (VT_BSTR) gets the SID of the calling user, as a string (security.cpp)
void InitFieldCurrentUserSid(PROPVARIANT* pvar);

// 76b89616: psz is a GUID in braces ("{...}"); *pguid (when not NULL) gets it
bool IsGuidString(LPCWSTR psz, GUID* pguid);

// The work item of the work pool of tier 1 (workpool.cpp, 76b896df, queues one per object to run and
// queues it with txf's WorkerQueueItem::QueueTo(DelayedWorkQueue), 76b97302). Its layout is that of
// txf's AutoDeleteWorker (com\ole32\com\txf\inc\threadpool.h): a WORK_QUEUE_ITEM (List,
// WorkerRoutine, Parameter) then m_pfn and m_pvContext; the routine (AutoDeleteWorker::DoWork) calls
// m_pfn(m_pvContext) and frees the item. Here m_pfn calls the work method of the object (its first
// method after IUnknown's) and releases it. 0x18 bytes, on the COM task allocator.
class CUnknownWorker
{
public:
    CUnknownWorker(IUnknown* punk);                                     // 76b896b5

    // WORK_QUEUE_ITEM (txf's threadpool.h)
    LIST_ENTRY m_List;
    void (__stdcall* m_pfnWorkerRoutine)(void* pvParameter);
    void* m_pvParameter;
    // AutoDeleteWorker
    void (__stdcall* m_pfn)(void* pvContext);
    void* m_pvContext;

private:
    static void __stdcall DoWork(void* pvContext);                     // 76b89699
    static void __stdcall CallWork(void* pvContext);                   // 76b89684
};

#endif // _UTILITIES_H_
