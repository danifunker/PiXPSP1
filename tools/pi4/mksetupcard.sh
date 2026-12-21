#!/usr/bin/env bash
# The setup card of the ARM64 port for a Raspberry Pi 4 (the board, not QEMU): the disk of text setup
# (tools/a64txt/mkdisk.sh: \EFI\BOOT\BOOTAA64.EFI is the setup loader, \arm64 the setup source) with what the
# board starts from beside it: the GPU firmware of the Pi 4 (sdcard/firmware), config.txt (sdcard/config.txt
# with the 64-bit kernel named) and the ARC firmware of the port (obj/arcfw64.bin), which runs the setup
# loader as the firmware of a virtual machine does. Windows is installed on a second partition of the card,
# which text setup makes of the space after this one and formats (NTFS or FAT), as on the 32-bit port.
#   tools/pi4/mksetupcard.sh [OUT.img]     default pixp-build/tmp/pi4/setupcard.img
#   PI4_CARD_MB=fit ...                    the size of the partition: by default what is on it and PI4_SPARE_MB
#                                          more (150), since the extra programs are on the card (2026-12-14: the
#                                          user, "right-size it, leave an extra 100-200mb"); or a number of MB.
#                                          The rest of the card is left for the partition text setup makes for
#                                          Windows
#   PI4_UNATTENDED=1 ...                   no question asked (default: the setup of XP asks its questions)
# The image holds the product key of pixp-build/productkey.txt in its answer file: it is not to leave the
# hands of its owner. Needs mtools.
set -uo pipefail
HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
. "$HERE/../../build/local.conf"
R=$(cd "$HERE/../.." && pwd)
W6=$PIXP_BUILD/work64/RASPI
OUT=${1:-$PIXP_BUILD/tmp/pi4/setupcard.img}
[ -f "$W6/obj/arcfw64.bin" ] || { echo "pi4: no obj/arcfw64.bin (build/make-arcfw64.sh)"; exit 1; }
# Pi 4 family and Pi 5 Model B (experimental). Keep validation and copying in sync.
dtbs=(
    bcm2711-rpi-4-b.dtb bcm2711-rpi-400.dtb bcm2711-rpi-cm4.dtb
    bcm2712-rpi-5-b.dtb bcm2712-d-rpi-5-b.dtb bcm2712d0-rpi-5-b.dtb
)
overlay=overlays/bcm2712d0.dtbo
for f in start4.elf fixup4.dat "$overlay" "${dtbs[@]}"; do [ -f "$R/sdcard/firmware/$f" ] || { echo "pi4: no sdcard/firmware/$f"; exit 1; }; done
# Pi Setup and Windows File Protection must install the same MP kernel.
A64TXT_MP_ONLY=1 A64TXT_MB=${PI4_CARD_MB:-fit} A64TXT_SPARE_MB=${PI4_SPARE_MB:-150} A64TXT_UNATTENDED=${PI4_UNATTENDED:-0} bash "$R/tools/a64txt/mkdisk.sh" | grep "^a64txt: " || exit 1
S=$PIXP_BUILD/tmp/a64txt/disk.img
[ -f "$S" ] || { echo "pi4: mkdisk.sh made no disk"; exit 1; }
mkdir -p "$(dirname "$OUT")"; rm -f "$OUT"
mv "$S" "$OUT" || exit 1
D="$OUT@@1M"
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
# config.txt: the template of the 32-bit card with the 64-bit firmware named, and where it is loaded said
# outright (the firmware of the GPU has put 64-bit kernels at 0x80000 and at 0x200000 over the years)
sed 's/^arm_64bit=0/arm_64bit=1/; s/^kernel=arcfw\.bin/kernel=arcfw64.bin\nkernel_address=0x80000\ninitial_turbo=0/; s/(ARM32)/(ARM64)/' "$R/sdcard/config.txt" > "$T/config.txt"
# Match ARC's framebuffer depth before the first Pi 5 mailbox modeset.
printf '\n[pi5]\nframebuffer_depth=32\nmax_framebuffers=1\n[all]\n' >> "$T/config.txt" || exit 1
grep -q '^arm_64bit=1' "$T/config.txt" && grep -q '^kernel=arcfw64.bin' "$T/config.txt" || { echo "pi4: config.txt not made 64-bit"; exit 1; }
# (the device trees of the BCM2711 boards: the firmware of the GPU did not start a 64-bit kernel on the user's
# Pi 4 without one, 2026-12-13: the rainbow, and not one instruction of arcfw64.bin run. Circle, which starts
# 64-bit programs on these boards, lists them as needed, and has kernel_address and initial_turbo=0 in its
# config.txt as this one has now. The 32-bit card starts on a Pi 4 without them.)
# Let the EEPROM select the stepping. Never force the D0 overlay on C0.
if ! mdir -i "$D" ::/overlays >/dev/null 2>&1; then
    mmd -i "$D" ::/overlays || exit 1
fi
mcopy -i "$D" -o "$R/sdcard/firmware/$overlay" "::/$overlay" || exit 1
for f in "${dtbs[@]}"; do
    mcopy -i "$D" -o "$R/sdcard/firmware/$f" ::/ || exit 1
done
mcopy -i "$D" -o "$R/sdcard/firmware/start4.elf" "$R/sdcard/firmware/fixup4.dat" "$T/config.txt" "$W6/obj/arcfw64.bin" ::/ || exit 1
# The boards with a BCM2837 (Pi 3A+, 3B, 3B+, Zero 2 W; hal\halarm64\halbcm.c): their GPU firmware, and their
# device trees where sdcard/firmware has them (a 64-bit kernel was not started on a Pi 4 without its tree).
for f in bootcode.bin start.elf fixup.dat bcm2710-rpi-3-b.dtb bcm2710-rpi-3-b-plus.dtb bcm2710-rpi-3-a-plus.dtb \
         bcm2710-rpi-zero-2-w.dtb bcm2710-rpi-zero-2.dtb bcm2710-rpi-cm3.dtb; do
    if [ -f "$R/sdcard/firmware/$f" ]; then mcopy -i "$D" -o "$R/sdcard/firmware/$f" ::/ || exit 1; else echo "pi4: no sdcard/firmware/$f (not on the card)"; fi
done
echo "pi4: $OUT ($(du -h "$OUT" | cut -f1) on disk, $(( $(stat -c %s "$OUT") / 1048576 )) MB as a card)"
