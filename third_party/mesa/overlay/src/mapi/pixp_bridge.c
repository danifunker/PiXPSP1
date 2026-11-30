/*
 * pixp_bridge.c (PiXP: the port's, not a file of Mesa): the public entry points of OpenGL (glBegin, ...) as
 * Mesa's own build makes them in its "bridge" library: src/mapi/entry.c compiled a second time, in bridge
 * mode, with the entry table of glapi/gen. The ICD hands the addresses of the OpenGL 1.1 ones to
 * opengl32.dll as its dispatch table (stw_context.c). The first time, in the list, entry.c is the dispatch
 * layer itself (MAPI_MODE_GLAPI of pixp_mesa.h).
 */
#undef MAPI_MODE_GLAPI
#undef MAPI_ABI_HEADER
#define MAPI_MODE_BRIDGE 1
#define MAPI_ABI_HEADER "glapi/gen/glapi_mapi_tmp.h"
#include "entry.c"
