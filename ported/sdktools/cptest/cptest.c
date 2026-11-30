/*++

Module Name:

    cptest.c

Abstract:

    A machine key container kept over a restart: "cptest make" makes the
    container with a signature and an exchange key pair, signs a text and
    writes the signature to a file, and ends without releasing the container;
    "cptest check" opens the container and verifies the signature;
    "cptest delete" removes the container. The port's own.

--*/

#include <windows.h>
#include <wincrypt.h>
#include <stdio.h>
#include <string.h>

#define CONTAINER "PiXP cptest"
#define SIGFILE   "c:\\cptest.sig"

static const char Text[] = "The text cptest signs.";

static int Fail(const char *What)
{
    printf("%s failed: %08lx\n", What, GetLastError());
    return 1;
}

int __cdecl main(int argc, char **argv)
{
    HCRYPTPROV Prov;
    HCRYPTKEY Key;
    HCRYPTHASH Hash;
    BYTE Sig[1024];
    DWORD Len;
    FILE *File;
    const char *Cmd = argc > 1 ? argv[1] : "";

    if (!strcmp(Cmd, "delete")) {
        if (!CryptAcquireContextA(&Prov, CONTAINER, NULL, PROV_RSA_FULL,
                                  CRYPT_MACHINE_KEYSET | CRYPT_DELETEKEYSET)) {
            return Fail("CryptAcquireContext(DELETEKEYSET)");
        }
        printf("container deleted\n");
        return 0;
    }

    if (!strcmp(Cmd, "make")) {
        if (!CryptAcquireContextA(&Prov, CONTAINER, NULL, PROV_RSA_FULL, CRYPT_MACHINE_KEYSET)) {
            if (GetLastError() != (DWORD)NTE_BAD_KEYSET) {
                return Fail("CryptAcquireContext");
            }
            if (!CryptAcquireContextA(&Prov, CONTAINER, NULL, PROV_RSA_FULL,
                                      CRYPT_MACHINE_KEYSET | CRYPT_NEWKEYSET)) {
                return Fail("CryptAcquireContext(NEWKEYSET)");
            }
            printf("container made\n");
        } else {
            printf("container was there\n");
        }

        if (!CryptGetUserKey(Prov, AT_KEYEXCHANGE, &Key)) {
            printf("no exchange key (%08lx): generated\n", GetLastError());
            if (!CryptGenKey(Prov, AT_KEYEXCHANGE, 0, &Key)) {
                return Fail("CryptGenKey(AT_KEYEXCHANGE)");
            }
        }

        if (!CryptGetUserKey(Prov, AT_SIGNATURE, &Key)) {
            printf("no signature key (%08lx): generated\n", GetLastError());
            if (!CryptGenKey(Prov, AT_SIGNATURE, 0, &Key)) {
                return Fail("CryptGenKey(AT_SIGNATURE)");
            }
        }

        if (!CryptCreateHash(Prov, CALG_MD5, 0, 0, &Hash) ||
            !CryptHashData(Hash, (const BYTE *)Text, sizeof(Text), 0)) {
            return Fail("hash");
        }

        Len = sizeof(Sig);
        if (!CryptSignHashA(Hash, AT_SIGNATURE, NULL, 0, Sig, &Len)) {
            return Fail("CryptSignHash");
        }

        File = fopen(SIGFILE, "wb");
        if (File == NULL || fwrite(Sig, 1, Len, File) != Len) {
            printf("cannot write %s\n", SIGFILE);
            return 1;
        }

        fclose(File);
        printf("signature of %lu bytes written; the container is not released\n", Len);
        return 0;
    }

    if (!strcmp(Cmd, "check")) {
        if (!CryptAcquireContextA(&Prov, CONTAINER, NULL, PROV_RSA_FULL, CRYPT_MACHINE_KEYSET)) {
            return Fail("CryptAcquireContext");
        }

        if (!CryptGetUserKey(Prov, AT_KEYEXCHANGE, &Key)) {
            return Fail("CryptGetUserKey(AT_KEYEXCHANGE)");
        }

        if (!CryptGetUserKey(Prov, AT_SIGNATURE, &Key)) {
            return Fail("CryptGetUserKey(AT_SIGNATURE)");
        }

        File = fopen(SIGFILE, "rb");
        if (File == NULL) {
            printf("cannot read %s\n", SIGFILE);
            return 1;
        }

        Len = (DWORD)fread(Sig, 1, sizeof(Sig), File);
        fclose(File);
        if (!CryptCreateHash(Prov, CALG_MD5, 0, 0, &Hash) ||
            !CryptHashData(Hash, (const BYTE *)Text, sizeof(Text), 0)) {
            return Fail("hash");
        }

        if (!CryptVerifySignatureA(Hash, Sig, Len, Key, NULL, 0)) {
            return Fail("CryptVerifySignature");
        }

        printf("PASS: both key pairs are there and the signature verifies\n");
        return 0;
    }

    printf("usage: cptest make | check | delete\n");
    return 1;
}
