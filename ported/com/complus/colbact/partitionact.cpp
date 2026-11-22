//
// partitionact.cpp: the partition activators of colbact.dll and its exports, written after the x86
// image of the XP SP1 CD (comsvcs\colbact\partitionact.cpp of the COM+ tree, which no tree has).
//
// An activation runs in a partition: the one it carries (ISpecialSystemProperties), else the
// user's default (the catalog's IPartitionLookup, then the directory), else the base partition. In
// a partition other than the base, the activator gives ole32 the class of that partition
// (IReplaceClassInfo, ERROR_RETRY); in every case it sets the partition on the activation and, in
// a client or server process, on the prototype context (the partition property ECABAEBA).
//
// The activator serves three CLSIDs (the catalog names it for the stages); the stage decides what
// the helper is: in the SCM it does not impersonate a client of its own.
//

#include "colbact.h"

enum PartitionHelperType {
    PartitionHelperSCM = 0,             // the server machine stage (rpcss)
    PartitionHelperClientContext = 1,
    PartitionHelperServerProcess = 2,
};

//
// The token of the caller: the thread's, the RPC client's (but in a client's context), or the
// process's.
//

HRESULT GetUserToken(BOOL fClientContext, IUserToken **ppToken)
{
    BYTE rgbTokenUser[0x80];
    HANDLE hToken = NULL;
    DWORD cb = 0;
    HRESULT hr = S_OK;

    if (ppToken == NULL) {
        return E_POINTER;
    }

    *ppToken = NULL;
    OpenThreadToken(GetCurrentThread(), TOKEN_DUPLICATE | TOKEN_QUERY, TRUE, &hToken);
    if (hToken == NULL) {
        if (fClientContext != TRUE && RpcImpersonateClient(NULL) == RPC_S_OK) {
            OpenThreadToken(GetCurrentThread(), TOKEN_DUPLICATE | TOKEN_IMPERSONATE | TOKEN_QUERY, TRUE, &hToken);
            RpcRevertToSelf();
        }

        if (hToken == NULL) {
            OpenProcessToken(GetCurrentProcess(), TOKEN_DUPLICATE | TOKEN_QUERY, &hToken);
            if (hToken == NULL) {
                DWORD dwError = GetLastError();
                hr = (int)dwError > 0 ? HRESULT_FROM_WIN32(dwError) : (HRESULT)dwError;
                if (hr != S_OK) {
                    goto Done;
                }
            }
        }
    }

    if (!GetTokenInformation(hToken, TokenUser, rgbTokenUser, sizeof(rgbTokenUser), &cb)) {
        DWORD dwError = GetLastError();
        hr = (int)dwError > 0 ? HRESULT_FROM_WIN32(dwError) : (HRESULT)dwError;
        if (hr != S_OK) {
            goto Done;
        }
    }

    hr = CreateUserToken(((TOKEN_USER *)rgbTokenUser)->User.Sid, hToken, IID_IUserToken, (void **)ppToken);

Done:
    if (hToken != NULL) {
        CloseHandle(hToken);
    }

    return hr;
}

//
// The class of the partition is kept per thread between the activation that asks to start again
// and ole32's IReplaceClassInfo::GetClassInfo.
//

static HRESULT SetThreadClassInfo(IComClassInfo *pClassInfo)
{
    if (g_dwTlsIndex == 0) {
        return E_UNEXPECTED;
    }

    IComClassInfo *pOld = (IComClassInfo *)TlsGetValue(g_dwTlsIndex);
    if (!TlsSetValue(g_dwTlsIndex, pClassInfo)) {
        DWORD dwError = GetLastError();
        return (int)dwError > 0 ? HRESULT_FROM_WIN32(dwError) : (HRESULT)dwError;
    }

    if (pOld != NULL) {
        pOld->Release();
    }

    if (pClassInfo != NULL) {
        pClassInfo->AddRef();
    }

    return S_OK;
}

static HRESULT GetThreadClassInfo(IComClassInfo **ppClassInfo)
{
    if (ppClassInfo == NULL) {
        return E_POINTER;
    }

    *ppClassInfo = NULL;
    if (g_dwTlsIndex == 0) {
        return E_UNEXPECTED;
    }

    IComClassInfo *pClassInfo = (IComClassInfo *)TlsGetValue(g_dwTlsIndex);
    if (pClassInfo != NULL) {
        *ppClassInfo = pClassInfo;
        pClassInfo->AddRef();
    }

    return S_OK;
}

//
// The helper of an activation (on the stack of each call).
//

class CPartitionHelper
{
public:
    CPartitionHelper(PartitionHelperType eHelperType);
    ~CPartitionHelper();

    HRESULT Init(IActivationPropertiesIn *pActIn);
    HRESULT FindPartition(IPartitionLookup *pLookup);
    HRESULT CheckAccess();
    HRESULT GetClassInfo(IComClassInfo **ppClassInfo);
    HRESULT SetPartitionProperty();
    HRESULT GetDefaultPartitionForSid(PSID psid, GUID *pguidPartition);
    HRESULT GetDefaultPartitionForCurrentUser(GUID *pguidPartition);
    HRESULT GetClassInfoForCurrentUser(REFCLSID rclsid, void **ppv);

    PSID m_pSystemSid;
    PartitionHelperType m_eHelperType;
    IComCatalog2 *m_pCatalog;
    IPartitionLookup *m_pLookup;
    IActivationPropertiesIn *m_pActIn;
    CLSID m_clsid;
    GUID m_guidPartition;
    GUID m_guidApplId;

private:
    HRESULT GetDefaultPartition(IPartitionLookup *pLookup, GUID *pguidPartition, IUserToken *pToken);
    HRESULT IsValidPartition(GUID guidPartition, IPartitionLookup *pLookup, BOOL *pfValid);
    HRESULT SetContextPartition(IObjContext *pContext);
};

