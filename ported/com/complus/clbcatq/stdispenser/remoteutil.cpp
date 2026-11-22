//
// remoteutil.cpp: the catalog server of a computer (comcat\remoteutil\remoteutil.cpp of the COM+ tree,
// which no tree has; clbcatq.dll, catsrvut.dll, comadmin.dll and comsetup.dll link it): the
// CatalogServer object of the computer (catsrv.dll, local or by DCOM), its session opened at the
// strongest security the server accepts, and the interface asked for. Written after the x86 XP SP1
// clbcatq.dll (770212ec, 77021409).
//

#include "stdispenser.h"
#include "catsrv.h"
#include <comsvcs.h>

static const float flSESSIONVERSION_LOWER = 3.0f;      // 77033344: the lowest the client speaks (COM+ 1.0)
static const float flSESSIONVERSION_UPPER = 4.0f;      // 770333e0: the highest (COM+ 1.5)

// The security of a session inside a transaction (no binary of the CD implements the class: the
// creation fails where it is not registered, and the session is not opened)
static const CLSID CLSID_TxSessionSecurity = {0xe423af7c, 0xfc2d, 0x11d2, {0xb1, 0x26, 0x00, 0x80, 0x5f, 0xc7, 0x32, 0x04}};  // 77038e30
static const IID IID_ITxSessionSecurity = {0xcb46e850, 0xfc2f, 0x11d2, {0xb1, 0x26, 0x00, 0x80, 0x5f, 0xc7, 0x32, 0x04}};     // 77038e20
struct ITxSessionSecurity : public IUnknown
{
	// (the names are this file's: the security to open a session on the catalog server of a computer)
	STDMETHOD(GetSessionSecurity)(LPCWSTR i_wszMachine, DWORD* o_pdwImpersonation, DWORD* o_pdwAuthentication) = 0;
};

// 770212ec: open the session of i_amqi[0] (ICatalogSession) with Kerberos and delegation, else NTLM
// and delegation, else NTLM and impersonation
static HRESULT InitializeSessionWithBestSecurity(MULTI_QI* i_amqi, ULONG i_cmqi, float* o_pflVerSession, LPCWSTR* i_pwszMachine,
				DWORD* o_pdwImpersonation, DWORD* o_pdwAuthentication)
{
	ICatalogSession*    pSession = (ICatalogSession*) i_amqi[0].pItf;
	DWORD               dwAuthentication;
	DWORD               dwImpersonation = RPC_C_IMP_LEVEL_DELEGATE;
	HRESULT             hr;

	dwAuthentication = RPC_C_AUTHN_GSS_KERBEROS;
	if (SUCCEEDED(CoSetProxyBlanket(pSession, dwAuthentication, RPC_C_AUTHZ_NONE, COLE_DEFAULT_PRINCIPAL, RPC_C_AUTHN_LEVEL_PKT_PRIVACY,
				dwImpersonation, COLE_DEFAULT_AUTHINFO, EOAC_DYNAMIC_CLOAKING)))
	{
		hr = pSession->InitializeSession(flSESSIONVERSION_LOWER, flSESSIONVERSION_UPPER, 0, o_pflVerSession);
		if (SUCCEEDED(hr))
			goto Done;
	}
	dwAuthentication = RPC_C_AUTHN_WINNT;
	if (SUCCEEDED(CoSetProxyBlanket(pSession, dwAuthentication, RPC_C_AUTHZ_NONE, COLE_DEFAULT_PRINCIPAL, RPC_C_AUTHN_LEVEL_PKT_PRIVACY,
				dwImpersonation, COLE_DEFAULT_AUTHINFO, EOAC_DYNAMIC_CLOAKING)))
	{
		hr = pSession->InitializeSession(flSESSIONVERSION_LOWER, flSESSIONVERSION_UPPER, 0, o_pflVerSession);
		if (SUCCEEDED(hr))
			goto Done;
	}
	dwAuthentication = RPC_C_AUTHN_WINNT;
	dwImpersonation = RPC_C_IMP_LEVEL_IMPERSONATE;
	hr = CoSetProxyBlanket(pSession, dwAuthentication, RPC_C_AUTHZ_NONE, COLE_DEFAULT_PRINCIPAL, RPC_C_AUTHN_LEVEL_PKT_PRIVACY,
				dwImpersonation, COLE_DEFAULT_AUTHINFO, EOAC_DYNAMIC_CLOAKING);
	if (FAILED(hr))
	{
		ASSERT(hr == S_OK || hr == E_OUTOFMEMORY);
		goto Done;
	}
	hr = pSession->InitializeSession(flSESSIONVERSION_LOWER, flSESSIONVERSION_UPPER, 0, o_pflVerSession);

Done:
	*o_pdwImpersonation = dwImpersonation;
	*o_pdwAuthentication = dwAuthentication;
	return hr;
}

