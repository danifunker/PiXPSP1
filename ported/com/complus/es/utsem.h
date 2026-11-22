//
// utsem.h: the locks of COM+ Events: CSemExclusive (a critical section), CLock (its scope guard),
// UTSemReadWrite (a reader/writer lock) and its scope guards.
//
// es.dll has these as shared\utsem.h and shared\utsem.cpp of its tree ("m_fInitialized" asserted in
// CSemExclusive::Lock, 76b7cf96; CLock's constructor 76b7cfbe; the constructors 76b8c2b2 and
// 76b8c33c; LockRead ... UnlockWrite 76b8c467 ... 76b8c6ca). The same classes, without the
// m_fInitialized of CSemExclusive, are the IIS configuration code's
// (inetsrv\iis\config\src\inc\utsem.h, shared\util\utsem.cpp), which this follows.
//

#ifndef __UTSEM_H__
#define __UTSEM_H__

// (in a namespace of their own: COM+ util, which es.dll links too, has classes of the same names and
// another layout, inc\utsem.h; the two would meet in the link)
namespace esevents {

//+--------------------------------------------------------------------------
//  CSemExclusive: a critical section, with a spin count where the system has
//  InitializeCriticalSectionAndSpinCount (NT). m_fInitialized is what that returned.
//---------------------------------------------------------------------------
class CSemExclusive {
public:
    CSemExclusive(unsigned long ulcSpinCount = 500);                     // 76b8c2b2
    ~CSemExclusive(void) {
        if (m_fInitialized)
            DeleteCriticalSection(&m_csx);
    }
    void Lock(void) {                                                    // 76b7cf96
        ES_ASSERT(m_fInitialized, ES_CAT_TIER1);
        EnterCriticalSection(&m_csx);
    }
    void UnLock(void) {
        LeaveCriticalSection(&m_csx);
    }
    void Unlock(void) {
        LeaveCriticalSection(&m_csx);
    }
    BOOL IsInitialized(void) const { return m_fInitialized; }

private:
    CRITICAL_SECTION m_csx;
    BOOL m_fInitialized;
};

//+--------------------------------------------------------------------------
//  CLock: locks a CSemExclusive for its scope (unless told otherwise).
//---------------------------------------------------------------------------
class CLock {
public:
    CLock(CSemExclusive* val) : m_locked(TRUE), m_pSem(val) {           // 76b7cfbe
        ES_CHECK_PTR(m_pSem, ES_CAT_TIER1);
        m_pSem->Lock();
    }
    CLock(CSemExclusive& val) : m_locked(TRUE), m_pSem(&val) { m_pSem->Lock(); }
    CLock(CSemExclusive* val, BOOL fLockMe) : m_locked(fLockMe), m_pSem(val) {
        ES_CHECK_PTR(m_pSem, ES_CAT_TIER1);
        if (fLockMe) m_pSem->Lock();
    }
    ~CLock() { if (m_locked) m_pSem->UnLock(); }

    void UnLock() { if (m_locked) { m_pSem->UnLock(); m_locked = FALSE; } }
    void Lock() { if (!m_locked) { m_pSem->Lock(); m_locked = TRUE; } }
    void Unlock() { UnLock(); }

private:
    BOOL m_locked;
    CSemExclusive* m_pSem;
};

#define LOCKON(x)       CLock _ll1(x)
#define LOCK()          CLock _ll1(&m_semCritical)
#define READYLOCKON(x)  CLock _ll1(x, FALSE)
#define READYLOCK()     CLock _ll1(&m_semCritical, FALSE)
#define UNLOCK()        _ll1.UnLock()
#define RELOCK()        _ll1.Lock()

//+--------------------------------------------------------------------------
//  UTSemReadWrite: many readers or one writer.
//---------------------------------------------------------------------------
typedef enum {SLT_READ, SLT_READPROMOTE, SLT_WRITE} SYNCH_LOCK_TYPE;

class UTSemReadWrite {
public:
    UTSemReadWrite(unsigned long ulcSpinCount = 0);                      // 76b8c33c
    ~UTSemReadWrite(void);                                               // 76b8c38a

    void LockRead(void);
    void LockWrite(void);
    void UnlockRead(void);
    void UnlockWrite(void);

    BOOL Lock(SYNCH_LOCK_TYPE t) {
        if (t == SLT_READ) LockRead();
        else if (t == SLT_WRITE) LockWrite();
        else return FALSE;
        return TRUE;
    }
    BOOL UnLock(SYNCH_LOCK_TYPE t) {
        if (t == SLT_READ) UnlockRead();
        else if (t == SLT_WRITE) UnlockWrite();
        else return FALSE;
        return TRUE;
    }

private:
    HANDLE GetReadWaiterSemaphore(void);
    HANDLE GetWriteWaiterEvent(void);

    unsigned long m_ulcSpinCount;       // spin counter
    volatile unsigned long m_dwFlag;    // internal state, see implementation
    HANDLE m_hReadWaiterSemaphore;      // semaphore for awakening read waiters
    HANDLE m_hWriteWaiterEvent;         // event for awakening write waiters
};

class UTSemRWMgrRead {
public:
    UTSemRWMgrRead(UTSemReadWrite* pSemRW) : m_pSemRW(pSemRW) { pSemRW->LockRead(); }
    ~UTSemRWMgrRead() { m_pSemRW->UnlockRead(); }
private:
    UTSemReadWrite* m_pSemRW;
};

class UTSemRWMgrWrite {
public:
    UTSemRWMgrWrite(UTSemReadWrite* pSemRW) : m_pSemRW(pSemRW) { m_pSemRW->LockWrite(); }
    ~UTSemRWMgrWrite() { m_pSemRW->UnlockWrite(); }
private:
    UTSemReadWrite* m_pSemRW;
};

} // namespace esevents
using namespace esevents;

#endif // __UTSEM_H__