CPartitionHelper::CPartitionHelper(PartitionHelperType eHelperType)
{
    SID_IDENTIFIER_AUTHORITY NtAuthority = SECURITY_NT_AUTHORITY;

    m_eHelperType = eHelperType;
    m_pSystemSid = NULL;
    m_pCatalog = NULL;
    m_pLookup = NULL;
    m_pActIn = NULL;
    m_clsid = GUID_NULL;
    m_guidPartition = GUID_NULL;
    m_guidApplId = GUID_NULL;
    AllocateAndInitializeSid(&NtAuthority, 1, SECURITY_LOCAL_SYSTEM_RID, 0, 0, 0, 0, 0, 0, 0, &m_pSystemSid);
}

CPartitionHelper::~CPartitionHelper()
{
    if (m_pSystemSid != NULL) {
        FreeSid(m_pSystemSid);
        m_pSystemSid = NULL;
    }

    if (m_pCatalog != NULL) {
        m_pCatalog->Release();
        m_pCatalog = NULL;
    }

    if (m_pLookup != NULL) {
        m_pLookup->Release();
        m_pLookup = NULL;
    }

    if (m_pActIn != NULL) {
        m_pActIn->Release();
        m_pActIn = NULL;
    }
}

//
// The partition of the activation and, in a process, the application of the client's context.
//

HRESULT CPartitionHelper::Init(IActivationPropertiesIn *pActIn)
{
    IGetCatalogObject *pGetCatalog = NULL;
    IComClassInfo *pClassInfo = NULL;
    ISpecialSystemProperties *pSpecial = NULL;
    IActivationContextInfo *pContextInfo = NULL;
    IContext *pPrototype = NULL;
    IContext *pClient = NULL;
    IObjContext *pClientObj = NULL;
    IObjContext *pPrototypeObj = NULL;
    IUnknown *pApplProperty = NULL;
    IComApplInfo *pApplInfo = NULL;
    GUID *pguid = NULL;
    CPFLAGS flags = 0;
    HRESULT hr;

    if (pActIn == NULL) {
        return E_INVALIDARG;
    }

    if (m_pActIn != NULL) {
        m_pActIn->Release();
        m_pActIn = NULL;
    }

    m_pActIn = pActIn;
    pActIn->AddRef();

    hr = pActIn->QueryInterface(IID_IGetCatalogObject, (void **)&pGetCatalog);
    if (hr != S_OK) {
        goto Done;
    }

    if (pGetCatalog == NULL) {
        goto OutOfMemory;
    }

    hr = pGetCatalog->GetCatalogObject(IID_IComCatalog2, (void **)&m_pCatalog);
    if (hr != S_OK) {
        goto Done;
    }

    if (m_pCatalog == NULL) {
        goto OutOfMemory;
    }

    hr = pGetCatalog->GetCatalogObject(IID_IPartitionLookup, (void **)&m_pLookup);
    if (hr != S_OK) {
        goto Done;
    }

    if (m_pLookup == NULL) {
        goto OutOfMemory;
    }

    hr = pActIn->GetClassInfo(IID_IComClassInfo, (void **)&pClassInfo);
    if (hr != S_OK) {
        goto Done;
    }

    if (pClassInfo == NULL) {
        goto OutOfMemory;
    }

    hr = pClassInfo->GetConfiguredClsid(&pguid);
    if (hr != S_OK) {
        goto Done;
    }

    if (pguid == NULL) {
        goto OutOfMemory;
    }

    m_clsid = *pguid;
    hr = pActIn->QueryInterface(IID_ISpecialSystemProperties, (void **)&pSpecial);
    if (hr != S_OK) {
        goto Done;
    }

    if (pSpecial == NULL) {
        goto OutOfMemory;
    }

    hr = pSpecial->GetPartitionId(&m_guidPartition);
    if (hr == E_FAIL) {
        m_guidPartition = GUID_NULL;
        hr = S_OK;
    }

    if (hr != S_OK) {
        goto Done;
    }

    if (m_guidPartition == GUID_NULL) {
        hr = FindPartition(NULL);
        if (hr != S_OK) {
            goto Done;
        }
    }

    if (m_guidPartition == GUID_NULL) {
        m_guidPartition = GUID_BasePartition;
    }

    if (m_eHelperType == PartitionHelperSCM) {
        goto Done;
    }

    hr = pActIn->QueryInterface(IID_IActivationContextInfo, (void **)&pContextInfo);
    if (hr != S_OK) {
        goto Done;
    }

    if (pContextInfo == NULL) {
        goto OutOfMemory;
    }

    hr = pContextInfo->GetPrototypeContext(&pPrototype);
    if (hr != S_OK) {
        goto Done;
    }

    if (pPrototype == NULL) {
        goto OutOfMemory;
    }

    hr = pPrototype->QueryInterface(IID_IObjContext, (void **)&pPrototypeObj);
    if (hr != S_OK) {
        goto Done;
    }

    if (pPrototypeObj == NULL) {
        goto OutOfMemory;
    }

    hr = pContextInfo->GetClientContext(&pClient);
    if (hr != S_OK) {
        goto Done;
    }

    if (pClient == NULL) {
        goto OutOfMemory;
    }

    hr = pClient->QueryInterface(IID_IObjContext, (void **)&pClientObj);
    if (hr != S_OK) {
        goto Done;
    }

    if (pClientObj == NULL) {
        goto OutOfMemory;
    }

    hr = pClientObj->GetProperty(GUID_ApplicationInfoProperty, &flags, &pApplProperty);
    if (FAILED(hr) || pApplProperty == NULL) {
        goto Done;
    }

    hr = pApplProperty->QueryInterface(IID_IComApplInfo, (void **)&pApplInfo);
    if (hr != S_OK) {
        goto Done;
    }

    if (pApplInfo == NULL) {
        goto OutOfMemory;
    }

    pguid = NULL;
    hr = pApplInfo->GetApplId(&pguid);
    if (hr != S_OK) {
        goto Done;
    }

    if (pguid != NULL) {
        m_guidApplId = *pguid;
        goto Done;
    }

OutOfMemory:
    hr = E_OUTOFMEMORY;

Done:
    if (pGetCatalog != NULL) {
        pGetCatalog->Release();
    }

    if (pClassInfo != NULL) {
        pClassInfo->Release();
    }

    if (pContextInfo != NULL) {
        pContextInfo->Release();
    }

    if (pClient != NULL) {
        pClient->Release();
    }

    if (pPrototype != NULL) {
        pPrototype->Release();
    }

    if (pApplProperty != NULL) {
        pApplProperty->Release();
    }

    if (pPrototypeObj != NULL) {
        pPrototypeObj->Release();
    }

    if (pClientObj != NULL) {
        pClientObj->Release();
    }

    if (pApplInfo != NULL) {
        pApplInfo->Release();
    }

    if (pSpecial != NULL) {
        pSpecial->Release();
    }

    return hr;
}

