#!/usr/bin/env bash
# The setup card of NT 5.1: MBR and one FAT32 partition with the Pi's GPU firmware, config.txt and
# the ARC firmware (as build/make-xpcard.sh lays them out), the tag file of Windows XP Professional's
# CD (\win51ip, which text setup looks for on its source), and the setup source in \arm, as the CD's
# \i386 on a PC, every file expanded: SETUPLDR, TXTSETUP.SIF and LAYOUT.INF (build/make-xptxtsetup.sh),
# SETUPREG.HIV, the hive of text setup (build/make-xphive.sh), and the files the setup loader loads:
# the kernel, the HAL, kdcom and bootvid, text setup (setupdd.sys, spddlang.sys), the drivers of the
# SD card, its storage stack and file systems, the display (bcmvideo) and input class drivers, the
# NLS tables, the OEM font and the US keyboard layout (kbdus.dll); and \arm\system32, where the kernel starts its first process
# (\SystemRoot\System32\smss.exe, SystemRoot the setup source): text setup's own, usetup.exe, as
# XP's media put it there (layout.inx), with ntdll.dll. The firmware's environment (sdcard/arcenv.pl)
# starts \arm\setupldr by itself.
#
# Usage:  build/make-xpsetupcard.sh        # -> obj/xp/xp-setup-sd.img
# Run:    IMG=obj/xp/xp-setup-sd.img build/run.sh
set -euo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
R="$(cd .. && pwd)"
X="$R/../../XPSP1"
O=$R/obj
I=$O/xp/image
IMG=$O/xp/xp-setup-sd.img
# (the size of the image is what its files take, and 1 GB at the least (MIN_MB): the user, 2026-11-29, "the
# minimum size should be 1GB and it should auto size". A FAT32 volume has 65,525 clusters or more, which
# xpfatfit.pl counts in: with clusters of 16 KB and tables of 128 MB that made 1,184 MB the least. The volume is grown to the card at the first start by
# the firmware, so the image need only hold the setup source; it was a fixed 2 GB from 2026-11-25. SIZE_MB
# gives a size by hand, and the build stops when the files do not fit it. A test in QEMU makes the disk 2 GB
# first, scratch/vm/install.sh: the installed system and the source need about 1.8 GB together.)
SIZE_MB=${SIZE_MB:-}; MIN_MB=${MIN_MB:-1024}
KERNEL=$O/xp/kernel/up/ntoskrnl.exe

# the images of the setup source: those text setup needs (missing: an error), then those it can
# start without (missing: listed)
NEED="ntdll.dll setupdd.sys spddlang.sys hal.dll kdcom.dll bootvid.dll bcmemmc.sys scsiport.sys classpnp.sys
      disk.sys partmgr.sys ftdisk.sys mountmgr.sys fastfat.sys wmilib.sys bcmvideo.sys videoprt.sys kbdus.dll"
WANT="kbdclass.sys mouclass.sys bcmusb.sys"
for f in $O/arcfw.bin $I/SETUPLDR $I/usetup.exe $KERNEL $O/xp/setup/txtsetup.sif $O/xp/setup/layout.inf $O/xp/setup/syssetup.inf $O/xp/setup/sysoc.inf $O/xp/setup/sti.inf $O/xp/setup/mchgr.inf $O/xp/setup/games.inf $O/xp/setup/communic.inf $O/xp/setup/wbemoc.inf $O/xp/setup/ie.inf \
         $O/xp/hives/SETUPREG.HIV; do
    [ -f $f ] || { echo "make-xpsetupcard: no $f"; exit 1; }
done
for f in $NEED; do [ -f $I/$f ] || { echo "make-xpsetupcard: no obj/xp/image/$f"; exit 1; }; done

# the modules of the Terminal Services stack signed, as the post build of XP leaves them (tscert.cmd): a
# module linked again since the last card has lost its signature, and Remote Desktop does not listen without
"$R/build/make-xptscert.sh"

