#!/usr/bin/env bash
# Build the x86 processor of arm!32 (ARM32.md) as a static library that arm32.dll links
# (ported/base/arm32/dll):
#
#   obj/xp/lib/arm32cpu.lib    Box86's interpreter and its translator of x86 code to ARM (MIT licence;
#                              third_party/box86: the files of Box86 the build reads, UPSTREAM the commit),
#                              with the port's files of ported/base/arm32/cpu that stand for Linux
#
# Box86 is GNU C, so this library is compiled with clang (the image pixp-clang: a Fedora with clang, lld and
# llvm; build it once with "docker build -t pixp-clang ." from a Dockerfile of the two lines
#   FROM registry.fedoraproject.org/fedora:43
#   RUN dnf -y install clang lld llvm && dnf clean all
# ) for the object format and the calling convention of the port (thumbv7-windows-msvc: Thumb-2 COFF, which
# Microsoft's linker takes), against the port's own small C library header (ported/base/arm32/compat): the
# library may use ntdll.dll alone. A file of third_party/box86/overlay stands for the one of the same path
# under third_party/box86 (the port's changes to Box86, each marked PiXP).
#   The translator's passes (dynarec_arm_*.c of PASS) are compiled four times, with STEP 0 to 3, as Box86's
# CMakeLists.txt does. Its three routines in ARM (not Thumb) code, arm/stubs.S, are assembled for ELF and
# become the words of stubs_bin.h (cpu/glue.c copies them to memory that can be run). Box86's thread
# variable goes (-D__thread=: one translation at a time, under its lock) since the thread storage of a
# process of the x86 side belongs to the x86 ntdll.
#
# Usage:  build/make-arm32lib.sh             (objects are kept: a source is compiled again when it, a header
#                                             or this script is newer; FORCE=1 compiles everything)
set -uo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. ./arch.sh
T="$(cd .. && pwd)"
[ -f "$T/third_party/box86/src/dynarec/dynarec_arm.c" ] || { echo "make-arm32lib: no sources of Box86 in third_party/box86"; exit 1; }
docker image inspect pixp-clang > /dev/null 2>&1 || { echo "make-arm32lib: no image pixp-clang (see the head of this script)"; exit 1; }
mkdir -p "$T/obj/xp/arm32cpu/o" "$T/obj/xp/arm32cpu/err" "$T/obj/xp/lib"
docker run --rm --user "$(id -u):$(id -g)" -e CJ="${CJ:-5}" -e FORCE="${FORCE:-0}" -v "$T":/r -w /r/build pixp-clang bash -c '
set -u
B=/r/third_party/box86; P=/r/ported/base/arm32; O=/r/obj/xp/arm32cpu
[ "$FORCE" != 1 ] || rm -f $O/o/*.obj
RES=$(clang -print-resource-dir)/include
# (the newest header: an object older than it is compiled again)
NEWH=$(find $B $P -name "*.h" -printf "%T@ %p\n" | sort -n | tail -1 | cut -d" " -f2)
# arm/stubs.S: ARM code as words
clang --target=armv7-none-eabi -c $P/cpu/arm/stubs.S -o $O/stubs.elf.o || exit 1
llvm-objcopy -O binary -j .text $O/stubs.elf.o $O/stubs.bin || exit 1
{ echo "/* made by build/make-arm32lib.sh from ported/base/arm32/cpu/arm/stubs.S */"
  echo "static const unsigned int pixp_stub_words[] = {"
  od -An -v -tx4 $O/stubs.bin | sed "s/ \([0-9a-f]\{8\}\)/0x\1,/g"
  echo "};"; } > $O/stubs_bin.h.new