//
// The user's default partition (LocalSystem's is the base partition).
//

HRESULT CPartitionHelper::GetDefaultPartition(IPartitionLookup *pLookup, GUID *pguidPartition, IUserToken *pToken)
{
    IPartitionProperty *pProperty = NULL;
    BYTE *pSid;
    USHORT cbSid;
    HRESULT hr;

    if (pLookup == NULL || pguidPartition == NULL) {
        return E_POINTER;
    }

    *pguidPartition = GUID_NULL;
    if (pToken != NULL) {
        pToken->AddRef();

    } else {
        hr = GetUserToken(m_eHelperType, &pToken);
        if (hr != S_OK) {
            goto Done;
        }

        if (pToken == NULL) {
            hr = E_OUTOFMEMORY;
            goto Done;
        }
    }

    hr = pToken->GetUserSid(&pSid, &cbSid);
    if (hr != S_OK) {
        goto Done;
    }

    if (m_pSystemSid != NULL && EqualSid(pSid, m_pSystemSid)) {
        *pguidPartition = GUID_BasePartition;
        goto Done;
    }

    hr = pLookup->GetDefaultPartitionForUserByToken(pToken, &pProperty);
    if (hr == S_FALSE) {
        hr = S_OK;
    }

    if (hr == S_OK && pProperty != NULL) {
        hr = pProperty->GetPartitionID(pguidPartition);
    }

Done:
    if (pToken != NULL) {
        pToken->Release();
    }

    if (pProperty != NULL) {
        pProperty->Release();
    }

    return hr;
}

HRESULT CPartitionHelper::IsValidPartition(GUID guidPartition, IPartitionLookup *pLookup, BOOL *pfValid)
{
    IUserToken *pToken = NULL;
    BYTE *pSid;
    USHORT cbSid;
    BOOL fValid = FALSE;
    HRESULT hr = S_OK;

    if (pLookup == NULL || pfValid == NULL) {
        hr = E_POINTER;
        goto Done;
    }

    fValid = (guidPartition == GUID_BasePartition);
    if (fValid) {
        goto Done;
    }

    hr = GetUserToken(m_eHelperType, &pToken);
    if (hr != S_OK) {
        goto Release;
    }

    if (pToken == NULL) {
        hr = E_OUTOFMEMORY;
        goto Release;
    }

    hr = pToken->GetUserSid(&pSid, &cbSid);
    if (hr != S_OK) {
        goto Release;
    }

    if (m_pSystemSid != NULL && EqualSid(pSid, m_pSystemSid)) {
        fValid = TRUE;
        goto Release;
    }

    hr = pLookup->IsPartitionValidForUserByToken(pToken, &guidPartition, &fValid);
    if (hr == S_FALSE) {
        hr = S_OK;
    }

Release:
    if (pToken != NULL) {
        pToken->Release();
    }

Done:
    if (pfValid != NULL) {
        *pfValid = fValid;
    }

    return hr;
}

//
// The partition: the catalog's (local store), then the directory's, unless the local one answered.
//

HRESULT CPartitionHelper::FindPartition(IPartitionLookup *pLookup)
{
    IPartitionLookup *pDSLookup = NULL;
    BOOL fLocalEnabled = TRUE;
    BOOL fDSEnabled = TRUE;
    BOOL fLocalFound;
    BOOL fDSFound;
    HRESULT hr;

    if (m_pLookup == NULL) {
        if (pLookup == NULL) {
            return E_POINTER;
        }

        m_pLookup = pLookup;
        pLookup->AddRef();
    }

    if (m_pLookup->IsLocalStoreEnabled(&fLocalEnabled) != S_OK) {
        fLocalEnabled = FALSE;
    }

    hr = m_pLookup->IsDSLookupEnabled(&fDSEnabled);
    if (hr != S_OK) {
        fDSEnabled = TRUE;
    }

    fLocalFound = fLocalEnabled;
    if (fLocalEnabled) {
        if (m_guidPartition == GUID_NULL) {
            hr = GetDefaultPartition(m_pLookup, &m_guidPartition, NULL);
            if (hr != S_OK) {
                return hr;
            }

            if (m_guidPartition != GUID_NULL) {
                fDSEnabled = FALSE;
            }

        } else {
            hr = IsValidPartition(m_guidPartition, m_pLookup, &fLocalFound);
            if (hr != S_OK) {
                return hr;
            }

            if (fLocalFound) {
                fDSEnabled = FALSE;
            }
        }
    }

    fDSFound = fDSEnabled;
    if (fDSEnabled) {
        pDSLookup = CreateDSPartitionLookup();
        if (pDSLookup == NULL) {
            return E_OUTOFMEMORY;
        }

        if (m_guidPartition == GUID_NULL) {
            hr = GetDefaultPartition(pDSLookup, &m_guidPartition, NULL);
        } else {
            hr = IsValidPartition(m_guidPartition, pDSLookup, &fDSFound);
        }

        if (hr != S_OK) {
            goto Done;
        }
    }

    if (!fLocalFound && !fDSFound) {
        hr = COMADMIN_E_INVALID_PARTITION;
    }

Done:
    if (pDSLookup != NULL) {
        pDSLookup->Release();
    }

    return hr;
}

