#!/usr/bin/env bash
# The SD card image of the Raspberry Pi 4 test (ARM64.md, "The Raspberry Pi 4"): tmp/pi4/sd.img, made from the
# disk of the kernel test (tmp/a64krn/disk.img, a system installed in QEMU's virt machine) with what the Pi
# needs put over it: the loader, the HAL and the drivers of the board of the ARM64 build, card.reg in the
# SYSTEM hive and cardsft.reg in the SOFTWARE hive. The image is 8 GB (QEMU takes an SD card of a power of two), sparse.
#   tools/pi4/mkcard.sh            make the image anew
#   tools/pi4/mkcard.sh files      put the built files over the image that is there (the hive is left alone)
#   PI4_OPTIONS="/SOS /SDTRACE" ...   load options (a BOOT.INI on the card; only when the image is made anew)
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
    mcopy -i "$D" -o ::/WINDOWS/system32/config/software "$T/software" || exit 1
    hivexregedit --merge --prefix 'HKEY_LOCAL_MACHINE\SOFTWARE' "$T/software" "$HERE/cardsft.reg" || { echo "pi4: cardsft.reg not merged"; exit 1; }
    perl "$HERE/../hivelf.pl" "$T/software" >> "$T/hivelf.log"
    mcopy -i "$D" -o "$T/software" ::/WINDOWS/system32/config/software || exit 1
    # (PI4_OPTIONS="/SOS /SDTRACE": a BOOT.INI with these load options)
    if [ -n "${PI4_OPTIONS:-}" ]; then
        printf '[boot loader]\r\ntimeout=0\r\ndefault=multi(0)disk(0)rdisk(0)partition(1)\\WINDOWS\r\n[operating systems]\r\nmulti(0)disk(0)rdisk(0)partition(1)\\WINDOWS="Windows XP (ARM64)" %s\r\n' "$PI4_OPTIONS" > "$T/boot.ini"
        mcopy -i "$D" -o "$T/boot.ini" ::/boot.ini || exit 1
    fi
fi
mcopy -i "$D" -o "$I/osloader.efi" ::/EFI/BOOT/BOOTAA64.EFI || exit 1
mcopy -i "$D" -o "$I/hal.dll" ::/WINDOWS/system32/hal.dll || exit 1
for d in bcmemmc bcmusb bcmvideo bcmsound bcmv3d bcmeth bcmwlan; do
    mcopy -i "$D" -o "$I/$d.sys" ::/WINDOWS/system32/drivers/$d.sys || exit 1
done
mcopy -i "$D" -o "$I/bcmsnd32.dll" ::/WINDOWS/system32/bcmsnd32.dll || exit 1
# (the INFs of the board's devices, for Plug and Play to install the network adapters by)
for f in "$HERE"/../../drivers/inf/raspi*.inf; do
    mcopy -i "$D" -o "$f" ::/WINDOWS/inf/$(basename "$f") || exit 1
done
# (PI4_MP=1: the multiprocessor kernel as the system's kernel; PI4_MP=0: the uniprocessor one again)
case "${PI4_MP:-}" in
1) mcopy -i "$D" -o "$W6/obj/xp/kernel/mp/ntkrnlmp.exe" ::/WINDOWS/system32/ntoskrnl.exe || exit 1 ;;
0) mcopy -i "$D" -o "$W6/obj/xp/kernel/up/ntoskrnl.exe" ::/WINDOWS/system32/ntoskrnl.exe || exit 1 ;;
esac
echo "pi4: $T/sd.img"
