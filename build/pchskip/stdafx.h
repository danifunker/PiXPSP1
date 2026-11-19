/* stdafx.h, where a component has none and compiles with a precompiled header of another name
   (PRECOMPILED_INCLUDE = priv.h of shell\ext\logondui). XP's compiler, told to use that header
   (/Yupriv.h), skips all of a source before the line that includes it; the port compiles without
   precompiled headers and reads those lines: the #include "stdafx.h" at the head of the stub.cpp
   and super.cpp GIDL writes (tools\directmt.gml) finds this, the last directory of the include
   path (build/make-xplib.sh). */