HRESULT CPartitionHelper::CheckAccess()
{
    if (m_guidPartition != GUID_NULL && m_guidPartition != GUID_BasePartition) {
        return FindPartition(NULL);
    }

    return S_OK;
}

HRESULT CPartitionHelper::GetClassInfo(IComClassInfo **ppClassInfo)
{
    IComClassInfo *pClassInfo = NULL;
    GUID guidPartition;

    if (ppClassInfo == NULL) {
        return E_POINTER;
    }

    *ppClassInfo = NULL;
    guidPartition = (m_guidPartition == GUID_NULL) ? GUID_BasePartition : m_guidPartition;
    HRESULT hr = m_pCatalog->GetClassInfoByPartition(m_clsid, guidPartition, IID_IComClassInfo, (void **)&pClassInfo);
    if (hr == S_OK) {
        if (pClassInfo == NULL) {
            hr = E_FAIL;
        }

    } else {
        if (pClassInfo != NULL) {
            pClassInfo->Release();
            pClassInfo = NULL;
        }

        if (hr == S_FALSE) {
            hr = S_OK;
        }
    }

    *ppClassInfo = pClassInfo;
    return hr;
}

HRESULT CPartitionHelper::SetContextPartition(IObjContext *pContext)
{
    IUnknown *punk = NULL;
    IPartitionProperty *pProperty = NULL;
    CPFLAGS flags = 0;
    GUID guid = GUID_NULL;
    HRESULT hr = S_OK;

    pContext->GetProperty(GUID_PartitionProperty, &flags, &punk);
    if (punk != NULL) {
        hr = punk->QueryInterface(IID_IPartitionProperty, (void **)&pProperty);
        if (hr != S_OK) {
            goto Done;
        }

        if (pProperty == NULL) {
            hr = E_OUTOFMEMORY;
            goto Done;
        }

        hr = pProperty->GetPartitionID(&guid);
        if (hr == S_OK && guid != m_guidPartition) {
            hr = pProperty->SetPartitionID(&m_guidPartition);
        }

    } else {
        CPartitionProperty *p = CPartitionProperty::Create(&m_guidPartition);
        pProperty = (p != NULL) ? static_cast<IPartitionProperty *>(p) : NULL;
        if (pProperty == NULL) {
            hr = E_OUTOFMEMORY;
            goto Done;
        }

        hr = pContext->SetProperty(GUID_PartitionProperty, 0, pProperty);
    }

Done:
    if (punk != NULL) {
        punk->Release();
    }

    if (pProperty != NULL) {
        pProperty->Release();
    }

    return hr;
}

HRESULT CPartitionHelper::SetPartitionProperty()
{
    ISpecialSystemProperties *pSpecial = NULL;
    IActivationContextInfo *pContextInfo = NULL;
    IContext *pPrototype = NULL;
    IObjContext *pPrototypeObj = NULL;
    HRESULT hr;

    hr = m_pActIn->QueryInterface(IID_ISpecialSystemProperties, (void **)&pSpecial);
    if (hr != S_OK) {
        goto Done;
    }

    if (pSpecial == NULL) {
        goto OutOfMemory;
    }

    hr = pSpecial->SetPartitionId(m_guidPartition);
    if (hr != S_OK || m_eHelperType == PartitionHelperSCM || m_guidPartition == GUID_BasePartition) {
        goto Done;
    }

    hr = m_pActIn->QueryInterface(IID_IActivationContextInfo, (void **)&pContextInfo);
    if (hr != S_OK) {
        goto Done;
    }

    if (pContextInfo == NULL) {
        goto OutOfMemory;
    }

    hr = pContextInfo->GetPrototypeContext(&pPrototype);
    if (hr != S_OK) {
        goto Done;
    }

    if (pPrototype == NULL) {
        goto OutOfMemory;
    }

    hr = pPrototype->QueryInterface(IID_IObjContext, (void **)&pPrototypeObj);
    if (hr != S_OK) {
        goto Done;
    }

    if (pPrototypeObj != NULL) {
        hr = SetContextPartition(pPrototypeObj);
        goto Done;
    }

OutOfMemory:
    hr = E_OUTOFMEMORY;

Done:
    if (pPrototype != NULL) {
        pPrototype->Release();
    }

    if (pPrototypeObj != NULL) {
        pPrototypeObj->Release();
    }

    if (pSpecial != NULL) {
        pSpecial->Release();
    }

    if (pContextInfo != NULL) {
        pContextInfo->Release();
    }

    return hr;
}

//
// The exports run outside activations: a helper of a client's context, which must not be the
// SCM's (an inconsistency fails fast).
//

static void CheckNotSCM(CPartitionHelper *pHelper, UINT uLine)
{
    if (pHelper->m_eHelperType == PartitionHelperSCM) {
        CErrorHR _e_(S_OK, ID_CAT_UNKNOWN_SVCERR, 0xC00212D6, L"m_eHelperType != PartitionHelperSCM", NULL, 0, TRUE, TRUE);
        _e_.WriteToLog(SVC_WIDEN(__FILE__), uLine);
    }
}

HRESULT CPartitionHelper::GetDefaultPartitionForSid(PSID psid, GUID *pguidPartition)
{
    IUserToken *pToken = NULL;
    HRESULT hr;

    CheckNotSCM(this, __LINE__);
    hr = CoCreateInstance(CLSID_ComCatalog, NULL, CLSCTX_INPROC_SERVER, IID_IComCatalog2, (void **)&m_pCatalog);
    if (hr != S_OK) {
        goto Done;
    }

    if (m_pCatalog == NULL) {
        hr = E_OUTOFMEMORY;
        goto Done;
    }

    hr = m_pCatalog->QueryInterface(IID_IPartitionLookup, (void **)&m_pLookup);
    if (hr == E_NOINTERFACE) {
        hr = S_OK;
        m_guidPartition = GUID_BasePartition;

    } else {
        if (hr != S_OK) {
            goto Done;
        }

        if (m_pLookup == NULL) {
            hr = E_OUTOFMEMORY;
            goto Done;
        }

        hr = CreateUserToken(psid, NULL, IID_IUserToken, (void **)&pToken);
        if (hr != S_OK) {
            goto Done;
        }

        hr = GetDefaultPartition(m_pLookup, &m_guidPartition, pToken);
        if (hr != S_OK) {
            goto Done;
        }
    }

    if (pguidPartition != NULL) {
        *pguidPartition = m_guidPartition;
    }

Done:
    if (pToken != NULL) {
        pToken->Release();
    }

    return hr;
}