T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
F=$R/sdcard/firmware
cp $F/bootcode.bin $F/start.elf $F/fixup.dat $F/bcm2709-rpi-2-b.dtb $F/start4.elf $F/fixup4.dat $T/
cp $R/sdcard/config.txt $O/arcfw.bin $T/
# the data of the XP SP1 CD (pixp-build/xpcd/setup: 7z e of its ISO, I386/EULA.TXT and SETUPP.INI, WIN51IP,
# WIN51IP.SP1): the tag files of the CD, the license agreement text setup shows and the product's
# identity of the media (setupp.ini: a full retail product, not an upgrade)
C=${XPSETUP:-$R/../../xpcd/setup}
for f in EULA.TXT SETUPP.INI WIN51IP WIN51IP.SP1; do [ -f $C/$f ] || { echo "make-xpsetupcard: no $C/$f (7z e of the CD's ISO)"; exit 1; }; done
cp $C/WIN51IP $T/win51ip; cp $C/WIN51IP.SP1 $T/win51ip.sp1
S=$T/arm
mkdir -p $S/system32
cp $I/SETUPLDR $S/setupldr
# (the loader of the installed system, which setup copies to the system partition: [SystemPartitionFiles])
[ -f $I/OSLOADER.EXE ] && cp $I/OSLOADER.EXE $S/osloader.exe || echo "   not on the card yet: osloader.exe"
cp $O/xp/setup/txtsetup.sif $O/xp/setup/layout.inf $O/xp/setup/syssetup.inf $O/xp/setup/sysoc.inf $O/xp/setup/sti.inf $O/xp/setup/mchgr.inf $O/xp/setup/games.inf $O/xp/setup/communic.inf $O/xp/setup/wbemoc.inf $O/xp/setup/ie.inf $S/
cp $O/xp/hives/SETUPREG.HIV $S/setupreg.hiv
cp $C/EULA.TXT $S/eula.txt
cp $C/SETUPP.INI $S/setupp.ini
cp $KERNEL $S/ntoskrnl.exe
# (the setup loader loads the multiprocessor kernel, ntkrnlmp.exe, always, and text setup installs it
# as ntoskrnl.exe where it counts more than one processor: every Pi the port runs on has four. The
# uniprocessor kernel stands for it only while the other is not built)
KERNELMP=$O/xp/kernel/mp/ntkrnlmp.exe; [ -f $KERNELMP ] || KERNELMP=$KERNEL
cp $KERNELMP $S/ntkrnlmp.exe
for f in $NEED; do cp $I/$f $S/; done
for f in $WANT; do [ -f $I/$f ] && cp $I/$f $S/ || echo "   not on the card yet: $f"; done
N=$X/base/win32/winnls/data
cp $N/codepage/ansi/c_1252.nls $N/codepage/oem/c_437.nls $N/other/l_intl.nls $S/
cp $X/windows/core/ntgdi/fonts/vgaoem.fon $S/
cp $I/usetup.exe $S/system32/smss.exe
cp $I/ntdll.dll $S/system32/
# and the rest of what text setup copies on a new install (tools/xpsetupfiles.pl): the data files of the
# CD, expanded (build/make-xpcddata.sh), and the images the port builds, but those that still have
# unresolved names (obj/xp/image/NAME.unresolved)
D=$R/../../xpcd
if [ -d $D/files ] && [ -s $D/report/built.txt ]; then
    cp --update=none $D/files/* $S/
    # (nothing of Windows Update, which the user left out, 2026-11-22 and 2026-11-26: layout.inf has setup copy
    # none of it, and the data files of the CD that belong to it do not go on the card either)
    rm -f $S/au.inf $S/wuau.adm $S/wuauhelp.chm $S/wuaucpl.cpl.manifest
    # (nor of NetWare and the camera driver of the Toshiba Tecra 750, left out by the user, 2026-12-11: layout.inf
    # and txtsetup.sif no longer name them (build/make-xptxtsetup.sh); these are their data files of the CD)
    rm -f $S/nwdoc.hlp $S/nwdoc.cnt $S/nwdocw.chm $S/nwdoc.chm $S/tsbvcap.inf $S/nwc.cpl.manifest
    # (a data file the port builds itself goes before the one of the CD: the MISCFILES a component placed in
    # obj/xp/image, by the record of who placed each, obj/xp/cache/owner. Until 2026-11-27 the card had XP's
    # file always: the stylesheets of wmic in the XSL of IE 5, the MOF of the event trigger provider without the
    # methods its tool calls. Images are not taken here: they go by the lists below)
    m=0; for f in $D/files/*; do b=$(basename $f | tr A-Z a-z); [ -s $O/xp/cache/owner/$b ] || continue
        e=$(ls $I | grep -ixF "$b" | head -1); [ -n "$e" ] || continue
        case $b in *.dll|*.exe|*.sys|*.ocx|*.cpl|*.ax|*.drv|*.ime|*.scr|*.tsp|*.acm) continue ;; esac
        cmp -s $f $I/$e || { cp $I/$e $S/$b; m=$((m + 1)); }
    done
    echo "   $m data files of the port in place of those of the CD"
    # (canyon.mid of NT 4 for the Media directory, if the owner of the build has put it in xpcd/extra: layout.inf
    # names it, build/make-xptxtsetup.sh)
    [ ! -f $D/extra/canyon.mid ] || cp $D/extra/canyon.mid $S/canyon.mid
    # (the type libraries of OLE Automation itself, stdole2.tlb and stdole32.tlb: files of the CD its lists have
    # under code, so that no card had them; without stdole2.tlb no type library that names IDispatch loads its
    # references (services.msc with an empty Extended view). On the ARM64 card since its card 18.)
    for f in stdole2.tlb stdole32.tlb; do [ ! -f $D/code/files/$f ] || cp $D/code/files/$f $S/$f; done
    k=0; while IFS=$'\t' read -r name dir tgt src; do
        b=$(basename "$src"); u=$I/${b%.*}.unresolved
        [ -s "$u" ] && { echo "   not on the card (unresolved names): $name"; continue; }
        [ -f $S/$(echo $name | tr A-Z a-z) ] || cp "$src" $S/$(echo $name | tr A-Z a-z); k=$((k + 1))
    done < $D/report/built.txt
    echo "   $(ls $D/files | wc -l) data files of the CD and $k built images that setup copies"
    # (and the images of the optional components, which text setup leaves on the source for GUI
    # setup to copy: calc.exe, sol.exe ... of accessor.inf, games.inf)
    if [ -s $D/report/gui.txt ]; then
        g=0; while IFS=$'\t' read -r name dir tgt src; do
            b=$(basename "$src"); u=$I/${b%.*}.unresolved
            [ -s "$u" ] && continue
            [ -f $S/$(echo $name | tr A-Z a-z) ] || cp "$src" $S/$(echo $name | tr A-Z a-z); g=$((g + 1))
        done < $D/report/gui.txt
        echo "   $g built images of optional components"
    fi
    # (and the images of the languages, I386\LANG of the CD, which intl.inf copies when a language group is
    # installed: no INF of text setup names them, so by the names of the code files of that directory, those
    # the port builds: the IMEs of Korean and Chinese, the word breakers. A compressed name, IMEKR61.IM_,
    # is the name of the image less its last letter)
    if [ -s $D/list/cdfiles.txt ]; then
        l=0; for c in $(grep -i "^I386/LANG/" $D/list/cdfiles.txt | cut -f1 | sed "s|.*/||" | grep -iE "\.(dl_|ex_|sy_|ax_|im_|dll|exe|ime|sys)$" | tr A-Z a-z); do
            case $c in *_) pat="${c%_}?" ;; *) pat=$c ;; esac
            src=$(find $I -maxdepth 1 -iname "$pat" \( -iname "*.dll" -o -iname "*.exe" -o -iname "*.ime" -o -iname "*.sys" -o -iname "*.ax" \) | head -1)
            [ -n "$src" ] || continue
            b=$(basename "$src"); [ -s "$I/${b%.*}.unresolved" ] && { echo "   not on the card (unresolved names): $b"; continue; }
            n=$(echo "$b" | tr A-Z a-z); [ -f $S/$n ] || cp "$src" $S/$n; l=$((l + 1))
        done
        echo "   $l built images of the languages (I386\LANG)"
    fi
