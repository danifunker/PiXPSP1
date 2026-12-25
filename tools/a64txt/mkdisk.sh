#!/usr/bin/env bash
# A disk that starts text-mode setup of the ARM64 port in QEMU's virt machine: tmp/a64txt/disk.img, one FAT32
# partition with the setup loader as the program the firmware starts (\EFI\BOOT\BOOTAA64.EFI), the tag files
# of the CD and the setup source in \arm64, as build/make-xpsetupcard.sh lays out the 32-bit card's \arm:
# the source the kernel test made for GUI setup (tmp/a64krn/esp/arm64, tools/a64krn/run.sh with
# A64KRN_GUISETUP=1: every file of the system, the setup INFs, the data files of the CD) with what text setup
# needs besides: the setup loader, the hive of text setup, the multiprocessor kernel under its own name, text
# setup's user half as \arm64\system32\smss.exe with ntdll.dll, and an answer file. Nothing of Windows is on
# the disk: text setup puts it there. The catalogs are made again, the INFs of the source being newer than
# those the kernel test signed.
#   tools/a64txt/mkdisk.sh          makes the disk and tmp/a64txt/qemu.cmd
#   A64TXT_MB=1022 ...              the size of the partition (4096)
#   A64TXT_DISK_MB=8192 ...         the size of the disk (the partition and its table)
#   A64TXT_DISK=nvme ...            the disk on an NVM Express controller, and no other
#   A64TXT_MACHINE=standard ...     a GIC of version 3, four processors, EHCI and UHCI for the keyboard
#   A64TXT_MP_ONLY=1 ...           Pi cards use the MP kernel for both Setup and file protection
#   A64TXT_UNATTENDED=0 ...         an answer file that asks every question (default: none asked)
# The answer file carries the product key (pixp-build/productkey.txt): it is never printed, and the disk is
# not to leave this machine.
set -uo pipefail
HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
. "$HERE/../../build/local.conf"
W6=$PIXP_BUILD/work64/RASPI; I=$W6/obj/xp/image
G=$PIXP_BUILD/tmp/a64krn/esp
T=$PIXP_BUILD/tmp/a64txt; S=$T/src/arm64; D=$T/disk.img
[ -d "$G/arm64" ] || { echo "a64txt: no $G/arm64 (A64KRN_GUISETUP=1 tools/a64krn/run.sh makes the source)"; exit 1; }
for f in "$I/setupldr.efi" "$I/usetup.exe" "$I/ntdll.dll" "$I/setupdd.sys" "$W6/obj/xp/kernel/mp/ntkrnlmp.exe" "$W6/obj/xp/setup/txtsetup.sif" \
         "$PIXP_BUILD/work/RASPI/obj/xp/hives/SETUPREG.HIV"; do
    [ -f "$f" ] || { echo "a64txt: no $f"; exit 1; }