cmp -s $O/stubs_bin.h.new $O/stubs_bin.h 2> /dev/null || mv $O/stubs_bin.h.new $O/stubs_bin.h
export CF="--target=thumbv7-windows-msvc -O2 -std=gnu11 -ffreestanding -fno-stack-protector -fno-math-errno -fcommon -nostdinc -isystem $RES -I$P/compat -I$P/cpu -I$O -I$B/overlay/src/include -I$B/overlay/src -I$B/src/include -I$B/src -I$B/src/dynarec -I$B/src/emu -DDYNAREC -DARM -DNOALIGN -DPIXP -D__thread= -Darm_prolog=(*pixp_arm_prolog) -Darm_epilog=(*pixp_arm_epilog) -Darm_epilog_fast=(*pixp_arm_epilog_fast) -Darm_next=(*pixp_arm_next) -w"
export B P O NEWH
# one NAME SOURCE [STEP]
one() {
    local o=$O/o/$1.obj
    if [ -s $o ] && [ $o -nt $2 ] && [ $o -nt $NEWH ] && [ $o -nt make-arm32lib.sh ] && [ $o -nt $O/stubs_bin.h ]; then return 0; fi
    rm -f $o
    case $2 in
      *lock_helper.S) sed "s/^\.global \(.*\)/.globl \1\n.def \1\n.scl 2\n.type 32\n.endef/" $2 > $O/$1.S
            clang --target=thumbv7-windows-msvc -Wa,-mimplicit-it=always -c $O/$1.S -o $o 2> $O/err/$1.err ;;
      *.S)  clang --target=thumbv7-windows-msvc -c $2 -o $o 2> $O/err/$1.err ;;
      *)    clang $CF ${3:+-DSTEP=$3} -c $2 -o $o 2> $O/err/$1.err ;;
    esac
    [ -s $o ] || { echo "   FAIL $2${3:+ (STEP=$3)}: $(grep -m1 "error" $O/err/$1.err)"; return 1; }
}
export -f one
src() { if [ -f $B/overlay/src/$1 ]; then echo $B/overlay/src/$1; else echo $B/src/$1; fi; }
PASS="helper emit_tests emit_math emit_logic emit_shift pass 00 0f 64 65 66 67 d8 d9 da db dc dd de df f0 660f 66f0 f20f f30f"
{ for p in $PASS; do for s in 0 1 2 3; do echo "dynarec_arm_${p}_s$s $(src dynarec/dynarec_arm_$p.c) $s"; done; done
  for f in dynarec/dynablock.c dynarec/dynarec.c dynarec/dynarec_arm.c dynarec/dynarec_arm_functions.c dynarec/dynarec_arm_jmpnext.c \
           dynarec/arm_lock_helper.S tools/my_cpuid.c tools/rbtree.c custommem.c \
           $(cd $B/src && ls emu/*.c | grep -v "x86trace\|x86test\|x86syscall\|x86int3\|x86tls"); do
      n=$(echo ${f%.*} | tr / _); echo "$n $(src $f)"
  done
  for f in $P/cpu/*.c $P/cpu/arm/call.S; do n=$(basename ${f%.*}); echo "pixp_$n $f"; done
} > $O/list
xargs -P "$CJ" -L 1 bash -c "one \$0 \$1 \${2:-}" < $O/list | sort
n=$(wc -l < $O/list); m=$(cut -d" " -f1 $O/list | while read -r x; do [ -s $O/o/$x.obj ] && echo y; done | wc -l)
[ "$n" = "$m" ] || { echo "make-arm32lib: $((n - m)) of $n sources failed"; exit 1; }
rm -f /r/obj/xp/lib/arm32cpu.lib
llvm-lib /nologo /machine:arm /out:/r/obj/xp/lib/arm32cpu.lib $(cut -d" " -f1 $O/list | sed "s|^|$O/o/|; s|$|.obj|") || exit 1
# what the library asks of others (ntdll.dll has to have all of it: checked by the link of arm32.dll)
llvm-nm -g /r/obj/xp/lib/arm32cpu.lib 2> /dev/null | awk "\$1==\"U\"{u[\$2]=1} NF==3&&\$2!=\"U\"{d[\$3]=1} END{for(s in u) if(!(s in d)) print s}" | sort > $O/undefined.txt
echo "   wrote obj/xp/lib/arm32cpu.lib ($n objects; $(wc -l < $O/undefined.txt) symbols from outside: obj/xp/arm32cpu/undefined.txt)"
'
