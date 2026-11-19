//
// The notification hook of the delay load helper: none, unless the image defines its own.
//

#include <windows.h>
#include <delayimp.h>

extern "C" PfnDliHook __pfnDliNotifyHook2 = NULL;