HRESULT CPartitionHelper::GetDefaultPartitionForCurrentUser(GUID *pguidPartition)
{
    HRESULT hr;

    CheckNotSCM(this, __LINE__);
    hr = CoCreateInstance(CLSID_ComCatalog, NULL, CLSCTX_INPROC_SERVER, IID_IComCatalog2, (void **)&m_pCatalog);
    if (hr != S_OK) {
        return hr;
    }

    if (m_pCatalog == NULL) {
        return E_OUTOFMEMORY;
    }

    hr = m_pCatalog->QueryInterface(IID_IPartitionLookup, (void **)&m_pLookup);
    if (hr == E_NOINTERFACE) {
        hr = S_OK;
        m_guidPartition = GUID_BasePartition;

    } else {
        if (hr != S_OK) {
            return hr;
        }

        if (m_pLookup == NULL) {
            return E_OUTOFMEMORY;
        }

        hr = FindPartition(NULL);
        if (hr != S_OK) {
            return hr;
        }

        if (m_guidPartition == GUID_NULL) {
            m_guidPartition = GUID_BasePartition;
        }
    }

    if (pguidPartition != NULL) {
        *pguidPartition = m_guidPartition;
    }

    return hr;
}

HRESULT CPartitionHelper::GetClassInfoForCurrentUser(REFCLSID rclsid, void **ppv)
{
    IComClassInfo *pClassInfo = NULL;
    HRESULT hr;

    if (ppv == NULL) {
        return E_POINTER;
    }

    *ppv = NULL;
    m_clsid = rclsid;
    hr = GetDefaultPartitionForCurrentUser(NULL);
    if (hr != S_OK) {
        return hr;
    }

    hr = GetClassInfo(&pClassInfo);
    if (pClassInfo == NULL && m_guidPartition != GUID_BasePartition) {
        m_guidPartition = GUID_BasePartition;
        hr = GetClassInfo(&pClassInfo);
    }

    if (hr != S_OK) {
        return hr;
    }

    if (pClassInfo == NULL) {
        hr = REGDB_E_CLASSNOTREG;
    }

    *ppv = pClassInfo;
    return hr;
}

//
// The stage of the activation, as the type of helper.
//

static HRESULT GetHelperType(IActivationPropertiesIn *pActIn, PartitionHelperType *peType)
{
    IActivationStageInfo *pStageInfo = NULL;
    ACTIVATION_STAGE stage;

    HRESULT hr = pActIn->QueryInterface(IID_IActivationStageInfo, (void **)&pStageInfo);
    if (FAILED(hr)) {
        return hr;
    }

    hr = pStageInfo->GetStage(&stage);
    pStageInfo->Release();
    if (FAILED(hr)) {
        return hr;
    }

    switch (stage) {
    case CLIENT_CONTEXT_STAGE:
        *peType = PartitionHelperClientContext;
        break;
    case SERVER_MACHINE_STAGE:
        *peType = PartitionHelperSCM;
        break;
    case SERVER_PROCESS_STAGE:
        *peType = PartitionHelperServerProcess;
        break;
    default:
        hr = E_UNEXPECTED;
        break;
    }

    return hr;
}

//
// A class of the base partition must be enabled there.
//

static HRESULT CheckBaseClassEnabled(IComClassInfo2 *pClassInfo)
{
    BOOL fEnabled = FALSE;

    HRESULT hr = pClassInfo->IsEnabled(&fEnabled);
    if (SUCCEEDED(hr)) {
        hr = (fEnabled == TRUE) ? S_OK : CO_E_CLASS_DISABLED;
    }

    return hr;
}

class CPartitionActivator : public CSystemActivatorBase, public IReplaceClassInfo
{
public:
    CPartitionActivator() : m_cRef(0) {}

    STDMETHOD(QueryInterface)(REFIID riid, void **ppv)
    {
        if (ppv == NULL) {
            return E_POINTER;
        }

        *ppv = NULL;
        if (riid == IID_IUnknown || riid == IID_ISystemActivator) {
            *ppv = static_cast<ISystemActivator *>(this);

        } else if (riid == IID_IReplaceClassInfo) {
            *ppv = static_cast<IReplaceClassInfo *>(this);

        } else {
            return E_NOINTERFACE;
        }

        ((IUnknown *)*ppv)->AddRef();
        return S_OK;
    }

    STDMETHOD_(ULONG, AddRef)()     { return InterlockedIncrement(&m_cRef); }

    STDMETHOD_(ULONG, Release)()
    {
        LONG cRef = InterlockedDecrement(&m_cRef);
        if (cRef == 0) {
            delete this;
        }

        return cRef;
    }

    STDMETHOD(GetClassObject)(IActivationPropertiesIn *pActProperties, IActivationPropertiesOut **ppActPropsOut)
    {
        return Activate(TRUE, NULL, pActProperties, ppActPropsOut);
    }

    STDMETHOD(CreateInstance)(IUnknown *pUnkOuter, IActivationPropertiesIn *pActProperties, IActivationPropertiesOut **ppActPropsOut)
    {
        return Activate(FALSE, pUnkOuter, pActProperties, ppActPropsOut);
    }

    //
    // The class of the partition, kept by the activation that asked to start again.
    //

