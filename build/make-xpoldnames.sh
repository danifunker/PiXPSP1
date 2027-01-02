#!/bin/bash
# oldnames.lib of the C run-time for a build whose run-time is XP's (ARM64): the aliases by which a program
# reaches a function under its name without the underscore (wcsicmp for _wcsicmp, and __imp_wcsicmp for
# __imp__wcsicmp), as the makefile of the tree makes them (base\crts\makefile, "Make Process for
# OLDNAMES.LIB": libw32\tools\<host>\aliasobj.exe FROM TO FILE for every name of OLDNAMES_OBJECTS, once
# for the function and once for its import). aliasobj is an x86 program and its objects are of no
# machine (IMAGE_FILE_MACHINE_UNKNOWN: one symbol undefined, one weak external that names it as its
# alias), so they are written here as it writes them (libw32\tools\source\aliasobj.c) and put together by
# the librarian of the build. The names of a machine without a prefix (PREFIX and IMP_PREFIX empty).
#
# Usage:  build/make-xpoldnames.sh        -> obj/xp/lib/oldnames.lib
set -euo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. ./arch.sh
R="$(cd .. && pwd)"
W="$(cd ../.. && pwd)"
MK=$W/../XPSP1/base/crts/makefile
[ -f "$MK" ] || { echo "make-xpoldnames: no $MK"; exit 1; }
# (the librarian of the clang platforms takes no object without a machine)
MACHINE=0; case ${PIXP_ARCH:-} in riscv64) MACHINE=5064 ;; esac
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
mkdir -p $T/o
perl -e '
    my ($mk, $out, $mach) = @ARGV; open my $h, "<", $mk or die; my (%n, $in);
    while (<$h>) {
        s/\r//;
        # the short names: $(OBJDIR_OLDNAMES)\NAME.object of OLDNAMES_SHORT_OBJECTS1 and 2 (the object is the name)
        $in = 1 if /^OLDNAMES_SHORT_OBJECTS[12]\s*=/; $in = 0 if /^\s*$/;
        $n{$1} = $1 if $in && /\$\(OBJDIR_OLDNAMES\)\\(\w+)\.object/;
        # the long ones, each by its own rule: $(ALIASEXE) $(PREFIX)filelength $(PREFIX)_filelength $@
        $n{$1} = $1 if /^\s+\$\(ALIASEXE\) \$\(PREFIX\)(\w+) \$\(PREFIX\)_\1 \$\@/;
    }
    die "no names\n" unless keys %n > 100;
    sub name { my ($s, $str) = @_; return pack("a8", $s) if length $s <= 8; my $o = 4 + length $$str; $$str .= "$s\0"; pack("VV", 0, $o) }
    sub obj {
        my ($from, $to, $file) = @_; my $str = "";
        my $sym = pack("a8VvvCC", "\@comp.id", 0x00000000, 0xffff, 0, 3, 0)                 # (the product id: absolute, static)
                . name($to, \$str) . pack("VvvCC", 0, 0, 0, 2, 0)                            # undefined, external
                . name($from, \$str) . pack("VvvCC", 0, 0, 0, 105, 1)                        # weak external, one auxiliary
                . pack("VVa10", 1, 3, "");                                                   # its alias: symbol 1, IMAGE_WEAK_EXTERN_SEARCH_ALIAS
        my $hdr = pack("vvVVVvv", hex $mach, 1, 0, 20 + 40, 4, 0, 0);
        my $sec = pack("a8VVVVVVvvV", ".text", 0, 0, 0, 0, 0, 0, 0, 0, 0x60000020);
        open my $o, ">:raw", $file or die "$file: $!"; print $o $hdr, $sec, $sym, pack("V", 4 + length $str), $str; close $o;
    }
    for my $x (sort keys %n) { obj($x, "_$x", "$out/$x.obj"); obj("__imp_$x", "__imp__$x", "$out/$x.obi") }
    print scalar(keys %n), "\n";
' "$MK" $T/o $MACHINE > $T/count
echo "   $(cat $T/count) names"
(cd $T/o && ls) | sed "s,^,o/," > $T/objs.rsp
docker run --rm -v "$W/../nt35/msvc":/opt/msvc -v "$W/../nt35":/nt35:ro -v "$W":/work -v "$W/../XPSP1":/work/nt:ro -v $T:/in:ro \
    -w /work/RASPI/build --entrypoint bash tenox7/msvc-arm32 -c '
set -u
. ./msvc.sh
mkdir -p /work/RASPI/obj/xp/lib
cd /in && lib -nologo -out:/work/RASPI/obj/xp/lib/oldnames.lib @objs.rsp > /tmp/lib.log 2>&1 || { cat /tmp/lib.log; exit 1; }'
echo "   wrote obj/xp/lib/oldnames.lib"
