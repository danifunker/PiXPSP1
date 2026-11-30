/*++

Module Name:

    dxguid.c

Abstract:

    The identifiers of DirectX, defined once: the interfaces and class
    identifiers of DirectDraw, Direct3D (to version 7, and 8), DirectInput (the
    device, object and effect identifiers too), DirectSound, DirectPlay and
    DirectMusic, as the headers of the SDK declare them. The port's own.

--*/

#define INITGUID
#define DIRECTINPUT_VERSION 0x0800

#include <windows.h>
#include <objbase.h>
#include <initguid.h>
#include <ddraw.h>
#include <d3d.h>
#include <d3d8.h>
#include <dinput.h>
#include <mmsystem.h>
#include <dsound.h>
#include <dplay.h>
#include <dplobby.h>
#include <dmusicc.h>
#include <dmusici.h>