done
rm -rf "$T/src"; mkdir -p "$T/src"
# (links, not copies: a file that is replaced below is removed first)
cp -al "$G/arm64" "$S" || exit 1
put() { rm -f "$S/$2"; cp "$1" "$S/$2" || exit 1; }
for f in "$W6"/obj/xp/setup/*.[Ii][Nn][Ff] "$W6"/obj/xp/setup/*.[Ss][Ii][Ff]; do
    case $(basename "$f" | tr A-Z a-z) in *winnt*) continue ;; esac
    put "$f" "$(basename "$f" | tr A-Z a-z)"
done
put "$I/setupldr.efi" setupldr.efi
put "$I/osloader.efi" osloader.efi
put "$PIXP_BUILD/work/RASPI/obj/xp/hives/SETUPREG.HIV" setupreg.hiv
# (with what the ARM64 port adds to the hive of text setup)
hivexregedit --merge --prefix 'HKEY_LOCAL_MACHINE\SYSTEM' "$S/setupreg.hiv" "$HERE/../../drivers/inf/arm64/setupreg.reg" || { echo "a64txt: setupreg.reg not merged"; exit 1; }
put "$W6/obj/xp/kernel/mp/ntkrnlmp.exe" ntkrnlmp.exe
if [ "${A64TXT_MP_ONLY:-0}" = 1 ]; then
    # Text Setup renames ntkrnlmp.exe to ntoskrnl.exe. GUI Setup can
    # restore by destination name, so sign identical bytes under both names.
    put "$S/ntkrnlmp.exe" ntoskrnl.exe
elif [ -f "$W6/obj/xp/kernel/up/ntoskrnl.exe" ]; then
    put "$W6/obj/xp/kernel/up/ntoskrnl.exe" ntoskrnl.exe
fi
for f in setupdd.sys spddlang.sys hal.dll kdcom.dll bootvid.dll; do put "$I/$f" $f; done
# every image of the build that the source of the kernel test has an older copy of (that source is made by
# tools/a64krn/run.sh and not at every build: a driver linked again since was left out of a card until it
# was named here, 2026-12-14). First the modules of the Terminal Services stack get the signature the
# service asks of them (build/make-xptscert.sh, with the tools of the 32-bit mirror): an image linked again
# has lost it, and the service then logs "Cannot load illegal module ...rdpwsx.DLL".
if [ -x "$PIXP_BUILD/work/RASPI/build/make-xptscert.sh" ] || [ -f "$PIXP_BUILD/work/RASPI/build/make-xptscert.sh" ]; then
    (cd "$PIXP_BUILD/work/RASPI/build" && TSCERT_DIR="$I" bash make-xptscert.sh) | grep -v "signed already" || true
else
    echo "a64txt: the Terminal Services modules are not signed (no make-xptscert.sh in the 32-bit mirror)"
fi
n=0
for f in "$I"/*; do
    [ -f "$f" ] || continue
    b=$(basename "$f" | tr A-Z a-z)
    case $b in ntoskrnl.exe|ntkrnlmp.exe|hal.dll|kdcom.dll|bootvid.dll|ehtest.exe|*.map|*.pdb|*.lib|*.exp) continue ;; esac
    [ -f "$S/$b" ] || continue
    cmp -s "$f" "$S/$b" && continue
    put "$f" "$b"; n=$((n + 1))
done
echo "a64txt: $n images of the build newer than the source"
# (and the images the build has made since that source was put together, which it has no copy of at all: each
# that the copy list of setup names and that linked with nothing unresolved. Until card 22 a module built for
# the first time reached no card until it was named below: dpvoice.dll, hlink.dll, qcap.dll were left behind)
if [ -f "$W6/obj/xp/setup/txtsetup.sif" ]; then
    tr -d '\r' < "$W6/obj/xp/setup/txtsetup.sif" | sed -n 's/^\([A-Za-z0-9_.-]*\)[ \t]*=.*/\1/p' | tr A-Z a-z | sort -u > "$T/copylist.names"
    m=0
    for f in "$I"/*; do
        [ -f "$f" ] || continue
        b=$(basename "$f" | tr A-Z a-z)
        # (an image; or a data file a component of the build placed there, by the record of who placed it,
        # obj/xp/cache/owner, as the 32-bit card takes them: pixpperf.ini and pixpperf.h were left behind
        # and the check of the card against the manifest stopped card 62, 2026-12-24)
        case $b in *.dll|*.exe|*.ocx|*.ax|*.cpl|*.sys|*.scr|*.drv|*.acm|*.tsp|*.ime) ;; *) [ -s "$W6/obj/xp/cache/owner/$b" ] || continue ;; esac
        [ ! -f "$S/$b" ] || continue
        grep -qxF "$b" "$T/copylist.names" || continue
        u="${f%.*}.unresolved"; [ ! -s "$u" ] || continue
        put "$f" "$b"; m=$((m + 1)); echo "a64txt: new in the source: $b"
    done
    echo "a64txt: $m images of the build the source did not have"
fi
# the firmware, NVRAM and regulatory files of the wireless chips of the Pi, which bcmwlan.sys reads from
# system32\drivers\BCMWLAN: files of the chip maker, not in this repository (WLANFW, by default those of
# the NT 4.0 port, as build/make-xpsetupcard.sh takes them). Without them the copy list leaves them out and
# the wireless adapter of a board cannot start: the ARM64 source had none until 2026-12-14 (the user's
# Pi 4: "Raspberry Pi Wireless LAN" with a yellow mark, system32\drivers\BCMWLAN empty).
WLANFW=${WLANFW-$PIXP_BUILD/pint-system32/Drivers/BCMWLAN}
if [ -n "$WLANFW" ] && [ -d "$WLANFW" ]; then
    for f in "$WLANFW"/*; do put "$f" "$(basename "$f" | tr A-Z a-z)"; done
else
    echo "a64txt: not in the source: the wireless firmware (WLANFW=)"
fi
# (and drivers built since the source of the kernel test was made)
for f in pixpnvme.sys pixpahci.sys pixphda.sys pixpuvc.sys pixphgfs.sys pixphgnp.dll pixpvmt.exe camtest.exe camset.exe usbuhci.sys e100bex.sys pixpe1k.sys hccoin.dll bcmusb.sys bcmemmc.sys xpsp1res.dll mpgcodec.ax spcmdcon.sys ssflwbox.scr; do [ ! -f "$I/$f" ] || put "$I/$f" $f; done
mkdir -p "$S/system32"
put "$I/usetup.exe" system32/smss.exe
put "$I/ntdll.dll" system32/ntdll.dll
# (the driver cabinet of the source and its index, as on the 32-bit card: text setup opens the cabinets
# drvindex.inf names before it copies a file, and the CD's index names driver.cab and sp1.cab, of x86 code:
# "Setup cannot access the CD")
CDX=$PIXP_BUILD/xpcd/files/drvindex.inf
[ -f "$CDX" ] || { echo "a64txt: no $CDX"; exit 1; }
rm -f "$S/drvindex.inf" "$S/driver.cab" "$S/sp1.cab"
# The Pi kernel is supplied loose. Do not also pick up an older image from obj/xp/image.
filters=(-e '/^tsbvcap\.sys/Id')
if [ "${A64TXT_MP_ONLY:-0}" = 1 ]; then
    filters+=(-e '/^[[:space:]]*nt\(krnlmp\|oskrnl\)\.exe[[:space:]]*$/Id')
fi
sed "${filters[@]}" "$CDX" > "$T/drvindex.cd.inf" || exit 1
perl "$HERE/../xpdrivercab.pl" "$T/drvindex.cd.inf" "$I" "$S" || exit 1
# (and the setup information without the files the source does not have: text setup stops at each, "Setup
# cannot copy the file". They are listed in tmp/a64txt/SETUP-GAPS.txt, as the 32-bit card's are in the tree)
# Windows Script Host (Wine's cscript.exe, wscript.exe, scrrun.dll and wshom.ocx, build/make-winelib.sh): the
# lists of setup name the four and register the two libraries, and the source of the kernel test, made before
# they were built, has none of them.
for f in cscript.exe wscript.exe scrrun.dll wshom.ocx scrobj.dll xmllite.dll; do [ ! -f "$I/$f" ] || put "$I/$f" $f; done
# x86 programs (PLAN-ARM64.md, W0 to W7): the three DLLs of WOW64, the optional component that installs the x86
# files (arm32.inf with a32setup.exe, as on the 32-bit card), the cabinet of those files (build/make-wow64x86.sh:
# the x86 files of the CD with the x86 DLLs the tree builds for WOW64 over them) and the x86 assemblies of
# the CD beside the own of the port, which setup hands to sxs.dll together. Without the cabinet the component
# installs nothing and no x86 program starts.
X86=$PIXP_BUILD/work86/RASPI/obj/xp/x86sys
for f in wow64.dll wow64win.dll; do [ ! -f "$I/$f" ] || put "$I/$f" $f; done
[ ! -f "$W6/obj/xp/box64cpu/wow64cpu.dll" ] || put "$W6/obj/xp/box64cpu/wow64cpu.dll" wow64cpu.dll
for f in a32setup.exe a32asms.exe; do [ ! -f "$I/$f" ] || put "$I/$f" $f; done
put "$HERE/../../ported/base/arm32/setup/arm32.inf" arm32.inf
if [ -s "$X86/x86sys.cab" ] && [ -f "$S/wow64cpu.dll" ]; then
    put "$X86/x86sys.cab" x86sys.cab
    if [ -d "$S/asms" ] && [ -d "$X86/asms" ]; then rm -rf "$S/asms/x86"; cp -r "$X86/asms" "$S/asms/x86" || exit 1; fi
    echo "a64txt: x86 programs: $(( $(stat -c %s "$X86/x86sys.cab") / 1048576 )) MB of x86 files, $(find "$S/asms/x86" -type f 2>/dev/null | wc -l) files of x86 assemblies"
else
    echo "a64txt: not in the source: the x86 files (build/make-wow64x86.sh); x86 programs will not start"
fi
# The type libraries of OLE Automation itself, stdole2.tlb and stdole32.tlb: files of the CD (type libraries are
# taken from the CD, tools/xptlb.pl), which the lists of the CD's files had under code and so no card had.
# Without stdole2.tlb no type library that names IDispatch or a standard type loads its references: MMC's
# object model was not there for the script of its Extended view (services.msc showed an empty page).
# (Before the copy list is made below: put after it, as until card 18, the list had them marked "not copied",
# the files were on the card and never reached system32; a program started outside system32, Help and
# Support, then found no stdole2.tlb and ended without a window.)
for f in stdole2.tlb stdole32.tlb; do
    [ -f "$PIXP_BUILD/xpcd/code/files/$f" ] && put "$PIXP_BUILD/xpcd/code/files/$f" $f || echo "a64txt: not in the source: $f"
done
# canyon.mid of NT 4 for the Media directory, if the owner of the build has put it in xpcd/extra.
[ ! -f "$PIXP_BUILD/xpcd/extra/canyon.mid" ] || put "$PIXP_BUILD/xpcd/extra/canyon.mid" canyon.mid
rm -f "$S/txtsetup.sif"
perl "$HERE/../xpsetupgaps.pl" "$W6/obj/xp/setup/txtsetup.sif" "$S" "$PIXP_BUILD/xpcd/report/code-components2.txt" "$S/txtsetup.sif" "$T/SETUP-GAPS.txt" || exit 1
# PiBGInfo, a program of the port the lists of setup name (system32): its sources are in nt4ports (pibginfo/,
# build/local.conf NT4PORTS), built here for ARM64 with the kit of the programs (tools/apps64/a64.sh).
if [ -n "${NT4PORTS:-}" ] && [ -x "$NT4PORTS/pibginfo/arm64/build.sh" ]; then
    rm -rf "$T/pibginfo"
    if PIXPSP1="$(cd "$HERE/../.." && pwd)" "$NT4PORTS/pibginfo/arm64/build.sh" "$T/pibginfo" > "$T/pibginfo.log" 2>&1; then
        put "$T/pibginfo/pibginfo.exe" pibginfo.exe; put "$T/pibginfo/pibginfo.ini" pibginfo.ini
    else
        echo "a64txt: not in the source: PiBGInfo (tmp/a64txt/pibginfo.log)"
    fi
    rm -rf "$T/pibginfo"
else
    echo "a64txt: not in the source: PiBGInfo (NT4PORTS of build/local.conf names no clone of nt4ports)"
fi
# The Japanese IME, MZ-IME (GPL version 3; build/make-mzimeja.sh, its tree pixp-build/mzimeja), as
# build/make-xpsetupcard.sh puts it on the 32-bit card: the IME and its pad, the dictionaries and tables of its
# tree, its licence; and intl.inf names them where XP's names the IME of Office, and no file that no tree has
# the source of (tools/xpintl.pl, build/intl-nosource.lst). Before the catalogs, which sign the INF and the files.
MZ=$(readlink -f "$PIXP_BUILD/mzimeja" 2>/dev/null)
if [ -f "$I/mzimeja.ime" ] && [ -f "$I/imepad.exe" ] && [ ! -s "$I/mzimeja.unresolved" ] && [ -n "$MZ" ] && [ -f "$MZ/res/basic.dic" ]; then
    put "$I/mzimeja.ime" mzimeja.ime; put "$I/imepad.exe" imepad.exe
    for f in basic.dic name.dic postal.dat kanji.dat radical.dat; do put "$MZ/res/$f" $f; done
    rm -f "$S/mzimeja.txt"
    { printf 'MZ-IME Japanese Input (mzimeja), by Katayama Hirofumi MZ: https://github.com/katahiromz/mzimeja\r\nBuilt for this system from its source at commit %s, unchanged, by build/make-mzimeja.sh of the port.\r\n\r\n' "$(git -C "$MZ" rev-parse HEAD 2>/dev/null)"; cat "$MZ/LICENSE.txt"; } > "$S/mzimeja.txt"
    cp "$S/intl.inf" "$T/intl.inf" && rm -f "$S/intl.inf" && cp "$T/intl.inf" "$S/intl.inf" && rm -f "$T/intl.inf" || exit 1
    perl "$HERE/../xpintl.pl" "$S/intl.inf" "$HERE/../../build/intl-nosource.lst" "$S" | sed "s/^/a64txt: intl.inf: /"
else
    echo "a64txt: not in the source: the Japanese IME (build/make-mzimeja.sh; pixp-build/mzimeja), intl.inf as XP has it"
fi
# the programs beside Windows, built for ARM64 (APPS64.md; EXTRA64, by default BigDisk/pixp-apps64/disk, laid out
# as the 32-bit card's: NT4APPS, PIXPPORTS): copied to the root of the card below, and their Start menu groups
# made by pintapps.inf, which GUI setup installs with the INFs of the components ([Infs.Always] of
# syssetup.inf) and text setup copies to the inf directory, as build/make-xpsetupcard.sh has it for the 32-bit
# card. EXTRA64= (empty) leaves them out.
EXTRA64=${EXTRA64-/run/media/dani/BigDisk/pixp-apps64/disk}
if [ -n "$EXTRA64" ] && [ -d "$EXTRA64" ]; then
    rm -rf "$T/oem"; mkdir -p "$T/oem"
    perl "$HERE/../xpstartmenu.pl" "$EXTRA64" "$T/oem" || exit 1
    if [ -f "$T/oem/pintapps.inf" ]; then
        put "$T/oem/pintapps.inf" pintapps.inf
        grep -qi "^raspinet.inf *=" "$S/layout.inf" && grep -qi "^raspinet.inf *=" "$S/txtsetup.sif" && grep -q "^\[Infs.Always\]" "$S/syssetup.inf" ||
            { echo "a64txt: no place for pintapps.inf in layout.inf, txtsetup.sif or syssetup.inf"; exit 1; }
        for f in layout.inf txtsetup.sif syssetup.inf; do cp "$S/$f" "$T/oem/$f" && rm -f "$S/$f" && cp "$T/oem/$f" "$S/$f" || exit 1; done
        sed -i "0,/^raspinet.inf *=.*/s//&\npintapps.inf = 1,,,,,,,20,0,0\r/" "$S/layout.inf" "$S/txtsetup.sif"
        sed -i "0,/^\[Infs.Always\]\r\?$/s//&\npintapps.inf,SetupInstall\r/" "$S/syssetup.inf"
        grep -q "^pintapps.inf" "$S/txtsetup.sif" && grep -q "^pintapps.inf,SetupInstall" "$S/syssetup.inf" || { echo "a64txt: pintapps.inf not entered"; exit 1; }
    fi
    rm -rf "$T/oem"
