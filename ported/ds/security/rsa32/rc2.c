/*++

Module Name:

    rc2.c

Abstract:

    The RC2 block cipher (RFC 2268) with the interface of rsa32.lib
    (public\internal\ds\inc\crypto\rc2.h): RC2Key and RC2KeyEx expand a key
    into the 64 words of a key table, RC2 encrypts or decrypts a block of 8
    bytes with it. The effective key size of RC2Key is the size of the key
    given (the 40 bits of the PKCS #12 key of an exported certificate);
    RC2KeyEx takes it in bits. As the other ciphers of the library, RC2 takes
    its output first, then its input: the chaining modes (modes.c) call it so.
    The tree has rsa32.lib only as a binary of x86; this is the port's own,
    from the RFC.

--*/

#include <windows.h>
#include <rc2.h>
#include <modes.h>

static const BYTE Rc2PiTable[256] = {
    0xd9, 0x78, 0xf9, 0xc4, 0x19, 0xdd, 0xb5, 0xed, 0x28, 0xe9, 0xfd, 0x79, 0x4a, 0xa0, 0xd8, 0x9d,
    0xc6, 0x7e, 0x37, 0x83, 0x2b, 0x76, 0x53, 0x8e, 0x62, 0x4c, 0x64, 0x88, 0x44, 0x8b, 0xfb, 0xa2,
    0x17, 0x9a, 0x59, 0xf5, 0x87, 0xb3, 0x4f, 0x13, 0x61, 0x45, 0x6d, 0x8d, 0x09, 0x81, 0x7d, 0x32,
    0xbd, 0x8f, 0x40, 0xeb, 0x86, 0xb7, 0x7b, 0x0b, 0xf0, 0x95, 0x21, 0x22, 0x5c, 0x6b, 0x4e, 0x82,
    0x54, 0xd6, 0x65, 0x93, 0xce, 0x60, 0xb2, 0x1c, 0x73, 0x56, 0xc0, 0x14, 0xa7, 0x8c, 0xf1, 0xdc,
    0x12, 0x75, 0xca, 0x1f, 0x3b, 0xbe, 0xe4, 0xd1, 0x42, 0x3d, 0xd4, 0x30, 0xa3, 0x3c, 0xb6, 0x26,
    0x6f, 0xbf, 0x0e, 0xda, 0x46, 0x69, 0x07, 0x57, 0x27, 0xf2, 0x1d, 0x9b, 0xbc, 0x94, 0x43, 0x03,
    0xf8, 0x11, 0xc7, 0xf6, 0x90, 0xef, 0x3e, 0xe7, 0x06, 0xc3, 0xd5, 0x2f, 0xc8, 0x66, 0x1e, 0xd7,
    0x08, 0xe8, 0xea, 0xde, 0x80, 0x52, 0xee, 0xf7, 0x84, 0xaa, 0x72, 0xac, 0x35, 0x4d, 0x6a, 0x2a,
    0x96, 0x1a, 0xd2, 0x71, 0x5a, 0x15, 0x49, 0x74, 0x4b, 0x9f, 0xd0, 0x5e, 0x04, 0x18, 0xa4, 0xec,
    0xc2, 0xe0, 0x41, 0x6e, 0x0f, 0x51, 0xcb, 0xcc, 0x24, 0x91, 0xaf, 0x50, 0xa1, 0xf4, 0x70, 0x39,
    0x99, 0x7c, 0x3a, 0x85, 0x23, 0xb8, 0xb4, 0x7a, 0xfc, 0x02, 0x36, 0x5b, 0x25, 0x55, 0x97, 0x31,
    0x2d, 0x5d, 0xfa, 0x98, 0xe3, 0x8a, 0x92, 0xae, 0x05, 0xdf, 0x29, 0x10, 0x67, 0x6c, 0xba, 0xc9,
    0xd3, 0x00, 0xe6, 0xcf, 0xe1, 0x9e, 0xa8, 0x2c, 0x63, 0x16, 0x01, 0x3f, 0x58, 0xe2, 0x89, 0xa9,
    0x0d, 0x38, 0x34, 0x1b, 0xab, 0x33, 0xff, 0xb0, 0xbb, 0x48, 0x0c, 0x5f, 0xb9, 0xb1, 0xcd, 0x2e,
    0xc5, 0xf3, 0xdb, 0x47, 0xe5, 0xa5, 0x9c, 0x77, 0x0a, 0xa6, 0x20, 0x68, 0xfe, 0x7f, 0xc1, 0xad
};

int
RSA32API
RC2KeyEx (
    WORD *keyTable,
    BYTE *key,
    DWORD keyLen,
    DWORD eSpace
    )

/*++

Routine Description:

    Expand a key of keyLen bytes (1 to 128) into the 64 words of a key table,
    its effective size eSpace bits (1 to 1024).

Return Value:

    1 if the key is expanded, 0 for a size out of range.

--*/

