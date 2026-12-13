#!/usr/bin/env bash
# The test of the ARM64 kernel: the real ntoskrnl.exe (or ntkrnlmp.exe), loaded by the real loader under EDK2
# in QEMU's virt machine, with the HAL, kdcom and bootvid that are built. It shows how far the system gets and
# where it stops (the picture of the screen at the end has the stop); it is not a pass or fail test yet.
# For each of the three there is a stand-in (stand.c) that says on the serial port which of its functions
# the kernel calls and prints what the kernel displays; it is used where the real image is not built, or
# when asked for (A64KRN_STANDIN_VID=1 puts the text of the boot and of a bug check on the serial port).
#   tools/a64krn/run.sh              prints the serial output after the loader
#   A64KRN_SECONDS=60 ...            how long to let it run (default 40)
#   A64KRN_QEMU="-d int" ...         more of QEMU's arguments (its log is in the test's directory, qemu.log)
#   A64KRN_STANDIN_LIBS=1 ...        put the stand-ins' import libraries in the mirror over whatever is there
#   A64KRN_STANDIN_HAL=1 ...         the stand-in HAL though the real one (build/make-xplib.sh base/hals/halarm64)
#                                    is built; the real one is used when it is there
#   A64KRN_MACHINE=,virtualization=on   more of the machine's properties (here: the firmware runs at exception level 2)
#   A64KRN_MP=4 ...                  the multiprocessor kernel (ntkrnlmp.exe, as the system's ntoskrnl.exe) on a machine of
#                                    that many processors
#   A64KRN_STANDIN_KD=1 ...          the stand-in kdcom though the real one (build/make-xplib.sh base/boot/kdcom) is built
#   A64KRN_OPTIONS="/DEBUG" ...      more load options of the system (boot.ini)
#   A64KRN_INITIAL=ehtest.exe ...   a test program in the place of winlogon.exe, the initial command of the session manager
#   A64KRN_SETUP="pixpsetup.exe User"   a boot with setup in progress: the LSA and SAM make their databases, and winlogon
#                                    runs this as the setup command (the hive's own is that of GUI setup, "setup -newsetup")
#                                    (a fixture of the test: the system stops when the program ends; its files stay on the disk)
#   A64KRN_STANDIN_VID=1 ...         the stand-in boot video driver (it prints what the kernel displays on the serial port)
#                                    though the real one (build/make-xplib.sh base/boot/bootvid/daytona) is built
# The machine has a display (QEMU's ramfb, which the firmware drives as a frame buffer): a picture of the
# screen at the end of the run is in the test's directory, screen.png (screen.ppm if there is no pnmtopng).
# The disk is one image attached twice (a virtio disk for the firmware and the loader, a SCSI disk on an LSI
# 53C810 for the kernel), and the hive gets the entries of disk.reg: needs sfdisk, mtools and hivexregedit.
# qemu.cmd in the test's directory is the command line, for a debugger's run of the same machine.
# Needs what tools/a64ldr/run.sh needs, and the kernel's libraries in the ARM64 mirror (build/make-xplib.sh
# of each, as build/make-xpkernel.sh names them). The import libraries of the three stand-ins are put in
# the mirror's obj/xp/lib where there are none, for the kernel to link with: the real images' replace them.
set -uo pipefail
HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
. "$HERE/../../build/local.conf"
W6=$PIXP_BUILD/work64/RASPI
T=$PIXP_BUILD/tmp/a64krn; S=$T/esp/WINDOWS/system32
mkdir -p "$T/esp/EFI/BOOT" "$S/config" "$S/drivers" "$T/esp/WINDOWS/SYSTEM" "$T/out"
# (the images an earlier run staged go first: one the build no longer has, or has since linked with names
# unresolved, must not stay on the disk. ole32.dll was gone from the build for a day and the disk still had it)
find "$S" "$S/drivers" "$T/esp/WINDOWS" -maxdepth 1 -type f \( -iname "*.dll" -o -iname "*.exe" -o -iname "*.sys" -o -iname "*.cpl" -o -iname "*.drv" \
    -o -iname "*.ocx" -o -iname "*.ax" -o -iname "*.acm" -o -iname "*.com" -o -iname "*.scr" -o -iname "*.ime" -o -iname "*.tsp" -o -iname "*.mst" \) -delete 2> /dev/null
