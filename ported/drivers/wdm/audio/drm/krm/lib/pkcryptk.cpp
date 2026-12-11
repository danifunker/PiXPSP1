//-----------------------------------------------------------------------------
//
// File:   pkcryptk.cpp
//
// The public key library of the DRM kernel component (drmk.sys), for the
// machines the Windows trees have no binary of it for.
//
// krm\lib holds pkcryptk.lib for i386, amd64 and ia64 and no source: the
// elliptic curve arithmetic of Microsoft's DRM and nothing else. drmk.sys
// uses one routine of it, PKdecrypt, in KRMStubs::initStream: the user mode
// DRM client (drmclien.dll, which has no source either and is not on the
// port) sends a session key encrypted to the private key of the driver.
//
// This library does not hold that arithmetic. Every operation fails and
// clears its output. initStream of the tree did not look at the result of
// PKdecrypt (its own comment says so); the port makes it look
// (krmstubs.cpp), so the connection of a DRM client is refused and
// protected content is not played. Audio that is not protected never
// comes here. GAPS.md, "DRM in the kernel".
//
//-----------------------------------------------------------------------------

extern "C" {
#include <wdm.h>
}
#include <windef.h>
#include "pkcrypto.h"

#ifndef E_NOTIMPL
#define E_NOTIMPL ((HRESULT)0x80004001L)
#endif

CDRMPKCrypto::CDRMPKCrypto()
{
    pkd = NULL;
}

CDRMPKCrypto::~CDRMPKCrypto()
{
}

HRESULT CDRMPKCrypto::PKinit()
{
    return E_NOTIMPL;
}

HRESULT CDRMPKCrypto::PKencrypt(PUBKEY *pk, BYTE *in, BYTE *out)
{
    UNREFERENCED_PARAMETER(pk);
    UNREFERENCED_PARAMETER(in);
    RtlZeroMemory(out, PK_ENC_CIPHERTEXT_LEN);
    return E_NOTIMPL;
}

HRESULT CDRMPKCrypto::PKdecrypt(PRIVKEY *pk, BYTE *in, BYTE *out)
{
    UNREFERENCED_PARAMETER(pk);
    UNREFERENCED_PARAMETER(in);
    RtlZeroMemory(out, PK_ENC_PLAINTEXT_LEN);
    return E_NOTIMPL;
}

HRESULT CDRMPKCrypto::PKsign(PRIVKEY *privkey, BYTE *buffer, DWORD lbuf, BYTE *sign)
{
    UNREFERENCED_PARAMETER(privkey);
    UNREFERENCED_PARAMETER(buffer);
    UNREFERENCED_PARAMETER(lbuf);
    RtlZeroMemory(sign, PK_ENC_SIGNATURE_LEN);
    return E_NOTIMPL;
}

BOOL CDRMPKCrypto::PKverify(PUBKEY *pubkey, BYTE *buffer, DWORD lbuf, BYTE *sign)
{
    UNREFERENCED_PARAMETER(pubkey);
    UNREFERENCED_PARAMETER(buffer);
    UNREFERENCED_PARAMETER(lbuf);
    UNREFERENCED_PARAMETER(sign);
    return FALSE;
}

HRESULT CDRMPKCrypto::PKGenKeyPair(PUBKEY *pPub, PRIVKEY *pPriv)
{
    UNREFERENCED_PARAMETER(pPub);
    UNREFERENCED_PARAMETER(pPriv);
    return E_NOTIMPL;
}