{
    BYTE Buffer[128];
    ULONG Index;
    ULONG Bytes;
    BYTE Mask;

    if ((keyLen == 0) || (keyLen > 128) || (eSpace == 0) || (eSpace > 1024)) {
        return 0;
    }

    for (Index = 0; Index < keyLen; Index += 1) {
        Buffer[Index] = key[Index];
    }

    for (Index = keyLen; Index < 128; Index += 1) {
        Buffer[Index] = Rc2PiTable[(Buffer[Index - 1] + Buffer[Index - keyLen]) & 0xFF];
    }

    Bytes = (eSpace + 7) / 8;
    Mask = (BYTE)(0xFF >> (8 * Bytes - eSpace));
    Buffer[128 - Bytes] = Rc2PiTable[Buffer[128 - Bytes] & Mask];
    for (Index = 128 - Bytes; Index > 0; Index -= 1) {
        Buffer[Index - 1] = Rc2PiTable[Buffer[Index] ^ Buffer[Index - 1 + Bytes]];
    }

    for (Index = 0; Index < 64; Index += 1) {
        keyTable[Index] = (WORD)(Buffer[2 * Index] | (Buffer[2 * Index + 1] << 8));
    }

    return 1;
}

int
RSA32API
RC2Key (
    WORD *pwKT,
    BYTE *pbKey,
    DWORD dwLen
    )
{
    return RC2KeyEx(pwKT, pbKey, dwLen, dwLen * 8);
}

#define ROL16(x, n) ((WORD)(((x) << (n)) | ((x) >> (16 - (n)))))
#define ROR16(x, n) ((WORD)(((x) >> (n)) | ((x) << (16 - (n)))))

void
RSA32API
RC2 (
    BYTE *pbOut,
    BYTE *pbIn,
    void *pwKT,
    int op
    )

/*++

Routine Description:

    Encrypt (op ENCRYPT) or decrypt (DECRYPT) the block of 8 bytes at pbIn
    with a key table, to pbOut (which may be pbIn).

--*/

{
    WORD *K = (WORD *)pwKT;
    WORD R[4];
    int Round;
    int j;

    R[0] = (WORD)(pbIn[0] | (pbIn[1] << 8));
    R[1] = (WORD)(pbIn[2] | (pbIn[3] << 8));
    R[2] = (WORD)(pbIn[4] | (pbIn[5] << 8));
    R[3] = (WORD)(pbIn[6] | (pbIn[7] << 8));

    if (op == ENCRYPT) {
        j = 0;
        for (Round = 0; Round < 16; Round += 1) {
            R[0] = (WORD)(R[0] + K[j++] + (R[3] & R[2]) + (~R[3] & R[1])); R[0] = ROL16(R[0], 1);
            R[1] = (WORD)(R[1] + K[j++] + (R[0] & R[3]) + (~R[0] & R[2])); R[1] = ROL16(R[1], 2);
            R[2] = (WORD)(R[2] + K[j++] + (R[1] & R[0]) + (~R[1] & R[3])); R[2] = ROL16(R[2], 3);
            R[3] = (WORD)(R[3] + K[j++] + (R[2] & R[1]) + (~R[2] & R[0])); R[3] = ROL16(R[3], 5);
            if ((Round == 4) || (Round == 10)) {
                R[0] = (WORD)(R[0] + K[R[3] & 63]);
                R[1] = (WORD)(R[1] + K[R[0] & 63]);
                R[2] = (WORD)(R[2] + K[R[1] & 63]);
                R[3] = (WORD)(R[3] + K[R[2] & 63]);
            }
        }

    } else {
        j = 63;
        for (Round = 15; Round >= 0; Round -= 1) {
            R[3] = ROR16(R[3], 5); R[3] = (WORD)(R[3] - K[j--] - (R[2] & R[1]) - (~R[2] & R[0]));
            R[2] = ROR16(R[2], 3); R[2] = (WORD)(R[2] - K[j--] - (R[1] & R[0]) - (~R[1] & R[3]));
            R[1] = ROR16(R[1], 2); R[1] = (WORD)(R[1] - K[j--] - (R[0] & R[3]) - (~R[0] & R[2]));
            R[0] = ROR16(R[0], 1); R[0] = (WORD)(R[0] - K[j--] - (R[3] & R[2]) - (~R[3] & R[1]));
            if ((Round == 5) || (Round == 11)) {
                R[3] = (WORD)(R[3] - K[R[2] & 63]);
                R[2] = (WORD)(R[2] - K[R[1] & 63]);
                R[1] = (WORD)(R[1] - K[R[0] & 63]);
                R[0] = (WORD)(R[0] - K[R[3] & 63]);
            }
        }
    }

    pbOut[0] = (BYTE)R[0]; pbOut[1] = (BYTE)(R[0] >> 8);
    pbOut[2] = (BYTE)R[1]; pbOut[3] = (BYTE)(R[1] >> 8);
    pbOut[4] = (BYTE)R[2]; pbOut[5] = (BYTE)(R[2] >> 8);
    pbOut[6] = (BYTE)R[3]; pbOut[7] = (BYTE)(R[3] >> 8);
}