    STDMETHOD(GetClassInfo)(REFGUID guidConfiguredClsid, REFIID riid, void **ppv)
    {
        IComClassInfo *pClassInfo = NULL;
        GUID *pguidClsid = NULL;
        HRESULT hr;

        if (ppv == NULL) {
            return E_POINTER;
        }

        *ppv = NULL;
        hr = GetThreadClassInfo(&pClassInfo);
        if (FAILED(hr)) {
            goto Done;
        }

        if (pClassInfo == NULL) {
            return E_UNEXPECTED;
        }

        hr = pClassInfo->GetConfiguredClsid(&pguidClsid);
        if (FAILED(hr)) {
            goto Done;
        }

        if (*pguidClsid != guidConfiguredClsid) {
            hr = E_FAIL;
            goto Done;
        }

        hr = pClassInfo->QueryInterface(riid, ppv);

    Done:
        if (pClassInfo != NULL) {
            pClassInfo->Release();
        }

        return hr;
    }

private:
    HRESULT Activate(BOOL fGetClassObject, IUnknown *pUnkOuter, IActivationPropertiesIn *pActIn, IActivationPropertiesOut **ppActOut);

    LONG m_cRef;
};

HRESULT CPartitionActivator::Activate(BOOL fGetClassObject, IUnknown *pUnkOuter, IActivationPropertiesIn *pActIn,
                                      IActivationPropertiesOut **ppActOut)
{
    IComClassInfo *pPartitionClass = NULL;
    IComClassInfo2 *pClassInfo2 = NULL;
    PartitionHelperType eType;
    HRESULT hr;

    *ppActOut = NULL;
    hr = GetHelperType(pActIn, &eType);
    if (FAILED(hr)) {
        return hr;
    }

    CPartitionHelper helper(eType);

    hr = helper.Init(pActIn);
    if (FAILED(hr)) {
        goto Done;
    }

    if (helper.m_guidPartition != GUID_BasePartition) {
        hr = helper.GetClassInfo(&pPartitionClass);
        if (FAILED(hr)) {
            goto Done;
        }

        if (pPartitionClass != NULL) {
            BOOL fRunsHere;

            hr = helper.CheckAccess();
            if (FAILED(hr)) {
                goto Done;
            }

            if (eType == PartitionHelperSCM) {
                DWORD clsctx;

                hr = pActIn->GetClsctx(&clsctx);
                if (FAILED(hr)) {
                    goto Done;
                }

                CLSCTX clsctxClass;
                hr = pPartitionClass->GetClassContext((CLSCTX)clsctx, &clsctxClass);
                if (FAILED(hr)) {
                    goto Done;
                }

                fRunsHere = (clsctxClass != 0);

            } else {
                fRunsHere = TRUE;
            }

            if (!fRunsHere) {
                hr = REGDB_E_CLASSNOTREG;
                goto Done;
            }

            hr = helper.SetPartitionProperty();
            if (FAILED(hr)) {
                goto Done;
            }

            hr = SetThreadClassInfo(pPartitionClass);
            if (FAILED(hr)) {
                goto Done;
            }

            //
            // ole32 takes the class of the partition and starts again.
            //

            hr = ERROR_RETRY;
            goto Done;
        }

        //
        // No such class in the partition: the base partition's.
        //

        helper.m_guidPartition = GUID_BasePartition;
    }

    hr = pActIn->GetClassInfo(IID_IComClassInfo2, (void **)&pClassInfo2);
    if (FAILED(hr)) {
        goto Done;
    }

    hr = CheckBaseClassEnabled(pClassInfo2);
    if (FAILED(hr)) {
        goto Done;
    }

    hr = helper.SetPartitionProperty();
    if (FAILED(hr)) {
        goto Done;
    }

    hr = fGetClassObject ? pActIn->DelegateGetClassObject(ppActOut) : pActIn->DelegateCreateInstance(pUnkOuter, ppActOut);

Done:
    if (pPartitionClass != NULL) {
        pPartitionClass->Release();
    }

    if (pClassInfo2 != NULL) {
        pClassInfo2->Release();
    }

    return hr;
}

HRESULT CreatePartitionActivator(REFIID riid, void **ppv)
{
    CPartitionActivator *p = new CPartitionActivator();
    if (p == NULL) {
        return E_OUTOFMEMORY;
    }

    HRESULT hr = p->QueryInterface(riid, ppv);
    if (*ppv == NULL) {
        CoTaskMemFree(p);
    }

    return hr;
}

//
// An activator that refuses every activation (E760E244).
//

class CFailingActivator : public CSystemActivatorBase
{
public:
    CFailingActivator() : m_cRef(0) {}

    STDMETHOD(QueryInterface)(REFIID riid, void **ppv)
    {
        if (ppv == NULL) {
            return E_POINTER;
        }

        *ppv = NULL;
        if (riid == IID_IUnknown || riid == IID_ISystemActivator) {
            *ppv = this;
            AddRef();
            return S_OK;
        }

        return E_NOINTERFACE;
    }

    STDMETHOD_(ULONG, AddRef)()     { return InterlockedIncrement(&m_cRef); }

    STDMETHOD_(ULONG, Release)()
    {
        LONG cRef = InterlockedDecrement(&m_cRef);
        if (cRef == 0) {
            delete this;
        }

        return cRef;
    }

    STDMETHOD(GetClassObject)(IActivationPropertiesIn *pActProperties, IActivationPropertiesOut **ppActPropsOut)
    {
        UNREFERENCED_PARAMETER(pActProperties);
        *ppActPropsOut = NULL;
        return E_FAIL;
    }

    STDMETHOD(CreateInstance)(IUnknown *pUnkOuter, IActivationPropertiesIn *pActProperties, IActivationPropertiesOut **ppActPropsOut)
    {
        UNREFERENCED_PARAMETER(pUnkOuter);
        UNREFERENCED_PARAMETER(pActProperties);
        *ppActPropsOut = NULL;
        return E_FAIL;
    }

private:
    LONG m_cRef;
};

HRESULT CreateFailingActivator(REFIID riid, void **ppv)
{
    CFailingActivator *p = new CFailingActivator();
    if (p == NULL) {
        return E_OUTOFMEMORY;
    }

    HRESULT hr = p->QueryInterface(riid, ppv);
    if (*ppv == NULL) {
        CoTaskMemFree(p);
    }

    return hr;
}

//
// An activator that lets a class be activated only from a context of its own application
// (2E167EA7): the application property of the client's context against the class's application.
//

