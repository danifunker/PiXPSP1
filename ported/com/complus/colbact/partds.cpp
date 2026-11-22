//
// partds.cpp: the partitions of the users in the directory, and the partition property of a
// context, of colbact.dll; written after the x86 image of the XP SP1 CD (comsvcs\colbact of the
// COM+ tree, which no tree has).
//
// A user's partitions are those of the partition set its object links (msCOM-UserPartitionSetLink:
// msCOM-PartitionLink, each partition's GUID its msCOM-ObjectId; the set's msCOM-DefaultPartitionLink
// the default). A user without a set takes that of the first container above it that has one, up
// to the first DC= of its distinguished name. The answers go to the cache of the machine
// (CPartitionCache), which only LocalSystem (rpcss) writes.
//

#include "colbact.h"
#include <winldap.h>
#include <ntdsapi.h>
#define SECURITY_WIN32
#include <security.h>

//
// The partition property (the GUID of the partition), marshaled by value.
//

static const WORD c_wMarshalVersion = 1;
static const WORD c_wMarshalFlags = 1;

CPartitionProperty *CPartitionProperty::Create(const GUID *pguid)
{
    void *pv = SafeMalloc(sizeof(CPartitionProperty));
    if (pv == NULL) {
        return NULL;
    }

    CPartitionProperty *p = new (pv) CPartitionProperty();
    p->AddRef();
    p->m_guidPartition = *pguid;
    return p;
}

STDMETHODIMP CPartitionProperty::QueryInterface(REFIID riid, void **ppv)
{
    if (ppv == NULL) {
        return E_POINTER;
    }

    *ppv = NULL;
    if (riid == IID_IUnknown || riid == IID_IMarshal) {
        *ppv = static_cast<IMarshal *>(this);

    } else if (riid == IID_IPartitionProperty) {
        *ppv = static_cast<IPartitionProperty *>(this);

    } else {
        return E_NOINTERFACE;
    }

    ((IUnknown *)*ppv)->AddRef();
    return S_OK;
}

STDMETHODIMP_(ULONG) CPartitionProperty::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

STDMETHODIMP_(ULONG) CPartitionProperty::Release()
{
    LONG cRef = InterlockedDecrement(&m_cRef);
    if (cRef == 0) {
        delete this;
    }

    return cRef;
}

STDMETHODIMP CPartitionProperty::GetUnmarshalClass(REFIID riid, void *pv, DWORD dwDestContext, void *pvDestContext,
                                                   DWORD mshlflags, CLSID *pCid)
{
    *pCid = CLSID_PartitionPropertyUnmarshal;
    return S_OK;
}

STDMETHODIMP CPartitionProperty::GetMarshalSizeMax(REFIID riid, void *pv, DWORD dwDestContext, void *pvDestContext,
                                                   DWORD mshlflags, DWORD *pSize)
{
    *pSize = 2 * sizeof(WORD) + sizeof(GUID);
    return S_OK;
}

STDMETHODIMP CPartitionProperty::MarshalInterface(IStream *pStm, REFIID riid, void *pv, DWORD dwDestContext,
                                                  void *pvDestContext, DWORD mshlflags)
{
    ULONG cb;

    pStm->Write(&c_wMarshalVersion, sizeof(WORD), &cb);
    pStm->Write(&c_wMarshalFlags, sizeof(WORD), &cb);
    pStm->Write(&m_guidPartition, sizeof(GUID), &cb);
    return S_OK;
}

STDMETHODIMP CPartitionProperty::UnmarshalInterface(IStream *pStm, REFIID riid, void **ppv)
{
    return E_NOTIMPL;
}

STDMETHODIMP CPartitionProperty::ReleaseMarshalData(IStream *pStm)
{
    return S_OK;
}

STDMETHODIMP CPartitionProperty::DisconnectObject(DWORD dwReserved)
{
    return S_OK;
}

STDMETHODIMP CPartitionProperty::GetPartitionID(GUID *pGuid)
{
    if (pGuid == NULL) {
        return E_POINTER;
    }

    *pGuid = m_guidPartition;
    return S_OK;
}

STDMETHODIMP CPartitionProperty::SetPartitionID(GUID *pGuid)
{
    if (pGuid == NULL) {
        return E_POINTER;
    }

    m_guidPartition = *pGuid;
    return S_OK;
}

