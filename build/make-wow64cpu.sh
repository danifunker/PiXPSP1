#!/usr/bin/env bash
# Build the x86 processor of the ARM64 port's WOW64 (PLAN-ARM64.md, stage W4) as a static library that
# wow64cpu.dll links:
#
#   obj/xp/box64cpu/box64cpu.lib    Box64's interpreter and its translator of x86 code to ARM64 (MIT licence; the
#                              source in third_party/box64, a copy of the files used: the user approved Box64 on 2026-12-10),
#                              the files its own build takes for its Windows module (wine/wow64/CMakeLists.txt)
#
# Box64 is GNU C, so the library is compiled with clang (the image pixp-clang, as build/make-arm32lib.sh says)
# for the object format and the calling convention of the port (aarch64-windows-msvc), against the Windows
# headers of the port's own tree (the view of the ARM64 mirror) and a few headers of C and POSIX that tree
# has not (ported/base/wow64/box64/posix).
#   The translator's passes are compiled four times, with STEP 0 to 3, as Box64's CMakeLists.txt does.
#
# Usage:  build/make-wow64cpu.sh             (objects are kept; FORCE=1 compiles everything)
#         PROBE=1 build/make-wow64cpu.sh     (compile only, one STEP of the passes, and count what fails)
set -uo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
T="$(cd .. && pwd)"
# (the source: the copy in the repository, third_party/box64, made by tools/box64-vendor.sh; BOX64= names a whole
# checkout instead, to try a newer one)
BOX64=${BOX64:-$T/third_party/box64}
[ -f "$BOX64/src/dynarec/arm64/dynarec_arm64_00.c" ] || { echo "make-wow64cpu: no sources of Box64 in $BOX64"; exit 1; }
docker image inspect pixp-clang > /dev/null 2>&1 || { echo "make-wow64cpu: no image pixp-clang (see build/make-arm32lib.sh)"; exit 1; }
# (the directory of the objects belongs to the user who builds: obj/xp is the build image's, made by root)
[ -w "$T/obj/xp/box64cpu" ] || docker run --rm -v "$T/obj/xp":/x --entrypoint bash tenox7/msvc-arm32 -c "mkdir -p /x/box64cpu && chown $(id -u):$(id -g) /x/box64cpu" || exit 1
mkdir -p "$T/obj/xp/box64cpu/o" "$T/obj/xp/box64cpu/err"
docker run --rm --user "$(id -u):$(id -g)" -e CJ="${CJ:-4}" -e FORCE="${FORCE:-0}" -e PROBE="${PROBE:-0}" \
    -v "$BOX64":/b:ro -v "$T/..":/work -v "$T/../../XPSP1":/work/nt:ro -w /work/RASPI/build pixp-clang bash -c '
