#!/bin/bash
# build.sh [PATTERN]: build everything text setup of RISC-V starts with, in the order the parts need each other: the
# libraries, the drivers, ntdll, usetup, then the kernel (ntkrnlmp) and the setup loader. What is up to date comes from
# the cache, so this is also the way to a working state after a change of the compiler, its flags or a shared header.
# PATTERN: only the components whose name holds it, without the kernel's link and the loader. One line for each part;
# ends with the list of what failed. KLIBS="ex po": only these libraries of the kernel (KLIBS= : its link alone).
cd "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../../.." || exit 1
. scripts/common.sh; bad=; n=0
# (the copy of the repository and the patches once, not for each part, with the mirror locked for the whole run)
W=$(pixp_mirror riscv64); exec 9> "$W/.pixp.lock"; flock -w 7200 9 || exit 1; export PIXP_LOCKED=1
pixp_sync riscv64 || exit 1; export PIXP_SYNCED=riscv64
while read -r c; do
    [[ $c == *"${1:-}"* ]] || continue
    n=$((n + 1)); r=$(CJ=${CJ:-10} KB_LINES=6 bash scripts/build/lib.sh riscv64 "$c" 2>&1 < /dev/null) || bad="$bad $c"
    echo "$r" | cut -c1-300 | head -8
    [ $n != 1 ] || export PIXP_NTDIFF_SKIP=1
done <<'END'
base/ntos/rtl/boot
ds/security/base/lsa/client/kernel
windows/appcompat/sdbapi/kmode
base/boot/kdcom
base/crts/crtw32/string/nt
base/crts/crtw32/convert/nt
base/crts/crtw32/hack/nt
base/crts/crtw32/helper/nt
base/crts/crtw32/misc/nt
base/crts/crtw32/startup/nt
base/crts/crtw32/stdio/nt
base/crts/fpw32/tran/nt
base/hals/halriscv64
base/boot/bootssp/boot
base/ntos/arb/lib
base/fdi
base/boot/bootcode/nlspatch
com/ole32/ilib/daytona
ds/win32/ntcrypto/randlib/kmode
ds/security/protocols/msv_sspi/kernel
ds/security/rsa32k
ds/security/common/cryptdll/kmode
drivers/ksfilter/ks/guids/sdk
ds/security/rsa32
base/boot/bootvid/daytona
base/fs/cdfs
base/boot/efi/daytona
base/boot/lib/daytona
base/fs/fastfat/mp
base/boot/bldr/daytona
base/boot/setup/daytona
base/fs/efs
base/boot/tftplib
base/ntos/config/boot
drivers/filters/mountmgr
drivers/wmilib
drivers/wdm/usb/usbd
drivers/ksfilter/ksdrmhlp
drivers/wdm/input/hidusb
drivers/wdm/usb/driver/hub.pnp/hub
drivers/raspi/efifb
ds/security/protocols/kerberos/idl
base/fs/utils/ulib/src/usa
drivers/wdm/input/hidparse
drivers/wdm/input/hidclass
drivers/storage/classpnp
drivers/storage/disk
drivers/storage/partmgr
drivers/storage/newft
drivers/storage/scsiport
drivers/input/kbdclass
drivers/input/mouclass
base/busdrv/pci
base/fs/lfs/mp
base/fs/ntfs/mp
base/ntsetup/complnce/kernel
base/ntsetup/textmode/spddlang/sbcs
ds/security/protocols/kerberos/kernel
ds/security/base/lsa/security/driver
drivers/video/ms/port
drivers/input/hidport/kbdhid
drivers/input/hidport/mouhid
drivers/raspi/pixpnvme
drivers/raspi/symc810
drivers/raspi/pixpahci
drivers/wdm/usb/hcd/usb2lib
base/ntsetup/textmode/kernel/daytona
drivers/wdm/usb/hcd/usbport
drivers/wdm/usb/hcd/miniport/usbehci
drivers/wdm/usb/hcd/miniport/usbuhci
drivers/wdm/usb/hcd/miniport/usbohci
base/fs/utils/ntlib/src/usa
base/wmi/ntdll
base/ntos/rtl/user
base/ntdll/daytona
windows/core/ntuser/kbd/kbdus/daytona
base/urtl
base/ntsetup/textmode/user
base/fs/utils/autofmt/usa
base/fs/utils/autochk/daytona
END
[ -z "${1:-}" ] || { echo "$n built; failed:${bad:- none}"; [ -z "$bad" ]; exit; }
bash scripts/build/kernel.sh riscv64 mp ${KLIBS-all} || bad="$bad kernel"
(cd "$W/build" && PIXP_ARCH=riscv64 bash make-xpsetupldr.sh && PIXP_ARCH=riscv64 bash make-xposloader.sh) > "$PIXP_LOGS/build/riscv64/setupldr.out" 2>&1 || bad="$bad setupldr"
echo "failed:${bad:- none}"; [ -z "$bad" ]
