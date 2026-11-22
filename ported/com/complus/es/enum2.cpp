//
// enum2.cpp: the enumerator of the objects of tier 2 a query found (tier2\enum2.cpp of the original
// tree; IEventSystemTier2::Query returns it).
//
// Reconstructed from es.dll of XP SP1 (76b96177-76b963fa; no tree has the source). The function after
// it (76b963fa, the DllMain hook of txf's worker queues) is txf's, not this file's.
//

#include "es.h"
#include "tier2.h"

// 76b963ca: the enumerator takes the array (CoTaskMemAlloc) and the references in it
CEnumUnknownTier2::CEnumUnknownTier2(IUnknown** rgpunk, ULONG cpunk)
{
    m_cRef = 0;
    m_iNext = 0;
    m_rgpunk = rgpunk;
    m_cpunk = cpunk;
    InterlockedIncrement(&g_cTier2Objects);
}

// 76b96177
CEnumUnknownTier2::~CEnumUnknownTier2()
{
    if (m_rgpunk != NULL)
    {
        for (ULONG i = 0; i < m_cpunk; i++)
            m_rgpunk[i]->Release();
        CoTaskMemFree(m_rgpunk);
    }
    InterlockedDecrement(&g_cTier2Objects);
}

// 76b961b6
STDMETHODIMP CEnumUnknownTier2::QueryInterface(REFIID riid, void** ppv)
{
    if (ppv == NULL)
        return E_POINTER;
    if (riid != IID_IUnknown && riid != IID_IEnumUnknown)
    {
        *ppv = NULL;
        return E_NOINTERFACE;
    }
    *ppv = (IEnumUnknown*)this;
    AddRef();
    return S_OK;
}

// 76b8985c
STDMETHODIMP_(ULONG) CEnumUnknownTier2::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

// 76b96370
STDMETHODIMP_(ULONG) CEnumUnknownTier2::Release()
{
    LONG cRef = InterlockedDecrement(&m_cRef);
    if (cRef != 0)
        return m_cRef;

    HRESULT hr = S_OK;
    ES_TRY
        delete this;
    ES_CATCH(hr)
    return 0;
}

// 76b96223. *pceltFetched is min(celt, the count of objects) even when fewer were left (the
// binary's; tier 1 reads all of them after a Reset).
STDMETHODIMP CEnumUnknownTier2::Next(ULONG celt, IUnknown** rgelt, ULONG* pceltFetched)
{
    HRESULT hr = S_OK;
    ES_TRY
        if (rgelt == NULL)
            ES_FAILFAST(ES_MSG_INTERNAL_ERROR, ES_CAT_TIER2);
        if (pceltFetched == NULL)
            ES_FAILFAST(ES_MSG_INTERNAL_ERROR, ES_CAT_TIER2);

        *pceltFetched = (celt < m_cpunk) ? celt : m_cpunk;
        hr = (*pceltFetched == 0) ? S_FALSE : S_OK;
        for (ULONG i = 0; i < *pceltFetched; i++)
        {
            if (m_iNext >= m_cpunk)
            {
                hr = S_FALSE;
                break;
            }
            rgelt[i] = m_rgpunk[m_iNext];
            rgelt[i]->AddRef();
            m_iNext++;
        }
    ES_CATCH(hr)
    return hr;
}

// 76b962d2
STDMETHODIMP CEnumUnknownTier2::Skip(ULONG celt)
{
    HRESULT hr = S_OK;
    ES_TRY
        if (m_rgpunk == NULL)
        {
            hr = S_FALSE;
        }
        else
        {
            m_iNext += celt;
            hr = (m_iNext < m_cpunk) ? S_OK : S_FALSE;
        }
    ES_CATCH(hr)
    return hr;
}

// 76b9632a
STDMETHODIMP CEnumUnknownTier2::Reset()
{
    HRESULT hr = S_OK;
    ES_TRY
        m_iNext = 0;
        hr = (m_rgpunk == NULL) ? S_FALSE : S_OK;
    ES_CATCH(hr)
    return hr;
}

// 76b94234 (es.dll's one E_NOTIMPL of one argument)
STDMETHODIMP CEnumUnknownTier2::Clone(IEnumUnknown** /* ppenum */)
{
    return E_NOTIMPL;
}
