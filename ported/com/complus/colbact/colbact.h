//
// colbact.h: the classes of colbact.dll, the COM+ activators of XP SP1 that run in every stage of
// an activation (comsvcs\colbact of the COM+ tree, which no tree has; written after the x86 image of
// the XP SP1 CD): the component load balancing activator, the application pooling activator, the
// partition activators and the partition lookup of the directory with its cache shared between
// processes.
//

#ifndef _COLBACT_H_
#define _COLBACT_H_

#include <windows.h>
#include <objbase.h>
#include <new.h>
#include <stdio.h>
#include <malloc.h>
#include <comsvcs.h>
#include <activate.h>
#include <privact.h>
#include <immact.h>
#include <contxt.h>
#include <catalog.h>
#include <partitions.h>
#include "catqcs.h"
#include "svcerr.h"
#include "svcmem.h"
#include "utsem.h"
#include "safegmap.h"

//
// The classes of the DLL.
//

extern const CLSID CLSID_ComLBActivator;            // 42044394, the component load balancing activator
extern const CLSID CLSID_ApplicationPoolActivator;  // 68C67565, the pooling of server processes
extern const CLSID CLSID_PartitionActivatorSCM;     // 33DE48C4 \  the partition activator, for the stages
extern const CLSID CLSID_PartitionActivator2;       // E2B07466  > of the catalog that name it
extern const CLSID CLSID_PartitionActivator3;       // 4405B37B /
extern const CLSID CLSID_FailingActivator;          // E760E244, fails every activation
extern const CLSID CLSID_AppPartitionCheckActivator;// 2E167EA7, the class's application must be the caller's

extern const CLSID CLSID_ComCatalog;                // 00000346, ole32's catalog
extern const CLSID CLSID_PartitionPropertyUnmarshal;// ECABAFCC, comsvcs.dll
extern const GUID GUID_PartitionProperty;           // ECABAEBA, the partition property of a context
extern const GUID GUID_ApplicationInfoProperty;     // ECABAEB7, the application property of a context
extern const GUID GUID_BasePartition;               // 41E90F3E, the base (global) partition
extern const IID IID_IApplicationPool;              // 9BD62ED7


extern DWORD g_dwTlsIndex;
extern LONG g_cLocks;
extern CRITICAL_SECTION g_csLBManager;

//
// The activators answer ISystemActivator with an Activate of their own behind its two methods,
// and a virtual destructor (the binary's vtables).
//

class CSystemActivatorBase : public ISystemActivator
{
public:
    virtual ~CSystemActivatorBase() {}
};

HRESULT CreateComLBActivator(REFIID riid, void **ppv);
HRESULT CreateApplicationPoolActivator(REFIID riid, void **ppv);
HRESULT CreatePartitionActivator(REFIID riid, void **ppv);
HRESULT CreateFailingActivator(REFIID riid, void **ppv);
HRESULT CreateAppPartitionCheckActivator(REFIID riid, void **ppv);

//
// The token of a user, as the catalog's partition lookup takes it.
//

class CUserToken : public IUserToken
{
public:
    CUserToken(HANDLE hToken);
    ~CUserToken();

    STDMETHOD(QueryInterface)(REFIID riid, void **ppv);
    STDMETHOD_(ULONG, AddRef)();
    STDMETHOD_(ULONG, Release)();
    STDMETHOD(GetUserClassesRootKey)(HKEY *phKey);
    STDMETHOD(ReleaseUserClassesRootKey)();
    STDMETHOD(GetUserSid)(BYTE **ppSid, USHORT *pcbSid);

    LONG m_cRef;
    HANDLE m_hToken;
    HKEY m_hKey;
    DWORD m_dwReserved;
    USHORT m_cbSid;
    PSID m_pSid;
};

HRESULT CreateUserToken(PSID psid, HANDLE hToken, REFIID riid, void **ppv);
HRESULT GetUserToken(BOOL fClientContext, IUserToken **ppToken);

//
// The partition of a context (IPartitionProperty), marshaled by value to comsvcs's unmarshaler:
// two WORDs (1, 1) and the GUID.
//

class CPartitionProperty : public IMarshal, public IPartitionProperty
{
public:
    CPartitionProperty() : m_cRef(0), m_guidPartition(GUID_NULL) {}
    virtual ~CPartitionProperty() {}
    static CPartitionProperty *Create(const GUID *pguid);

    STDMETHOD(QueryInterface)(REFIID riid, void **ppv);
    STDMETHOD_(ULONG, AddRef)();
    STDMETHOD_(ULONG, Release)();

