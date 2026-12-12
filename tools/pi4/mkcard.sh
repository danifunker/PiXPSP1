#!/usr/bin/env bash
# The SD card image of the Raspberry Pi 4 test (ARM64.md, "The Raspberry Pi 4"): tmp/pi4/sd.img, made from the
# disk of the kernel test (tmp/a64krn/disk.img, a system installed in QEMU's virt machine) with what the Pi
# needs put over it: the loader, the HAL and the SD card's miniport of the ARM64 build, and card.reg in the
# SYSTEM hive. The image is 8 GB (QEMU takes an SD card of a power of two), sparse.
#   tools/pi4/mkcard.sh            make the image anew
#   tools/pi4/mkcard.sh files      put the built files over the image that is there (the hive is left alone)
#   PI4_MP=1 ...                   with the multiprocessor kernel (PI4_MP=0: the uniprocessor one again)
#   tools/pi4/run.sh SECONDS [qemu args]   runs the firmware (obj/arcfw64.bin) with it in QEMU raspi4b
# Needs mtools and hivexregedit.
set -uo pipefail
HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
. "$HERE/../../build/local.conf"
W6=$PIXP_BUILD/work64/RASPI; I=$W6/obj/xp/image
T=$PIXP_BUILD/tmp/pi4; D=$T/sd.img@@1048576
mkdir -p "$T"
if [ "${1:-}" != files ]; then
    [ -f "$PIXP_BUILD/tmp/a64krn/disk.img" ] || { echo "pi4: no tmp/a64krn/disk.img (tools/a64krn/run.sh makes it)"; exit 1; }
    rm -f "$T/sd.img"
    cp --sparse=always "$PIXP_BUILD/tmp/a64krn/disk.img" "$T/sd.img" && truncate -s 8G "$T/sd.img" || exit 1
    mcopy -i "$D" -o ::/WINDOWS/system32/config/system "$T/system" || exit 1
    hivexregedit --merge --prefix 'HKEY_LOCAL_MACHINE\SYSTEM' "$T/system" "$HERE/card.reg" || { echo "pi4: card.reg not merged"; exit 1; }
    perl "$HERE/../hivelf.pl" "$T/system" > "$T/hivelf.log"
    mcopy -i "$D" -o "$T/system" ::/WINDOWS/system32/config/system || exit 1
fi
mcopy -i "$D" -o "$I/osloader.efi" ::/EFI/BOOT/BOOTAA64.EFI || exit 1
mcopy -i "$D" -o "$I/hal.dll" ::/WINDOWS/system32/hal.dll || exit 1
mcopy -i "$D" -o "$I/bcmemmc.sys" ::/WINDOWS/system32/drivers/bcmemmc.sys || exit 1
# (PI4_MP=1: the multiprocessor kernel as the system's kernel; PI4_MP=0: the uniprocessor one again)
case "${PI4_MP:-}" in
1) mcopy -i "$D" -o "$W6/obj/xp/kernel/mp/ntkrnlmp.exe" ::/WINDOWS/system32/ntoskrnl.exe || exit 1 ;;
0) mcopy -i "$D" -o "$W6/obj/xp/kernel/up/ntoskrnl.exe" ::/WINDOWS/system32/ntoskrnl.exe || exit 1 ;;
esac
echo "pi4: $T/sd.img"
