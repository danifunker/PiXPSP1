# env.sh: sourced in the container of tools/apps64/a64.sh. The tools of Microsoft C for ARM64 (cl, link, lib, rc,
# armasm64, dumpbin, editbin, cvtres, nmake, mt, undname) on the PATH under their own names, run by the image's
# wine-msvc pointed at bin/Host*/arm64 as build/msvc.sh does for the XP build, and set up so that what they make
# is a program of XP for ARM64 (APPS64.md, "The kit"):
#   INCLUDE  the kit's headers (XP's SDK and its C run-time), tools/apps64/inc before them (what an outside program
#            wants that XP's SDK has not: stdint.h and the like), none of the compiler's own headers (those are
#            of the C run-time of Windows 10) but the few of the compiler itself that XP's have no equal of
#            (intrin.h, arm_neon.h, vadefs.h: A64_MSVCINC=0 leaves them out)
#   LIB      the kit's libraries: XP's msvcrt.lib (the DLL msvcrt.dll of the port, with its startup objects),
#            oldnames.lib and the import libraries of the system; none of the compiler's (vcruntime, ucrt)
#   CL       -D_ARM64_ (as the XP build of ARM64 defines it: windows.h of the port would take _M_ARM64 for
#            AMD64 without it, APPS64.md), -MD (msvcrt.dll), -GS- (msvcrt has no security cookie), -d2FH4- (C++ frames of __CxxFrameHandler3,
#            which msvcrt exports; FH4 is a function of vcruntime140), no thread-safe statics, sized deallocation
#            or TLS guards (vcruntime too), wchar_t as a type of its own, and XP as the target version
#   _LINK_   a64rt.lib (tools/apps64/rt: the helpers of the compiler msvcrt.dll has not), none of the compiler's default libraries by name (vcruntime.lib, ucrt.lib, libcmt.lib), XP's versions
# The linker for ARM64 writes subsystem version 6.02 whatever it is told: a64.sh stamps 5.01 on every image the
# command made (pever.pl).
M=/opt/msvc
# (A64_CPU=arm: the same for the 32-bit ARM port, with the 32-bit kit (a64.sh), Microsoft C for ARM and -D_ARM_)
C=arm64; [ "${A64_CPU:-arm64}" != arm ] || C=arm
case $(uname -m) in aarch64) HB=$(ls -d $M/VC/Tools/MSVC/*/bin/Hostarm64/$C 2> /dev/null | tail -1) ;; *) HB=$(ls -d $M/VC/Tools/MSVC/*/bin/Hostx64/$C 2> /dev/null | tail -1) ;; esac
[ -n "$HB" ] || { echo "a64: no Microsoft C for ARM64 in $M (build/get-msvc-arm64.sh)" >&2; exit 1; }
V=${HB%/bin/*}
# (the Windows PATH of what Wine runs: nmake runs cl, link and rc itself, by their Windows names)
KB=$(ls -d $M/kits/bin/*/x64 2> /dev/null | tail -1)
B=/tmp/a64bin
if [ ! -x $B/cl ]; then
    mkdir -p $B
    if [ $C = arm ]; then cp /usr/local/bin/wine-msvc $B/wine-msvc; else
    sed -e 's#bin/Host\$h/arm 2>#bin/Host$h/arm64 2>#' -e 's#lib/arm)#lib/arm64)#' /usr/local/bin/wine-msvc > $B/wine-msvc
    grep -q "bin/Host\$h/arm64 2>" $B/wine-msvc || { echo "a64: the wrapper of the image is not as expected (wine-msvc)" >&2; exit 1; }
    fi
    for t in cl link lib dumpbin editbin cvtres nmake undname rc mt armasm armasm64; do printf '#!/bin/sh\nexec %s/wine-msvc %s "$@"\n' $B $t > $B/$t; done
    # (CL.EXE, LINK.EXE and the rest by those names too: some makefiles say them so)
    for t in cl link lib rc; do ln -sf $t $B/$(echo $t | tr a-z A-Z); ln -sf $t $B/$t.exe; done
    chmod +x $B/*
fi
export PATH=$B:$PATH MSVC_ENV=0 WINEDEBUG=-all
w() { printf 'Z:%s' "$1" | tr / '\\'; }
INCLUDE="$(w /a64/inc);$(w $KIT/inc);$(w $KIT/inc/crt)"
if [ "${A64_MSVCINC:-1}" != 0 ]; then
    mkdir -p /tmp/a64msvcinc
    for f in intrin.h intrin0.h intrin0.inl.h armintr.h arm_neon.h arm64_neon.h vcruntime.h vadefs.h sal.h concurrencysal.h; do
        [ -f $V/include/$f ] && ln -sf $V/include/$f /tmp/a64msvcinc/$f
    done
    # (arm64intr.h by another name: inc/arm64intr.h includes it with the barrier macros of winnt.h put aside)
    ln -sf $V/include/arm64intr.h /tmp/a64msvcinc/a64_msvc_arm64intr.h
    INCLUDE="$INCLUDE;$(w /tmp/a64msvcinc)"
fi
export INCLUDE LIB="$(w $KIT/lib)" WINEPATH="$(w $HB)${KB:+;$(w $KB)}"
D=-D_ARM64_; [ $C = arm64 ] || D=-D_ARM_
export CL="$D -MD -GS- -d2FH4- -Zc:threadSafeInit- -Zc:sizedDealloc- -Zc:tlsGuards- -D_WIN32_WINNT=0x0501 -DWINVER=0x0501 -D_WIN32_IE=0x0600 ${A64_CL:-}"
export _LINK_="-defaultlib:a64rt.lib -nodefaultlib:vcruntime.lib -nodefaultlib:ucrt.lib -nodefaultlib:libcmt.lib -nodefaultlib:libvcruntime.lib -nodefaultlib:libucrt.lib -nodefaultlib:msvcrtd.lib -osversion:5.01 ${A64_LINK:-}"
# (the 32-bit mirror has no oldnames.lib of ARM, the aliases of the C run-time's POSIX names, which every object
# of Microsoft C asks for: none, there; a program that uses those names fails to link, and says which)
[ $C = arm64 ] || _LINK_="$_LINK_ -nodefaultlib:oldnames.lib"
ulimit -n "$(ulimit -Hn)" 2> /dev/null || true
wineserver -p 2> /dev/null