//
// The directory.
//

static WCHAR c_wszFilter[] = L"(objectclass=*)";

//
// The partitions of the set linked from an object (and its default when asked).
//

HRESULT LdapGetUserPartitions(LPWSTR pwszHost, LPWSTR pwszDN, GUID **ppPartitions, DWORD *pcPartitions,
                              GUID *pguidDefault, ULONG *pulLdapError)
{
    WCHAR wszAttribute[0x104];
    WCHAR wszFilter[16];
    LPWSTR rgpwszAttributes[2];
    LDAPMessage *pResult = NULL;
    LDAP *pldap;
    LPWSTR *ppwszValues;
    LPWSTR *ppwszSet;
    berval **ppbvValues = NULL;
    ULONG ulError = 0;
    HRESULT hr = E_FAIL;

    memcpy(wszFilter, c_wszFilter, sizeof(wszFilter));
    rgpwszAttributes[0] = wszAttribute;
    rgpwszAttributes[1] = NULL;
    if (pwszDN == NULL || ppPartitions == NULL || pcPartitions == NULL) {
        return E_INVALIDARG;
    }

    *ppPartitions = NULL;
    *pcPartitions = 0;
    if (pulLdapError != NULL) {
        *pulLdapError = 0;
    }

    pldap = ldap_openW(pwszHost, LDAP_PORT);
    if (pldap == NULL) {
        ulError = GetLastError();
        goto Done;
    }

    ulError = ldap_bind_sW(pldap, NULL, NULL, LDAP_AUTH_NEGOTIATE);
    if (ulError != LDAP_SUCCESS) {
        goto Done;
    }

    lstrcpyW(wszAttribute, L"msCOM-UserPartitionSetLink");
    ulError = ldap_search_sW(pldap, pwszDN, LDAP_SCOPE_BASE, wszFilter, rgpwszAttributes, 0, &pResult);
    if (ulError != LDAP_SUCCESS) {
        goto Done;
    }

    ppwszValues = ldap_get_valuesW(pldap, pResult, wszAttribute);
    if (ppwszValues == NULL) {
        hr = S_OK;
        goto Release;
    }

    ldap_msgfree(pResult);
    pResult = NULL;

    if (pguidDefault != NULL) {
        LPWSTR *ppwszDefault;

        ppwszSet = ppwszValues;
        lstrcpyW(wszAttribute, L"msCOM-DefaultPartitionLink");
        ulError = ldap_search_sW(pldap, ppwszValues[0], LDAP_SCOPE_SUBTREE, wszFilter, rgpwszAttributes, 0, &pResult);
        if (ulError != LDAP_SUCCESS) {
            goto Release;
        }

        ppwszDefault = ldap_get_valuesW(pldap, pResult, wszAttribute);
        ppwszValues = ppwszDefault;
        if (ppwszDefault == NULL) {
            *pguidDefault = GUID_NULL;

        } else {
            ldap_msgfree(pResult);
            pResult = NULL;
            lstrcpyW(wszAttribute, L"msCOM-ObjectId");
            ulError = ldap_search_sW(pldap, ppwszDefault[0], LDAP_SCOPE_SUBTREE, wszFilter, rgpwszAttributes, 0, &pResult);
            if (ulError != LDAP_SUCCESS) {
                goto Release;
            }

            ppbvValues = ldap_get_values_lenW(pldap, pResult, wszAttribute);
            ldap_msgfree(pResult);
            pResult = NULL;
            if (ppbvValues == NULL) {
                goto Release;
            }

            if (ppbvValues[0] == NULL || ppbvValues[0]->bv_val == NULL) {
                goto FreeValues;
            }

            *pguidDefault = *(GUID *)ppbvValues[0]->bv_val;
            ldap_value_free_len(ppbvValues);
            ppbvValues = NULL;

            //
            // (The values of the default link are not freed: as the binary.)
            //
        }

        hr = S_OK;
        ppwszValues = ppwszSet;
    }

    lstrcpyW(wszAttribute, L"msCOM-PartitionLink");
    ulError = ldap_search_sW(pldap, ppwszValues[0], LDAP_SCOPE_SUBTREE, wszFilter, rgpwszAttributes, 0, &pResult);
    ldap_value_freeW(ppwszValues);
    ppwszValues = NULL;
    if (ulError != LDAP_SUCCESS) {
        goto Done;
    }

    ppwszValues = ldap_get_valuesW(pldap, pResult, wszAttribute);
    if (ppwszValues == NULL) {
        hr = S_OK;
        goto Release;
    }

    ldap_msgfree(pResult);
    pResult = NULL;
    *pcPartitions = ldap_count_valuesW(ppwszValues);
    *ppPartitions = (GUID *)CoTaskMemAlloc(*pcPartitions * sizeof(GUID));
    if (*ppPartitions == NULL) {
        hr = E_OUTOFMEMORY;
        goto Release;
    }

    for (DWORD i = 0; ppwszValues[i] != NULL; i++) {
        lstrcpyW(wszAttribute, L"msCOM-ObjectId");
        ulError = ldap_search_sW(pldap, ppwszValues[i], LDAP_SCOPE_SUBTREE, wszFilter, rgpwszAttributes, 0, &pResult);
        if (ulError != LDAP_SUCCESS) {
            goto Release;
        }

        ppbvValues = ldap_get_values_lenW(pldap, pResult, wszAttribute);
        ldap_msgfree(pResult);
        pResult = NULL;
        if (ppbvValues == NULL || ppbvValues[0] == NULL || ppbvValues[0]->bv_val == NULL) {

            //
            // (The array is freed but left to the caller with its count: as the binary.)
            //

            CoTaskMemFree(*ppPartitions);
            goto FreeValues;
        }

        (*ppPartitions)[i] = *(GUID *)ppbvValues[0]->bv_val;
        ldap_value_free_len(ppbvValues);
        ppbvValues = NULL;
    }

    hr = S_OK;

FreeValues:
    if (ppbvValues != NULL) {
        ldap_value_free_len(ppbvValues);
    }

Release:
    if (ppwszValues != NULL) {
        ldap_value_freeW(ppwszValues);
    }

Done:
    if (pResult != NULL) {
        ldap_msgfree(pResult);
    }

    if (pldap != NULL) {
        ldap_unbind(pldap);
    }

    if (pulLdapError != NULL) {
        *pulLdapError = ulError;
    }

    return hr;
}