// 77021409: the interface i_riid of the catalog server of i_wszMachine (NULL, empty or this computer:
// the local one), after its session is opened (*o_pflSessionVersion: the version the server speaks);
// o_pdwImpersonation and o_pdwAuthentication: the security the interface has (and the caller should
// give the interfaces it gets from it)
HRESULT GetCatalogServer(LPCWSTR i_wszMachine, REFIID i_riid, float* o_pflSessionVersion, BOOL* o_pf64BitQueryCells,
				DWORD* o_pdwImpersonation, DWORD* o_pdwAuthentication, LPVOID* o_ppItf)
{
	WCHAR               wszComputerName[0x104];
	DWORD               cchComputerName;
	COSERVERINFO        serverinfo;
	COSERVERINFO*       pServerInfo = NULL;
	MULTI_QI            amqi[3];
	IObjectContext*     pContext = NULL;
	ITxSessionSecurity* pTxSecurity = NULL;
	DWORD               dwImpersonation;
	DWORD               dwAuthentication;
	float               flSessionVersion = 0.0f;  // (left unset by the binary when the blanket of a
                                                // transaction's session fails)
	HRESULT             hr;

	ASSERT((0 != o_ppItf));
	if (0 == o_ppItf)
		return E_INVALIDARG;
	*o_ppItf = NULL;
	if (o_pflSessionVersion)
		*o_pflSessionVersion = 0.0f;
	if (o_pdwImpersonation)
		*o_pdwImpersonation = RPC_C_IMP_LEVEL_ANONYMOUS;
	if (o_pdwAuthentication)
		*o_pdwAuthentication = RPC_C_AUTHN_WINNT;
	if (o_pf64BitQueryCells)
		*o_pf64BitQueryCells = FALSE;

	memset(amqi, 0, sizeof(amqi));
	if (NULL != i_wszMachine)
	{
		cchComputerName = 0x104;
		if (!GetComputerNameW(wszComputerName, &cchComputerName))
			return (LONG) GetLastError() > 0 ? HRESULT_FROM_WIN32(GetLastError()) : (HRESULT) GetLastError();
		if (0 != _wcsicmp(i_wszMachine, wszComputerName) && 0 != wcslen(i_wszMachine))
		{
			serverinfo.pwszName = (LPWSTR) i_wszMachine;
			serverinfo.pAuthInfo = NULL;
			serverinfo.dwReserved1 = 0;
			serverinfo.dwReserved2 = 0;
			pServerInfo = &serverinfo;
		}
	}

	amqi[0].pIID = &IID_ICatalogSession;
	amqi[1].pIID = &i_riid;
	amqi[2].pIID = &IID_ICatalog64BitSupport;
	hr = CoCreateInstanceEx(CLSID_CatalogServer, NULL, CLSCTX_LOCAL_SERVER | CLSCTX_REMOTE_SERVER, pServerInfo, 3, amqi);
	if (FAILED(hr))
		goto Cleanup;
	if (S_OK != amqi[0].hr)
	{
		hr = COMADMIN_E_SESSION;
		goto Cleanup;
	}

// Inside a transaction the session takes the security of the transaction's caller:
	if (SUCCEEDED(CoGetObjectContext(IID_IObjectContext, (LPVOID*) &pContext)))
	{
		BOOL fInTransaction = pContext->IsInTransaction();
		pContext->Release();
		pContext = NULL;
		if (fInTransaction)
		{
			hr = CoCreateInstance(CLSID_TxSessionSecurity, NULL, CLSCTX_INPROC_SERVER | CLSCTX_INPROC_HANDLER, IID_ITxSessionSecurity, (LPVOID*) &pTxSecurity);
			if (FAILED(hr)) { ASSERT(hr == S_OK || hr == E_OUTOFMEMORY); goto Cleanup; }
			hr = pTxSecurity->GetSessionSecurity(i_wszMachine, &dwImpersonation, &dwAuthentication);
			if (FAILED(hr))
				goto Cleanup;
			if (SUCCEEDED(CoSetProxyBlanket(amqi[0].pItf, dwAuthentication, RPC_C_AUTHZ_NONE, COLE_DEFAULT_PRINCIPAL, RPC_C_AUTHN_LEVEL_PKT_PRIVACY,
						dwImpersonation, COLE_DEFAULT_AUTHINFO, EOAC_DYNAMIC_CLOAKING)))
			{
				hr = ((ICatalogSession*) amqi[0].pItf)->InitializeSession(flSESSIONVERSION_LOWER, flSESSIONVERSION_UPPER, 0, &flSessionVersion);
				if (FAILED(hr))
					goto Cleanup;
			}
			goto Session;
		}
	}
	hr = InitializeSessionWithBestSecurity(amqi, 3, &flSessionVersion, &i_wszMachine, &dwImpersonation, &dwAuthentication);
	if (FAILED(hr))
		goto Cleanup;

Session:
	hr = amqi[1].hr;
	if (FAILED(hr))
		goto Cleanup;
	*o_ppItf = amqi[1].pItf;
	hr = CoSetProxyBlanket(amqi[1].pItf, dwAuthentication, RPC_C_AUTHZ_NONE, COLE_DEFAULT_PRINCIPAL, RPC_C_AUTHN_LEVEL_PKT_PRIVACY,
				dwImpersonation, COLE_DEFAULT_AUTHINFO, EOAC_DYNAMIC_CLOAKING);
	if (o_pflSessionVersion)
		*o_pflSessionVersion = flSessionVersion;
	if (o_pdwImpersonation)
		*o_pdwImpersonation = dwImpersonation;
	if (o_pdwAuthentication)
		*o_pdwAuthentication = dwAuthentication;
	if (o_pf64BitQueryCells)
		*o_pf64BitQueryCells = FALSE;

Cleanup:
	if (FAILED(hr) && NULL != amqi[1].pItf)
	{
		amqi[1].pItf->Release();
		amqi[1].pItf = NULL;
	}
	if (NULL != amqi[0].pItf)
	{
		amqi[0].pItf->Release();
		amqi[0].pItf = NULL;
	}
	if (NULL != amqi[2].pItf)
	{
		amqi[2].pItf->Release();
		amqi[2].pItf = NULL;
	}
	if (NULL != pContext)
	{
		pContext->Release();
		pContext = NULL;
	}
	if (NULL != pTxSecurity)
		pTxSecurity->Release();
	return hr;
}