else
    EXTRA64=
    echo "a64txt: without the extra programs (EXTRA64=)"
fi
rm -f "$S/winnt.sif" "$S/\$winnt\$.inf"
if [ "${A64TXT_UNATTENDED:-1}" = 1 ]; then
    printf '[Data]\r\nMsDosInitiated = "0"\r\nAutoPartition = 1\r\nUnattendedInstall = "Yes"\r\n\r\n[Unattended]\r\nUnattendMode = FullUnattended\r\nOemSkipEula = Yes\r\nOemPreinstall = No\r\nTargetPath = \\WINDOWS\r\nFileSystem = LeaveAlone\r\nDriverSigningPolicy = Ignore\r\n\r\n[GuiUnattended]\r\nAdminPassword = *\r\nOEMSkipRegional = 1\r\nOemSkipWelcome = 1\r\nTimeZone = 4\r\n\r\n[SetupParams]\r\nDriverSigningPolicy = Ignore\r\n\r\n[UserData]\r\nFullName = "User"\r\nOrgName = "PiXP"\r\nComputerName = PIXP64\r\n' > "$S/winnt.sif"
else
    printf '[Data]\r\nMsDosInitiated = "0"\r\n\r\n[SetupParams]\r\nDriverSigningPolicy = Ignore\r\n\r\n[UserData]\r\n' > "$S/winnt.sif"
