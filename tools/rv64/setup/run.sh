#!/usr/bin/env bash
# XP's text setup on the riscv64 port in QEMU's virt machine: a disk with the setup loader, the kernel and what
# the build tree has of the drivers, started by the machine's UEFI firmware.
#   tools/rv64/setup/run.sh disk              put the disk together
#   tools/rv64/setup/run.sh start [QEMU ARG]  start the machine (detached), as: start -s -S for a debugger
#   tools/rv64/setup/run.sh log [LINES]       the end of the serial port's log
#   tools/rv64/setup/run.sh shot FILE.png     a picture of the screen
#   tools/rv64/setup/run.sh key NAME...       keys (names of the monitor's sendkey, sleep:N between them)
#   tools/rv64/setup/run.sh mon COMMAND...    commands of the monitor, and what it says
#   tools/rv64/setup/run.sh stop              stop it
# SMP (1), MEM (1024), RV64_CPU, RV64_SETUP (the directory, default $PIXP_BUILD/tmp/rv64setup), DISK_MB (3072).
# The setup lists (txtsetup.sif and the INFs) are those of the ARM64 tree with the names of this platform. What
# the source does not have yet is marked there as not to be copied. At most two emulators run at once
# (SLOT_WAIT: the seconds to wait for a place, 0).
set -uo pipefail
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../../../scripts/common.sh"
T=${RV64_SETUP:-$PIXP_BUILD/tmp/rv64setup}; W=$(pixp_mirror riscv64); O=$W/obj/xp; I=$O/image; A=$(pixp_mirror arm64)/obj/xp; FW=${RV64_FIRMWARE:-/usr/local/share/qemu}
mkdir -p "$T"
mon() { perl -MIO::Socket::UNIX -e '$| = 1; my $s = IO::Socket::UNIX->new(Peer => shift) or die "no monitor\n"; for (@ARGV) { if (/^sleep:(\d+)$/) { sleep $1 } else { print $s "$_\n"; select(undef, undef, undef, 0.3) } } shutdown($s, 1); print while sysread($s, $_, 65536);' "$T/mon.sock" "$@"; }
case ${1:-} in
disk)
    V=$T/src; S=$V/riscv64; rm -rf "$V"; mkdir -p "$S/system32" "$V/EFI/BOOT"
    cp "$I/setupldr.efi" "$V/EFI/BOOT/BOOTRISCV64.EFI" && cp "$I/setupldr.efi" "$S/" || exit 1
    [ ! -f "$I/osloader.efi" ] || cp "$I/osloader.efi" "$S/"
    for f in WIN51IP WIN51IP.SP1; do cp "$PIXP_BUILD/xpcd/setup/$f" "$V/$(echo $f | tr A-Z a-z)" || exit 1; done
    cp "$PIXP_BUILD/xpcd/setup/EULA.TXT" "$S/eula.txt"; cp "$PIXP_BUILD/xpcd/setup/SETUPP.INI" "$S/setupp.ini"
    cp "$O/kernel/mp/ntkrnlmp.exe" "$S/" && cp "$O/kernel/up/ntoskrnl.exe" "$S/" || exit 1
    find "$I" -maxdepth 1 -type f \( -name '*.sys' -o -name '*.dll' -o -name '*.exe' \) -exec cp -t "$S" {} +
    for f in "$S"/*; do u=$I/$(basename "${f%.*}").unresolved; [ ! -s "$u" ] || echo "   unresolved names: $(basename "$f"): $(head -3 "$u" | tr '\n' ' ')"; done
    N=$PIXP_BUILD/XPSP1
    cp "$N/base/win32/winnls/data/codepage/ansi/c_1252.nls" "$N/base/win32/winnls/data/codepage/oem/c_437.nls" "$N/base/win32/winnls/data/other/l_intl.nls" "$N/windows/core/ntgdi/fonts/vgaoem.fon" "$S/" || exit 1
    cp "$PIXP_BUILD/work/RASPI/obj/xp/hives/SETUPREG.HIV" "$S/setupreg.hiv" || exit 1
    hivexregedit --merge --prefix 'HKEY_LOCAL_MACHINE\SYSTEM' "$S/setupreg.hiv" "$PIXP_REPO/drivers/inf/arm64/setupreg.reg" || exit 1
    for f in "$A"/setup/*; do case $(basename "$f" | tr A-Z a-z) in *winnt*) ;; *) [ ! -f "$f" ] || cp "$f" "$S/$(basename "$f" | tr A-Z a-z)" ;; esac; done
    sed -i -e 's/\.arm64\]/.riscv64]/' -e 's/\\arm64/\\riscv64/' -e 's/^arm64_mp/riscv64_mp/' -e 's/BOOTAA64\.EFI/BOOTRISCV64.EFI/' -e 's/"ARM64 computer with UEFI"/"RISC-V computer with UEFI"/' "$S/txtsetup.sif" "$S/layout.inf"
    # (the drivers of the Raspberry Pi, and what is not built: out of the lists of what the loader loads)
    tr -d '\r' < "$S/txtsetup.sif" | S="$S" perl -ne 'if (/^\[/) { $l = /\.Load\]/i; } if ($l && /^\s*\w+\s*=\s*([\w.]+)/ && !-f "$ENV{S}/" . lc $1) { print STDERR "   not loaded: $1\n"; next } print "$_"' | sed 's/$/\r/' > "$T/sif" && mv "$T/sif" "$S/txtsetup.sif"
    # (the driver cabinet and its index, which setup opens before it copies: as build/make-card.sh makes them)
    sed -e '/^tsbvcap\.sys/Id' -e '/^[[:space:]]*nt\(krnlmp\|oskrnl\)\.exe[[:space:]]*$/Id' "$PIXP_BUILD/xpcd/files/drvindex.inf" > "$T/drvindex.inf"
    rm -f "$S/drvindex.inf" "$S"/{driver,sp1}.cab; perl "$PIXP_REPO/tools/xpdrivercab.pl" "$T/drvindex.inf" "$I" "$S" || exit 1
    [ ! -f "$I/usetup.exe" ] || cp "$I/usetup.exe" "$S/system32/smss.exe"
    [ ! -f "$I/ntdll.dll" ] || cp "$I/ntdll.dll" "$S/system32/"
    cp "$S/txtsetup.sif" "$T/txtsetup.sif"
    perl "$PIXP_REPO/tools/xpsetupgaps.pl" "$T/txtsetup.sif" "$S" "$PIXP_BUILD/xpcd/report/code-components2.txt" "$S/txtsetup.sif" "$T/gaps.txt" 2>&1 | tail -2
    printf '[Data]\r\nMsDosInitiated = "0"\r\n' > "$S/winnt.sif"
    # the partition of the source, and room after it for the one of Windows
    # (at least 300 MB: with fewer clusters the firmware takes the volume for FAT16)
    MB=$(( $(du -sm "$V" | cut -f1) + 300 )); D=$T/disk.img; rm -f "$D"; truncate -s ${DISK_MB:-3072}M "$D"
    printf 'label: dos\nlabel-id: 0x52565854\nstart=2048, size=%s, type=c, bootable\n' $((MB * 2048)) | sfdisk -q "$D" || exit 1
    mformat -i "$D@@1M" -F -T $((MB * 2048)) -c 8 -h 255 -s 63 -H 2048 -v PIXPRV :: && (cd "$V" && mcopy -s -i "$D@@1M" ./* ::) || exit 1
    echo "$D: $MB MB of source" ;;
start)
    shift; for ((i = 0; i < ${SLOT_WAIT:-0}; i += 3)); do [ "$(pgrep -c '^qemu-system')" -ge ${PIXP_QEMU_MAX:-3} ] || break; sleep 3; done
    [ "$(pgrep -c '^qemu-system')" -lt ${PIXP_QEMU_MAX:-3} ] || { echo "${PIXP_QEMU_MAX:-3} emulators are running"; exit 1; }
    rm -f "$T/mon.sock"; : > "$T/ser.log"; cp "$FW/edk2-riscv-vars.fd" "$FW/edk2-riscv-code.fd" "$T"
    setsid qemu-system-riscv64 -M virt -cpu "${RV64_CPU:-rv64,sv48=off,sv57=off,v=off,svade=on,svadu=off}" -smp ${SMP:-1} -m ${MEM:-1024} \
        -drive if=pflash,unit=0,format=raw,readonly=on,file="$T/edk2-riscv-code.fd" -drive if=pflash,unit=1,format=raw,file="$T/edk2-riscv-vars.fd" \
        -drive file="$T/disk.img",format=raw,if=none,id=d -device nvme,drive=d,serial=rv64 -device ramfb \
        -device pci-ohci,id=usb0 -device usb-kbd,bus=usb0.0,msos-desc=off -device usb-tablet,bus=usb0.0,msos-desc=off \
        -monitor unix:"$T/mon.sock",server,nowait -serial file:"$T/ser.log" -display none -no-shutdown -no-reboot "$@" > "$T/qemu.log" 2>&1 < /dev/null &
    echo $! > "$T/qemu.pid"; sleep 1; cat "$T/qemu.log"; kill -0 "$(cat "$T/qemu.pid")" && echo "started $(cat "$T/qemu.pid")" ;;
log) tr -d '\r' < "$T/ser.log" | sed 's/\x1b\[[0-9;=?]*[A-Za-z]//g' | tail -n "${2:-40}" ;;
shot) rm -f "$T/shot.ppm"; mon "screendump $T/shot.ppm" sleep:1 > /dev/null 2>&1; pnmtopng "$T/shot.ppm" > "$2" 2> /dev/null && ls -la "$2" ;;
key) shift; a=(); for k in "$@"; do case $k in sleep:*) a+=("$k") ;; *) a+=("sendkey $k") ;; esac; done; mon "${a[@]}" > /dev/null 2>&1 ;;
mon) shift; mon "$@" | tr -d '\r' | sed 's/\x1b\[[0-9;]*[A-Za-z]//g' | grep -v '^(qemu) *$' ;;
stop) p=$(cat "$T/qemu.pid" 2> /dev/null); [ -n "$p" ] && [ "$(ps -o comm= -p "$p")" != "" ] && kill "$p"; rm -f "$T/qemu.pid"; echo stopped ;;
*) sed -n '2,15p' "$0"; exit 2 ;;
esac