else
    echo "   no pixp-build/xpcd/files: only what setup loads (build/make-xpcddata.sh)"
fi
# (and the stand-ins for what is not built yet, pixp-build/xpcd/standin: the C run-time DLL of the NT 4.0
# port, build/make-xpcddata.sh)
if [ -d $D/standin ]; then for f in $D/standin/*; do [ -f "$f" ] && [ ! -f $S/$(basename $f) ] && cp "$f" $S/; done; fi
# the hive INFs, of which text setup makes the registry of the new system (build/make-xptxtsetup.sh)
for h in hivesys hivesft hivedef hivecls hiveusd; do
    [ -f $O/xp/setup/$h.inf ] || { echo "make-xpsetupcard: no obj/xp/setup/$h.inf"; exit 1; }
    cp $O/xp/setup/$h.inf $S/
done
# the driver cabinet and its index, which setup opens before it copies: the port's own, of the drivers
# it has built (tools/xpdrivercab.pl; the cabinets of the CD are x86 code)
# (the index without tsbvcap.sys, the camera driver left out above: the cabinet has no file its INF is not there for)
sed "/^tsbvcap\.sys/Id" $D/files/drvindex.inf > $O/xp/drvindex.card.inf
perl $R/tools/xpdrivercab.pl $O/xp/drvindex.card.inf $I $S || exit 1
# the side by side assemblies, which the setup pass of the installed system hands to sxs.dll
# ([AssemblyDirectories] of syssetup.inf: asms under the directory of the platform; build/make-xpasms.sh)
if [ -d $O/xp/asms ]; then cp -r $O/xp/asms $S/asms; else echo "   not on the card yet: asms (build/make-xpasms.sh)"; fi
# arm!32, x86 programs on the port (ARM32.md): the x86 files of Windows in one cabinet, which a32setup.exe
# expands into %SystemRoot%\SysX86 when setup installs the optional component arm32.inf (sysoc.inf names it),
# and the x86 assemblies of the CD beside the port's own, installed with them (build/make-arm32x86.sh)
cp $R/ported/base/arm32/setup/arm32.inf $S/
if [ -s $O/xp/x86sys/x86sys.cab ]; then
    cp $O/xp/x86sys/x86sys.cab $S/
    [ ! -d $S/asms ] || [ ! -d $O/xp/x86sys/asms ] || cp -r $O/xp/x86sys/asms $S/asms/x86
else
    echo "   not on the card yet: the x86 files of arm!32 (build/make-arm32x86.sh); x86 programs will not start"
fi
# the firmware, NVRAM and regulatory files of the wireless chips of the Pi, which bcmwlan.sys reads from
# system32\drivers\BCMWLAN (layout.inx of the port names them): files of the chip maker, not in this
# repository (WLANFW, by default those of the NT 4.0 port, pint-build; without them setup is told not to
# copy them, and the wireless adapter does not start)
WLANFW=${WLANFW-$R/../../pint-system32/Drivers/BCMWLAN}; [ -z "$WLANFW" ] || [ -d "$WLANFW" ] || WLANFW=$R/../../../pint-build/work/RASPI/sdcard/root/WINNT/System32/Drivers/BCMWLAN
if [ -n "$WLANFW" ] && [ -d "$WLANFW" ]; then for f in "$WLANFW"/*; do cp "$f" $S/$(basename "$f" | tr A-Z a-z); done; echo "   with the wireless firmware of $WLANFW"; else echo "   not on the card: the wireless firmware (WLANFW=)"; fi
# the INFs of the devices of the Pi (drivers\inf: the computer, the processors, the SD host, the keyboard,
# the mouse and the sound), which setup copies to the inf directory and installs the devices with
cp $R/drivers/inf/*.inf $S/
# the developer test root (sdk/driversign), which the layout names as pixpdev.cer and syssetup installs from the
# source beside the test root of the port: without the file GUI setup stops at "Files Needed" (card 91, 2026-12-24;
# tools/a64txt/mkdisk.sh has put it on the ARM64 card since the line came into the layout)
if grep -qi "^pixpdev.cer " $O/xp/setup/layout.inf; then
    cp $R/sdk/driversign/keys/pixp-dev-root.cer $S/pixpdev.cer || { echo "make-xpsetupcard: no sdk/driversign/keys/pixp-dev-root.cer"; exit 1; }
fi
# the product key of whoever builds the card, if they put one in pixp-build/productkey.txt (PRODUCTKEY_FILE=;
# a file of their own, never in the repository, and never printed here): \arm\winnt.sif, which the setup
# loader loads from where it was started, with [UserData] ProductKey and nothing that makes setup unattended.
# Text setup and GUI setup both stay attended, every page of the wizard shown, but the Product Key page:
# syssetup takes a key the answer file has (pid.c, KeyPresent, as it takes the one winnt32 asked for) and
# pidgen checks it as it would one typed there; a key it refuses brings the page back. A [GuiUnattended]
# section, which the file had until run 29, made GUI setup unattended (DefaultHide): no Regional Settings
# page, and the licence agreement once more after that of text setup. [Data] MsDosInitiated = "0" is what a
# winnt.sif of a setup started from its own medium has to say (text setup adds it itself only where it finds
# no winnt.sif): GUI setup reads it first of all, and without it stops at once, "Internal Setup data
# structures are corrupted (phase 0)" (run 28). No key file: the winnt.sif has no [UserData], and setup asks for the key.
# The same file sets the policy for drivers that are not signed to Ignore, [SetupParams]
# DriverSigningPolicy, which syssetup reads in an attended setup as well (cmdline.c, WINNT_S_DRVSIGNPOL) and
# which stays the policy of the installed system (XP: Warn). The files of the card are in its own catalogs;
# a driver of the port added later, an INF by itself, is not, and each asked "has not passed Windows Logo
# testing" (the user, on a Pi, with raspinet.inf: 2026-11-23, who asked for this default).
printf '[Data]\r\nMsDosInitiated = "0"\r\n\r\n[SetupParams]\r\nDriverSigningPolicy = Ignore\r\n' > $S/winnt.sif
KEYFILE=${PRODUCTKEY_FILE:-$R/../../productkey.txt}
if [ -f "$KEYFILE" ]; then
    PK=$(tr -d ' \t\r\n' < "$KEYFILE" | tr a-z A-Z)
    [[ $PK =~ ^[A-Z0-9]{5}(-[A-Z0-9]{5}){4}$ ]] || { echo "make-xpsetupcard: $KEYFILE does not hold a key of the form XXXXX-XXXXX-XXXXX-XXXXX-XXXXX"; exit 1; }
    printf '\r\n[UserData]\r\nProductKey = "%s"\r\n' "$PK" >> $S/winnt.sif
    unset PK
    echo "   with the product key of $KEYFILE (in \\arm\\winnt.sif: the wizard does not ask for it)"
else
    echo "   no product key (no $KEYFILE): setup asks for it"
fi
# what setup would copy and the card lacks: out of the card's TXTSETUP.SIF, into SETUP-GAPS.txt
perl $R/tools/xpsetupgaps.pl $O/xp/setup/txtsetup.sif $S $D/report/code-components2.txt $S/txtsetup.sif $R/SETUP-GAPS.txt
# (before the catalogs are made: the INFs changed here are among what they vouch for)
# programs to try on the installed system, outside the system itself: a directory copied to the root of
# the card as it is (EXTRA, by default pixp-build/nt4apps/disk when it is there: programs built for
# NT 4.0 on ARM, \NT4APPS; none of it is in this repository)
EXTRA=${EXTRA-$R/../../nt4apps/disk}
# (and what GitHub has of each of them now, against what is there: a report, CHECK=1 build/get-apps.sh arm32; the
# programs come by their recipes, extras/NAME.sh, as PINT takes them)
[ -z "$EXTRA" ] || [ ! -d "$EXTRA/../release" ] || NT4APPS="$EXTRA/.." CHECK=1 bash "$(dirname "${BASH_SOURCE[0]}")/get-apps.sh" arm32 || true
if [ -n "$EXTRA" ] && [ -d "$EXTRA" ]; then cp -r "$EXTRA"/. $T/; echo "   with $(ls "$EXTRA" | tr "\n" " ")of $EXTRA"; perl $R/tools/xpstartmenu.pl "$EXTRA" "$S/\$OEM\$"; fi
# (the Start menu groups of those programs, pintapps.inf. Setup runs $OEM$\CMDLINES.TXT only in an OEM
# preinstallation, which this card is not: the wizard is the attended one. So GUI setup installs the INF
# with those of the components, [Infs.Always] of syssetup.inf, which processes its ProfileItems; text setup
# copies it to the inf directory by a line of layout.inf and txtsetup.sif, as it does raspinet.inf.
# CMDLINES.TXT stays for the setup pass of the port, PIXPSETUP=1.)
if [ -f "$S/\$OEM\$/pintapps.inf" ] && [ "${PIXPSETUP:-0}" != 1 ]; then
    cp "$S/\$OEM\$/pintapps.inf" $S/pintapps.inf
    grep -qi "^raspinet.inf *=" $S/layout.inf && grep -qi "^raspinet.inf *=" $S/txtsetup.sif && grep -q "^\[Infs.Always\]" $S/syssetup.inf ||
        { echo "make-xpsetupcard: no place for pintapps.inf in layout.inf, txtsetup.sif or syssetup.inf"; exit 1; }
    sed -i "0,/^raspinet.inf *=.*/s//&\npintapps.inf = 1,,,,,,,20,0,0\r/" $S/layout.inf $S/txtsetup.sif
    sed -i "0,/^\[Infs.Always\]\r\?$/s//&\npintapps.inf,SetupInstall\r/" $S/syssetup.inf
    echo "   pintapps.inf: installed by GUI setup ([Infs.Always])"