    STDMETHOD(GetUnmarshalClass)(REFIID riid, void *pv, DWORD dwDestContext, void *pvDestContext, DWORD mshlflags, CLSID *pCid);
    STDMETHOD(GetMarshalSizeMax)(REFIID riid, void *pv, DWORD dwDestContext, void *pvDestContext, DWORD mshlflags, DWORD *pSize);
    STDMETHOD(MarshalInterface)(IStream *pStm, REFIID riid, void *pv, DWORD dwDestContext, void *pvDestContext, DWORD mshlflags);
    STDMETHOD(UnmarshalInterface)(IStream *pStm, REFIID riid, void **ppv);
    STDMETHOD(ReleaseMarshalData)(IStream *pStm);
    STDMETHOD(DisconnectObject)(DWORD dwReserved);

    STDMETHOD(GetPartitionID)(GUID *pGuid);
    STDMETHOD(SetPartitionID)(GUID *pGuid);

    LONG m_cRef;
    GUID m_guidPartition;
};

//
// The partitions of the users in the directory (msCOM-UserPartitionSetLink ...), with the cache of
// the processes of the machine (CPartitionCache).
//

class CDSPartitionLookup : public IPartitionLookup
{
public:
    CDSPartitionLookup() : m_cRef(0) {}
    virtual ~CDSPartitionLookup() {}

    STDMETHOD(QueryInterface)(REFIID riid, void **ppv);
    STDMETHOD_(ULONG, AddRef)();
    STDMETHOD_(ULONG, Release)();
    STDMETHOD(GetDefaultPartitionForUser)(IPartitionProperty **ppPartitionProperty);
    STDMETHOD(IsPartitionValidForUser)(GUID *pguidPartitionId, BOOL *pfIsPartitionValid);
    STDMETHOD(GetDefaultPartitionForUserByToken)(IUserToken *pUserToken, IPartitionProperty **ppPartitionProperty);
    STDMETHOD(IsPartitionValidForUserByToken)(IUserToken *pUserToken, GUID *pguidPartitionId, BOOL *pfIsPartitionValid);
    STDMETHOD(IsLocalStoreEnabled)(BOOL *pfEnabled);
    STDMETHOD(IsDSLookupEnabled)(BOOL *pfEnabled);

    LONG m_cRef;
};

IPartitionLookup *CreateDSPartitionLookup();

HRESULT LdapGetUserPartitions(LPWSTR pwszHost, LPWSTR pwszDN, GUID **ppPartitions, DWORD *pcPartitions,
                              GUID *pguidDefault, ULONG *pulLdapError);
HRESULT LdapGetDefaultPartition(LPWSTR pwszHost, LPWSTR pwszDN, GUID **ppguidDefault, ULONG *pulLdapError);
HRESULT NextParentDN(LPWSTR *ppwszDN);

class CPartitionCache
{
public:
    CPartitionCache();
    virtual ~CPartitionCache();

    HRESULT LookupSidDefault(PSID psid, GUID *pguid);
    HRESULT LookupNameDefault(LPCWSTR pwszName, GUID *pguid);
    HRESULT IsValidForSid(PSID psid, const GUID *pguid);
    HRESULT IsValidForName(LPCWSTR pwszName, const GUID *pguid);
    HRESULT AddSid(PSID psid, const GUID *pguid, BOOL fDefault, BOOL fValid);
    HRESULT AddName(LPCWSTR pwszName, const GUID *pguid, BOOL fDefault, BOOL fValid);
    HRESULT Clear();

private:
    HRESULT CreateMutex();
    HRESULT OpenMapping();
    HRESULT CreateMapping();
    void ReadConfiguration(WORD *pcSid, WORD *pcName, WORD *pcPartition);
    BOOL Lock();
    void Unlock()   { if (m_hMutex != NULL) ReleaseMutex(m_hMutex); }
    void EnsureMapped();
    USHORT SidProbes();
    USHORT NameProbes();
    void ResetSidEntry(BYTE *pEntry);
    void ResetNameEntry(BYTE *pEntry);
    USHORT FindSid(PSID psid);
    USHORT FindName(LPCWSTR pwszName);
    USHORT FindPartition(const GUID *pguid);
    USHORT AddPartition(const GUID *pguid);

    DWORD m_dwSignature;
    BOOL m_fMapped;
    BOOL m_fIsLocalSystem;
    HANDLE m_hMapping;
    HANDLE m_hMutex;
    BYTE *m_pView;
    BYTE *m_pSids;
    BYTE *m_pNames;
    GUID *m_pPartitions;
    DWORD m_dwExpiration;
};

CPartitionCache *GetPartitionCache();

extern BOOL g_fUsePartitionCache;
extern CSemExclusive g_csPartitionCache;
extern CSemExclusive g_csApplicationPools;
extern CSafeGuidToInterfaceMap g_mapApplicationPools;

#endif