fi
KEYFILE=${PRODUCTKEY_FILE:-$PIXP_BUILD/productkey.txt}
if [ -f "$KEYFILE" ]; then
    PK=$(tr -d ' \t\r\n' < "$KEYFILE" | tr a-z A-Z)
    [[ $PK =~ ^[A-Z0-9]{5}(-[A-Z0-9]{5}){4}$ ]] || { echo "a64txt: $KEYFILE does not hold a key of the form XXXXX-XXXXX-XXXXX-XXXXX-XXXXX"; exit 1; }
    printf 'ProductKey = "%s"\r\n' "$PK" >> "$S/winnt.sif"
    unset PK
else
    echo "a64txt: no product key ($KEYFILE): setup asks for it"
fi
# the developer test root (sdk/driversign: a second root, its key public, for the drivers of others), which GUI
# setup adds after the port's own when layout.inf lists it; in the source before the catalogs are made of it
DEVROOT=$HERE/../../sdk/driversign/keys/pixp-dev-root.cer
if [ -s "$DEVROOT" ] && grep -qi "^pixpdev.cer " "$S/layout.inf"; then
    rm -f "$S/pixpdev.cer"; cp "$DEVROOT" "$S/pixpdev.cer" || exit 1
else
    echo "a64txt: without the developer test root (sdk/driversign/keys/pixp-dev-root.cer, or no line of it in layout.inf)"