fi
# (the names of the files of the source, for the list of protected files: tools/xpsfclist.pl, build/build-xp.sh card)
(ls $S; sed -n "/^\[driver\]/,/^\[/p" $S/drvindex.inf 2>/dev/null | tr -d "\r" | grep -v "^\[") | grep . | tr A-Z a-z | sort -u > $O/xp/card-files.txt
# the product catalogs, signed under the port's test root, as a test-signed build of the lab has them:
# GUI setup installs testroot.cer as a root (syssetup, SetupAddOrRemoveTestCertificate, for the usages
# of drivers and system components), verifies syssetup.inf against nt5inf.cat and installs nt5.cat,
# ntprint.cat and nt5iis.cat ([ProductCatalogsToInstall]); setupapi checks what it copies and installs
# against them. They replace the CD's, which are of its x86 files (tools/xpmakecat.pl; GAPS.md). The
# key and the certificates are those of the repository (sign/: public, private keys and all, the user,
# 2026-12-17: every build signs under the one root, and anybody can; a signature of the port says what
# the files are, not who made them), copied to obj/xp/sign; made there once where the repository has
# none: the root (CA, no
# usage of its own) and the signer (the usages of the driver policy, softpub drvprov.cpp: Windows
# System Component Verification, WHQL; and code signing), RSA 2048 and SHA-1 (XP SP1 has no SHA-2),
# valid from 2000 to 2049 (a Pi has no clock that keeps the time while it is off)
K=$O/xp/sign
if [ -s $R/sign/signer.key ] && [ -s $R/sign/signer.cer ] && [ -s $R/sign/testroot.cer ] && ! cmp -s $R/sign/signer.key $K/signer.key; then
    mkdir -p $K; cp $R/sign/testroot.cer $R/sign/signer.cer $R/sign/signer.key $K/ && { [ ! -s $R/sign/testroot.key ] || cp $R/sign/testroot.key $K/; } || exit 1
    echo "   the test root and its signer of the repository (sign/)"