//
// The default partition of the set linked from an object.
//

HRESULT LdapGetDefaultPartition(LPWSTR pwszHost, LPWSTR pwszDN, GUID **ppguidDefault, ULONG *pulLdapError)
{
    WCHAR wszAttribute[0x104];
    WCHAR wszFilter[16];
    LPWSTR rgpwszAttributes[2];
    LDAPMessage *pResult = NULL;
    LDAP *pldap;
    LPWSTR *ppwszValues = NULL;
    berval **ppbvValues;
    ULONG ulError = 0;
    HRESULT hr = E_FAIL;

    memcpy(wszFilter, c_wszFilter, sizeof(wszFilter));
    rgpwszAttributes[0] = wszAttribute;
    rgpwszAttributes[1] = NULL;
    if (pwszDN == NULL || ppguidDefault == NULL) {
        return E_INVALIDARG;
    }

    *ppguidDefault = NULL;
    if (pulLdapError != NULL) {
        *pulLdapError = 0;
    }

    pldap = ldap_openW(pwszHost, LDAP_PORT);
    if (pldap == NULL) {
        ulError = GetLastError();
        goto Done;
    }

    ulError = ldap_bind_sW(pldap, NULL, NULL, LDAP_AUTH_NEGOTIATE);
    if (ulError != LDAP_SUCCESS) {
        goto Done;
    }

    lstrcpyW(wszAttribute, L"msCOM-UserPartitionSetLink");
    ulError = ldap_search_sW(pldap, pwszDN, LDAP_SCOPE_BASE, wszFilter, rgpwszAttributes, 0, &pResult);
    if (ulError != LDAP_SUCCESS) {
        goto Done;
    }

    ppwszValues = ldap_get_valuesW(pldap, pResult, wszAttribute);
    if (ppwszValues == NULL) {
        hr = S_OK;
        goto Release;
    }

    ldap_msgfree(pResult);
    pResult = NULL;
    lstrcpyW(wszAttribute, L"msCOM-DefaultPartitionLink");
    ulError = ldap_search_sW(pldap, ppwszValues[0], LDAP_SCOPE_SUBTREE, wszFilter, rgpwszAttributes, 0, &pResult);
    ldap_value_freeW(ppwszValues);
    ppwszValues = NULL;
    if (ulError != LDAP_SUCCESS) {
        goto Done;
    }

    ppwszValues = ldap_get_valuesW(pldap, pResult, wszAttribute);
    if (ppwszValues == NULL) {
        hr = E_FAIL;
        goto Release;
    }

    ldap_msgfree(pResult);
    pResult = NULL;
    lstrcpyW(wszAttribute, L"msCOM-ObjectId");
    ulError = ldap_search_sW(pldap, ppwszValues[0], LDAP_SCOPE_SUBTREE, wszFilter, rgpwszAttributes, 0, &pResult);
    if (ulError != LDAP_SUCCESS) {
        goto Release;
    }

    ppbvValues = ldap_get_values_lenW(pldap, pResult, wszAttribute);
    ldap_msgfree(pResult);
    pResult = NULL;
    *ppguidDefault = (GUID *)CoTaskMemAlloc(sizeof(GUID));
    if (*ppguidDefault == NULL) {
        hr = E_OUTOFMEMORY;

    } else if (ppbvValues != NULL && ppbvValues[0] != NULL && ppbvValues[0]->bv_val != NULL) {
        **ppguidDefault = *(GUID *)ppbvValues[0]->bv_val;
        ldap_value_free_len(ppbvValues);
        hr = S_OK;
        goto Release;

    } else {

        //
        // (Freed but left to the caller: as the binary.)
        //

        CoTaskMemFree(*ppguidDefault);
    }

    if (ppbvValues != NULL) {
        ldap_value_free_len(ppbvValues);
    }

Release:
    if (ppwszValues != NULL) {
        ldap_value_freeW(ppwszValues);
    }

Done:
    if (pResult != NULL) {
        ldap_msgfree(pResult);
    }

    if (pldap != NULL) {
        ldap_unbind(pldap);
    }

    if (pulLdapError != NULL) {
        *pulLdapError = ulError;
    }

    return hr;
}