fi
# the catalogs of the source, as the kernel test signs them (the port's test root)
K=$PIXP_BUILD/work/RASPI/obj/xp/sign
if [ "${A64TXT_MP_ONLY:-0}" = 1 ]; then
    cmp -s "$S/ntkrnlmp.exe" "$W6/obj/xp/kernel/mp/ntkrnlmp.exe" &&
        cmp -s "$S/ntoskrnl.exe" "$S/ntkrnlmp.exe" ||
        { echo "a64txt: inconsistent Pi kernels before signing" >&2; exit 1; }
fi
if [ -s "$K/signer.key" ] && [ -s "$K/signer.cer" ] && [ -s "$K/testroot.cer" ]; then
    rm -f "$S"/nt5inf.cat "$S"/nt5.cat "$S"/ntprint.cat "$S"/nt5iis.cat "$S"/iasnt4.cat
    find "$S" -maxdepth 1 -type f -iname "*.inf" | sort > "$T/cat.infs"
    find "$S" -maxdepth 1 -type f ! -iname "*.cat" ! -iname "winnt.sif" | sort > "$T/cat.files"
    perl "$HERE/../xpmakecat.pl" -osattr 2:5.1 -sign "$K/signer.key" "$K/signer.cer" "$K/testroot.cer" "$S/nt5inf.cat" $(cat "$T/cat.infs") &&
    perl "$HERE/../xpmakecat.pl" -osattr 2:5.1 -sign "$K/signer.key" "$K/signer.cer" "$K/testroot.cer" "$S/nt5.cat" $(cat "$T/cat.files") || { echo "a64txt: the catalogs were not made"; exit 1; }
    if [ "${A64TXT_MP_ONLY:-0}" = 1 ]; then
        # xpmakecat stores identical binaries as one catalog member.
        grep -Fxq "$S/ntkrnlmp.exe" "$T/cat.files" &&
            openssl x509 -inform DER -in "$K/testroot.cer" -out "$T/testroot.pem" &&
            openssl smime -verify -binary -inform DER -in "$S/nt5.cat" -CAfile "$T/testroot.pem" -purpose any -out /dev/null ||
            { echo "a64txt: cannot verify the Pi kernel catalog" >&2; exit 1; }
    fi
    # (ntprint.cat and nt5iis.cat, which the printing and the IIS INFs name as their catalogs: until card 17
    # each was a copy of nt5.cat, over a megabyte that the catalog database took in three times, the slow
    # part of GUI setup. Now each is the catalog of the files its INFs name, which nt5.cat has as well.)
    smallcat() {    # CATALOG INF...: a catalog of the files of the source that the INFs name
        local c=$1 i; shift
        for i; do [ -f "$S/$i" ] && { echo "$S/$i"; { if [ "$(head -c 2 "$S/$i" | od -An -tx1 | tr -d " ")" = fffe ]; then iconv -f UTF-16 -t UTF-8 "$S/$i"; else cat "$S/$i"; fi; } | tr -d "\r" | grep -oiE "[a-z0-9_$~-]+\.[a-z0-9_]{1,3}" | tr A-Z a-z | sort -u | while read -r n; do [ -f "$S/$n" ] && echo "$S/$n"; done; }; done | grep -vi "\.cat$" | sort -u > "$T/cat.small"
        [ -s "$T/cat.small" ] || { echo "a64txt: no files for $c"; return 1; }
        perl "$HERE/../xpmakecat.pl" -osattr 2:5.1 -sign "$K/signer.key" "$K/signer.cer" "$K/testroot.cer" "$S/$c" $(cat "$T/cat.small") || return 1
        echo "a64txt: $c: $(wc -l < "$T/cat.small") files, $(stat -c %s "$S/$c") bytes"
    }
    smallcat ntprint.cat ntprint.inf || exit 1
    smallcat nt5iis.cat iis.inf iisnts.inf || { echo "a64txt: nt5iis.cat was not made"; exit 1; }
    # (iasnt4.cat, the catalog of the files IAS keeps for NT 4.0, was the one of the CD: Windows File Protection
    # said of it "An internal certificate chaining error has occurred" on the user's Pi 4, 2026-12-15, its
    # chain ending nowhere on this system. The port's own, of the files of IAS alone: a small one, since every
    # catalog of 4000 files GUI setup registers costs it minutes on a card.)
    find "$S" -maxdepth 1 -type f -iname "ias*" ! -iname "*.cat" | sort > "$T/cat.ias"
    [ -s "$T/cat.ias" ] || { echo "a64txt: no files of IAS in the source for iasnt4.cat"; exit 1; }
    perl "$HERE/../xpmakecat.pl" -osattr 2:5.1 -sign "$K/signer.key" "$K/signer.cer" "$K/testroot.cer" "$S/iasnt4.cat" $(cat "$T/cat.ias") || { echo "a64txt: iasnt4.cat was not made"; exit 1; }
