# build-app.sh: run by a64.sh in the directory that holds WinCDEmu, BazisLib and wtl80 (WTL 8.0); makes the
# user-mode programs of WinCDEmu for ARM64 (and with A64_CPU=arm for ARM), as its "Release (User-mode)" configuration builds them for x64:
# vmnt64.exe (vmnt.exe for ARM: the mounter, its settings and the dialogs), batchmnt64.exe (the command line), the Explorer
# extension WinCDEmuContextMenu.dll and VirtualAutorunDisabler.exe. ATL is XP's own (ATL 3.0 of the kit,
# linked in statically); WTL is 8.0, the version WinCDEmu names, the last for ATL 3.0.
set -e
# (A64_CPU=arm: for the 32-bit ARM port, with kit32, under the names of the x86 build: vmnt.exe, batchmnt.exe, and
# arm\ for what x86\ has)
if [ "${A64_CPU:-arm64}" = arm ]; then MC=arm X=; else MC=arm64 X=64; fi
w() { printf 'Z:%s' "$1" | tr / '\\'; }
T=$(pwd)
export INCLUDE="$(w $T/inc);$(w $T/wtl80/include);$(w $KIT/inc/atl30);$INCLUDE;$(w $T/BazisLib);$(w $T)"
# (-Zc:wchar_t-: wchar_t as XP's C++ library has it, unsigned short: the strings of its STL are exported by
# msvcp60.dll under that type; -Zc:forScope-: ATL 3.0 uses a for variable after its loop)
export CL="$CL -FIa64wcdu.h -Zc:forScope- -Zc:wchar_t- -nologo -O2 -Gy -GF -EHsc -DUNICODE -D_UNICODE -DWIN32 -DNDEBUG -D_CRT_SECURE_NO_WARNINGS -wd4996"
rm -rf uobj; mkdir -p uobj
# the interfaces of the two COM servers, by XP's MIDL as the port builds it (kit/host, tools/apps64/mkmidl.sh):
# its 64-bit stubs are those the port's NDR engine takes on ARM64; stubless, as the projects have it
# (GenerateStublessProxies). The type library goes into the resources of each.
# (MIDL's C preprocessor is the compiler: without the options of this build in CL)
# (XP_SHOBJIDL: XP's shobjidl.idl has no IContextMenu or IShellExtInit, which XP declares in shlobj.h alone;
# the coclasses of WinCDEmuContextMenu.idl name them for its type library only, patches/WinCDEmu.diff)
for i in VirtualAutorunDisabler WinCDEmuContextMenu; do
    (cd WinCDEmu/$i && env -u CL -u _LINK_ NTROOT=$KIT/host bash $KIT/host/RASPI/tools/host.sh xpmidl -Zp8 -Oicf -I$KIT/inc -I$KIT/host/tlb \
        -char unsigned -ms_ext -c_ext -proxy ${i}_p.c -dlldata dlldata.c -iid ${i}_i.c -header ${i}_i.h -tlb $i.tlb \
        -cpp_cmd $KIT/host/RASPI/obj/host/MIDLCPP.EXE -DXP_SHOBJIDL -no_stamp -nologo $i.idl < /dev/null > $T/uobj/$i.midl 2>&1) &&
        ! grep -q "error MIDL\|fatal error" uobj/$i.midl || { tail -5 uobj/$i.midl; echo "== midl $i failed"; wineserver -k; exit 1; }
