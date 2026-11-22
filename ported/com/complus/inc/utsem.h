//
// utsem.h: the locks of COM+ (shared\util\utsem.cpp and its header of the COM+ tree, which no tree
// has; written after the x86 XP SP1 binaries and the symbols of the published util.lib):
// CSemExclusive, a critical section with a spin count, and UTSemReadWrite, a reader/writer lock
// in one interlocked DWORD with a semaphore for the waiting readers and an event for the waiting
// writers, made when first needed.
//

#ifndef _UTSEM_H_
#define _UTSEM_H_

#include <windows.h>

class CSemExclusive
{
public:
    CSemExclusive(ULONG ulcSpinCount);
    ~CSemExclusive()            { DeleteCriticalSection(&m_csx); }
    void Lock()                 { EnterCriticalSection(&m_csx); }
    void UnLock()               { LeaveCriticalSection(&m_csx); }
    void Unlock()               { LeaveCriticalSection(&m_csx); }

private:
    CRITICAL_SECTION m_csx;
};

class CLock
{
public:
    CLock(CSemExclusive *pSem) : m_locked(TRUE), m_pSem(pSem) { m_pSem->Lock(); }
    ~CLock()                    { if (m_locked) m_pSem->UnLock(); }
    void Lock()                 { m_pSem->Lock(); m_locked = TRUE; }
    void UnLock()               { m_locked = FALSE; m_pSem->UnLock(); }
    void Unlock()               { UnLock(); }

private:
    BOOL m_locked;
    CSemExclusive *m_pSem;
};

//
// m_dwFlag: the readers (bits 0-9), the writer (bit 10; 11 never set), the readers waiting (bits
// 12-21), the writers waiting (bits 22-31).
//

#define READERS_MASK        0x000003ff
#define READERS_INCR        0x00000001
#define WRITERS_MASK        0x00000c00
#define WRITERS_INCR        0x00000400
#define READWAITERS_MASK    0x003ff000
#define READWAITERS_INCR    0x00001000
#define WRITEWAITERS_MASK   0xffc00000
#define WRITEWAITERS_INCR   0x00400000

class UTSemReadWrite
{
public:
    UTSemReadWrite(ULONG ulcSpinCount);
    ~UTSemReadWrite();
    void LockRead();
    void LockWrite();
    void UnlockRead();
    void UnlockWrite();

private:
    HANDLE GetReadWaiterSemaphore();
    HANDLE GetWriteWaiterEvent();

    ULONG m_ulcSpinCount;
    volatile ULONG m_dwFlag;
    HANDLE m_hReadWaiterSemaphore;
    HANDLE m_hWriteWaiterEvent;
};

class UTSemRWMgrRead
{
public:
    UTSemRWMgrRead(UTSemReadWrite *pSemRW) : m_pSemRW(pSemRW) { m_pSemRW->LockRead(); }
    ~UTSemRWMgrRead()           { m_pSemRW->UnlockRead(); }
private:
    UTSemReadWrite *m_pSemRW;
};

class UTSemRWMgrWrite
{
public:
    UTSemRWMgrWrite(UTSemReadWrite *pSemRW) : m_pSemRW(pSemRW) { m_pSemRW->LockWrite(); }
    ~UTSemRWMgrWrite()          { m_pSemRW->UnlockWrite(); }
private:
    UTSemReadWrite *m_pSemRW;
};

#endif