//
// The container of an object (its distinguished name without its first RDN), until DC=.
//

HRESULT NextParentDN(LPWSTR *ppwszDN)
{
    LPCWCH pwszKey;
    LPCWCH pwszVal;
    DWORD cKey;
    DWORD cVal;

    if (ppwszDN == NULL || *ppwszDN == NULL) {
        return E_POINTER;
    }

    LPCWCH pwsz = *ppwszDN;
    DWORD cch = (DWORD)wcslen(pwsz);
    if (cch < 3) {
        return FALSE;
    }

    if (DsGetRdnW(&pwsz, &cch, &pwszKey, &cKey, &pwszVal, &cVal) != ERROR_SUCCESS || pwsz == NULL) {
        return FALSE;
    }

    if (cch != 0 && *pwsz == L',') {
        pwsz++;
        cch--;
    }

    if (cch == 0) {
        return FALSE;
    }

    if (pwsz != NULL && cch >= 2 && (pwsz[0] == L'D' || pwsz[0] == L'd') && (pwsz[1] == L'C' || pwsz[1] == L'c')) {
        return FALSE;
    }

    *ppwszDN = (LPWSTR)pwsz;
    return TRUE;
}

//
// The partition lookup of the directory.
//

IPartitionLookup *CreateDSPartitionLookup()
{
    void *pv = CoTaskMemAlloc(sizeof(CDSPartitionLookup));
    if (pv == NULL) {
        return NULL;
    }

    CDSPartitionLookup *p = new (pv) CDSPartitionLookup();
    p->AddRef();
    return p;
}

STDMETHODIMP CDSPartitionLookup::QueryInterface(REFIID riid, void **ppv)
{
    if (ppv == NULL) {
        return E_POINTER;
    }

    *ppv = NULL;
    if (riid == IID_IUnknown || riid == IID_IPartitionLookup) {
        *ppv = this;
        AddRef();
        return S_OK;
    }

    return E_NOINTERFACE;
}

STDMETHODIMP_(ULONG) CDSPartitionLookup::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

