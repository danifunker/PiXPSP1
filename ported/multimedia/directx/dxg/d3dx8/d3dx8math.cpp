/*++

Module Name:

    d3dx8math.cpp

Abstract:

    Three matrix functions of D3DX 8, as the DirectX 8 SDK documents them and d3dx8math.h
    declares them: D3DXMatrixMultiply, D3DXMatrixRotationX, D3DXMatrixRotationY and
    D3DXMatrixPerspectiveFovLH. dxdiag's Direct3D 8 test calls them (testd3d8.cpp), and
    D3DXMATRIX's operator * and *= (d3dx8math.inl, inline) call D3DXMatrixMultiply.

    D3DX's convention: row vectors (v' = v * M), so M1 * M2 is the transformation M1
    followed by M2; _41.._43 hold the translation. The rest of D3DX's math is not here.

--*/

#include <windows.h>
#include <math.h>
#include <d3dx8.h>


D3DXMATRIX* WINAPI
D3DXMatrixMultiply(
    D3DXMATRIX *pOut,
    CONST D3DXMATRIX *pM1,
    CONST D3DXMATRIX *pM2
    )

/*++

Routine Description:

    pOut = pM1 * pM2. The product is formed in a local matrix and copied out, so pOut may be
    pM1 or pM2 (operator *= passes this as both pOut and pM1).

--*/

{
    FLOAT r[4][4];
    UINT i, j;

    for (i = 0; i < 4; i++) {
        for (j = 0; j < 4; j++) {
            r[i][j] = pM1->m[i][0] * pM2->m[0][j] +
                      pM1->m[i][1] * pM2->m[1][j] +
                      pM1->m[i][2] * pM2->m[2][j] +
                      pM1->m[i][3] * pM2->m[3][j];
        }
    }
    for (i = 0; i < 4; i++) {
        for (j = 0; j < 4; j++) {
            pOut->m[i][j] = r[i][j];
        }
    }
    return pOut;
}


D3DXMATRIX* WINAPI
D3DXMatrixRotationX(
    D3DXMATRIX *pOut,
    FLOAT Angle
    )

/*++

Routine Description:

    A rotation of Angle radians about the x axis, clockwise looking along +x toward the
    origin (the SDK's left-handed sense):

        1   0   0   0
        0   c   s   0
        0  -s   c   0
        0   0   0   1

--*/

{
    FLOAT c = cosf(Angle);
    FLOAT s = sinf(Angle);

    pOut->_11 = 1.0f; pOut->_12 = 0.0f; pOut->_13 = 0.0f; pOut->_14 = 0.0f;
    pOut->_21 = 0.0f; pOut->_22 = c;    pOut->_23 = s;    pOut->_24 = 0.0f;
    pOut->_31 = 0.0f; pOut->_32 = -s;   pOut->_33 = c;    pOut->_34 = 0.0f;
    pOut->_41 = 0.0f; pOut->_42 = 0.0f; pOut->_43 = 0.0f; pOut->_44 = 1.0f;
    return pOut;
}


D3DXMATRIX* WINAPI
D3DXMatrixRotationY(
    D3DXMATRIX *pOut,
    FLOAT Angle
    )

/*++

Routine Description:

    A rotation of Angle radians about the y axis:

        c   0  -s   0
        0   1   0   0
        s   0   c   0
        0   0   0   1

--*/

{
    FLOAT c = cosf(Angle);
    FLOAT s = sinf(Angle);

    pOut->_11 = c;    pOut->_12 = 0.0f; pOut->_13 = -s;   pOut->_14 = 0.0f;
    pOut->_21 = 0.0f; pOut->_22 = 1.0f; pOut->_23 = 0.0f; pOut->_24 = 0.0f;
    pOut->_31 = s;    pOut->_32 = 0.0f; pOut->_33 = c;    pOut->_34 = 0.0f;
    pOut->_41 = 0.0f; pOut->_42 = 0.0f; pOut->_43 = 0.0f; pOut->_44 = 1.0f;
    return pOut;
}


D3DXMATRIX* WINAPI
D3DXMatrixPerspectiveFovLH(
    D3DXMATRIX *pOut,
    FLOAT fovy,
    FLOAT Aspect,
    FLOAT zn,
    FLOAT zf
    )

/*++

Routine Description:

    A left-handed perspective projection from a vertical field of view (fovy, radians), the
    aspect ratio width / height, and the near and far planes:

        yScale = cot(fovy / 2)
        xScale = yScale / Aspect

        xScale  0       0                   0
        0       yScale  0                   0
        0       0       zf / (zf - zn)      1
        0       0       -zn * zf / (zf - zn) 0

    As in D3DX, the arguments are not checked: zf == zn or fovy == 0 give infinities.

--*/

{
    FLOAT yScale = 1.0f / tanf(fovy * 0.5f);
    FLOAT xScale = yScale / Aspect;
    FLOAT q = zf / (zf - zn);

    pOut->_11 = xScale; pOut->_12 = 0.0f;   pOut->_13 = 0.0f;     pOut->_14 = 0.0f;
    pOut->_21 = 0.0f;   pOut->_22 = yScale; pOut->_23 = 0.0f;     pOut->_24 = 0.0f;
    pOut->_31 = 0.0f;   pOut->_32 = 0.0f;   pOut->_33 = q;        pOut->_34 = 1.0f;
    pOut->_41 = 0.0f;   pOut->_42 = 0.0f;   pOut->_43 = -zn * q;  pOut->_44 = 0.0f;
    return pOut;
}