elif [ "${A64TXT_MP_ONLY:-0}" = 1 ]; then
    echo "a64txt: cannot reuse old catalogs for Pi Setup. Missing signing files in $K" >&2
    exit 1
else
    echo "a64txt: no signing key in $K: the catalogs of the source are those of the kernel test"
fi
mkdir -p "$T/src/EFI/BOOT"; cp "$I/setupldr.efi" "$T/src/EFI/BOOT/BOOTAA64.EFI" || exit 1
rm -f "$D"
# (A64TXT_MB: the size of the partition in megabytes, 4096 unless given; A64TXT_DISK_MB: that of the disk,
# where it is to have room beyond the partition: for a second partition text setup makes)
# A64TXT_MB=fit: the partition as large as what goes on it and A64TXT_SPARE_MB more (150 unless given): the
# files in clusters of 4 KB, a fiftieth more for the tables and directories, and 12 MB for what a card of
# a board gets beside (firmware, device trees).
MB=${A64TXT_MB:-4096}
if [ "$MB" = fit ]; then
    kb=$(find "$T/src" ${EXTRA64:+"$EXTRA64"} -type f -printf '%s\n' | awk '{ n += int(($1 + 4095) / 4096) * 4 } END { print n }')
    MB=$(( kb / 1024 + kb / 1024 / 50 + 12 + ${A64TXT_SPARE_MB:-150} ))
    echo "a64txt: $((kb / 1024)) MB of files, a partition of $MB MB"
