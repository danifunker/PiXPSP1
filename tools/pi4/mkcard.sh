#!/usr/bin/env bash
# The SD card image of the Raspberry Pi 4 test (ARM64.md, "The Raspberry Pi 4"): tmp/pi4/sd.img, a copy of the
# disk of the kernel test (tmp/a64krn/disk.img, a system installed by XP's GUI setup in QEMU's virt machine)
# made 8 GB (QEMU takes an SD card of a power of two; sparse). That system has the drivers of the board as it
# was installed (base drivers of the port, in the hives and the signed catalogs of its setup source): the
# card adds nothing to its registry and replaces none of its files.
# "files" puts newer builds of the loader, the HAL, the kernel and the drivers over those of the image that
# is there, for work on them; a driver replaced this way is no longer the file its catalog names.
#   tools/pi4/mkcard.sh            make the image anew
#   tools/pi4/mkcard.sh files      put the built files over the image that is there (the hive is left alone)
#   PI4_OPTIONS="/SOS /SDTRACE" ...   load options (a BOOT.INI on the card; only when the image is made anew)
#   PI4_LOGON=User ...             log that account on by itself (only when the image is made anew)
#   PI4_REG=file ...               registry entries merged into the SYSTEM hive, for a test (only anew)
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
    : > "$T/hivelf.log"
    # (PI4_REG=file: entries merged into the SYSTEM hive, for a test. The card needs none: the drivers of the
    # board are base drivers of the installation, drivers\inf\arm64\hivesys.add and hivesys.inx)
    if [ -n "${PI4_REG:-}" ]; then
        mcopy -i "$D" -o ::/WINDOWS/system32/config/system "$T/system" || exit 1
        hivexregedit --merge --prefix 'HKEY_LOCAL_MACHINE\SYSTEM' "$T/system" "$PI4_REG" || { echo "pi4: $PI4_REG not merged"; exit 1; }
        perl "$HERE/../hivelf.pl" "$T/system" >> "$T/hivelf.log"
        mcopy -i "$D" -o "$T/system" ::/WINDOWS/system32/config/system || exit 1
    fi
    mcopy -i "$D" -o ::/WINDOWS/system32/config/software "$T/software" || exit 1
    # (PI4_LOGON=User: that account, which has no password, is logged on by itself: QEMU's Pi 4 has no
    # keyboard or mouse to click a name on the Welcome screen with)
    if [ -n "${PI4_LOGON:-}" ]; then
        printf 'Windows Registry Editor Version 5.00\r\n\r\n[HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon]\r\n"AutoAdminLogon"="1"\r\n"DefaultUserName"="%s"\r\n"DefaultPassword"=""\r\n"ForceAutoLogon"="1"\r\n' "$PI4_LOGON" > "$T/logon.reg"
        hivexregedit --merge --prefix 'HKEY_LOCAL_MACHINE\SOFTWARE' "$T/software" "$T/logon.reg" || { echo "pi4: the logon not merged"; exit 1; }
    fi
    perl "$HERE/../hivelf.pl" "$T/software" >> "$T/hivelf.log"
    mcopy -i "$D" -o "$T/software" ::/WINDOWS/system32/config/software || exit 1
    # (PI4_OPTIONS="/SOS /SDTRACE": a BOOT.INI with these load options)
    if [ -n "${PI4_OPTIONS:-}" ]; then
        printf '[boot loader]\r\ntimeout=0\r\ndefault=multi(0)disk(0)rdisk(0)partition(1)\\WINDOWS\r\n[operating systems]\r\nmulti(0)disk(0)rdisk(0)partition(1)\\WINDOWS="Windows XP (ARM64)" %s\r\n' "$PI4_OPTIONS" > "$T/boot.ini"
        mcopy -i "$D" -o "$T/boot.ini" ::/boot.ini || exit 1
    fi
fi
if [ "${1:-}" = files ]; then
    mcopy -i "$D" -o "$I/osloader.efi" ::/EFI/BOOT/BOOTAA64.EFI || exit 1
    mcopy -i "$D" -o "$I/hal.dll" ::/WINDOWS/system32/hal.dll || exit 1
    for d in bcmemmc bcmusb bcmvideo bcmsound bcmv3d bcmeth bcmwlan; do
        mcopy -i "$D" -o "$I/$d.sys" ::/WINDOWS/system32/drivers/$d.sys || exit 1
    done
    mcopy -i "$D" -o "$I/bcmsnd32.dll" ::/WINDOWS/system32/bcmsnd32.dll || exit 1
    # (PI4_MP=1: the multiprocessor kernel as the system's kernel; PI4_MP=0: the uniprocessor one again)
    case "${PI4_MP:-}" in
    1) mcopy -i "$D" -o "$W6/obj/xp/kernel/mp/ntkrnlmp.exe" ::/WINDOWS/system32/ntoskrnl.exe || exit 1 ;;
    0) mcopy -i "$D" -o "$W6/obj/xp/kernel/up/ntoskrnl.exe" ::/WINDOWS/system32/ntoskrnl.exe || exit 1 ;;
    esac
fi
echo "pi4: $T/sd.img"
