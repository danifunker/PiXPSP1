// pixpd3d8.dll: what every source includes
#pragma once
#include <windows.h>
#include <stdlib.h>
#include <string.h>
// (ddrawi.h of this tree is the one before the DDK split: with DIRECT3D_VERSION 0x0800 it brings the
// private d3dhalp.h and d3d8typesp.h, so the private d3d8p.h goes with it, not the public d3d8.h and
// d3dhal.h that Microsoft's sample device includes)
#include <ddrawi.h>
#include <d3d8p.h>
#include <d3d8ddi.h>
#include <d3d8sddi.h>