STDMETHODIMP_(ULONG) CDSPartitionLookup::Release()
{
    LONG cRef = InterlockedDecrement(&m_cRef);
    if (cRef == 0) {
        delete this;
    }

    return cRef;
}

STDMETHODIMP CDSPartitionLookup::GetDefaultPartitionForUser(IPartitionProperty **ppPartitionProperty)
{
    return E_NOTIMPL;
}

STDMETHODIMP CDSPartitionLookup::IsPartitionValidForUser(GUID *pguidPartitionId, BOOL *pfIsPartitionValid)
{
    return E_NOTIMPL;
}

STDMETHODIMP CDSPartitionLookup::IsLocalStoreEnabled(BOOL *pfEnabled)
{
    return E_NOTIMPL;
}

STDMETHODIMP CDSPartitionLookup::IsDSLookupEnabled(BOOL *pfEnabled)
{
    return E_NOTIMPL;
}

//
// The distinguished name of the caller (impersonating the RPC client when the thread has no
// token), on the stack of the caller of the macro.
//

#define GET_CALLER_DN(pwszName, fOk)                                                    \
    {                                                                                   \
        HANDLE hThreadToken = NULL;                                                     \
        BOOL fImpersonating = FALSE;                                                    \
        ULONG cchName = 0;                                                              \
                                                                                        \
        if (!OpenThreadToken(GetCurrentThread(), TOKEN_QUERY, TRUE, &hThreadToken)) {   \
            fImpersonating = (RpcImpersonateClient(NULL) == RPC_S_OK);                  \
        } else {                                                                        \
            CloseHandle(hThreadToken);                                                  \
        }                                                                               \
                                                                                        \
        GetUserNameExW(NameFullyQualifiedDN, NULL, &cchName);                           \
        pwszName = (LPWSTR)_alloca((cchName * sizeof(WCHAR) + 3) & ~3);                 \
        fOk = GetUserNameExW(NameFullyQualifiedDN, pwszName, &cchName);                 \
        if (fImpersonating) {                                                           \
            RpcRevertToSelf();                                                          \
        }                                                                               \
    }

STDMETHODIMP CDSPartitionLookup::GetDefaultPartitionForUserByToken(IUserToken *pUserToken,
                                                                   IPartitionProperty **ppPartitionProperty)
{
    CPartitionCache *pCache = NULL;
    GUID guidPartition = GUID_NULL;
    BYTE *pSid = NULL;
    USHORT cbSid;
    LPWSTR pwszName;
    LPWSTR pwszDN;
    BOOL fOk;
    HRESULT hr;

    if (pUserToken == NULL || ppPartitionProperty == NULL) {
        return E_POINTER;
    }

    *ppPartitionProperty = NULL;
    hr = pUserToken->GetUserSid(&pSid, &cbSid);
    if (hr != S_OK) {
        return hr;
    }

    if (g_fUsePartitionCache) {
        pCache = GetPartitionCache();
        if (pCache == NULL) {
            return E_OUTOFMEMORY;
        }

        hr = pCache->LookupSidDefault(pSid, &guidPartition);
        if (hr == S_OK) {
            goto Create;
        }
    }

    GET_CALLER_DN(pwszName, fOk);
    if (!fOk) {
        return S_FALSE;
    }

    pwszDN = pwszName;
    for (;;) {
        GUID *pguidDefault;

        if (pCache != NULL) {
            hr = pCache->LookupNameDefault(pwszDN, &guidPartition);
            if (hr == S_OK) {
                break;
            }
        }

        pguidDefault = NULL;
        hr = LdapGetDefaultPartition(NULL, pwszDN, &pguidDefault, NULL);
        if (hr != S_OK) {
            return hr;
        }

        if (pguidDefault == NULL) {
            if (NextParentDN(&pwszDN)) {
                continue;
            }

            break;
        }

        guidPartition = *pguidDefault;
        CoTaskMemFree(pguidDefault);
        if (pCache != NULL) {

            //
            // Every name from the user's up to the one that had the set.
            //

            LPWSTR pwszFound = pwszDN;
            pCache->AddName(pwszFound, &guidPartition, TRUE, TRUE);
            for (pwszDN = pwszName; wcscmp(pwszFound, pwszDN) != 0; ) {
                HRESULT hrAdd = pCache->AddName(pwszDN, &guidPartition, TRUE, TRUE);
                if (!NextParentDN(&pwszDN) || FAILED(hrAdd)) {
                    break;
                }
            }
        }

        hr = S_OK;
        break;
    }

    if (pCache != NULL) {
        pCache->AddSid(pSid, &guidPartition, TRUE, TRUE);
        hr = S_OK;
    }

    if (hr != S_OK) {
        return hr;
    }

Create:
    CPartitionProperty *pProperty = CPartitionProperty::Create(&guidPartition);
    *ppPartitionProperty = (pProperty != NULL) ? static_cast<IPartitionProperty *>(pProperty) : NULL;
    return *ppPartitionProperty != NULL ? S_OK : E_OUTOFMEMORY;
}

