# Mozilla's root certificates

`cacert.pem` is curl's bundle of the root certificates of Mozilla's root program
(`https://curl.se/ca/cacert.pem`, "Certificate data from Mozilla as of: Thu Nov 5 04:12:01 2026 GMT",
made by curl's `mk-ca-bundle.pl` 1.35 of Mozilla's `security/nss/lib/ckfw/builtins/certdata.txt`), taken
unchanged on 2026-11-22. It holds the roots Mozilla trusts to identify web sites. The data is Mozilla's,
under the **Mozilla Public License, version 2.0** (`https://mozilla.org/MPL/2.0/`), as `certdata.txt` is.

The port builds the store of third-party roots that XP's setup installs of it (initpki's resource
`IDR_AUTHROOTS`, the local machine's AuthRoot store), in place of XP's of 2002, whose roots have mostly
expired: `tools/xpsst.pl` in pass 0 of `ds\security\cryptoapi\pkitrust\initpki`
(`ported/.../initpki/makefile.inc`). Of the 118 roots, the 79 of an RSA key are kept, each trusted for
server authentication; the 39 of an elliptic-curve key are left out, since XP's crypto providers have no
elliptic curves (`GAPS.md`). The roots signed with SHA-256, SHA-384 and SHA-512 verify through the
SHA-2 support the port adds to crypt32 (`ported/ds/security/cryptoapi/pki/certstor/oidinfo.cpp.ntdiff`).

To take a newer bundle, replace `cacert.pem` with curl's current one and rebuild initpki.
