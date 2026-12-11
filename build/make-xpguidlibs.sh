#!/usr/bin/env bash
# The GUID libraries the XP tree has only as x86 binaries, for ARM: the identifiers they hold
# (data, the same on every processor) read out of the x86 library by tools/xpguidlib.pl and compiled:
# svcguid.lib (COM+: GUID_FinalizerCID of ole32), oledb.lib and mdacuuid.lib (OLE DB), osptk.lib,
# wiaguid.lib (WIA), wdmguid.lib (the device interface and bus type identifiers: audiosrv), hlinkuuid.obj (hlink), which mergedcomponents\uuid merges into uuid.lib or
# images link by name; and of d3dx.lib (which holds code as well) the DirectDraw identifiers alone,
# all shell32 takes of it. -> obj/xp/lib/NAME.lib
#
# Usage:  build/make-xpguidlibs.sh
set -uo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. ./arch.sh
W="$(cd ../.. && pwd)"
docker run --rm -v "$W/../nt35/msvc":/opt/msvc -v "$W/../nt35":/nt35:ro -v "$W":/work -v "$W/../XPSP1":/work/nt:ro \
    -w /work/RASPI/build --entrypoint bash tenox7/msvc-arm32 -c '
set -u
. ./msvc.sh
S=/work/nt/public/sdk/lib/i386 E=/work/nt/public/internal/enduser/lib/i386 IL=/work/RASPI/obj/xp/lib T=/tmp/guidlib
mkdir -p $T $IL
one() {
  local src=$1 out=$2 re=${3:-} b=$(basename ${2%.*})
  perl /work/RASPI/tools/xpguidlib.pl $src $re > $T/$b.c || return 1
  cl -nologo -c -Zl -Fo$T/$b.obj $T/$b.c > $T/$b.err 2>&1 || { echo "   CC FAIL $b: $(grep -m1 error $T/$b.err)"; return 1; }
  case $out in *.obj) cp $T/$b.obj $IL/$out ;; *) rm -f $IL/$out; lib -nologo -out:$IL/$out $T/$b.obj > $T/$b.lib.err 2>&1 || { cat $T/$b.lib.err; return 1; } ;; esac
  # (and it is the library of that name: a DLL of the same name keeps its import library in its own directory.
  # enduser\stuff\oledbdll, oledb.dll, wrote its import library over oledb.lib on 2026-12-10, and uuid.lib,
  # merged again that day, lost the identifiers of OLE DB: mfc42.dll no longer linked)
  case $out in *.lib) mkdir -p $IL/.published; echo build/make-xpguidlibs.sh > $IL/.published/$b ;; esac
  echo "   wrote obj/xp/lib/$out ($(grep -c selectany $T/$b.c) GUIDs)"
}
one $S/svcguid.lib svcguid.lib
one $S/oledb.lib oledb.lib
one $S/osptk.lib osptk.lib
one $S/wiaguid.lib wiaguid.lib
one $S/wdmguid.lib wdmguid.lib
one $E/mdacuuid.lib mdacuuid.lib
one $E/hlinkuuid.obj hlinkuuid.obj
one $S/d3dx.lib d3dx.lib "^(CLSID|IID)_I?DirectDraw"
'
