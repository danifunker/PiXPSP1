# build-sys.sh: run by a64.sh in the directory that holds WinCDEmu, BazisLib and stlport-kernel; makes the
# virtual CD bus driver, BazisVirtualCDBus.sys, for ARM64. It builds what the WDK7 projects of WinCDEmu build
# for x64: BazisLib's bzscore and bzshlp in their WinKernel configuration (a source not for the kernel
# compiles to nothing, BazisLib's own guards), ImageFormats and the driver. It builds against the port's DDK
# (kit/ddk, tools/apps64/mkddk.sh).
set -e
# (A64_CPU=arm: for the 32-bit ARM port, with kit32; its ntoskrnl.exe exports the C run-time and Microsoft C for ARM
# makes the interlocked routines inline: no libcntpr.lib, no a64krt.lib)
if [ "${A64_CPU:-arm64}" = arm ]; then CPUD=-D_ARM_ MC=arm KL=; else CPUD=-D_ARM64_ MC=arm64 KL="libcntpr.lib a64krt.lib"; fi
D=$KIT/ddk
w() { printf 'Z:%s' "$1" | tr / '\\'; }
T=$(pwd)
K="$(w $D/inc);$(w $D/inc/wdm);$(w $KIT/inc);$(w $KIT/inc/crt);$(w /a64/inc);$(w /tmp/a64msvcinc);$(w $T/BazisLib);$(w $T)"
export INCLUDE="$(w $T/inc);$(w $T/stlport-kernel/stlport);$K"
export LIB="$(w $D/lib)"
# (no -MD and no C run-time of the kit: a driver has nothing of msvcrt.dll)
export CL="-nologo -O2 -Gy -GF -GR- -GS- -EHs-c- -D_HAS_EXCEPTIONS=0 -FIa64wcd.h -D_A64_XPDDK_ -D_KERNEL_MODE $CPUD -D_DDK_ -DWIN32 -D_NDEBUG -DNDEBUG -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0501 -DWINVER=0x0501 -Zc:threadSafeInit- -Zc:sizedDealloc- -Zc:tlsGuards- -d2FH4- -wd4996 ${A64_CL:-}"
export _LINK_=
C="Release (WinKernel-WDK7)|x64"
rm -rf obj; mkdir -p obj
n=0 bad=0
# (the sources of each project as its vcxproj lists them; a source not for the kernel compiles to nothing;
# but bzshlp/Win32, all of it for user mode, would find the stdafx.h of its own directory: the projects build
# with a precompiled stdafx.h of the project, which this build does not)
S="$(perl vcxfiles.pl BazisLib/bzscore/bzscore.vcxproj "$C" | sed s,^,BazisLib/bzscore/,)
$(perl vcxfiles.pl BazisLib/bzshlp/bzshlp.vcxproj "$C" | sed s,^,BazisLib/bzshlp/, | grep -v ^BazisLib/bzshlp/Win32/)
$(perl vcxfiles.pl WinCDEmu/ImageFormats/ImageFormats.vcxproj Release\|x64 | sed s,^,WinCDEmu/ImageFormats/,)
$(perl vcxfiles.pl WinCDEmu/BazisVirtualCDBus/BazisVirtualCDBus.vcxproj Release\|x64 | sed s,^,WinCDEmu/BazisVirtualCDBus/,)"
for f in $S a64wcdk.c; do
    o=obj/$(echo "${f%.c*}" | tr / _).obj
    n=$((n+1))
    case $f in WinCDEmu/*) i=-I$(echo "$f" | cut -d/ -f1-2) ;; *) i= ;; esac
    # (a64wcdk.c is C of the DDK alone: no STLport, no a64wcd.h)
    (case $f in a64wcdk.c) INCLUDE=$K CL=${CL/-FIa64wcd.h/} ;; esac
     cl -c $i -Fo"$o" "$f") > obj/cl.out 2>&1 || { bad=$((bad+1)); echo "== failed: $f"; }
    grep -v "^$(basename "$f")\$" obj/cl.out || true
done
echo ">> $n sources, $bad failed"
[ "$bad" = 0 ]
cd WinCDEmu/BazisVirtualCDBus && rc -nologo -i"$(w $KIT/inc)" -i"$(w $KIT/inc/mfc42)" -fo"$T/obj/BazisVirtualCDBus.res" BazisVirtualCDBus.rc && cd "$T"
link -nologo -machine:$MC -driver -subsystem:native -osversion:5.01 -entry:DriverEntry -nodefaultlib -release -opt:ref -opt:icf \
    -merge:.CRT=.rdata -ignore:4210 -out:BazisVirtualCDBus.sys obj/*.obj obj/BazisVirtualCDBus.res \
    ntoskrnl.lib hal.lib ksecdd.lib $KL
# (the linker writes the versions of its own Windows; the image is for XP: 5.01, and its checksum)
perl /a64/pever.pl -$MC BazisVirtualCDBus.sys