# (the directory of the 32-bit system files of a 64-bit system, which the session manager opens: disk.reg)
mkdir -p "$T/esp/WINDOWS/SysWow64"
[ -f "$W6/obj/xp/image/osloader.efi" ] || { echo "a64krn: no osloader.efi in the ARM64 mirror (build/make-xposloader.sh)"; exit 1; }
HIVE=$PIXP_BUILD/work/RASPI/obj/xp/hives/SYSTEM
[ -f "$HIVE" ] || { echo "a64krn: no SYSTEM hive in the 32-bit mirror (build/make-xphive.sh)"; exit 1; }
CD=$PIXP_BUILD/xpcd/files
# (and the tables kernel32 maps when it starts: without unicode.nls no Win32 DLL loads)
for f in c_1252.nls c_437.nls l_intl.nls unicode.nls locale.nls sortkey.nls sorttbls.nls ctype.nls; do cp "$CD/$f" "$S/" || exit 1; done
cp "$CD/vgaoem.fon" "$T/esp/WINDOWS/SYSTEM/" || exit 1
# (the fonts of the CD, which the SOFTWARE hive names: win32k loads them when the Win32 subsystem starts)
mkdir -p "$T/esp/WINDOWS/Fonts"
for f in "$CD"/*.[Ff][Oo][Nn] "$CD"/*.[Tt][Tt][Ff]; do [ -f "$f" ] && cp "$f" "$T/esp/WINDOWS/Fonts/"; done
# (the INF files of an installation: the CD's, and over them the port's own of the 32-bit mirror (syssetup.inf names
# the DLLs setup registers: without it no shell class is registered and Explorer ends at once). Never the answer
# files of a setup, which carry the product key.)
mkdir -p "$T/esp/WINDOWS/inf"
for f in "$CD"/*.[Ii][Nn][Ff] "$PIXP_BUILD"/work/RASPI/obj/xp/setup/*.[Ii][Nn][Ff] "$W6"/obj/xp/setup/*.[Ii][Nn][Ff] "$W6"/obj/xp/setup/*.[Ss][Ii][Ff]; do
    [ -f "$f" ] || continue; case $(basename "$f" | tr A-Z a-z) in *winnt*) continue ;; esac
    cp "$f" "$T/esp/WINDOWS/inf/"
done
cp "$HIVE" "$S/config/system"
# (and the hive INF of the ARM64 source over it, as text setup applies the one of its source: the port's
# hivesys.inf, with the base drivers of the ARM64 machines, drivers\inf\arm64\hivesys.add. The hive of the
# 32-bit mirror has the CD's, of x86. Then again what text setup writes after the hive INF, the code pages
# and the language of intl.inf and the license data, build/xphive-setup.reg: the hive INF has those values
# empty, and the loader then names no code page file, "\windows\system32\ is missing or corrupt".)
if [ -f "$W6/obj/xp/setup/hivesys.inf" ]; then
    perl "$HERE/../inf2reg.pl" "$W6/obj/xp/setup/hivesys.inf" > "$T/hivesys64.reg" &&
    hivexregedit --merge --prefix 'HKEY_LOCAL_MACHINE\SYSTEM' "$S/config/system" "$T/hivesys64.reg" &&
    hivexregedit --merge --prefix 'HKEY_LOCAL_MACHINE\SYSTEM' "$S/config/system" "$HERE/../../build/xphive-setup.reg" || { echo "a64krn: hivesys.inf of the ARM64 mirror not merged"; exit 1; }
else
    echo "a64krn: no obj/xp/setup/hivesys.inf in the ARM64 mirror (build/make-xptxtsetup.sh): the system has no base drivers"; exit 1
fi
# (the SOFTWARE hive and that of the default user, of the CD's setup INFs: mkhives.sh; the Win32 subsystem reads them)
bash "$HERE/mkhives.sh" "$T/hives" || exit 1
cp "$T/hives/SOFTWARE" "$S/config/software" && cp "$T/hives/DEFAULT" "$S/config/default" || exit 1
# (and the port's hivesft.inf of the ARM64 source over the SOFTWARE hive of the CD's: what the port adds to it)
if [ -f "$W6/obj/xp/setup/hivesft.inf" ]; then
    perl "$HERE/../inf2reg.pl" -software "$W6/obj/xp/setup/hivesft.inf" > "$T/hivesft64.reg" &&
    hivexregedit --merge --prefix 'HKEY_LOCAL_MACHINE\SOFTWARE' "$S/config/software" "$T/hivesft64.reg" || { echo "a64krn: hivesft.inf of the ARM64 mirror not merged"; exit 1; }
fi
# (the test's own registry entries: the boot-start drivers of the disk path, disk.reg)
hivexregedit --merge --prefix 'HKEY_LOCAL_MACHINE\SYSTEM' "$S/config/system" "$HERE/disk.reg" || { echo "a64krn: disk.reg not merged (hivexregedit)"; exit 1; }
if [ -n "${A64KRN_SETUP:-}" ]; then
    printf 'Windows Registry Editor Version 5.00\r\n\r\n[HKEY_LOCAL_MACHINE\\SYSTEM\\Setup]\r\n"SetupType"=dword:00000001\r\n"SystemSetupInProgress"=dword:00000001\r\n"CmdLine"="%s"\r\n' "$A64KRN_SETUP" > "$T/setup.reg"
    hivexregedit --merge --prefix 'HKEY_LOCAL_MACHINE\SYSTEM' "$S/config/system" "$T/setup.reg" || { echo "a64krn: the setup state not merged (hivexregedit)"; exit 1; }
fi
cp "$W6/obj/xp/image/osloader.efi" "$T/esp/EFI/BOOT/BOOTAA64.EFI"
printf '[boot loader]\r\ntimeout=0\r\ndefault=multi(0)disk(0)rdisk(0)partition(1)\\WINDOWS\r\n[operating systems]\r\nmulti(0)disk(0)rdisk(0)partition(1)\\WINDOWS="PiXP on ARM64 (kernel test)" /fastdetect %s\r\n' "${A64KRN_OPTIONS:-}" > "$T/esp/boot.ini"

mkdir -p "$W6/tools/a64krn" && cp "$HERE/stand.c" "$W6/tools/a64krn/"
cd "$W6/build" && . ./arch.sh
W="$(cd ../.. && pwd)"
REALHAL=0; [ -f "$W6/obj/xp/image/hal.dll" ] && [ "${A64KRN_STANDIN_HAL:-0}" != 1 ] && REALHAL=1
REALVID=0; [ -f "$W6/obj/xp/image/bootvid.dll" ] && [ "${A64KRN_STANDIN_VID:-0}" != 1 ] && REALVID=1
REALKD=0; [ -f "$W6/obj/xp/image/kdcom.dll" ] && [ "${A64KRN_STANDIN_KD:-0}" != 1 ] && REALKD=1
docker run --rm -e FORCE="${A64KRN_STANDIN_LIBS:-0}" -e REALHAL=$REALHAL -e REALVID=$REALVID -e REALKD=$REALKD -v "$W/../nt35/msvc":/opt/msvc -v "$W":/work -v "$T/out":/out -w /work/RASPI/build --entrypoint bash tenox7/msvc-arm32 -c '
set -u
. ./msvc.sh > /tmp/msvc.log 2>&1
cl -nologo -c -Zl -GS- -O2 -Fo/tmp/stand.obj /work/RASPI/tools/a64krn/stand.c > /out/stand.log 2>&1 || { cat /out/stand.log; exit 1; }
# (the HAL calls the kernel: its image is linked with the import library of the kernel, which
# build/make-xpkernel.sh makes before it links the kernel itself)
cl -nologo -c -Zl -GS- -O2 -DSTAND_HAL -Fo/tmp/standhal.obj /work/RASPI/tools/a64krn/stand.c > /out/standhal.log 2>&1 || { cat /out/standhal.log; exit 1; }
[ -f /work/RASPI/obj/xp/lib/ntoskrnl.lib ] || { echo "a64krn: no ntoskrnl.lib yet: run build/make-xpkernel.sh once (it may fail at its link)"; exit 1; }
exports() { grep -o "^STUB([A-Za-z0-9]*\|^QUIET([A-Za-z0-9]*\|^[A-Za-z0-9]* ($" /work/RASPI/tools/a64krn/stand.c | sed "s/^STUB(//; s/^QUIET(//; s/ (\$//" | grep "^$1" | sed "s/^/-export:/" | tr "\n" " "; }
for d in "hal Hal|Ke" "kdcom Kd" "bootvid Vid"; do set -- $d
  link -nologo -dll -machine:arm64 -subsystem:native -entry:StandEntry -nodefaultlib $(exports "\($(echo $2 | sed "s/|/\\\\|/g")\)") \
      -out:/out/$1.dll -implib:/out/$1.lib $([ $1 = hal ] && echo "/tmp/standhal.obj /work/RASPI/obj/xp/lib/ntoskrnl.lib" || echo /tmp/stand.obj) > /out/$1.link.log 2>&1 || { cat /out/$1.link.log; exit 1; }
  # (the import library of a stand-in is marked as one, and replaced by that of the next)
  L=/work/RASPI/obj/xp/lib/$1.lib
  # (the real HAL, when it is built and not put aside: its own import library stays)
  if [ $1 = hal ] && [ "$REALHAL" = 1 ]; then rm -f /work/RASPI/obj/xp/lib/hal.lib.standin; continue; fi
  if [ $1 = bootvid ] && [ "$REALVID" = 1 ]; then rm -f /work/RASPI/obj/xp/lib/bootvid.lib.standin; continue; fi
  if [ $1 = kdcom ] && [ "$REALKD" = 1 ]; then rm -f /work/RASPI/obj/xp/lib/kdcom.lib.standin; continue; fi
  if [ ! -f $L ] || [ -f $L.standin ] || [ "$FORCE" = 1 ]; then cp /out/$1.lib $L && : > $L.standin; fi
done
link -nologo -driver -machine:arm64 -subsystem:native -entry:StandEntry -nodefaultlib \
    -out:/out/driver.sys /tmp/stand.obj > /out/driver.link.log 2>&1 || { cat /out/driver.link.log; exit 1; }
' < /dev/null > "$T/build.log" 2>&1 || { cat "$T/build.log"; exit 1; }

KVAR=up; KNAME=ntoskrnl; SMP=
if [ "${A64KRN_MP:-0}" -gt 1 ]; then KVAR=mp; KNAME=ntkrnlmp; SMP="-smp $A64KRN_MP"; fi
(cd "$W6/build" && bash make-xpkernel.sh $KVAR) > "$T/kernel.log" 2>&1 || { tail -30 "$T/kernel.log"; exit 1; }
cp "$W6/obj/xp/kernel/$KVAR/$KNAME.exe" "$S/ntoskrnl.exe"
cp "$T/out/hal.dll" "$T/out/kdcom.dll" "$T/out/bootvid.dll" "$S/"
[ $REALHAL = 1 ] && cp "$W6/obj/xp/image/hal.dll" "$S/hal.dll"
[ $REALVID = 1 ] && cp "$W6/obj/xp/image/bootvid.dll" "$S/bootvid.dll"
[ $REALKD = 1 ] && cp "$W6/obj/xp/image/kdcom.dll" "$S/kdcom.dll"
# (and of user mode what is built: ntdll, which the kernel maps in phase 1; the session manager)
for f in ntdll.dll smss.exe win32k.sys framebuf.dll csrss.exe csrsrv.dll basesrv.dll winsrv.dll kernel32.dll user32.dll gdi32.dll advapi32.dll rpcrt4.dll msvcrt.dll; do [ -f "$W6/obj/xp/image/$f" ] && cp "$W6/obj/xp/image/$f" "$S/"; done
# (and every other DLL and program of user mode that is built and linked with nothing unresolved: an image with
# unresolved names has address zero for each and is never put on the disk)
for f in "$W6"/obj/xp/image/*.[Dd][Ll][Ll] "$W6"/obj/xp/image/*.[Ee][Xx][Ee] "$W6"/obj/xp/image/*.[Cc][Pp][Ll] "$W6"/obj/xp/image/*.[Dd][Rr][Vv] "$W6"/obj/xp/image/*.[Oo][Cc][Xx] "$W6"/obj/xp/image/*.[Aa][Xx] "$W6"/obj/xp/image/*.[Aa][Cc][Mm] \
         "$W6"/obj/xp/image/*.[Cc][Oo][Mm] "$W6"/obj/xp/image/*.[Ss][Cc][Rr] "$W6"/obj/xp/image/*.[Ii][Mm][Ee] "$W6"/obj/xp/image/*.[Tt][Ss][Pp] "$W6"/obj/xp/image/*.[Mm][Ss][Tt]; do
    [ -f "$f" ] || continue; b=${f%.*}; n=$(basename "$f")
    case $(echo "$n" | tr A-Z a-z) in ntoskrnl.exe|ntkrnlmp.exe|hal.dll|kdcom.dll|bootvid.dll|ehtest.exe) continue ;; esac
    [ -s "$b.unresolved" ] && continue
    # (the programs XP keeps in the Windows directory itself: userinit starts the shell as %SystemRoot%\Explorer.EXE)
    case $(echo "$n" | tr A-Z a-z) in explorer.exe|regedit.exe|notepad.exe|hh.exe|winhlp32.exe|winhelp.exe|taskman.exe) cp "$f" "$T/esp/WINDOWS/$n"; continue ;; esac
    cp "$f" "$S/$n"
done
# (and what the build makes that is no program: type libraries, colour profiles, the counter names of the
# performance DLLs, luna.mst. Everything of the image directory but what a link leaves beside an image; until
# 2026-12-10 only the kinds of program files named above were taken, and mshtml.dll and activeds.dll could not
# register for want of their .tlb)
for f in "$W6"/obj/xp/image/*; do
    [ -f "$f" ] || continue; n=$(basename "$f")
    case $(echo "$n" | tr A-Z a-z) in
    *.map|*.pdb|*.unresolved|*.err|*.def|*.lib|*.exp|*.obj|*.res|*.log|*.sld|*.idl|*.odl|*.c|*.hxx|*.inc|*.wine-files|*.efi) continue ;;
    *.dll|*.exe|*.cpl|*.drv|*.ocx|*.ax|*.acm|*.com|*.scr|*.ime|*.tsp|*.mst|*.sys) continue ;;
    esac
    cp -f "$f" "$S/$n"      # (-f: some are read only in the build, and so is the copy of the run before)
done
# (the directories text setup makes in the Windows directory, [WinntDirectories] of TXTSETUP.SIF: Temp among them,
# where advpack writes the INF a DLL registers itself by while no profile exists yet; without it DllRegisterServer of
# browseui.dll and shdocvw.dll fails during setup, their DllInstall is not called, and Explorer finds no class)
tr -d '\r' < "$CD/txtsetup.sif" | awk '/^\[WinntDirectories\]/ { f = 1; next } /^\[/ { f = 0 } f' | sed -n 's/^[0-9]* *= *"\{0,1\}\([^"]*\)"\{0,1\} *$/\1/p' | while read -r d; do
    case $d in ''|'\') continue ;; esac
    mkdir -p "$T/esp/WINDOWS/$(printf '%s' "$d" | tr '\\' /)"
done
# (the installation source of a setup boot, as text setup leaves it on a card: the side by side assemblies the build
# made (build/make-xpasms.sh), in the directory of the platform, and where it is, the one line of $winnt$.inf setup
# reads for that. This $winnt$.inf is written here and has nothing else in it: no answer file is copied.)
rm -rf "$T/esp/arm64"; mkdir -p "$T/esp/arm64"
if [ -d "$W6/obj/xp/asms" ]; then
    cp -r "$W6/obj/xp/asms" "$T/esp/arm64/asms"
    printf '[data]\r\nsourcepath="\\device\\harddisk0\\partition1"\r\n' > "$S/\$winnt\$.inf"
fi
# (A64KRN_GUISETUP=1: what text setup leaves for XP's own GUI setup, "setup -newsetup", to start from, as
# build/make-xpsetupcard.sh writes the card's winnt.sif: a setup started from its own medium, attended, the policy
# for unsigned drivers Ignore, and the product key of whoever builds, if pixp-build/productkey.txt holds one. The
# key goes from that file into the disk image and is never printed.)
if [ -n "${A64KRN_GUISETUP:-}" ]; then
    printf '[Data]\r\nMsDosInitiated = "0"\r\nfloppyless = "1"\r\nproducttype = "winnt"\r\nwin31upgrade = "no"\r\nwin9xupgrade = "no"\r\nwinntupgrade = "no"\r\nstandardserverupgrade = "no"\r\nsourcepath = "\\device\\harddisk0\\partition1"\r\nunattendedinstall = "no"\r\neulacomplete = "1"\r\n\r\n[SetupParams]\r\nDriverSigningPolicy = Ignore\r\n' > "$S/\$winnt\$.inf"
    # (A64KRN_SKIPMISSING=1: setup goes on past a file its source lacks and names it in setuperr.log, instead of asking
    # for it: for a trace in the emulator that is to list everything missing in one run, never for a card)
    [ -z "${A64KRN_SKIPMISSING:-}" ] || printf 'SkipMissingFiles = "1"\r\n' >> "$S/\$winnt\$.inf"
    # (and the source itself, as a card has it: the tag files of the CD at its root, and in the directory of the
    # platform every file of the system once more, flat, with the setup INFs and the CD's data files GUI setup reads
    # (EULA.TXT, SETUPP.INI): GUI setup copies the files of its INFs from there)
    C=$PIXP_BUILD/xpcd/setup
    for f in EULA.TXT SETUPP.INI WIN51IP WIN51IP.SP1; do [ -f "$C/$f" ] || { echo "a64krn: no $C/$f (7z e of the CD's ISO)"; exit 1; }; done
    cp "$C/WIN51IP" "$T/esp/win51ip"; cp "$C/WIN51IP.SP1" "$T/esp/win51ip.sp1"
    cp "$C/EULA.TXT" "$T/esp/arm64/eula.txt"; cp "$C/SETUPP.INI" "$T/esp/arm64/setupp.ini"
    # (first the data files of the CD the card carries, pixp-build/xpcd/files: INFs, catalogs, fonts, help; never its
    # code, and never an answer file. What the build made goes over them.)
    for f in "$CD"/*; do
        [ -f "$f" ] || continue
        case $(basename "$f" | tr A-Z a-z) in *winnt*) continue ;; esac
        cp "$f" "$T/esp/arm64/$(basename "$f" | tr A-Z a-z)"
    done
    for f in "$S"/* "$S"/drivers/* "$T/esp/WINDOWS/inf"/* "$T/esp/WINDOWS"/*.exe "$T/esp/WINDOWS/Fonts"/*; do
        [ -f "$f" ] || continue
        case $(basename "$f") in '$winnt$.inf'|system|software|default) continue ;; esac
        cp "$f" "$T/esp/arm64/$(basename "$f" | tr A-Z a-z)"
    done
    # (and the drivers, which are staged further down, after this: until the staged images of earlier runs
    # were removed first, the source had those of the run before and nobody saw it)
    for f in "$W6"/obj/xp/image/*.[Ss][Yy][Ss]; do
        [ -f "$f" ] || continue
        case $(basename "$f" | tr A-Z a-z) in win32k.sys) ;; *) [ -s "${f%.*}.unresolved" ] && continue ;; esac
        cp "$f" "$T/esp/arm64/$(basename "$f" | tr A-Z a-z)"
    done
    # (wdmaudio.inf without the two software devices of the WDM audio stack no tree has the source of, aec.sys
    # and the kernel dmusic.sys: tools/xpwdmaudio.pl, as build/make-xpsetupcard.sh does for a card)
    perl "$HERE/../xpwdmaudio.pl" "$T/esp/arm64/wdmaudio.inf" "$T/esp/WINDOWS/inf/wdmaudio.inf" > /dev/null
    # (the CD's INFs that name their source disks for x86 only get them for ARM64, tools/xpinfarm.pl; then the
    # root of the port's test signatures and the catalogs GUI setup installs and checks its files against, as
    # build/make-xpsetupcard.sh makes them for a card, signed with the same key of the build machine)
    XPINF_ARCH=arm64 perl "$HERE/../xpinfarm.pl" "$T/esp/arm64"/*.inf "$T/esp/WINDOWS/inf"/*.inf > /dev/null 2>&1
    # (and the files text setup copies from its source into the Windows directory, by the lists of TXTSETUP.SIF:
    # ieuinit.inf, the help, the cursors and whatever else is no image. Until 2026-12-10 only what the rig named
    # itself was there, and the first logon asked for system32\ieuinit.inf)
    perl "$HERE/txtcopy.pl" "$T/esp/arm64/txtsetup.sif" "$T/esp/arm64" "$T/esp/WINDOWS" arm64 > "$T/txtcopy.log" || { cat "$T/txtcopy.log"; echo "a64krn: text setup's copy not done (tools/a64krn/txtcopy.pl)"; exit 1; }
    K=$PIXP_BUILD/work/RASPI/obj/xp/sign
    if [ -s "$K/signer.key" ] && [ -s "$K/signer.cer" ] && [ -s "$K/testroot.cer" ]; then
        cp "$K/testroot.cer" "$T/esp/arm64/"
        find "$T/esp/arm64" -maxdepth 1 -type f -iname "*.inf" | sort > "$T/cat.infs"
        find "$T/esp/arm64" -maxdepth 1 -type f ! -iname "*.cat" | sort > "$T/cat.files"
        perl "$HERE/../xpmakecat.pl" -osattr 2:5.1 -sign "$K/signer.key" "$K/signer.cer" "$K/testroot.cer" "$T/esp/arm64/nt5inf.cat" $(cat "$T/cat.infs") &&
        perl "$HERE/../xpmakecat.pl" -osattr 2:5.1 -sign "$K/signer.key" "$K/signer.cer" "$K/testroot.cer" "$T/esp/arm64/nt5.cat" $(cat "$T/cat.files") || { echo "a64krn: the catalogs were not made (tools/xpmakecat.pl)"; exit 1; }
        cp "$T/esp/arm64/nt5.cat" "$T/esp/arm64/ntprint.cat"; cp "$T/esp/arm64/nt5.cat" "$T/esp/arm64/nt5iis.cat"
    else
        echo "a64krn: no signing key in $K (build/make-xpsetupcard.sh makes it): GUI setup will ask for testroot.cer"
    fi
    # (the product id of the media, which text setup reads from SETUPP.INI of its source and leaves in the SYSTEM
    # hive, Setup\Pid (spconfig.c): GUI setup stops without it, "unable to retrieve the Product Id")
    PIDV=$(tr -d '\r' < "$C/SETUPP.INI" | sed -n 's/^Pid=//p' | head -1)
    [ -n "$PIDV" ] || { echo "a64krn: no Pid in $C/SETUPP.INI"; exit 1; }
    printf 'Windows Registry Editor Version 5.00\r\n\r\n[HKEY_LOCAL_MACHINE\\SYSTEM\\Setup\\Pid]\r\n"Pid"="%s"\r\n' "$PIDV" > "$T/pid.reg"
    hivexregedit --merge --prefix 'HKEY_LOCAL_MACHINE\SYSTEM' "$S/config/system" "$T/pid.reg" || { echo "a64krn: the product id not merged (hivexregedit)"; exit 1; }
    KEYFILE=${PRODUCTKEY_FILE:-$PIXP_BUILD/productkey.txt}
    if [ -f "$KEYFILE" ]; then
        PK=$(tr -d ' \t\r\n' < "$KEYFILE" | tr a-z A-Z)
        [[ $PK =~ ^[A-Z0-9]{5}(-[A-Z0-9]{5}){4}$ ]] || { echo "a64krn: $KEYFILE does not hold a key of the form XXXXX-XXXXX-XXXXX-XXXXX-XXXXX"; exit 1; }
        printf '\r\n[UserData]\r\nProductKey = "%s"\r\n' "$PK" >> "$S/\$winnt\$.inf"
        unset PK
    fi
fi
for d in fastfat setupdd; do cp "$T/out/driver.sys" "$S/drivers/$d.sys"; done
# (the real drivers of the disk path, those of them that are built)
# (a test program as the initial command: A64KRN_INITIAL)
# (the session manager starts an image of the Windows GUI subsystem only: the copy is marked as one, so a
# console program runs without a console and is of use for what it writes to a file)
if [ -n "${A64KRN_INITIAL:-}" ]; then
    cp "$W6/obj/xp/image/$A64KRN_INITIAL" "$S/winlogon.exe" || exit 1
    perl -e 'open my $h, "+<:raw", $ARGV[0] or die; read $h, my $d, 0x40; my $o = unpack("V", substr($d, 0x3c, 4)); seek $h, $o + 24 + 68, 0; print $h pack("v", 2)' "$S/winlogon.exe" || exit 1
fi
# (every driver that is built and linked with nothing unresolved, as an installation has them: setup installs the
# devices by their INFs, and a filter an INF names must be there, or the device does not start. volsnap.sys is
# the upper filter of the Volume class: without it the installed disk stops with 0x7B.)
for f in "$W6"/obj/xp/image/*.[Ss][Yy][Ss]; do
    [ -f "$f" ] || continue; n=$(basename "$f")
    case $(echo "$n" | tr A-Z a-z) in win32k.sys) continue ;; esac
    [ -s "${f%.*}.unresolved" ] && continue
    cp "$f" "$S/drivers/$n"
done

# (the hives as their version has them: hivexregedit, which put the .reg files above into them, writes the
# subkey lists of a version 1.5 hive into these version 1.3 ones, and the kernel then splits a full list
# wrongly: tools/hivelf.pl)
for f in "$S/config"/*; do
    [ -f "$f" ] && [ "$(head -c 4 "$f")" = regf ] && perl "$HERE/../hivelf.pl" "$f" >> "$T/hivelf.log"
done

# The disk: one image with a master boot record and one FAT partition, attached twice, as a virtio disk
# (read only) for the firmware and the loader, and as a SCSI disk on an LSI 53C810, which the firmware has
# no driver for and the kernel has (symc810). The kernel finds its boot disk by the signature and the
# checksum of the first sector, which the loader hands it.
D=$T/disk.img
rm -f "$D" "$T/fat.img"
# (the volume is made in the image itself, at its place in the partition: no second image beside it. Only two
# test images are kept on this drive, the one run and the installed one: RESUME-ARM64.md)
truncate -s 4098M "$D" || exit 1
printf 'label: dos\nlabel-id: 0x50695850\nstart=2048, size=8388608, type=c, bootable\n' | sfdisk -q "$D" > "$T/sfdisk.log" 2>&1 || { cat "$T/sfdisk.log"; exit 1; }
mformat -i "$D@@1M" -F -T 8388608 -c 8 -h 255 -s 63 -H 2048 -v PIXP64 :: && mcopy -i "$D@@1M" -s "$T/esp/EFI" "$T/esp/WINDOWS" "$T/esp/arm64" ::/ &&
    mcopy -i "$D@@1M" "$T/esp/boot.ini" ::/ || exit 1
for f in win51ip win51ip.sp1; do [ ! -f "$T/esp/$f" ] || mcopy -i "$D@@1M" "$T/esp/$f" ::/ || exit 1; done

rm -f "$T/ser.log"
# (the command line is kept, for a debugger's run of the same machine: qemu.cmd)
printf 'exec qemu-system-aarch64 -M virt%s -cpu cortex-a72 %s -m 1024 -bios /usr/local/share/qemu/edk2-aarch64-code.fd -no-reboot \\\n    -drive if=none,id=d0,file=%s,format=raw,file.locking=off,readonly=on -device virtio-blk-pci,drive=d0 \\\n    -drive if=none,id=d1,file=%s,format=raw,file.locking=off -device lsi53c810,id=scsi0 -device scsi-hd,drive=d1,bus=scsi0.0 \\\n    -device ramfb -device pci-ohci,id=usb0 -device usb-kbd,bus=usb0.0MSOSDESC -device usb-tablet,bus=usb0.0MSOSDESC -monitor unix:%s,server,nowait -serial file:%s -display none -D %s %s "$@"\n' \
    "${A64KRN_MACHINE:-}" "$SMP" "$D" "$D" "$T/mon.sock" "$T/ser.log" "$T/qemu.log" "${A64KRN_QEMU:-}" > "$T/qemu.cmd"
# (QEMU's HID devices carry a Microsoft OS descriptor that turns selective suspend on when XP installs them; it is
# left out unless A64KRN_MSOS=1 asks for it: GAPS.md, the selective suspend of USB HID devices)
if [ -n "${A64KRN_MSOS:-}" ]; then sed -i "s/MSOSDESC//g" "$T/qemu.cmd"; else sed -i "s/MSOSDESC/,msos-desc=off/g" "$T/qemu.cmd"; fi
# (A64KRN_RAMFILL=1: the machine starts with its memory full of a pattern instead of zeros, as a board has it and
# as it is after a restart: whatever in the loader or the kernel takes fresh memory for empty stops at once. Found
# 2026-12-10, when a restart from the desktop never came back: a page table page of MiInitMachineDependent.
# The file is as large as the memory and is made again for each run.)
if [ -n "${A64KRN_RAMFILL:-}" ]; then
    MEM=$(grep -o -- "-m [0-9]*" "$T/qemu.cmd" | head -1 | cut -d" " -f2)
    perl -e 'my ($f, $mb) = @ARGV; open my $o, ">:raw", $f or die; my $blk = pack("Q*", map { 0xA5A5A5A5DEADBEEF } 1 .. 131072); print $o $blk for 1 .. $mb' "$T/ram.fill" "$MEM"
    sed -i "s| -M virt | -M virt,memory-backend=fillram -object memory-backend-file,id=fillram,size=${MEM}M,mem-path=$T/ram.fill,share=off |" "$T/qemu.cmd"
else
    rm -f "$T/ram.fill"
fi
rm -f "$T/screen.ppm" "$T/screen.png" "$T/mon.sock"
bash "$T/qemu.cmd" > "$T/qemu.out" 2>&1 &
QPID=$!
sleep "${A64KRN_SECONDS:-40}"
# (the picture of the screen, then the end of the machine: by its monitor)
perl -MIO::Socket::UNIX -e '$s = IO::Socket::UNIX->new(Peer => $ARGV[0]) or exit 1; print $s "screendump $ARGV[1]\n"; sleep 2; print $s "quit\n"; sleep 1' "$T/mon.sock" "$T/screen.ppm" > /dev/null 2>&1
sleep 1; kill $QPID 2> /dev/null; wait $QPID 2> /dev/null
[ -f "$T/screen.ppm" ] && command -v pnmtopng > /dev/null && pnmtopng "$T/screen.ppm" > "$T/screen.png" 2> /dev/null
tr -d '\r' < "$T/ser.log" | sed 's/\x1b\[[0-9;]*[A-Za-z]//g; s/\x1b\[=3h//g' | grep -av "^\s*$" | sed -n '/BdsDxe: starting/,$p' | cut -c1-200 | tail -${A64KRN_LINES:-60}