class CAppPartitionCheckActivator : public CSystemActivatorBase
{
public:
    CAppPartitionCheckActivator() : m_cRef(0) {}

    STDMETHOD(QueryInterface)(REFIID riid, void **ppv)
    {
        if (ppv == NULL) {
            return E_POINTER;
        }

        *ppv = NULL;
        if (riid == IID_IUnknown || riid == IID_ISystemActivator) {
            *ppv = this;
            AddRef();
            return S_OK;
        }

        return E_NOINTERFACE;
    }

    STDMETHOD_(ULONG, AddRef)()     { return InterlockedIncrement(&m_cRef); }

    STDMETHOD_(ULONG, Release)()
    {
        LONG cRef = InterlockedDecrement(&m_cRef);
        if (cRef == 0) {
            delete this;
        }

        return cRef;
    }

    STDMETHOD(GetClassObject)(IActivationPropertiesIn *pActProperties, IActivationPropertiesOut **ppActPropsOut)
    {
        return Activate(TRUE, NULL, pActProperties, ppActPropsOut);
    }

    STDMETHOD(CreateInstance)(IUnknown *pUnkOuter, IActivationPropertiesIn *pActProperties, IActivationPropertiesOut **ppActPropsOut)
    {
        return Activate(FALSE, pUnkOuter, pActProperties, ppActPropsOut);
    }

    virtual HRESULT Activate(BOOL fGetClassObject, IUnknown *pUnkOuter, IActivationPropertiesIn *pActIn,
                             IActivationPropertiesOut **ppActOut);

private:
    LONG m_cRef;
};

HRESULT CAppPartitionCheckActivator::Activate(BOOL fGetClassObject, IUnknown *pUnkOuter, IActivationPropertiesIn *pActIn,
                                              IActivationPropertiesOut **ppActOut)
{
    IActivationContextInfo *pContextInfo = NULL;
    IContext *pClient = NULL;
    IObjContext *pClientObj = NULL;
    IUnknown *pApplProperty = NULL;
    IComApplInfo *pClientAppl = NULL;
    IComClassInfo *pClassInfo = NULL;
    IComApplInfo *pClassAppl = NULL;
    GUID *pguidClientAppl = NULL;
    GUID *pguidClassAppl = NULL;
    CPFLAGS flags = 0;
    HRESULT hr;

    if (pActIn == NULL || ppActOut == NULL) {
        return E_INVALIDARG;
    }

    *ppActOut = NULL;
    hr = pActIn->QueryInterface(IID_IActivationContextInfo, (void **)&pContextInfo);
    if (hr != S_OK) {
        goto Done;
    }

    if (pContextInfo == NULL) {
        goto OutOfMemory;
    }

    hr = pContextInfo->GetClientContext(&pClient);
    if (hr != S_OK) {
        goto Done;
    }

    if (pClient == NULL) {
        goto OutOfMemory;
    }

    hr = pClient->QueryInterface(IID_IObjContext, (void **)&pClientObj);
    if (hr != S_OK) {
        goto Done;
    }

    if (pClientObj == NULL) {
        goto OutOfMemory;
    }

    pClientObj->GetProperty(GUID_ApplicationInfoProperty, &flags, &pApplProperty);
    if (pApplProperty == NULL) {
        hr = COMADMIN_E_PRIVATE_ACCESSDENIED;
        goto Done;
    }

    hr = pApplProperty->QueryInterface(IID_IComApplInfo, (void **)&pClientAppl);
    if (hr != S_OK) {
        goto Done;
    }

    if (pClientAppl == NULL) {
        goto OutOfMemory;
    }

    hr = pClientAppl->GetApplId(&pguidClientAppl);
    if (hr != S_OK) {
        goto Done;
    }

    if (pguidClientAppl == NULL) {
        goto OutOfMemory;
    }

    hr = pActIn->GetClassInfo(IID_IComClassInfo, (void **)&pClassInfo);
    if (hr != S_OK) {
        goto Done;
    }

    if (pClassInfo == NULL) {
        goto OutOfMemory;
    }

    hr = pClassInfo->GetApplication(IID_IComApplInfo, (void **)&pClassAppl);
    if (hr != S_OK) {
        goto Done;
    }

    if (pClassAppl == NULL) {
        goto OutOfMemory;
    }

    hr = pClassAppl->GetApplId(&pguidClassAppl);
    if (hr != S_OK) {
        goto Done;
    }

    if (pguidClassAppl == NULL) {
        goto OutOfMemory;
    }

    if (*pguidClientAppl != *pguidClassAppl) {
        hr = COMADMIN_E_PRIVATE_ACCESSDENIED;
        goto Done;
    }

    hr = fGetClassObject ? pActIn->DelegateGetClassObject(ppActOut) : pActIn->DelegateCreateInstance(pUnkOuter, ppActOut);
    goto Done;

OutOfMemory:
    hr = E_OUTOFMEMORY;

Done:
    if (pContextInfo != NULL) {
        pContextInfo->Release();
    }

    if (pClient != NULL) {
        pClient->Release();
    }

    if (pClientObj != NULL) {
        pClientObj->Release();
    }

    if (pApplProperty != NULL) {
        pApplProperty->Release();
    }

    if (pClientAppl != NULL) {
        pClientAppl->Release();
    }

    if (pClassInfo != NULL) {
        pClassInfo->Release();
    }

    if (pClassAppl != NULL) {
        pClassAppl->Release();
    }

    return hr;
}

HRESULT CreateAppPartitionCheckActivator(REFIID riid, void **ppv)
{
    CAppPartitionCheckActivator *p = new CAppPartitionCheckActivator();
    if (p == NULL) {
        return E_OUTOFMEMORY;
    }

    HRESULT hr = p->QueryInterface(riid, ppv);
    if (*ppv == NULL) {
        CoTaskMemFree(p);
    }

    return hr;
}

//
// The exports.
//

