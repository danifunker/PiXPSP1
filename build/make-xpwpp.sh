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
NT=${NTROOT:-${PIXP_NTROOT:-$(cd ../../.. && pwd)/ntroot}}/nt
[ -f $NT/tools/x86/tracewpp.exe ] || { echo "make-xpwpp: no $NT/tools/x86/tracewpp.exe (NTROOT=)"; exit 1; }
command -v wine > /dev/null || { echo "make-xpwpp: no wine on this host"; exit 1; }
export WINEDEBUG=-all
for c; do
    d=$R/obj/xp/wpp/$c
    [ -f $NT/$c/sources ] || { echo "make-xpwpp: no $c in the tree"; exit 1; }
    # the sources file with the files it includes (!include ..\sources.inc of base\fs\srv\daytonam:
    # paths from the directory of the component), its continuation lines joined
    t=$(perl -e 'sub rd { my ($f) = @_; open my $h, "<", $f or return ""; local $/; my $s = <$h>; $s =~ s/\r//g;
            $s =~ s/^!include\s+(\S+)/my $i = $1; $i =~ s|\\|\/|g; rd("$ARGV[0]\/$i")/gmie; $s }
        my $s = rd("$ARGV[0]/sources"); $s =~ s/\\\n/ /g; print $s' $NT/$c)
    # RUN_WPP, its last definition, without an -odir of its own (-odir:$(O) of netbt); $(SOURCES):
    # the C and C++ files of the SOURCES macro (or, without one, of the directory) that include a
    # trace header
    a=$(echo "$t" | sed -n 's/^ *RUN_WPP *= *//p' | tail -1 | sed 's/-odir:[^ ]*//')
    [ -n "$a" ] || { echo "make-xpwpp: $c: no RUN_WPP in its sources file"; exit 1; }
    l=$(echo "$t" | sed -n 's/^ *SOURCES *= *//p' | tail -1 | tr '\\' / | tr ' \t' '\n' | grep -iE '\.(c|cpp|cxx)$' || true)
    [ -n "$l" ] || l=$(cd $NT/$c && ls *.c *.cpp *.cxx 2>/dev/null || true)
    s=$(cd $NT/$c && for f in $l; do grep -l -i '#include *"[a-z0-9_]*\.tmh"' $f 2>/dev/null || true; done | tr '/\n' '\\ ')
    a=$(S="$s" perl -pe 's/\$\(SOURCES\)/$ENV{S}/' <<< "$a")
    mkdir -p $d
    (cd $NT/$c && wine $NT/tools/x86/tracewpp.exe "-cfgdir:$(winepath -w $NT/tools/wppconfig/rev1)" "-odir:$(winepath -w $d)" $a) | sed "s|^|   $c: |"
    # (WPP_EVAL(WPP_) ## WPP_EVAL(Id) ... pastes ")" and a name, which only Microsoft's preprocessor does)
    [ "${PIXP_ARCH:-}" != riscv64 ] || perl -pi -e 's/^#define WPP_\(Id\) WPP_EVAL.*?(\r?)$/#define WPP_PASTE5_(a, b, c, d, e) a ## b ## c ## d ## e$1\n#define WPP_PASTE5(a, b, c, d, e) WPP_PASTE5_(a, b, c, d, e)$1\n#define WPP_(Id) WPP_PASTE5(WPP_, Id, _, WPP_THIS_FILE, __LINE__)$1/' $d/*.tmh
done