fi
SECTORS=$((MB * 2048)); DISK_MB=${A64TXT_DISK_MB:-$((MB + 2))}
[ $DISK_MB -ge $((MB + 2)) ] || { echo "a64txt: A64TXT_DISK_MB is less than the partition and its table"; exit 1; }
truncate -s ${DISK_MB}M "$D" || exit 1
printf 'label: dos\nlabel-id: 0x50695854\nstart=2048, size=%s, type=c, bootable\n' $SECTORS | sfdisk -q "$D" > "$T/sfdisk.log" 2>&1 || { cat "$T/sfdisk.log"; exit 1; }
mformat -i "$D@@1M" -F -T $SECTORS -c 8 -h 255 -s 63 -H 2048 -v PIXP64 :: && mcopy -i "$D@@1M" -s "$T/src/EFI" "$T/src/arm64" ::/ || exit 1
for f in win51ip win51ip.sp1; do [ ! -f "$G/$f" ] || mcopy -i "$D@@1M" "$G/$f" ::/ || exit 1; done
# \LICENSES: what on the card is under the GPL or LGPL, where its source is, and the licence texts
# (GPL-COMPONENTS.txt and licenses/ of the repository; the user, 2026-12-25). A card is not made without them.
LR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
[ -f "$LR/GPL-COMPONENTS.txt" ] && [ -f "$LR/licenses/GPL-2.0.txt" ] || { echo "a64txt: no GPL-COMPONENTS.txt and licenses/ in the repository"; exit 1; }
sed 's/\r*$/\r/' "$LR/GPL-COMPONENTS.txt" > "$T/GPL-COMPONENTS.txt" || exit 1
mmd -i "$D@@1M" ::/LICENSES && mcopy -i "$D@@1M" "$T/GPL-COMPONENTS.txt" "$LR"/licenses/*.txt ::/LICENSES/ || exit 1
# Sysprep (base\ntsetup\opktools; XP has it in SUPPORT\TOOLS\DEPLOY.CAB of its CD): in SUPPORT\TOOLS\SYSPREP of the card
if [ -f "$I/sysprep.exe" ] && [ -f "$I/setupcl.exe" ] && [ ! -s "$I/sysprep.unresolved" ]; then
    mmd -i "$D@@1M" ::/SUPPORT ::/SUPPORT/TOOLS ::/SUPPORT/TOOLS/SYSPREP && mcopy -i "$D@@1M" "$I/sysprep.exe" "$I/setupcl.exe" ::/SUPPORT/TOOLS/SYSPREP/ || exit 1
    # (pixpgrow.exe: Sysprep takes it from its own directory and has the first start of the image grow the system volume)
    [ ! -f "$I/pixpgrow.exe" ] || mcopy -i "$D@@1M" "$I/pixpgrow.exe" ::/SUPPORT/TOOLS/SYSPREP/ || exit 1
fi
[ -z "$EXTRA64" ] || { mcopy -i "$D@@1M" -s "$EXTRA64"/* ::/ || exit 1; echo "a64txt: with $(ls "$EXTRA64" | tr '\n' ' ')of $EXTRA64"; }
# WinCDEmu (APPS64.md), which setup does not install: beside its files, a catalog of the developer test key (sdk/driversign) for its
# driver (the INF names it, CatalogFile=BazisVirtualCDBus.cat: the INF and the driver are then signed files to
# setupapi) and install.cmd, which runs "wcdsetup /install" (the root device of the driver, the Explorer
# extension, the image file types). Run on the rig 2026-12-17: exit code 0, the driver installed.
W=${EXTRA64:+$EXTRA64/NT4APPS/APPS/WINCDEMU}
if [ -n "$W" ] && [ -f "$W/wcdsetup.exe" ] && [ -f "$W/BazisVirtualCDBus.inf" ] && [ -f "$W/arm64/BazisVirtualCDBus.sys" ]; then
    rm -rf "$T/wcd"; mkdir -p "$T/wcd"
    # (signed as any driver that is not the port's own: with the developer key, by the script of the SDK)
    bash "$HERE/../../sdk/driversign/sign-driver.sh" "$T/wcd/BazisVirtualCDBus.cat" "$W/BazisVirtualCDBus.inf" "$W/arm64/BazisVirtualCDBus.sys" > /dev/null ||
        { echo "a64txt: the catalog of WinCDEmu was not made"; exit 1; }
    mcopy -o -i "$D@@1M" "$T/wcd/BazisVirtualCDBus.cat" ::/NT4APPS/APPS/WINCDEMU/ || exit 1
    printf '@echo off\r\nrem Installs WinCDEmu: the virtual CD drive bus, the Explorer menu and the image file types\r\nrem (wcdsetup /uninstall removes them). Run as an administrator; it takes two or three minutes.\r\necho Installing WinCDEmu ...\r\n"%%~dp0wcdsetup.exe" /install\r\nif errorlevel 1 goto failed\r\necho WinCDEmu is installed. Double-click an image file (.iso, .cue, .img, .nrg, .mds, .ccd) to mount it.\r\ngoto end\r\n:failed\r\necho WinCDEmu was not installed: error %%errorlevel%%.\r\n:end\r\npause\r\n' > "$T/wcd/install.cmd"
    mcopy -o -i "$D@@1M" "$T/wcd/install.cmd" ::/NT4APPS/APPS/WINCDEMU/ || exit 1
    echo "a64txt: WinCDEmu with install.cmd$([ -f "$T/wcd/BazisVirtualCDBus.cat" ] && echo " and a signed catalog of its driver")"
    rm -rf "$T/wcd"
fi
if [ "${A64TXT_MP_ONLY:-0}" = 1 ]; then
    # Check the FAT copies after adding all optional files.
    for f in ntkrnlmp.exe ntoskrnl.exe nt5.cat; do
        mcopy -i "$D@@1M" "::/arm64/$f" - | cmp - "$S/$f" ||
            { echo "a64txt: packaged arm64/$f differs from the signed source" >&2; exit 1; }
    done
    echo "a64txt: verified both Pi kernel names and nt5.cat"
fi
rm -rf "$T/src"
# the machine of the kernel test, with this disk
[ -f "$PIXP_BUILD/tmp/a64krn/qemu.cmd" ] && sed "s|$PIXP_BUILD/tmp/a64krn/disk.img|$D|g; s|$PIXP_BUILD/tmp/a64krn/|$T/|g" "$PIXP_BUILD/tmp/a64krn/qemu.cmd" > "$T/qemu.cmd"
# A64TXT_DISK=nvme: the disk on an NVM Express controller alone, as a standard virtual machine has it (the
# firmware starts from it and pixpnvme.sys reads it): no LSI 53C810 and no second copy of the disk on VirtIO
if [ "${A64TXT_DISK:-}" = nvme ] && [ -f "$T/qemu.cmd" ]; then
    perl -0pi -e 's/-drive if=none,id=d0,\S*readonly=on\s+-device virtio-blk-pci,drive=d0\s*(\\\n)?\s*//; s/-device lsi53c810,id=scsi0\s+-device scsi-hd,drive=d1,bus=scsi0\.0/-device nvme,drive=d1,serial=PIXP0001/' "$T/qemu.cmd"
    grep -q "device nvme" "$T/qemu.cmd" || { echo "a64txt: qemu.cmd has no disk to put on NVMe"; exit 1; }
