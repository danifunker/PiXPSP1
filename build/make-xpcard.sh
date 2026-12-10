#!/usr/bin/env bash
# The system card of phase 1: MBR and one FAT32 partition with the Pi's GPU firmware, config.txt
# and the ARC firmware (as sdcard/make-sd-image.sh lays them out), and NT 5.1 where its loader on
# ARC looks: OSLOADER.EXE in \os\winnt50 (the firmware's OSLOADER), and in \WINDOWS\system32
# (OSLOADFILENAME) the kernel, the HAL, kdcom and bootvid, ntdll, smss and the Win32 subsystem, XP's NLS tables of the system code
# pages (1252, 437) and language, and config\system, the SYSTEM hive of NT 5 (build/make-xphive.sh,
# with build/xpcard.reg merged); XP's OEM font in \WINDOWS\Fonts.
#
# Usage:  build/make-xpcard.sh [mp]        # -> obj/xp/xp-sd.img (mp: the multiprocessor kernel)
# Run:    IMG=obj/xp/xp-sd.img build/run.sh -display none
set -euo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
R="$(cd .. && pwd)"
X="$R/../../XPSP1"
O=$R/obj
IMG=$O/xp/xp-sd.img
SIZE_MB=${SIZE_MB:-4096}
KERNEL=$O/xp/kernel/up/ntoskrnl.exe
# the boot drivers: the SD card's miniport and the storage stack of NT 5 over it, the file system of
# the boot volume (which the loader adds itself), and the export drivers they import
DRV=; for d in bcmemmc scsiport wmilib classpnp disk partmgr ftdisk mountmgr volsnap fastfat; do DRV="$DRV $O/xp/image/$d.sys"; done
# the Win32 subsystem: its server process (csrss) and the server DLLs of the subsystem key (csrsrv,
# basesrv, winsrv), the client DLLs they import, and win32k (Kmode of the subsystem key)
USR=; for f in csrss.exe csrsrv.dll basesrv.dll winsrv.dll kernel32.dll user32.dll gdi32.dll win32k.sys; do USR="$USR $O/xp/image/$f"; done
# (and the drivers win32k imports, which the loader of system images finds in drivers: watchdog, which
# imports videoprt, and dxapi)
KDRV=; for d in watchdog videoprt dxapi; do KDRV="$KDRV $O/xp/image/$d.sys"; done
[ "${1:-}" = mp ] && KERNEL=$O/xp/kernel/mp/ntkrnlmp.exe

for f in $O/arcfw.bin $O/xp/image/OSLOADER.EXE $KERNEL $O/xp/image/hal.dll $O/xp/image/kdcom.dll \
         $O/xp/image/bootvid.dll $O/xp/image/ntdll.dll $O/xp/image/smss.exe $O/xp/hives/SYSTEM $DRV $USR $KDRV; do
    [ -f $f ] || { echo "make-xpcard: no $f"; exit 1; }
done

T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
F=$R/sdcard/firmware
cp $F/bootcode.bin $F/start.elf $F/fixup.dat $F/bcm2709-rpi-2-b.dtb $F/start4.elf $F/fixup4.dat $T/
cp $R/sdcard/config.txt $O/arcfw.bin $T/
mkdir -p $T/os/winnt50 $T/WINDOWS/system32/config $T/WINDOWS/Fonts
cp $O/xp/image/OSLOADER.EXE $T/os/winnt50/osloader.exe
cp $KERNEL $T/WINDOWS/system32/ntoskrnl.exe
cp $O/xp/image/hal.dll $O/xp/image/kdcom.dll $O/xp/image/bootvid.dll $T/WINDOWS/system32/
# user mode: the system DLL and the session manager, the first process
cp $O/xp/image/ntdll.dll $O/xp/image/smss.exe $T/WINDOWS/system32/
cp $USR $T/WINDOWS/system32/
N=$X/base/win32/winnls/data
cp $N/codepage/ansi/c_1252.nls $N/codepage/oem/c_437.nls $N/other/l_intl.nls $T/WINDOWS/system32/
cp $X/windows/core/ntgdi/fonts/vgaoem.fon $T/WINDOWS/Fonts/
cp $O/xp/hives/SYSTEM $T/WINDOWS/system32/config/system
chmod u+w $T/WINDOWS/system32/config/system
hivexregedit --merge --prefix "HKEY_LOCAL_MACHINE\\SYSTEM" $T/WINDOWS/system32/config/system $R/build/xpcard.reg
# (and its subkey lists again those of a version 1.3 hive: tools/hivelf.pl)
perl $R/tools/hivelf.pl $T/WINDOWS/system32/config/system
mkdir -p $T/WINDOWS/system32/drivers
cp $DRV $T/WINDOWS/system32/drivers/
cp $KDRV $T/WINDOWS/system32/drivers/

echo ">> assembling ${IMG#$R/} (MBR + FAT32)"
mkdir -p $(dirname $IMG)
truncate -s 0 "$IMG"; truncate -s ${SIZE_MB}M "$IMG"
printf "label: dos\nstart=2048, type=0c, bootable\n" | sfdisk "$IMG" > /dev/null
truncate -s $(( (SIZE_MB * 2048 - 2048) * 512 )) $T.part
mkfs.vfat -F 32 -n PIXPSP1 $T.part > /dev/null
(cd $T && mcopy -s -i $T.part ./* ::)
dd if=$T.part of="$IMG" bs=1M seek=1 conv=notrunc,sparse status=none
rm -f $T.part
echo "   wrote ${IMG#$R/}"
