#!/usr/bin/env bash
# The trace headers (NAME.tmh) of a component whose sources file has RUN_WPP: XP's own trace
# preprocessor, tools\x86\tracewpp.exe, run over its sources as makefile.def runs it, into
# obj/xp/wpp/COMPONENT, which make-xplib.sh copies into the $(O) of the component, where the
# compiler looks. The preprocessor is an x86 program: it runs under the Wine of the host (the
# container of the compiler has none for x86), so this is a step of its own, before
# make-xplib.sh COMPONENT.
#
# Usage:  build/make-xpwpp.sh COMPONENT...       (NTROOT=: the XP tree, the root above nt/)
set -euo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
R="$(cd .. && pwd)"
NT=${NTROOT:-$(cd ../../.. && pwd)/scratch/ntroot}/nt
[ -f $NT/tools/x86/tracewpp.exe ] || { echo "make-xpwpp: no $NT/tools/x86/tracewpp.exe (NTROOT=)"; exit 1; }
command -v wine > /dev/null || { echo "make-xpwpp: no wine on this host"; exit 1; }
export WINEDEBUG=-all
for c; do
    d=$R/obj/xp/wpp/$c
    [ -f $NT/$c/sources ] || { echo "make-xpwpp: no $c in the tree"; exit 1; }
    # RUN_WPP of the sources file, its continuation lines joined; $(SOURCES) is every C and C++ file
    # of the directory that includes a trace header
    a=$(tr -d '\r' < $NT/$c/sources | perl -0pe 's/\\\n/ /g' | sed -n 's/^ *RUN_WPP *= *//p' | tail -1)
    [ -n "$a" ] || { echo "make-xpwpp: $c: no RUN_WPP in its sources file"; exit 1; }
    s=$(cd $NT/$c && grep -l -i '#include *"[a-z0-9_]*\.tmh"' *.c *.cpp *.cxx 2>/dev/null | tr '\n' ' ' || true)
    a=$(echo "$a" | sed "s/\$(SOURCES)/$s/")
    mkdir -p $d
    (cd $NT/$c && wine $NT/tools/x86/tracewpp.exe "-cfgdir:$(winepath -w $NT/tools/wppconfig/rev1)" "-odir:$(winepath -w $d)" $a) | sed "s|^|   $c: |"
done
