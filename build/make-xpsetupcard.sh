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
SIZE_MB=${SIZE_MB:-512}
KERNEL=$O/xp/kernel/up/ntoskrnl.exe

# the images of the setup source: those text setup needs (missing: an error), then those it can
# start without (missing: listed)
NEED="ntdll.dll setupdd.sys spddlang.sys hal.dll kdcom.dll bootvid.dll bcmemmc.sys scsiport.sys classpnp.sys
      disk.sys partmgr.sys ftdisk.sys mountmgr.sys fastfat.sys wmilib.sys bcmvideo.sys videoprt.sys kbdus.dll"
WANT="kbdclass.sys mouclass.sys bcmusb.sys ntfs.sys ksecdd.sys"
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
printf 'Windows XP Professional\r\n' > $T/win51ip
S=$T/arm
mkdir -p $S/system32
cp $I/SETUPLDR $S/setupldr
cp $O/xp/setup/txtsetup.sif $O/xp/setup/layout.inf $S/
cp $O/xp/hives/SETUPREG.HIV $S/setupreg.hiv
cp $KERNEL $S/ntoskrnl.exe
# (the setup loader loads the multiprocessor kernel, ntkrnlmp.exe, always: the uniprocessor kernel
# stands for it until the multiprocessor one is built, phase 3)
cp $KERNEL $S/ntkrnlmp.exe
for f in $NEED; do cp $I/$f $S/; done
for f in $WANT; do [ -f $I/$f ] && cp $I/$f $S/ || echo "   not on the card yet: $f"; done
N=$X/base/win32/winnls/data
cp $N/codepage/ansi/c_1252.nls $N/codepage/oem/c_437.nls $N/other/l_intl.nls $S/
cp $X/windows/core/ntgdi/fonts/vgaoem.fon $S/
cp $I/usetup.exe $S/system32/smss.exe
cp $I/ntdll.dll $S/system32/

echo ">> assembling ${IMG#$R/} (MBR + FAT32)"
mkdir -p $(dirname $IMG)
dd if=/dev/zero of="$IMG" bs=1M count="$SIZE_MB" status=none
printf "label: dos\nstart=2048, type=0c, bootable\n" | sfdisk "$IMG" > /dev/null
dd if=/dev/zero of=$T.part bs=512 count=$(( SIZE_MB * 2048 - 2048 )) status=none
mkfs.vfat -F 32 -n XPSETUP $T.part > /dev/null
(cd $T && mcopy -s -i $T.part ./* ::)
dd if=$T.part of="$IMG" bs=512 seek=2048 conv=notrunc status=none
rm -f $T.part
P="scsi(0)disk(0)rdisk(0)partition(1)"
perl $R/sdcard/arcenv.pl "$IMG" "SYSTEMPARTITION=$P" "OSLOADER=$P\\arm\\setupldr" "OSLOADPARTITION=$P" \
    "OSLOADFILENAME=\\arm" "OSLOADOPTIONS=" "LOADIDENTIFIER=Windows XP Setup" "FWSEARCHPATH=$P\\" \
    "AUTOLOAD=YES" "COUNTDOWN=1"
echo "   wrote ${IMG#$R/}"