done
# (MIDL leaves the services of Wine running, which hold the output of the container open: ended here)
wineserver -k 2> /dev/null || true
n=0 bad=0
# compile PROJECT-OBJDIR SOURCE...: each with the directory of its project on the include path, as the vcxproj
# builds it (its precompiled stdafx.h is the one of the project's own directory)
compile() {
    local d=$1; shift
    mkdir -p "uobj/$d"
    for f in "$@"; do
        n=$((n+1))
        cl -c $PI -Fo"uobj/$d/$(echo "${f%.c*}" | tr / _).obj" "$f" > uobj/cl.out 2>&1 || { bad=$((bad+1)); echo "== failed: $f"; }
        grep -v "^$(basename "$f")\$" uobj/cl.out || true
    done
}
src() { perl vcxfiles.pl "$1" "$2" | sed "s,^,$(dirname "$1")/,"; }
PI= compile bzscore $(src BazisLib/bzscore/bzscore.vcxproj "Release (Win32)|x64" | grep -v /Win32/win32_socket.cpp)
# (but the boot configuration, WMI and the sockets of BazisLib, which WinCDEmu does not use and which want the
# ATL of Visual C++ 2005 on and the Winsock of Vista on)
PI= compile bzshlp $(src BazisLib/bzshlp/bzshlp.vcxproj "Release (Win32)|x64" | grep -v -e /Win32/BCD.cpp -e /Win32/WMI.cpp)
PI=-IWinCDEmu/ImageFormats compile ImageFormats $(src WinCDEmu/ImageFormats/ImageFormats.vcxproj "Release (user-mode)|x64")
PI=-IWinCDEmu/VirtualCDCtl compile VirtualCDCtl $(src WinCDEmu/VirtualCDCtl/VirtualCDCtl.vcxproj "Release|x64")
# (vmnt_lng.h and vmnt_lng.cpp, which the project makes with BazisLib's strgen.exe before it builds)
perl strgen.pl WinCDEmu/vmnt
PI=-IWinCDEmu/vmnt compile vmnt $(src WinCDEmu/vmnt/vmnt.vcxproj "Release|x64")
PI=-IWinCDEmu/batchmnt compile batchmnt $(src WinCDEmu/batchmnt/batchmnt.vcxproj "Release|x64")
for l in bzscore bzshlp ImageFormats VirtualCDCtl; do lib -nologo -out:uobj/$l.lib uobj/$l/*.obj; done
# rc PROJECT RC: its resources, with the headers of WTL, ATL and MFC's afxres.h on the path
rcc() { (cd WinCDEmu/$1 && rc -nologo -i"$(w $T/wtl80/include)" -i"$(w $KIT/inc/atl30)" -i"$(w $KIT/inc/mfc42)" -i"$(w $KIT/inc)" \
    -fo"$T/uobj/$1.res" $2); }
# (the libraries of a Windows program of Visual C++, which the projects take by default, XP's C++ library
# (msvcp60.dll) for the strings of the STL, and those their
# sources ask for by #pragma comment)
SYS="msvcprt.lib kernel32.lib user32.lib gdi32.lib comdlg32.lib advapi32.lib shell32.lib ole32.lib oleaut32.lib uuid.lib comctl32.lib"
rcc vmnt vmnt.rc
link -nologo -machine:$MC -subsystem:windows -opt:ref -opt:icf -out:vmnt$X.exe uobj/vmnt/*.obj uobj/vmnt.res uobj/VirtualCDCtl.lib \
    uobj/ImageFormats.lib uobj/bzshlp.lib uobj/bzscore.lib $SYS
link -nologo -machine:$MC -subsystem:console -opt:ref -opt:icf -out:batchmnt$X.exe uobj/batchmnt/*.obj uobj/VirtualCDCtl.lib \
    uobj/ImageFormats.lib uobj/bzshlp.lib uobj/bzscore.lib $SYS
# The two COM servers and the proxy of the second, as the x64 build names them, in arm64\ (arm\) beside the mounter, where x64\ (x86\) is,
# with ATL 7's module classes on ATL 3.0 (inc/a64atl7.h); they register by XP's atl.dll, the registrar of ATL
# 3.0 (ATL 3.0's static one, statreg.h, opens a second namespace ATL inside the first). WINCDEMU_NO_WIC: the
# icons of the menu items are made by the Windows Imaging Component, which XP has not (patches/WinCDEmu.diff)
# (vmnt_lng.cpp, which the extension shares with vmnt, compiled with the extension's stdafx.h, as its precompiled
# header has it: a copy away from vmnt's own stdafx.h)
cp WinCDEmu/vmnt/vmnt_lng.cpp uobj/ctx_vmnt_lng.cpp
PI="-IWinCDEmu/WinCDEmuContextMenu -IWinCDEmu/vmnt -DA64_ATL7_DLL -DWINCDEMU_NO_WIC -D_WINDOWS -D_USRDLL -D_MERGE_PROXYSTUB" \
    compile WinCDEmuContextMenu $(src WinCDEmu/WinCDEmuContextMenu/WinCDEmuContextMenu.vcxproj "Release|x64" | sed s,WinCDEmu/WinCDEmuContextMenu/../vmnt/vmnt_lng.cpp,uobj/ctx_vmnt_lng.cpp,)
PI="-IWinCDEmu/VirtualAutorunDisabler -DA64_ATL7_EXE -D_WINDOWS" \
    compile VirtualAutorunDisabler $(src WinCDEmu/VirtualAutorunDisabler/VirtualAutorunDisabler.vcxproj "Release|x64")
PI="-IWinCDEmu/VirtualAutorunDisabler -DREGISTER_PROXY_DLL -D_WIN32_WINNT=0x0501" \
    compile VirtualAutorunDisablerPS $(src WinCDEmu/VirtualAutorunDisabler/VirtualAutorunDisablerPS.vcxproj "Release|x64")
echo ">> $n sources, $bad failed"
[ "$bad" = 0 ]
mkdir -p $MC
rcc WinCDEmuContextMenu WinCDEmuContextMenu.rc
link -nologo -machine:$MC -dll -subsystem:windows -opt:ref -opt:icf -def:WinCDEmu/WinCDEmuContextMenu/WinCDEmuContextMenu.def \
    -out:$MC/WinCDEmuContextMenu.dll uobj/WinCDEmuContextMenu/*.obj uobj/WinCDEmuContextMenu.res uobj/VirtualCDCtl.lib \
    uobj/ImageFormats.lib uobj/bzshlp.lib uobj/bzscore.lib $SYS rpcrt4.lib shlwapi.lib
rcc VirtualAutorunDisabler VirtualAutorunDisabler.rc
link -nologo -machine:$MC -subsystem:windows -opt:ref -opt:icf -out:$MC/VirtualAutorunDisabler.exe uobj/VirtualAutorunDisabler/*.obj \
    uobj/VirtualAutorunDisabler.res uobj/VirtualCDCtl.lib uobj/ImageFormats.lib uobj/bzshlp.lib uobj/bzscore.lib $SYS
link -nologo -machine:$MC -dll -subsystem:windows -opt:ref -opt:icf -def:WinCDEmu/VirtualAutorunDisabler/VirtualAutorunDisablerps.def \
    -out:$MC/VirtualAutorunDisablerPS.dll uobj/VirtualAutorunDisablerPS/*.obj kernel32.lib rpcrt4.lib oleaut32.lib uuid.lib
# wcdsetup.exe: what WinCDEmu's installer does, for the card (wcdsetup.cpp)
cl -c -Fouobj/wcdsetup.obj wcdsetup.cpp
link -nologo -machine:$MC -subsystem:console -opt:ref -out:wcdsetup.exe uobj/wcdsetup.obj setupapi.lib newdev.lib \
    advapi32.lib ole32.lib kernel32.lib
