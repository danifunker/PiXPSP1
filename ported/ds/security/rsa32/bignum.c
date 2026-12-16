/*++

Module Name:

    bignum.c

Abstract:

    The three routines of the RSA library's multiple precision arithmetic that the system
    takes by name (public\internal\ds\inc\crypto\rsa_fast.h, rsa_math.h): Add, Sub and
    Compare over numbers of N DWORDs, the least significant first; and desparityonkey of
    des.h, which sets the parity bit of each byte of a DES key. fips.sys uses them (the
    random number generator of FIPS 186-2: fipsapi.c; the self tests: algself.c).
    The port's own, from their descriptions in those headers.

--*/

#include <windows.h>
#include "rsa_fast.h"
#include "rsa_math.h"
#include "des.h"

//
// A = B + C; returns the carry out of the most significant DWORD.
//

DWORD
Add (
    LPDWORD A,
    LPDWORD B,
    LPDWORD C,
    DWORD N
    )
{
    DWORD Carry = 0;
    DWORD i;

    for (i = 0; i < N; i += 1) {
        DWORD b = B[i];
        DWORD Sum = b + C[i];
        DWORD CarryOut = (Sum < b);

        Sum += Carry;
        CarryOut |= (Sum < Carry);
        A[i] = Sum;
        Carry = CarryOut;
    }

    return Carry;
}

//
// A = B - C; returns the borrow out of the most significant DWORD.
//

DWORD
Sub (
    LPDWORD A,
    LPDWORD B,
    LPDWORD C,
    DWORD N
    )
{
    DWORD Borrow = 0;
    DWORD i;

    for (i = 0; i < N; i += 1) {
        DWORD b = B[i];
        DWORD c = C[i];
        DWORD Difference = b - c;
        DWORD BorrowOut = (b < c);

        BorrowOut |= (Difference < Borrow);
        A[i] = Difference - Borrow;
        Borrow = BorrowOut;
    }

    return Borrow;
}

//
// 1 if A > B, 0 if A = B, -1 if A < B.
//

int
Compare (
    LPDWORD A,
    LPDWORD B,
    DWORD N
    )
{
    while (N != 0) {
        N -= 1;
        if (A[N] > B[N]) {
            return 1;
        }

        if (A[N] < B[N]) {
            return -1;
        }
    }

    return 0;
}

//
// Each byte of a DES key has seven bits of key and, as its least significant bit, the bit
// that makes the number of ones in the byte odd (FIPS 46-3).
//

void RSA32API
desparityonkey (
    UCHAR *pbKey,
    ULONG cbKey
    )
{
    ULONG i;

    for (i = 0; i < cbKey; i += 1) {
        UCHAR Byte = pbKey[i] & 0xFE;
        UCHAR Ones = Byte;

        Ones ^= Ones >> 4;
        Ones ^= Ones >> 2;
        Ones ^= Ones >> 1;
        pbKey[i] = Byte | (UCHAR)((Ones & 1) ^ 1);
    }
}
