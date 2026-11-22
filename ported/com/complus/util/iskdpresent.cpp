//
// iskdpresent.cpp: IsKernelDebuggerPresent (shared\util of the COM+ tree, which no tree has;
// written after the x86 XP SP1 binaries): KdDebuggerEnabled of the shared user data page
// (USER_SHARED_DATA at 0x7ffe0000, KdDebuggerEnabled at +0x2d4, the same on every 32-bit NT).
//

#include <windows.h>

extern "C" BOOL __stdcall IsKernelDebuggerPresent()
{
    return *(volatile BOOLEAN *)0x7ffe02d4;
}
