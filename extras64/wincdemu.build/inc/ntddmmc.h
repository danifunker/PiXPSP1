/* ntddmmc.h: XP's own (of the DDK), included once only. XP's has no guard against a second include, which
   WinCDEmu makes after a64wcd.h; the path goes from the DDK's wdm directory, on the include path of
   build-sys.sh, to the DDK's own ntddmmc.h */
#pragma once
#include <../ntddmmc.h>