fi
# A64TXT_MACHINE=standard: nearer to what stock QEMU and UTM give a virtual machine than the kernel test's: a
# GIC of version 3, four processors, 2 GB, and the keyboard and tablet behind an EHCI with its UHCI companions
# (UTM's "USB 2.0"); with A64TXT_DISK=nvme the disk is NVMe alone. The network adapter stays the i8255x, the
# display ramfb, the sound AC97.
if [ "${A64TXT_MACHINE:-}" = standard ] && [ -f "$T/qemu.cmd" ]; then
    perl -0pi -e 's/-M virt(?![,\w])/-M virt,gic-version=3/; s/-m 1024/-m 2048 -smp 4/; s/-device pci-ohci,id=usb0/-device ich9-usb-ehci1,id=usb0 -device ich9-usb-uhci1,masterbus=usb0.0,firstport=0,multifunction=on -device ich9-usb-uhci2,masterbus=usb0.0,firstport=2 -device ich9-usb-uhci3,masterbus=usb0.0,firstport=4/' "$T/qemu.cmd"
    grep -q "gic-version=3" "$T/qemu.cmd" && grep -q "ich9-usb-ehci1" "$T/qemu.cmd" || { echo "a64txt: qemu.cmd not made a standard machine"; exit 1; }
fi
echo "a64txt: $D ($(du -h "$D" | cut -f1) on disk)"