fi
if [ ! -s $K/signer.key ] || [ ! -s $K/signer.cer ] || [ ! -s $K/testroot.cer ]; then
    mkdir -p $K; rm -f $K/*
    printf "basicConstraints=critical,CA:TRUE\nkeyUsage=critical,keyCertSign,cRLSign\nsubjectKeyIdentifier=hash\n" > $K/root.ext
    printf "basicConstraints=CA:FALSE\nkeyUsage=critical,digitalSignature\nextendedKeyUsage=1.3.6.1.4.1.311.10.3.6,1.3.6.1.4.1.311.10.3.5,codeSigning\nsubjectKeyIdentifier=hash\nauthorityKeyIdentifier=keyid\n" > $K/signer.ext
    openssl req -new -newkey rsa:2048 -nodes -keyout $K/testroot.key -subj "/CN=PiXP Test Root" -out $K/testroot.csr 2> /dev/null
    openssl x509 -req -in $K/testroot.csr -key $K/testroot.key -sha1 -not_before 20000101000000Z -not_after 20491231235959Z \
        -extfile $K/root.ext -set_serial 1 -outform DER -out $K/testroot.cer 2> /dev/null
    openssl req -new -newkey rsa:2048 -nodes -keyout $K/signer.key -subj "/CN=PiXP Test Signer" -out $K/signer.csr 2> /dev/null
    openssl x509 -req -in $K/signer.csr -CA $K/testroot.cer -CAform DER -CAkey $K/testroot.key -sha1 -not_before 20000101000000Z \
        -not_after 20491231235959Z -extfile $K/signer.ext -set_serial 2 -outform DER -out $K/signer.cer 2> /dev/null
    [ -s $K/signer.cer ] || { echo "make-xpsetupcard: openssl made no test certificates"; exit 1; }
    echo "   made the test root and its signer (obj/xp/sign)"
fi
cp $K/testroot.cer $S/
CAT="perl $R/tools/xpmakecat.pl -osattr 2:5.1 -sign $K/signer.key $K/signer.cer $K/testroot.cer"
# (nt5inf.cat: the INFs of the source; nt5.cat: every file of it, with system32 and what driver.cab holds,
# but the catalogs themselves and the assemblies, which have catalogs of their own)
# (the INFs of the CD that name their source disks for x86, ia64 and amd64 only get them for ARM, before the
# catalog of the INFs is made: tools/xpinfarm.pl; and the INFs are then checked, tools/xpinfaudit.pl, its
# report in INF-AUDIT.txt beside SETUP-GAPS.txt: what an INF of the card copies that the card has not)
# The Japanese IME of the port, MZ-IME (GPL version 3; build/make-mzimeja.sh, its tree pixp-build/mzimeja): the
# IME and its pad of obj/xp/image, the dictionaries and tables of its tree as its author compiled them, its
# licence; and the intl.inf of the card names them where XP's names the IME of Office, and names no file that
# no tree has the source of (tools/xpintl.pl, build/intl-nosource.lst): a language group then installs with
# what the card has. Before the catalogs are made, which sign the INF and the files.
MZ=$(readlink -f $R/../../mzimeja 2>/dev/null)
if [ -f $I/mzimeja.ime ] && [ -f $I/imepad.exe ] && [ -n "$MZ" ] && [ -f "$MZ/res/basic.dic" ]; then
    cp $I/mzimeja.ime $I/imepad.exe $S/
    for f in basic.dic name.dic postal.dat kanji.dat radical.dat; do cp "$MZ/res/$f" $S/; done
    { printf 'MZ-IME Japanese Input (mzimeja), by Katayama Hirofumi MZ: https://github.com/katahiromz/mzimeja\r\nBuilt for this system from its source at commit %s, unchanged, by build/make-mzimeja.sh of the port.\r\n\r\n' "$(git -C "$MZ" rev-parse HEAD 2>/dev/null)"; cat "$MZ/LICENSE.txt"; } > $S/mzimeja.txt
    perl $R/tools/xpintl.pl $S/intl.inf $R/build/intl-nosource.lst $S
else
    echo "   not on the card: the Japanese IME (build/make-mzimeja.sh; pixp-build/mzimeja), intl.inf as XP's"
fi
# (and wdmaudio.inf without the two software devices of the WDM audio stack that no tree has the source of,
# aec.sys and the kernel dmusic.sys: tools/xpwdmaudio.pl says why)
perl $R/tools/xpwdmaudio.pl $S/wdmaudio.inf $S/WDMAUDIO.INF 2>/dev/null | sed "s/^/   /"
perl $R/tools/xpinfarm.pl $S/*.inf $S/*.INF 2>/dev/null
(ls $S; 7z l $S/driver.cab 2>/dev/null | awk "NR>15 && \$NF ~ /\\./ {print \$NF}") > $T.names 2>/dev/null
perl $R/tools/xpinfaudit.pl $S $T.names -v > $R/INF-AUDIT.txt 2>/dev/null && grep -E "^[0-9]+ (INFs|files that)" $R/INF-AUDIT.txt | sed "s/^/   INF audit: /"
rm -f $T.names
find $S -maxdepth 1 -type f -iname "*.inf" | sort > $T.infs
{ find $S -maxdepth 1 -type f ! -iname "*.cat"; find $S/system32 -type f
  sed -n '/^\[driver\]/,/^\r\?$/p' $S/drvindex.inf | tr -d '\r' | tail -n +2 | while read -r f; do [ -n "$f" ] && [ -f $I/$f ] && echo $I/$f; done || true
  # (|| true: the loop ends with the status of the test of its last line, false for the empty line that ends
  # the section or a driver not built, which under set -e and pipefail ended the script here with no message)
} | sort -u > $T.files
$CAT $S/nt5inf.cat $(cat $T.infs) || exit 1
$CAT $S/nt5.cat $(cat $T.files) || exit 1
# (ntprint.cat and nt5iis.cat, which the printing and the IIS INFs name as their catalogs: each the catalog of
# the files its INFs name, which nt5.cat has as well, as the ARM64 card has had them since its card 17
# (tools/a64txt/mkdisk.sh). Until 2026-12-24 each was a copy of nt5.cat here, over a megabyte that the catalog
# database took in three times, the slow part of GUI setup.)
smallcat() {    # CATALOG INF...: a catalog of the files of the source that the INFs name
    local c=$1 i; shift
    for i; do [ -f "$S/$i" ] && { echo "$S/$i"; { if [ "$(head -c 2 "$S/$i" | od -An -tx1 | tr -d " ")" = fffe ]; then iconv -f UTF-16 -t UTF-8 "$S/$i"; else cat "$S/$i"; fi; } | tr -d "\r" | grep -oiE "[a-z0-9_$~-]+\.[a-z0-9_]{1,3}" | tr A-Z a-z | sort -u | while read -r n; do [ -f "$S/$n" ] && echo "$S/$n"; done; }; done | grep -vi "\.cat$" | sort -u > $T.small
    [ -s $T.small ] || { echo "make-xpsetupcard: no files for $c"; return 1; }
    $CAT $S/$c $(cat $T.small) || return 1
    echo "   $c: $(wc -l < $T.small) files, $(stat -c %s $S/$c) bytes"
}
smallcat ntprint.cat ntprint.inf || exit 1
smallcat nt5iis.cat iis.inf iisnts.inf || exit 1
# (iasnt4.cat, the catalog of the files IAS keeps for NT 4.0: the one of the CD ends its chain nowhere on this
# system ("An internal certificate chaining error has occurred", setuperr.log of card 91). The port's own, of
# the files of IAS, as on the ARM64 card.)
find $S -maxdepth 1 -type f -iname "ias*" ! -iname "*.cat" | sort > $T.small
[ ! -s $T.small ] || $CAT $S/iasnt4.cat $(cat $T.small) || exit 1
rm -f $T.small
echo "   signed catalogs: nt5inf.cat ($(wc -l < $T.infs) INFs), nt5.cat, ntprint.cat, nt5iis.cat ($(wc -l < $T.files) files)"
rm -f $T.infs $T.files


echo ">> assembling ${IMG#$R/} (MBR + FAT32)"
mkdir -p $(dirname $IMG)
# (the volume: made as one of GROW_GB, the largest size it is to grow to, so that its file allocation tables
# have the entries of such a volume; then cut to the partition of the image. The firmware gives it the size of
# the card it finds itself on, at the first start, up to that: arcfw/arm/sdcard.c, SdGrowVolume.
# Clusters of 4 KB and 32 GB since 2026-11-29 (CLUSTER_KB, GROW_GB): tables of 64 MB. With clusters of 16 KB
# and tables for 256 GB (128 MB), as it was from 2026-11-25, a Pi 3B and a Zero 2 W did not start from the
# card at all (no green light: their boot ROM found no bootcode.bin), a 3A+ did; with 4 KB both of the user's
# cards started them, the one with tables of its own size and the one with tables for 32 GB. On a card
# larger than 32 GB the volume stops at 32 GB; the rest of the card is for a second partition, once text
# setup can format one.)
truncate -s ${GROW_GB:-32}G $T.part
mkfs.vfat -F 32 -s $(( ${CLUSTER_KB:-4} * 2 )) -n XPSETUP $T.part > /dev/null
# \LICENSES: what on the card is under the GPL or LGPL, where its source is, and the licence texts
# (GPL-COMPONENTS.txt and licenses/ of the repository; the user, 2026-12-25). A card is not made without them.
[ -f $R/GPL-COMPONENTS.txt ] && [ -f $R/licenses/GPL-2.0.txt ] || { echo "make-xpsetupcard: no GPL-COMPONENTS.txt and licenses/ in the repository"; exit 1; }
mkdir -p $T/LICENSES && sed 's/\r*$/\r/' $R/GPL-COMPONENTS.txt > $T/LICENSES/GPL-COMPONENTS.txt && cp $R/licenses/*.txt $T/LICENSES/ || exit 1

# Sysprep (base\ntsetup\opktools; XP has it in SUPPORT\TOOLS\DEPLOY.CAB of its CD) in SUPPORT\TOOLS\SYSPREP of the
# card, with pixpgrow.exe, which it has the first start of a resealed image grow the system volume with: as on
# the ARM64 card (tools/a64txt/mkdisk.sh)
if [ -f $I/sysprep.exe ] && [ -f $I/setupcl.exe ] && [ ! -s $I/sysprep.unresolved ]; then
    mkdir -p $T/SUPPORT/TOOLS/SYSPREP; cp $I/sysprep.exe $I/setupcl.exe $T/SUPPORT/TOOLS/SYSPREP/
    [ ! -f $I/pixpgrow.exe ] || cp $I/pixpgrow.exe $T/SUPPORT/TOOLS/SYSPREP/
fi
(cd $T && mcopy -s -i $T.part ./* ::)
# (the size: the megabyte of the partition table, the volume up to its last cluster in use (xpfatfit.pl need:
# sectors), 16 MB of room, to the next 32 MB; no less than MIN_MB)
if [ -z "$SIZE_MB" ]; then
    need=$(perl $R/tools/xpfatfit.pl $T.part need) || exit 1
    SIZE_MB=$(( ((need + 2047) / 2048 + 1 + 16 + 31) / 32 * 32 )); [ $SIZE_MB -ge $MIN_MB ] || SIZE_MB=$MIN_MB
    echo "   the files take $(( (need + 2047) / 2048 )) MB with the tables: an image of $SIZE_MB MB"
fi
truncate -s 0 "$IMG"; truncate -s ${SIZE_MB}M "$IMG"
printf "label: dos\nstart=2048, type=0c, bootable\n" | sfdisk "$IMG" > /dev/null
perl $R/tools/xpfatfit.pl $T.part $(( SIZE_MB * 2048 - 2048 )) || exit 1
dd if=$T.part of="$IMG" bs=1M seek=1 count=$(( SIZE_MB - 1 )) conv=notrunc,sparse status=none
rm -f $T.part
P="scsi(0)disk(0)rdisk(0)partition(1)"
perl $R/sdcard/arcenv.pl "$IMG" "SYSTEMPARTITION=$P" "OSLOADER=$P\\arm\\setupldr" "OSLOADPARTITION=$P" \
    "OSLOADFILENAME=\\arm" "OSLOADOPTIONS=" "LOADIDENTIFIER=Windows XP Setup" "FWSEARCHPATH=$P\\" \
    "AUTOLOAD=YES" "COUNTDOWN=1"
echo "   wrote ${IMG#$R/}"