//
// (The cache answers 0x8007000C for a partition known not to be valid; the binary compares the
// answer with 0xC, which it never is, and asks the directory again. Kept as it is.)
//

#define CACHE_KNOWN_INVALID_AS_COMPARED     0xC

STDMETHODIMP CDSPartitionLookup::IsPartitionValidForUserByToken(IUserToken *pUserToken, GUID *pguidPartitionId,
                                                                BOOL *pfIsPartitionValid)
{
    CPartitionCache *pCache = NULL;
    BYTE *pSid = NULL;
    USHORT cbSid;
    BOOL fValid = FALSE;
    BOOL fDefault = FALSE;
    LPWSTR pwszName;
    LPWSTR pwszDN;
    BOOL fOk;
    HRESULT hr;

    if (pUserToken == NULL || pguidPartitionId == NULL || pfIsPartitionValid == NULL) {
        return E_POINTER;
    }

    *pfIsPartitionValid = FALSE;
    hr = pUserToken->GetUserSid(&pSid, &cbSid);
    if (hr != S_OK) {
        return hr;
    }

    if (g_fUsePartitionCache) {
        pCache = GetPartitionCache();
        if (pCache == NULL) {
            return E_OUTOFMEMORY;
        }

        hr = pCache->IsValidForSid(pSid, pguidPartitionId);
        if (hr == S_OK) {
            fValid = TRUE;
            goto Answer;
        }

        if (hr == CACHE_KNOWN_INVALID_AS_COMPARED) {
            goto Known;
        }
    }

    GET_CALLER_DN(pwszName, fOk);
    if (!fOk) {
        return S_FALSE;
    }

    pwszDN = pwszName;
    for (;;) {
        GUID *pPartitions = NULL;
        DWORD cPartitions = 0;
        GUID guidDefault = GUID_NULL;

        if (pCache != NULL) {
            hr = pCache->IsValidForName(pwszDN, pguidPartitionId);
            if (hr == S_OK) {
                fValid = TRUE;
                goto AddSid;
            }

            if (hr == CACHE_KNOWN_INVALID_AS_COMPARED) {
                goto Known;
            }
        }

        hr = LdapGetUserPartitions(NULL, pwszDN, &pPartitions, &cPartitions, &guidDefault, NULL);
        if (hr != S_OK) {
            return hr;
        }

        if (pPartitions == NULL) {
            if (NextParentDN(&pwszDN)) {
                continue;
            }

            goto AddSid;
        }

        for (DWORD i = 0; i < cPartitions; i++) {
            if (pPartitions[i] == *pguidPartitionId) {
                fDefault = (guidDefault == *pguidPartitionId);
                fValid = TRUE;
                break;
            }
        }

        CoTaskMemFree(pPartitions);
        if (pCache != NULL) {
            LPWSTR pwszFound = pwszDN;
            pCache->AddName(pwszFound, pguidPartitionId, fDefault, fValid);
            for (pwszDN = pwszName; wcscmp(pwszFound, pwszDN) != 0; ) {
                HRESULT hrAdd = pCache->AddName(pwszDN, pguidPartitionId, fDefault, fValid);
                if (!NextParentDN(&pwszDN) || FAILED(hrAdd)) {
                    break;
                }
            }
        }

        break;
    }

AddSid:
    if (pCache != NULL) {
        pCache->AddSid(pSid, pguidPartitionId, fDefault, fValid);
    }

Known:
    hr = S_OK;

Answer:
    *pfIsPartitionValid = fValid;
    return hr;
}
