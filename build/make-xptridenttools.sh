#!/usr/bin/env bash
# Build the build tools of Trident (inetcore\mshtml\btools) as host tools: pdlparse (the property
# description files of the object model, .pdl, into the .hdl headers, the .idl interfaces and the
# dispatch ids the sources of mshtml include, and the function signatures of funcsig.dat),
# ascparse (the association tables of the HTML tags and entities, .asc) and nfparse (the notification
# table, .nf). The tree has them as x86 programs (btools\bin\i386) for the recipes of
# types\makefile.inc; here, as the other host tools (build/make-xpmidl.sh), ARM programs of Microsoft
# C with its own run-time, run on the ARM Wine (tools/host.sh): obj/host/PDLPARSE.EXE,
# ASCPARSE.EXE, NFPARSE.EXE. The recipes reach them through build/xpnmk.sh (nmk_pdlparse...).
#
# Usage:  build/make-xptridenttools.sh
set -uo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. ./arch.sh
W="$(cd ../.. && pwd)"

docker run --rm -v "$W/../nt35/msvc":/opt/msvc -v "$W/../nt35":/nt35:ro -v "$W/../XPSP1":/XPSP1:ro -v "$W":/work \
    -v "$W/../nt40/private":/work/private:ro -v "$W/../nt40/public":/work/public:ro -v "$W/../XPSP1":/work/nt:ro -v "$W/../w2k":/work/w2k:ro -v "$W/../ws03":/work/ws03:ro \
    -w /work/RASPI/build --entrypoint bash tenox7/msvc-arm32 -c '
set -u
export WINEDEBUG=-all
wineserver -p
# (the versions of the sources the port changes, from their edit scripts, then the view of the tree with them)
perl /work/RASPI/tools/ntdiff.pl apply /work /work/RASPI || exit 1
V=$(bash xptree.sh) || exit 1
M=$V/inetcore/mshtml H=/work/RASPI/obj/host T=/tmp/tridenttools
rm -rf $T; mkdir -p $T/compat
# (the headers of the tree they take beside those of the compiler: platform.h of the SDK of XP (with
# unaligned.hpp, which it includes) and
# the debug interface of mshtml, mshtmdbg.h, which ascparse names)
cp $V/public/sdk/inc/platform.h $V/public/sdk/inc/unaligned.hpp $V/inetcore/published/inc/mshtmdbg.h $T/compat/
fail=0
for t in pdlparse ascparse nfparse; do
    d=$M/btools/$t; mkdir -p $T/$t
    # (the sources of the tool, the files of mshtml it includes by name, assoc.cxx and assoc.hxx of
    # core, which its makefile copies into its $(O))
    s=$(bash srcmacro.sh /work/nt/inetcore/mshtml/btools/$t/sources SOURCES 2>/dev/null | tr " " "\n" | grep -iE "\.(cxx|cpp|c)$")
    (cd $T/$t && cl -nologo -O2 -MT -GR -EHsc -w -wd4430 -D_ARM_ -DWIN32 -D_WIN32 -DSTRICT -DUNICODE -D_UNICODE -Zc:wchar_t- -Zc:forScope- -permissive \
        -D_CRT_SECURE_NO_WARNINGS -D_CRT_NON_CONFORMING_SWPRINTFS -D_ALLOW_KEYWORD_MACROS \
        -I$d -I$M/src/core/include -I$M/src/core/cdutil -I$T/compat $(for f in $s; do echo $d/$f; done) \
        -Fe$H/$(echo $t | tr a-z A-Z).EXE user32.lib advapi32.lib > cl.err 2>&1) ||
      { tr -d "\r" < $T/$t/cl.err | grep -m8 -E "error|fatal"; echo ">> $t failed"; fail=1; continue; }
    echo "   obj/host/$(echo $t | tr a-z A-Z).EXE"
done
exit $fail
'