STDAPI PartitionAccessCheck(GUID *pguidPartition, BOOL *pfAllowed)
{
    IPartitionLookup *pLookup = NULL;
    IUserToken *pToken = NULL;
    IPartitionLookup *pDSLookup = NULL;
    BOOL fEnabled;
    HRESULT hr;

    if (pfAllowed == NULL) {
        return E_POINTER;
    }

    *pfAllowed = FALSE;
    hr = CoCreateInstance(CLSID_ComCatalog, NULL, CLSCTX_INPROC_SERVER, IID_IPartitionLookup, (void **)&pLookup);
    if (FAILED(hr)) {
        goto Done;
    }

    hr = pLookup->IsLocalStoreEnabled(&fEnabled);
    if (FAILED(hr)) {
        goto Done;
    }

    if (fEnabled) {
        hr = GetUserToken(TRUE, &pToken);
        if (FAILED(hr)) {
            goto Done;
        }

        hr = pLookup->IsPartitionValidForUserByToken(pToken, pguidPartition, pfAllowed);
        if (hr != S_FALSE) {
            goto AccessCheck;
        }
    }

    hr = pLookup->IsDSLookupEnabled(&fEnabled);
    if (FAILED(hr)) {
        goto Done;
    }

    if (!fEnabled) {
        hr = COMADMIN_E_INVALID_PARTITION;
        goto Done;
    }

    if (pToken == NULL) {
        hr = GetUserToken(TRUE, &pToken);
        if (FAILED(hr)) {
            goto Done;
        }
    }

    pDSLookup = CreateDSPartitionLookup();
    if (pDSLookup == NULL) {
        hr = E_OUTOFMEMORY;
        goto Done;
    }

    hr = pDSLookup->IsPartitionValidForUserByToken(pToken, pguidPartition, pfAllowed);
    if (hr == S_FALSE) {
        hr = COMADMIN_E_INVALID_PARTITION;
        goto Done;
    }

AccessCheck:
    if (hr == E_ACCESSDENIED) {
        hr = COMADMIN_E_PARTITION_ACCESSDENIED;
    }

Done:
    if (pLookup != NULL) {
        pLookup->Release();
        pLookup = NULL;
    }

    if (pToken != NULL) {
        pToken->Release();
        pToken = NULL;
    }

    if (pDSLookup != NULL) {
        pDSLookup->Release();
    }

    return hr;
}

STDAPI GetDefaultPartitionForSid(PSID psid, GUID *pguidPartition)
{
    CPartitionHelper helper(PartitionHelperClientContext);

    if (psid == NULL || pguidPartition == NULL) {
        return E_POINTER;
    }

    return helper.GetDefaultPartitionForSid(psid, pguidPartition);
}

STDAPI GetDefaultPartitionForCurrentUser(GUID *pguidPartition)
{
    CPartitionHelper helper(PartitionHelperClientContext);

    if (pguidPartition == NULL) {
        return E_POINTER;
    }

    return helper.GetDefaultPartitionForCurrentUser(pguidPartition);
}

STDAPI GetClassInfoForCurrentUser(REFCLSID rclsid, void **ppv)
{
    CPartitionHelper helper(PartitionHelperClientContext);

    return helper.GetClassInfoForCurrentUser(rclsid, ppv);
}

//
// The token object.
//

CUserToken::CUserToken(HANDLE hToken)
{
    m_cRef = 0;
    m_hToken = NULL;
    m_hKey = NULL;
    m_cbSid = 0;
    m_pSid = NULL;
    if (hToken == NULL || !DuplicateToken(hToken, SecurityIdentification, &m_hToken)) {
        m_hToken = NULL;
    }
}

CUserToken::~CUserToken()
{
    if (m_hToken != NULL) {
        CloseHandle(m_hToken);
    }
}

STDMETHODIMP CUserToken::QueryInterface(REFIID riid, void **ppv)
{
    if (ppv == NULL) {
        return E_POINTER;
    }

    *ppv = NULL;
    if (riid == IID_IUnknown || riid == IID_IUserToken) {
        *ppv = this;
        AddRef();
        return S_OK;
    }

    return E_NOINTERFACE;
}

STDMETHODIMP_(ULONG) CUserToken::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

STDMETHODIMP_(ULONG) CUserToken::Release()
{
    LONG cRef = InterlockedDecrement(&m_cRef);
    if (cRef == 0) {
        this->~CUserToken();
        CoTaskMemFree(this);
    }

    return cRef;
}

STDMETHODIMP CUserToken::GetUserClassesRootKey(HKEY *phKey)
{
    UNREFERENCED_PARAMETER(phKey);
    return E_NOTIMPL;
}

STDMETHODIMP CUserToken::ReleaseUserClassesRootKey()
{
    return E_NOTIMPL;
}

STDMETHODIMP CUserToken::GetUserSid(BYTE **ppSid, USHORT *pcbSid)
{
    *ppSid = (BYTE *)m_pSid;
    *pcbSid = m_cbSid;
    return S_OK;
}

//
// The token object holds its SID after itself.
//

HRESULT CreateUserToken(PSID psid, HANDLE hToken, REFIID riid, void **ppv)
{
    DWORD cbSid = GetLengthSid(psid);
    BYTE *pb = (BYTE *)CoTaskMemAlloc(sizeof(CUserToken) + cbSid);
    if (pb == NULL) {
        return E_OUTOFMEMORY;
    }

    CUserToken *pToken = new (pb) CUserToken(hToken);
    pToken->m_cbSid = (USHORT)cbSid;
    pToken->m_pSid = (PSID)(pb + sizeof(CUserToken));
    if (!CopySid(cbSid, pToken->m_pSid, psid)) {
        pToken->~CUserToken();
        CoTaskMemFree(pToken);
        DWORD dwError = GetLastError();
        return (int)dwError > 0 ? HRESULT_FROM_WIN32(GetLastError()) : (HRESULT)GetLastError();
    }

    HRESULT hr = pToken->QueryInterface(riid, ppv);
    if (FAILED(hr)) {
        pToken->~CUserToken();
        CoTaskMemFree(pToken);
    }

    return hr;
}