set -u
P=/work/RASPI/ported/base/wow64/box64; O=/work/RASPI/obj/xp/box64cpu; V=/work/RASPI/obj/xp/tree
# the sources as they are built: a copy of Box64 (what is newer), with the files of the overlay of the port over it
# (ported/base/wow64/box64/overlay: a file there stands for the one of the same path, its changes marked PiXP)
mkdir -p $O/src && cp -au /b/src /b/wine /b/external $O/src/ && cp -a $P/overlay/. $O/src/ || exit 1
B=$O/src
[ "$FORCE" != 1 ] || rm -f $O/o/*.obj
RES=$(clang -print-resource-dir)/include
export CF="--target=aarch64-windows-msvc -O2 -std=gnu11 -fms-extensions -fms-compatibility -fno-stack-protector -fno-math-errno -fcommon -nostdinc -isystem $RES -I$P/posix -I$P/case -I$P -I$P/gen -include $P/pixp_win.h -isystem $V/public/sdk/inc -isystem $V/public/sdk/inc/crt -isystem $V/public/internal/base/inc -I$B/src/include -I$B/src -I$B/wine/include -I$B/external/musl -I$B/external/musl/internal -I$V/base/wow64/inc -D_ARM64_ -DARM64 -D_WIN64 -DWIN32 -D_WIN32_WINNT=0x0501 -DWIN32_LEAN_AND_MEAN -D__WIN32 -D_KERNEL32_ -D_ADVAPI32_ -DDYNAREC -DPIXP -Wno-everything"
export B P O
one() {
    local o=$O/o/$1.obj
    if [ -s $o ] && [ $o -nt $2 ] && [ $o -nt make-wow64cpu.sh ]; then return 0; fi
    rm -f $o
    case $2:${3:-} in
      *.S:*) clang $CF -mcpu=cortex-a76 -c $2 -o $o 2> $O/err/$1.err ;;
      *:T)   clang $CF -DTEST_INTERPRETER -c $2 -o $o 2> $O/err/$1.err ;;
      *)     clang $CF ${3:+-DSTEP=$3} -c $2 -o $o 2> $O/err/$1.err ;;
    esac
    [ -s $o ] || { echo "   FAIL $2${3:+ (STEP=$3)}: $(grep -m1 "error" $O/err/$1.err | sed "s/^[^ ]* //" | cut -c1-150)"; return 1; }
}
export -f one
PASS="helper emit_tests emit_math emit_logic emit_shift 00 0f 66 d8 d9 da db dc dd de df f0 660f 66f20f 66f30f 66f0 f20f f30f avx avx_0f avx_0f38 avx_66_0f avx_f2_0f avx_f3_0f avx_66_0f38 avx_66_0f3a avx_f2_0f38 avx_f2_0f3a avx_f3_0f38 avx_f3_0f3a"
STEPS="0 1 2 3"; [ "$PROBE" != 1 ] || STEPS=0
{ for p in $PASS; do [ -f $B/src/dynarec/arm64/dynarec_arm64_$p.c ] || continue; for s in $STEPS; do echo "pass_${p}_s$s $B/src/dynarec/arm64/dynarec_arm64_$p.c $s"; done; done
  # (the two passes that are not dynarec_arm64_*.c, and the interpreter a second time as the one the translator
  # is tested against, TEST_INTERPRETER, as Box64 builds them)
  for s in $STEPS; do echo "pass_native_s$s $B/src/dynarec/dynarec_native_pass.c $s"; echo "pass_updateflags_s$s $B/src/dynarec/arm64/updateflags_arm64_pass.c $s"; done
  for f in $(cd $B/src && ls emu/x64run*.c | grep -v x64run_private); do n=$(basename ${f%.*}); echo "test_$n $B/src/$f T"; done
  for f in dynarec/arm64/arm64_prolog.S dynarec/arm64/arm64_epilog.S dynarec/arm64/arm64_next.S dynarec/arm64/arm64_lock.S \
           build_info.c custommem.c dynarec/arm64/arm64_immenc.c dynarec/arm64/arm64_printer.c dynarec/arm64/dynarec_arm64_arch.c \
           dynarec/arm64/dynarec_arm64_functions.c dynarec/arm64/dynarec_arm64_jmpnext.c dynarec/arm64/dynarec_arm64_consts.c \
           dynarec/arm64/updateflags_arm64.c dynarec/dynablock.c dynarec/dynarec_native_functions.c dynarec/dynarec_native.c \
           dynarec/dynarec.c dynarec/dynacache_reloc.c emu/x64compstrings.c emu/x64emu.c emu/x64primop.c emu/x64shaext.c emu/x64test.c \
           emu/x64trace.c emu/x64run_private.c emu/x87emu_private.c os/backtrace.c os/os_wine.c os/hostext_common.c os/hostext_wine.c \
           os/freq_wine.c os/symbolfuncs_wine.c os/emit_signal_wine.c os/perfmap.c os/random_wine.c os/my_cpuid.c os/sysinfo.c \
           tools/alternate.c tools/bitutils.c tools/env.c tools/dynacache.c tools/rbtree.c tools/volatile_fences.c tools/cpumask.c \
           $(cd $B/src && ls emu/x64run*.c | grep -v x64run_private); do
      n=$(echo ${f%.*} | tr / _); echo "$n $B/src/$f"
  done
  for f in $B/wine/common/crt.c $B/wine/common/wrt.c; do echo "wine_$(basename ${f%.*}) $f"; done
  for f in __cos __math_divzero __math_invalid __rem_pio2_large __rem_pio2 __sin cos exp_data exp2 expm1 frexp ldexp log1p log2_data log2 scalbn sin sincos sqrt_data sqrt sqrtf; do echo "musl_$f $B/external/musl/$f.c"; done
  for f in $P/*.c; do [ -f $f ] && echo "pixp_$(basename ${f%.*}) $f"; done
} > $O/list
xargs -P "$CJ" -L 1 bash -c "one \$0 \$1 \${2:-}" < $O/list | sort > $O/fail.txt
n=$(wc -l < $O/list); m=$(cut -d" " -f1 $O/list | while read -r x; do [ -s $O/o/$x.obj ] && echo y; done | wc -l)
echo "   $m of $n sources compiled"
sed "s/^   FAIL [^:]*: //" $O/fail.txt | sort | uniq -c | sort -rn | head -${SHOW:-25}
[ "$n" = "$m" ] || exit 1
[ "$PROBE" != 1 ] || exit 0
rm -f $O/box64cpu.lib
llvm-lib /nologo /machine:arm64 /out:$O/box64cpu.lib $(cut -d" " -f1 $O/list | sed "s|^|$O/o/|; s|$|.obj|") || exit 1
llvm-nm -g $O/box64cpu.lib 2> /dev/null | awk "\$1==\"U\"{u[\$2]=1} NF==3&&\$2!=\"U\"{d[\$3]=1} END{for(s in u) if(!(s in d)) print s}" | sort > $O/undefined.txt
echo "   wrote obj/xp/box64cpu/box64cpu.lib ($n objects; $(wc -l < $O/undefined.txt) symbols from outside: obj/xp/box64cpu/undefined.txt)"
# wow64cpu.dll: the library with the exports of wow64cpu.def of the tree, against ntdll.dll and wow64.dll alone
# (lld-link takes the import libraries the build of the system made; a function of Windows that Box64 brings
# itself, wine/common/wrt.c, and calls as an import is bound to its own)
D=/work/nt/base/wow64/cpu/amd64/cpu/wow64cpu.def; L=/work/RASPI/obj/xp/lib
lld-link /nologo /dll /machine:arm64 /noentry /nodefaultlib /subsystem:windows,5.1 /def:$D /out:$O/wow64cpu.dll /implib:$O/wow64cpu.lib \
    /map:$O/wow64cpu.map /ignore:4217 /ignore:4049 $O/box64cpu.lib $L/ntdll.lib $L/wow64.lib > $O/link.err 2>&1
[ -s $O/wow64cpu.dll ] || { echo "   wow64cpu.dll not linked: $(grep -c "undefined symbol" $O/link.err) undefined"; grep "undefined symbol" $O/link.err | sed "s/.*undefined symbol: //" | sort -u | tr "\n" " " | cut -c1-1500; echo; grep -v "undefined symbol\|referenced by" $O/link.err | head -5; exit 1; }
echo "   wrote obj/xp/box64cpu/wow64cpu.dll ($(stat -c %s $O/wow64cpu.dll) bytes) and wow64cpu.lib"
'
