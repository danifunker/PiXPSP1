/**************************************************************************\
*
* hp_vdp.h
*
*   Included by entry\precomp.hpp. VDP (printer form support) is not
*   supported in GDI+ v1: create.cpp sets DriverPrint::UseVDP to FALSE and
*   its VDP_GetFormSupport call is commented out, so nothing of VDP is used.
*   The SP1 binary has no VDP code. This header is empty by design (written
*   for the port: engine\PDrivers is missing from the XP tree).
*
\**************************************************************************/

#ifndef _HP_VDP_H
#define _HP_VDP_H

#endif
