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
SIZE_MB=${SIZE_MB:-4096}
KERNEL=$O/xp/kernel/up/ntoskrnl.exe

# the images of the setup source: those text setup needs (missing: an error), then those it can
# start without (missing: listed)
NEED="ntdll.dll setupdd.sys spddlang.sys hal.dll kdcom.dll bootvid.dll bcmemmc.sys scsiport.sys classpnp.sys
      disk.sys partmgr.sys ftdisk.sys mountmgr.sys fastfat.sys wmilib.sys bcmvideo.sys videoprt.sys kbdus.dll"
WANT="kbdclass.sys mouclass.sys bcmusb.sys"
for f in $O/arcfw.bin $I/SETUPLDR $I/usetup.exe $KERNEL $O/xp/setup/txtsetup.sif $O/xp/setup/layout.inf \
         $O/xp/hives/SETUPREG.HIV; do
    [ -f $f ] || { echo "make-xpsetupcard: no $f"; exit 1; }
done
for f in $NEED; do [ -f $I/$f ] || { echo "make-xpsetupcard: no obj/xp/image/$f"; exit 1; }; done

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
cp $O/xp/setup/txtsetup.sif $O/xp/setup/layout.inf $S/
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
perl $R/tools/xpdrivercab.pl $D/files/drvindex.inf $I $S || exit 1
# the side by side assemblies, which the setup pass of the installed system hands to sxs.dll
# ([AssemblyDirectories] of syssetup.inf: asms under the directory of the platform; build/make-xpasms.sh)
if [ -d $O/xp/asms ]; then cp -r $O/xp/asms $S/asms; else echo "   not on the card yet: asms (build/make-xpasms.sh)"; fi
# the firmware, NVRAM and regulatory files of the wireless chips of the Pi, which bcmwlan.sys reads from
# system32\drivers\BCMWLAN (layout.inx of the port names them): files of the chip maker, not in this
# repository (WLANFW, by default those of the NT 4.0 port, pint-build; without them setup is told not to
# copy them, and the wireless adapter does not start)
WLANFW=${WLANFW-$R/../../../pint-build/work/RASPI/sdcard/root/WINNT/System32/Drivers/BCMWLAN}
if [ -n "$WLANFW" ] && [ -d "$WLANFW" ]; then for f in "$WLANFW"/*; do cp "$f" $S/$(basename "$f" | tr A-Z a-z); done; echo "   with the wireless firmware of $WLANFW"; else echo "   not on the card: the wireless firmware (WLANFW=)"; fi
# the INFs of the devices of the Pi (drivers\inf: the computer, the processors, the SD host, the keyboard,
# the mouse and the sound), which setup copies to the inf directory and installs the devices with
cp $R/drivers/inf/*.inf $S/
# what setup would copy and the card lacks: out of the card's TXTSETUP.SIF, into SETUP-GAPS.txt
perl $R/tools/xpsetupgaps.pl $O/xp/setup/txtsetup.sif $S $D/report/code-components2.txt $S/txtsetup.sif $R/SETUP-GAPS.txt

# programs to try on the installed system, outside the system itself: a directory copied to the root of
# the card as it is (EXTRA, by default pixp-build/nt4apps/disk when it is there: programs built for
# NT 4.0 on ARM, \NT4APPS; none of it is in this repository)
EXTRA=${EXTRA-$R/../../nt4apps/disk}
if [ -n "$EXTRA" ] && [ -d "$EXTRA" ]; then cp -r "$EXTRA"/. $T/; echo "   with $(ls "$EXTRA" | tr "\n" " ")of $EXTRA"; perl $R/tools/xpstartmenu.pl "$EXTRA" "$S/\$OEM\$"; fi

echo ">> assembling ${IMG#$R/} (MBR + FAT32)"
mkdir -p $(dirname $IMG)
truncate -s 0 "$IMG"; truncate -s ${SIZE_MB}M "$IMG"
printf "label: dos\nstart=2048, type=0c, bootable\n" | sfdisk "$IMG" > /dev/null
truncate -s $(( (SIZE_MB * 2048 - 2048) * 512 )) $T.part
mkfs.vfat -F 32 -n XPSETUP $T.part > /dev/null
(cd $T && mcopy -s -i $T.part ./* ::)
dd if=$T.part of="$IMG" bs=1M seek=1 conv=notrunc,sparse status=none
rm -f $T.part
P="scsi(0)disk(0)rdisk(0)partition(1)"
perl $R/sdcard/arcenv.pl "$IMG" "SYSTEMPARTITION=$P" "OSLOADER=$P\\arm\\setupldr" "OSLOADPARTITION=$P" \
    "OSLOADFILENAME=\\arm" "OSLOADOPTIONS=" "LOADIDENTIFIER=Windows XP Setup" "FWSEARCHPATH=$P\\" \
    "AUTOLOAD=YES" "COUNTDOWN=1"
echo "   wrote ${IMG#$R/}"
