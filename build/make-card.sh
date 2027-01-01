#!/usr/bin/env bash
# The card script: build/make-card.sh --platform NAME [options]
#
# Makes the setup card of a platform (build/platforms/NAME.conf) from what its build tree holds: one FAT32
# partition with what the board starts from (the Pi's GPU firmware, config.txt, the ARC firmware of the port),
# the tag files of the Windows XP CD, and the setup source in the directory of the platform (\arm, \arm64), as
# \i386 on a PC's CD, every file expanded. Both platforms are put together the same way, from lists:
#
#   1. what the board starts from, and the loaders
#   2. the setup INFs and the hive of text setup (build stage "lists")
#   3. the data files of the XP CD (pixp-build/xpcd/files: INFs, fonts, help; never its code)
#   4. the images the build made that setup copies: by TXTSETUP.SIF for text setup, by the INFs of the optional
#      components for GUI setup, and the language images (tools/xpsetupfiles.pl); one with unresolved names is
#      left out and named
#   5. the driver cabinet, the side by side assemblies, the x86 files for x86 programs, the wireless firmware,
#      the INFs of the port's own devices, the Japanese IME, the bundled programs
#   6. the answer file (with the product key of whoever builds, never printed), TXTSETUP.SIF without what the
#      source lacks, the signed catalogs
#   7. the image: partition table, the volume sized to its files
# and then compared with the manifest (build/manifest/files.tsv): a card that is not what the manifest says is
# not handed out.
#
#   --out FILE        a copy of the card image at FILE (the image itself is CARD_IMAGE of the platform)
#   --unattended      a card that asks nothing: a test card for the emulators (arm64; the 32-bit rig answers
#                     the wizard itself)
#   --firewall        the Internet Connection Firewall on for every network connection of the installed system
#                     (off without it; the lines are in winnt.sif either way, as a comment that can be taken out)
#   --disk-mb N       the image made N MB long, the partition as its files need (arm64: room for text setup to
#                     make the Windows partition after it, in an emulator)
#   --strip-key       the copy at FILE has no product key (tools/strip-product-key.sh). Needs --out
#   --no-verify       do not compare the card with the manifest afterwards
#   --keep-source     leave the files put together in card-src of the build tree (to look at what went on the card)
# "build/pixp.sh --platform NAME card" is this script with --no-verify (its "verify" stage follows).
#
# Until 2026-12-25 each platform had a script of its own (build/make-xpsetupcard.sh; tools/a64txt/mkdisk.sh with
# tools/pi4/mksetupcard.sh), and the ARM64 one copied newer images over a source directory a test rig had made
# weeks before. What differs between the platforms is in the "case $P" lines here and nowhere else.
set -uo pipefail
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../scripts/common.sh"
P=; OUT=; UNATTENDED=0; STRIP=0; VERIFY=1; DISK_MB=; KEEP=0; FIREWALL=0
while [ $# -gt 0 ]; do
    case $1 in
    --platform|-p) P=${2:-}; shift 2 ;;
    --platform=*) P=${1#*=}; shift ;;
    --out) OUT=${2:-}; shift 2 ;;
    --unattended) UNATTENDED=1; shift ;;
    --firewall) FIREWALL=1; shift ;;
    --disk-mb) DISK_MB=${2:-}; shift 2 ;;
    --strip-key) STRIP=1; shift ;;
    --no-verify) VERIFY=0; shift ;;
    --keep-source) KEEP=1; shift ;;
    -h|--help) sed -n '2,36p' "$0"; exit 0 ;;
    *) echo "make-card: no option $1"; exit 2 ;;
    esac
done
[ -n "$P" ] && [ -f "$PIXP_REPO/build/platforms/$P.conf" ] || { echo "make-card: --platform NAME, one of: $(ls "$PIXP_REPO/build/platforms" | sed -n 's/\.conf$//p' | tr '\n' ' ')"; exit 2; }
[ $STRIP = 0 ] || [ -n "$OUT" ] || { echo "make-card: --strip-key needs --out FILE (the platform's own image keeps its key)"; exit 2; }
. "$PIXP_REPO/build/platforms/$P.conf"
R=$PIXP_REPO; B=$PIXP_BUILD
O=$OBJ/xp; I=$O/image; X=$B/XPSP1; D=$B/xpcd; IMG=$CARD_IMAGE
O32=$B/work/RASPI/obj/xp        # (the 32-bit tree: the hive of text setup and the signing keys are made there)
LOGD=$PIXP_LOGS/pixp/$P; mkdir -p "$LOGD"; LOG=$LOGD/make-card-$(date +%Y%m%d-%H%M%S).log
say() { echo "$*" | tee -a "$LOG"; }
note() { echo "   $*" | tee -a "$LOG"; }
die() { echo "make-card: $*" | tee -a "$LOG"; exit 1; }
lc() { tr A-Z a-z; }

say ">> make-card: $P ($TITLE)$([ $UNATTENDED = 1 ] && echo ', unattended')"
pixp_sync "$PIXP_ARCH" || die "the build tree could not be brought up to date"

# ---------------------------------------------------------------------------------- what differs, by platform
case $P in
arm)
    [ $UNATTENDED = 0 ] || die "the 32-bit card has no unattended form with a key (its test rig answers the wizard, scripts/hardware/arm32)"
    LABEL=XPSETUP
    ARCFW=$OBJ/arcfw.bin
    # (the device trees of the BCM2711 boards since 2026-12-26: the card stayed at the GPU firmware's rainbow on
    # a Pi 400 (the user), as the ARM64 card did on a Pi 4 until it had them. The firmware and the loaders
    # of this port read none; config.txt keeps the tree away from them, device_tree_address)
    PIFILES="bootcode.bin start.elf fixup.dat bcm2709-rpi-2-b.dtb start4.elf fixup4.dat bcm2711-rpi-4-b.dtb bcm2711-rpi-400.dtb bcm2711-rpi-cm4.dtb"; PIOPTIONAL=
    SETUPLDR=$I/SETUPLDR; SETUPLDR_AS=setupldr; OSLOADER=$I/OSLOADER.EXE; OSLOADER_AS=osloader.exe
    KERNEL_UP=$O/kernel/up/ntoskrnl.exe; KERNEL_MP=$O/kernel/mp/ntkrnlmp.exe
    NEED="ntdll.dll setupdd.sys spddlang.sys hal.dll kdcom.dll bootvid.dll bcmemmc.sys scsiport.sys classpnp.sys
          disk.sys partmgr.sys ftdisk.sys mountmgr.sys fastfat.sys wmilib.sys bcmvideo.sys videoprt.sys kbdus.dll"
    WANT="kbdclass.sys mouclass.sys bcmusb.sys"
    ALWAYS=
    X86SYS=$O/x86sys
    EXTRA=${EXTRA-$B/nt4apps/disk}
    REPORT=$D/report
    ;;
arm64)
    LABEL=PIXP64
    ARCFW=$OBJ/arcfw64.bin
    PIFILES="start4.elf fixup4.dat bcm2711-rpi-4-b.dtb bcm2711-rpi-400.dtb bcm2711-rpi-cm4.dtb bcm2712-rpi-5-b.dtb bcm2712-d-rpi-5-b.dtb bcm2712d0-rpi-5-b.dtb overlays/bcm2712d0.dtbo"
    PIOPTIONAL="bootcode.bin start.elf fixup.dat bcm2710-rpi-3-b.dtb bcm2710-rpi-3-b-plus.dtb bcm2710-rpi-3-a-plus.dtb bcm2710-rpi-zero-2-w.dtb bcm2710-rpi-zero-2.dtb bcm2710-rpi-cm3.dtb"
    SETUPLDR=$I/setupldr.efi; SETUPLDR_AS=setupldr.efi; OSLOADER=$I/osloader.efi; OSLOADER_AS=osloader.efi
    # (every machine of this port has more than one processor: the multiprocessor kernel under both names)
    KERNEL_MP=$O/kernel/mp/ntkrnlmp.exe; KERNEL_UP=$KERNEL_MP
    NEED="ntdll.dll setupdd.sys spddlang.sys hal.dll kdcom.dll bootvid.dll"
    WANT=
    # (images no list of setup names, which the port's own INFs and its setup pass take from the source: the
    # drivers of the virtual machines, the camera tools, the x86 side)
    ALWAYS="pixpnvme.sys pixpahci.sys pixphda.sys pixpuvc.sys pixphgfs.sys pixphgnp.dll pixpvmt.exe camtest.exe camset.exe usbuhci.sys
            e100bex.sys pixpe1k.sys hccoin.dll bcmusb.sys bcmemmc.sys xpsp1res.dll mpgcodec.ax spcmdcon.sys ssflwbox.scr
            cscript.exe wscript.exe scrrun.dll wshom.ocx scrobj.dll xmllite.dll wow64.dll wow64win.dll a32setup.exe a32asms.exe"
    X86SYS=$B/work86/RASPI/obj/xp/x86sys
    EXTRA=${EXTRA64-/run/media/dani/BigDisk/pixp-apps64/disk}
    REPORT=$D/report-$P
    ;;
*) die "no card is described for the platform $P (the case at the head of build/make-card.sh)" ;;
esac

# --------------------------------------------------------------------------------------------------- the inputs
for f in "$ARCFW" "$SETUPLDR" "$I/usetup.exe" "$KERNEL_MP" "$O/setup/txtsetup.sif" "$O/setup/layout.inf" "$O/setup/syssetup.inf" \
         "$O32/hives/SETUPREG.HIV" "$D/files/drvindex.inf" "$D/list/cdfiles.txt"; do
    [ -f "$f" ] || die "no $f"
done
for f in $NEED; do [ -f "$I/$f" ] || die "no obj/xp/image/$f"; done
for f in $PIFILES; do [ -f "$R/sdcard/firmware/$f" ] || die "no sdcard/firmware/$f"; done
C=${XPSETUP:-$D/setup}
for f in EULA.TXT SETUPP.INI WIN51IP WIN51IP.SP1; do [ -f "$C/$f" ] || die "no $C/$f (7z e of the CD's ISO)"; done
[ -f "$R/GPL-COMPONENTS.txt" ] && [ -f "$R/licenses/GPL-2.0.txt" ] || die "no GPL-COMPONENTS.txt and licenses/ in the repository: a card is not made without them"

# the modules of the Terminal Services stack signed, as XP's post build leaves them (tscert.cmd): a module
# linked again since the last card has lost its signature, and Remote Desktop does not listen without
(cd "$B/work/RASPI/build" && TSCERT_DIR="$I" bash make-xptscert.sh) 2>&1 | grep -v "signed already" | sed 's/^/   /' | tee -a "$LOG"
# (by the status of make-xptscert.sh itself: the grep ends with 1 when every module was signed already)
[ ${PIPESTATUS[0]} -eq 0 ] || { echo "make-card: a module of Terminal Services was not signed (make-xptscert.sh): Remote Desktop would not listen. No card." | tee -a "$LOG"; exit 1; }

# what setup copies, by the lists of this platform's TXTSETUP.SIF (for arm, build/make-xpcddata.sh has just made
# them, with the data files of the CD they name; for the others here, from the data files already expanded)
if [ "$REPORT" != "$D/report" ]; then
    mkdir -p "$REPORT"
    perl "$R/tools/xpsetupfiles.pl" "$O/setup/txtsetup.sif" "$I" "$D/list/cdfiles.txt" "$REPORT" "$D/raw" >> "$LOG" 2>&1 || die "tools/xpsetupfiles.pl failed ($LOG)"
fi
[ -s "$REPORT/built.txt" ] || die "no $REPORT/built.txt (build stage lists)"

# (the files of the card are put together in the build tree, beside obj: obj itself may belong to the user the
# compilers' container runs as. PIXP_CARD_TMP of build/local.conf names another place, for a tree on a small disk)
# (one card of a platform at a time, and none while a component of it is built: the lock of build/pixp.sh)
if [ -z "${PIXP_LOCKED:-}" ]; then
    exec 9> "$MIRROR/.pixp.lock"; flock -n 9 || die "a build or another card works on $P ($MIRROR/.pixp.lock)"
    export PIXP_LOCKED=1
fi
T=${PIXP_CARD_TMP:-$MIRROR}/card-src-$P; rm -rf "$T" "$T".*; mkdir -p "$T" || die "no place to put the card together ($T)"
[ $KEEP = 1 ] || trap 'rm -rf "$T" "$T".*' EXIT
# Every copy onto the card is looked at: one that fails is said, and no image is made of what there is then
# (section 7). Most of the copies below had no test, and a disk that filled up half way gave a card with empty
# or cut files, which "verify" passes, since it goes by names.
cp() { command cp "$@" || { echo "make-card: a copy failed: cp $*" | tee -a "$LOG" >&2; : > "$T.copyfailed"; return 1; }; }
S=$T/$SRCDIR; mkdir -p "$S/system32"

# ------------------------------------------------------------------------ 1. what the board starts from; loaders
F=$R/sdcard/firmware
for f in $PIFILES; do mkdir -p "$T/$(dirname "$f")"; cp "$F/$f" "$T/$f" || die "sdcard/firmware/$f not copied"; done
for f in $PIOPTIONAL; do if [ -f "$F/$f" ]; then cp "$F/$f" "$T/$f"; else note "no sdcard/firmware/$f (not on the card)"; fi; done
cp "$ARCFW" "$T/" || exit 1
# (the same firmware as an ELF file, where the build makes one: what QEMU takes with -kernel, since its Pi
# machines do not run the Pi's own start from the card)
[ ! -f "${ARCFW%.bin}.elf" ] || cp "${ARCFW%.bin}.elf" "$T/" || exit 1
# (FWLOG.TXT: the file fw_log=1 of config.txt has the firmware write its start-up lines into, in place)
head -c 32768 /dev/zero | tr '\0' ' ' > "$T/fwlog.txt"
case $P in
# (config.txt: one template for both cards, sdcard/config.txt; a line of one card alone begins @32: or @64:)
arm)   sed -e '/^@64:/d' -e 's/^@32://' "$R/sdcard/config.txt" > "$T/config.txt" ;;
arm64) sed -e '/^@32:/d' -e 's/^@64://' "$R/sdcard/config.txt" > "$T/config.txt"
       grep -q '^arm_64bit=1' "$T/config.txt" && grep -q '^kernel=arcfw64.bin' "$T/config.txt" || die "config.txt not made 64-bit"
       # (the program the firmware starts: the setup loader, where the firmware of any machine looks for one)
       mkdir -p "$T/EFI/BOOT"; cp "$SETUPLDR" "$T/EFI/BOOT/BOOTAA64.EFI" || exit 1 ;;
esac
cp "$C/WIN51IP" "$T/win51ip"; cp "$C/WIN51IP.SP1" "$T/win51ip.sp1"
cp "$SETUPLDR" "$S/$SETUPLDR_AS" || exit 1
# (the loader of the installed system, which setup copies to the system partition: [SystemPartitionFiles])
if [ -f "$OSLOADER" ]; then cp "$OSLOADER" "$S/$OSLOADER_AS"; else note "not on the card yet: $OSLOADER_AS"; fi

# -------------------------------------------------------------------------- 2. the setup INFs, the hive, kernels
for f in "$O"/setup/*; do
    [ -f "$f" ] || continue
    case $(basename "$f" | lc) in *winnt*) continue ;; esac
    cp "$f" "$S/$(basename "$f" | lc)" || exit 1
done
cp "$O32/hives/SETUPREG.HIV" "$S/setupreg.hiv" || exit 1
# (what text setup of this platform has in its registry beside the 32-bit port's: its own boot drivers)
[ ! -f "$R/drivers/inf/$INFDIR/setupreg.reg" ] || [ "$P" = arm ] ||
    hivexregedit --merge --prefix 'HKEY_LOCAL_MACHINE\SYSTEM' "$S/setupreg.hiv" "$R/drivers/inf/$INFDIR/setupreg.reg" || die "drivers/inf/$INFDIR/setupreg.reg not merged (hivexregedit)"
cp "$C/EULA.TXT" "$S/eula.txt"; cp "$C/SETUPP.INI" "$S/setupp.ini"
# (the setup loader loads the multiprocessor kernel, ntkrnlmp.exe, always, and text setup installs it as
# ntoskrnl.exe where it counts more than one processor)
[ -f "$KERNEL_UP" ] || KERNEL_UP=$KERNEL_MP
cp "$KERNEL_UP" "$S/ntoskrnl.exe"; cp "$KERNEL_MP" "$S/ntkrnlmp.exe"
for f in $NEED; do cp "$I/$f" "$S/" || exit 1; done
for f in $WANT; do if [ -f "$I/$f" ]; then cp "$I/$f" "$S/"; else note "not on the card yet: $f"; fi; done
N=$X/base/win32/winnls/data
cp "$N/codepage/ansi/c_1252.nls" "$N/codepage/oem/c_437.nls" "$N/other/l_intl.nls" "$X/windows/core/ntgdi/fonts/vgaoem.fon" "$S/" || die "the NLS tables and the OEM font of the XP tree not copied"
# (\SRCDIR\system32, where the kernel starts its first process: text setup, as smss.exe, with ntdll.dll)
cp "$I/usetup.exe" "$S/system32/smss.exe"; cp "$I/ntdll.dll" "$S/system32/"

# ----------------------------------------------------------------------------- 3. the data files of the XP CD
cp --update=none "$D"/files/* "$S/" || die "the data files of the CD were not copied (disk full? PIXP_CARD_TMP)"
# (left out by the owner: Windows Update, 2026-11-22; NetWare and the camera of the Toshiba Tecra, 2026-12-11.
# layout.inf has setup copy none of it; these are their data files)
rm -f "$S"/au.inf "$S"/wuau.adm "$S"/wuauhelp.chm "$S"/wuaucpl.cpl.manifest \
      "$S"/nwdoc.hlp "$S"/nwdoc.cnt "$S"/nwdocw.chm "$S"/nwdoc.chm "$S"/tsbvcap.inf "$S"/nwc.cpl.manifest
# (a data file the port builds itself goes before the one of the CD: what a component placed in obj/xp/image as
# its MISCFILES, by the record of who placed each, obj/xp/cache/owner. Images go by the lists below)
m=0
for f in "$D"/files/*; do
    b=$(basename "$f" | lc); [ -s "$O/cache/owner/$b" ] || continue
    e=$(ls "$I" | grep -ixF "$b" | head -1); [ -n "$e" ] || continue
    case $b in *.dll|*.exe|*.sys|*.ocx|*.cpl|*.ax|*.drv|*.ime|*.scr|*.tsp|*.acm) continue ;; esac
    cmp -s "$f" "$I/$e" || { cp "$I/$e" "$S/$b"; m=$((m + 1)); }
done
note "$(ls "$D/files" | wc -l) data files of the CD, $m of them the port's own in their place"
# (files that are not of this CD: canyon.mid of NT 4, the help of the Terminal Services panels, build/make-ws03help.sh)
for f in "$D"/extra/*; do [ ! -f "$f" ] || cp "$f" "$S/$(basename "$f" | lc)"; done
# (the type libraries of OLE Automation itself: files of the CD its lists have under code; without stdole2.tlb
# no type library that names IDispatch loads its references)
for f in stdole2.tlb stdole32.tlb; do if [ -f "$D/code/files/$f" ]; then cp "$D/code/files/$f" "$S/$f"; else note "not on the card: $f"; fi; done

# ------------------------------------------------------------------------- 4. the images the build made
take() {    # LISTFILE: "name<TAB>dir<TAB>target<TAB>source" lines; the count of those put on the card
    local name dir tgt src b k=0
    while IFS=$'\t' read -r name dir tgt src; do
        b=$(basename "$src")
        if [ -s "$I/${b%.*}.unresolved" ]; then [ -z "${2:-}" ] || note "not on the card (unresolved names): $name"; continue; fi
        [ -f "$S/$(echo "$name" | lc)" ] || cp "$src" "$S/$(echo "$name" | lc)"; k=$((k + 1))
    done < "$1"
    echo $k
}
k=$(take "$REPORT/built.txt" say); note "$k built images that text setup copies"
if [ -s "$REPORT/gui.txt" ]; then g=$(take "$REPORT/gui.txt"); note "$g built images of the optional components, which GUI setup copies"; fi
# (the images of the languages, I386\LANG of the CD, which intl.inf copies when a language group is installed:
# no list of text setup names them, so by the names of the code files of that directory, those the port
# builds. A compressed name, IMEKR61.IM_, is the name of the image less its last letter)
l=0
for c in $(grep -i "^I386/LANG/" "$D/list/cdfiles.txt" | cut -f1 | sed "s|.*/||" | grep -iE "\.(dl_|ex_|sy_|ax_|im_|dll|exe|ime|sys)$" | lc); do
    case $c in *_) pat="${c%_}?" ;; *) pat=$c ;; esac
    src=$(find "$I" -maxdepth 1 -iname "$pat" \( -iname "*.dll" -o -iname "*.exe" -o -iname "*.ime" -o -iname "*.sys" -o -iname "*.ax" \) | head -1)
    [ -n "$src" ] || continue
    b=$(basename "$src"); if [ -s "$I/${b%.*}.unresolved" ]; then note "not on the card (unresolved names): $b"; continue; fi
    n=$(echo "$b" | lc); [ -f "$S/$n" ] || cp "$src" "$S/$n"; l=$((l + 1))
done
note "$l built images of the languages (I386\\LANG)"
for f in $ALWAYS; do [ ! -f "$I/$f" ] || [ -s "$I/${f%.*}.unresolved" ] || cp "$I/$f" "$S/$f"; done
# (stand-ins for what is not built yet, pixp-build/xpcd/standin: build/make-xpcddata.sh)
if [ "$P" = arm ] && [ -d "$D/standin" ]; then for f in "$D"/standin/*; do [ -f "$f" ] && [ ! -f "$S/$(basename "$f")" ] && cp "$f" "$S/"; done; fi

# ----------------------------------------------- 5. the driver cabinet, assemblies, x86 files, firmware, INFs, IME
# the driver cabinet and its index, which setup opens before it copies: the port's own, of the drivers it has
# built (the cabinets of the CD are x86 code). Without the Tecra's camera; and where the kernel is one image
# under two names, without the kernels, which text setup copies itself.
filters=(-e '/^tsbvcap\.sys/Id')
[ "$KERNEL_UP" != "$KERNEL_MP" ] || filters+=(-e '/^[[:space:]]*nt\(krnlmp\|oskrnl\)\.exe[[:space:]]*$/Id')
sed "${filters[@]}" "$D/files/drvindex.inf" > "$T.drvindex.inf"
rm -f "$S/drvindex.inf" "$S/driver.cab" "$S/sp1.cab"
perl "$R/tools/xpdrivercab.pl" "$T.drvindex.inf" "$I" "$S" >> "$LOG" 2>&1 || die "the driver cabinet was not made (tools/xpdrivercab.pl; $LOG)"
# the side by side assemblies, which the setup pass of the installed system hands to sxs.dll (build/make-xpasms.sh)
if [ -d "$O/asms" ]; then cp -r "$O/asms" "$S/asms"; else note "not on the card yet: asms (build/make-xpasms.sh)"; fi
# x86 programs: the x86 files of Windows in one cabinet, which a32setup.exe expands when setup installs the
# optional component arm32.inf, and the x86 assemblies of the CD beside the port's own
cp "$R/ported/base/arm32/setup/arm32.inf" "$S/" || exit 1
[ ! -f "$O/box64cpu/wow64cpu.dll" ] || cp "$O/box64cpu/wow64cpu.dll" "$S/wow64cpu.dll"
if [ -s "$X86SYS/x86sys.cab" ] && { [ "$P" = arm ] || [ -f "$S/wow64cpu.dll" ]; }; then
    cp "$X86SYS/x86sys.cab" "$S/"
    [ ! -d "$S/asms" ] || [ ! -d "$X86SYS/asms" ] || { rm -rf "$S/asms/x86"; cp -r "$X86SYS/asms" "$S/asms/x86"; }
    note "x86 programs: $(( $(stat -c %s "$X86SYS/x86sys.cab") / 1048576 )) MB of x86 files"
else
    note "not on the card yet: the x86 files (build/make-arm32x86.sh, build/make-wow64x86.sh); x86 programs will not start"
fi
# the firmware, NVRAM and regulatory files of the Pi's wireless chips, which bcmwlan.sys reads: files of the chip
# maker, not in this repository (WLANFW; by default those of the NT 4.0 port)
WLANFW=${WLANFW-$B/pint-system32/Drivers/BCMWLAN}
if [ -n "$WLANFW" ] && [ -d "$WLANFW" ]; then for f in "$WLANFW"/*; do cp "$f" "$S/$(basename "$f" | lc)"; done; note "with the wireless firmware of $WLANFW"; else note "not on the card: the wireless firmware (WLANFW=)"; fi
# the INFs of the port's own devices: for arm those of drivers/inf; the others have theirs among the setup INFs
[ "$P" != arm ] || cp "$R"/drivers/inf/*.inf "$S/"
# the developer test root (sdk/driversign), which the layout names as pixpdev.cer: without the file GUI setup
# stops at "Files Needed"
if grep -qi "^pixpdev.cer " "$S/layout.inf"; then cp "$R/sdk/driversign/keys/pixp-dev-root.cer" "$S/pixpdev.cer" || die "no sdk/driversign/keys/pixp-dev-root.cer"; fi
# PiBGInfo for this processor, where the clone of nt4ports has its recipe
if [ "$P" = arm64 ]; then
    if [ -n "${NT4PORTS:-}" ] && [ -x "$NT4PORTS/pibginfo/arm64/build.sh" ] && PIXPSP1="$R" "$NT4PORTS/pibginfo/arm64/build.sh" "$T.pibginfo" > "$LOGD/pibginfo.log" 2>&1; then
        cp "$T.pibginfo/pibginfo.exe" "$T.pibginfo/pibginfo.ini" "$S/"
    else
        note "not on the card: PiBGInfo (NT4PORTS of build/local.conf, or $LOGD/pibginfo.log)"
    fi
    rm -rf "$T.pibginfo"
fi
# the Japanese IME of the port, MZ-IME (GPL 3; build/make-mzimeja.sh), with its dictionaries and its licence
MZ=$(readlink -f "$B/mzimeja" 2>/dev/null)
if [ -f "$I/mzimeja.ime" ] && [ -f "$I/imepad.exe" ] && [ ! -s "$I/mzimeja.unresolved" ] && [ -n "$MZ" ] && [ -f "$MZ/res/basic.dic" ]; then
    cp "$I/mzimeja.ime" "$I/imepad.exe" "$S/"
    for f in basic.dic name.dic postal.dat kanji.dat radical.dat; do cp "$MZ/res/$f" "$S/"; done
    { printf 'MZ-IME Japanese Input (mzimeja), by Katayama Hirofumi MZ: https://github.com/katahiromz/mzimeja\r\nBuilt for this system from its source at commit %s, unchanged, by build/make-mzimeja.sh of the port.\r\n\r\n' "$(git -C "$MZ" rev-parse HEAD 2>/dev/null)"; cat "$MZ/LICENSE.txt"; } > "$S/mzimeja.txt"
    perl "$R/tools/xpintl.pl" "$S/intl.inf" "$R/build/intl-nosource.lst" "$S" 2>&1 | sed 's/^/   intl.inf: /' | tee -a "$LOG"
else
    note "not on the card: the Japanese IME (build/make-mzimeja.sh; pixp-build/mzimeja), intl.inf as XP's"
fi
# the firewall service as the PiXP Firewall needs it installed: started with the system, with the defaults of
# the policy (tools/xpnetfw.pl)
if [ -f "$S/netrass.inf" ]; then
    perl "$R/tools/xpnetfw.pl" "$S/netrass.inf" 2>&1 | sed 's/^/   netrass.inf: /' | tee -a "$LOG"
else
    note "not on the card: netrass.inf, the firewall service is not set up for the PiXP Firewall"
fi
# the bundled programs (apps/, build/get-apps.sh): on the card beside the setup source, with the INF that makes
# their entries in the Start menu, which GUI setup installs
if [ -n "$EXTRA" ] && [ -d "$EXTRA" ]; then
    [ "$P" != arm ] || [ ! -d "$EXTRA/../release" ] || NT4APPS="$EXTRA/.." CHECK=1 bash "$R/build/get-apps.sh" arm32 >> "$LOG" 2>&1 || true
    cp -r "$EXTRA"/. "$T/" || exit 1
    # (and, on the 32-bit card, the programs built from source for it with the kit of the ARM64 port, which
    # writes them to a tree of its own, disk32: WinCDEmu. Until 2026-12-26 nothing took that tree, and the
    # 32-bit card had no WinCDEmu though it was built. MENU: both trees as one, for the Start menu)
    MENU=$EXTRA; EXTRA32=${EXTRA32-${APPS64:-/run/media/dani/BigDisk/pixp-apps64}/disk32}
    if [ "$P" = arm ] && [ -n "$EXTRA32" ] && [ -d "$EXTRA32" ]; then
        cp -r "$EXTRA32"/. "$T/" || exit 1
        MENU=$T.menu; rm -rf "$MENU"; mkdir -p "$MENU"; cp -rs "$EXTRA"/. "$MENU/" && cp -rs "$EXTRA32"/. "$MENU/" || die "the two trees of programs were not joined"
        note "with $(ls "$EXTRA32/NT4APPS/APPS" 2>/dev/null | tr '\n' ' ')of $EXTRA32"
    fi
    # (the icons of the entries of programs that carry none, beside those programs: build/startmenu.tsv)
    awk -F'\t' '!/^#/ && $5 != "" { print $1 "\t" $5 }' "$R/build/startmenu.tsv" | while IFS=$'\t' read -r prog icon; do
        d=$(cd "$T" && find . -ipath "./$(dirname "$prog")" -type d | head -1)
        [ -z "$d" ] || cp "$R/apps/icons/$icon" "$T/$d/$icon" || die "apps/icons/$icon not copied"
    done
    note "with $(ls "$EXTRA" | tr '\n' ' ')of $EXTRA"
    rm -rf "$T.oem"; mkdir -p "$T.oem"
    perl "$R/tools/xpstartmenu.pl" "$MENU" "$T.oem" >> "$LOG" 2>&1 || die "tools/xpstartmenu.pl failed ($LOG)"
    [ "$MENU" = "$EXTRA" ] || rm -rf "$MENU"
    # (the 32-bit card keeps what xpstartmenu.pl makes in \arm\$OEM$ too, where the setup pass of the port,
    # PIXPSETUP=1, reads it)
    [ "$P" != arm ] || { mkdir -p "$S/\$OEM\$"; cp -r "$T.oem"/. "$S/\$OEM\$/"; }
    if [ -f "$T.oem/pintapps.inf" ] && [ "${PIXPSETUP:-0}" != 1 ]; then
        cp "$T.oem/pintapps.inf" "$S/pintapps.inf"
        PINTAPPS=1
    fi
    rm -rf "$T.oem"
else
    EXTRA=; note "without the bundled programs (no $EXTRA)"
fi

# ---------------------------------------------- 6. the answer file, TXTSETUP.SIF, the INFs made ready, catalogs
# The answer file, which the setup loader loads from where it was started. Attended: every page of the wizard
# is shown but the Product Key page, when the builder's key is in it (syssetup takes a key the answer file has
# and pidgen checks it as one typed). Unsigned drivers are installed without a question: the files of the card
# are in its own catalogs, a driver of the port added later is not.
if [ $UNATTENDED = 1 ]; then
    printf '[Data]\r\nMsDosInitiated = "0"\r\nAutoPartition = 1\r\nUnattendedInstall = "Yes"\r\n\r\n[Unattended]\r\nUnattendMode = FullUnattended\r\nOemSkipEula = Yes\r\nOemPreinstall = No\r\nTargetPath = \\WINDOWS\r\nFileSystem = LeaveAlone\r\nDriverSigningPolicy = Ignore\r\n\r\n[GuiUnattended]\r\nAdminPassword = *\r\nOEMSkipRegional = 1\r\nOemSkipWelcome = 1\r\nTimeZone = 4\r\n\r\n[SetupParams]\r\nDriverSigningPolicy = Ignore\r\n\r\n[UserData]\r\nFullName = "User"\r\nOrgName = "PiXP"\r\nComputerName = PIXP64\r\n' > "$S/winnt.sif"
else
    printf '[Data]\r\nMsDosInitiated = "0"\r\n\r\n[SetupParams]\r\nDriverSigningPolicy = Ignore\r\n\r\n[UserData]\r\n' > "$S/winnt.sif"
fi
KEYFILE=${PRODUCTKEY_FILE:-$B/productkey.txt}
if [ -f "$KEYFILE" ]; then
    PK=$(tr -d ' \t\r\n' < "$KEYFILE" | tr a-z A-Z)
    [[ $PK =~ ^[A-Z0-9]{5}(-[A-Z0-9]{5}){4}$ ]] || die "$KEYFILE does not hold a key of the form XXXXX-XXXXX-XXXXX-XXXXX-XXXXX"
    printf 'ProductKey = "%s"\r\n' "$PK" >> "$S/winnt.sif"
    unset PK
    note "with the product key of $KEYFILE (in \\$SRCDIR\\winnt.sif: the wizard does not ask for it)"
else
    note "no product key (no $KEYFILE): setup asks for it"
fi
# XP's own firewall: off, as in SP1, unless the answer file says so (netsetup, net\config\shell\netsetup\icsupgrd.cpp,
# which reads this section on an attended install too)
c=';'; [ $FIREWALL = 0 ] || { c=; note "the Internet Connection Firewall is on for all network connections (winnt.sif, [Homenet])"; }
printf '\r\n; The Internet Connection Firewall for all network connections: it is on with the next two lines, off without them.\r\n%s[Homenet]\r\n%sInternetConnectionFirewall = *\r\n' "$c" "$c" >> "$S/winnt.sif"
# TXTSETUP.SIF as the card has it: a file the source lacks is marked not to be copied, and listed
rm -f "$S/txtsetup.sif"
perl "$R/tools/xpsetupgaps.pl" "$O/setup/txtsetup.sif" "$S" "$D/report/code-components2.txt" "$S/txtsetup.sif" "$MIRROR/SETUP-GAPS.txt" 2>&1 | sed 's/^/   /' | tee -a "$LOG"
[ -s "$S/txtsetup.sif" ] || die "tools/xpsetupgaps.pl wrote no TXTSETUP.SIF"
if [ -n "${PINTAPPS:-}" ]; then
    grep -qi "^raspinet.inf *=" "$S/layout.inf" && grep -qi "^raspinet.inf *=" "$S/txtsetup.sif" && grep -q "^\[Infs.Always\]" "$S/syssetup.inf" ||
        die "no place for pintapps.inf in layout.inf, txtsetup.sif or syssetup.inf"
    sed -i "0,/^raspinet.inf *=.*/s//&\npintapps.inf = 1,,,,,,,20,0,0\r/" "$S/layout.inf" "$S/txtsetup.sif"
    sed -i "0,/^\[Infs.Always\]\r\?$/s//&\npintapps.inf,SetupInstall\r/" "$S/syssetup.inf"
    grep -q "^pintapps.inf" "$S/txtsetup.sif" && grep -q "^pintapps.inf,SetupInstall" "$S/syssetup.inf" || die "pintapps.inf not entered"
    note "pintapps.inf: installed by GUI setup ([Infs.Always])"
fi
# wdmaudio.inf without the two software devices no tree has the source of (aec.sys, the kernel dmusic.sys); the
# CD's INFs that name their source disks for x86 alone get them for this processor
perl "$R/tools/xpwdmaudio.pl" "$S/wdmaudio.inf" "$S/WDMAUDIO.INF" 2>/dev/null | sed "s/^/   /" | tee -a "$LOG"
XPINF_ARCH=$P perl "$R/tools/xpinfarm.pl" "$S"/*.inf "$S"/*.INF >> "$LOG" 2>&1 || true
(ls "$S"; 7z l "$S/driver.cab" 2>/dev/null | awk 'NR>15 && $NF ~ /\./ {print $NF}') > "$T.names" 2>/dev/null
XPINF_ARCH=$P perl "$R/tools/xpinfaudit.pl" "$S" "$T.names" -v > "$MIRROR/INF-AUDIT.txt" 2>/dev/null && grep -E "^[0-9]+ (INFs|files that)" "$MIRROR/INF-AUDIT.txt" | sed "s/^/   INF audit: /" | tee -a "$LOG"
(ls "$S"; sed -n "/^\[driver\]/,/^\[/p" "$S/drvindex.inf" 2>/dev/null | tr -d "\r" | grep -v "^\[") | grep . | lc | sort -u > "$MIRROR/card-files.txt"
# (the list of the card's files, which build/make-xpsfclist.sh makes the list of protected files of)
[ ! -w "$O" ] || cp "$MIRROR/card-files.txt" "$O/card-files.txt"

# The catalogs: setup counts a file signed when a catalog it installed has the file's hash and the catalog is
# signed by a certificate that chains to a root it trusts. The root is the port's test root, sign/ of the
# repository (its keys are public, on purpose: anyone may sign for a card they build), kept in the 32-bit tree.
K=$O32/sign
if [ -s "$R/sign/signer.key" ] && [ -s "$R/sign/signer.cer" ] && [ -s "$R/sign/testroot.cer" ] && ! cmp -s "$R/sign/signer.key" "$K/signer.key"; then
    mkdir -p "$K"; cp "$R/sign/testroot.cer" "$R/sign/signer.cer" "$R/sign/signer.key" "$K/" || exit 1
    [ ! -s "$R/sign/testroot.key" ] || cp "$R/sign/testroot.key" "$K/"
    note "the test root and its signer of the repository (sign/)"
fi
[ -s "$K/signer.key" ] && [ -s "$K/signer.cer" ] && [ -s "$K/testroot.cer" ] || die "no signing keys in $K (sign/ of the repository holds them)"
cp "$K/testroot.cer" "$S/" || exit 1
CAT="perl $R/tools/xpmakecat.pl -osattr 2:5.1 -sign $K/signer.key $K/signer.cer $K/testroot.cer"
find "$S" -maxdepth 1 -type f -iname "*.inf" | sort > "$T.infs"
{ find "$S" -maxdepth 1 -type f ! -iname "*.cat" ! -iname "winnt.sif"; find "$S/system32" -type f
  sed -n '/^\[driver\]/,/^\r\?$/p' "$S/drvindex.inf" | tr -d '\r' | tail -n +2 | while read -r f; do [ -n "$f" ] && [ -f "$I/$f" ] && echo "$I/$f"; done || true
} | sort -u > "$T.files"
rm -f "$S"/nt5inf.cat "$S"/nt5.cat "$S"/ntprint.cat "$S"/nt5iis.cat "$S"/iasnt4.cat
$CAT "$S/nt5inf.cat" $(cat "$T.infs") >> "$LOG" 2>&1 && $CAT "$S/nt5.cat" $(cat "$T.files") >> "$LOG" 2>&1 || die "the catalogs were not made (tools/xpmakecat.pl; $LOG)"
smallcat() {    # CATALOG INF...: a catalog of the files of the source that the INFs name
    local c=$1 i; shift
    for i; do [ -f "$S/$i" ] && { echo "$S/$i"; { if [ "$(head -c 2 "$S/$i" | od -An -tx1 | tr -d " ")" = fffe ]; then iconv -f UTF-16 -t UTF-8 "$S/$i"; else cat "$S/$i"; fi; } | tr -d "\r" | grep -oiE "[a-z0-9_$~-]+\.[a-z0-9_]{1,3}" | lc | sort -u | while read -r n; do [ -f "$S/$n" ] && echo "$S/$n"; done; }; done | grep -vi "\.cat$" | sort -u > "$T.small"
    [ -s "$T.small" ] || { echo "make-card: no files for $c"; return 1; }
    $CAT "$S/$c" $(cat "$T.small") >> "$LOG" 2>&1 || return 1
    note "$c: $(wc -l < "$T.small") files"
}
smallcat ntprint.cat ntprint.inf || die "ntprint.cat was not made"
smallcat nt5iis.cat iis.inf iisnts.inf || die "nt5iis.cat was not made"
find "$S" -maxdepth 1 -type f -iname "ias*" ! -iname "*.cat" | sort > "$T.small"
[ ! -s "$T.small" ] || $CAT "$S/iasnt4.cat" $(cat "$T.small") >> "$LOG" 2>&1 || die "iasnt4.cat was not made"
# (the kernel the loader loads is the one the catalog has, under both names)
openssl x509 -inform DER -in "$K/testroot.cer" -out "$T.pem" 2>/dev/null &&
    openssl smime -verify -binary -inform DER -in "$S/nt5.cat" -CAfile "$T.pem" -purpose any -out /dev/null 2>/dev/null || die "nt5.cat does not verify against the test root"
note "signed catalogs: nt5inf.cat ($(wc -l < "$T.infs") INFs), nt5.cat ($(wc -l < "$T.files") files), ntprint.cat, nt5iis.cat"
rm -f "$T.infs" "$T.files" "$T.small" "$T.names" "$T.pem"

# ------------------------------------------------------------------------- beside the setup source on the card
mkdir -p "$T/LICENSES" && sed 's/\r*$/\r/' "$R/GPL-COMPONENTS.txt" > "$T/LICENSES/GPL-COMPONENTS.txt" && cp "$R"/licenses/*.txt "$T/LICENSES/" || exit 1
# (sysprep, for whoever makes an image of an installed system to pass on, where it is built)
if [ -f "$I/sysprep.exe" ] && [ -f "$I/setupcl.exe" ] && [ ! -s "$I/sysprep.unresolved" ]; then
    mkdir -p "$T/SUPPORT/TOOLS/SYSPREP"; cp "$I/sysprep.exe" "$I/setupcl.exe" "$T/SUPPORT/TOOLS/SYSPREP/"
    [ ! -f "$I/pixpgrow.exe" ] || cp "$I/pixpgrow.exe" "$T/SUPPORT/TOOLS/SYSPREP/"
fi
# (WinCDEmu, among the bundled programs of either card: its driver gets a catalog signed with the developer
# root, and install.cmd, which runs its own setup)
W=$T/NT4APPS/APPS/WINCDEMU
if [ -f "$W/wcdsetup.exe" ] && [ -f "$W/BazisVirtualCDBus.inf" ] && [ -f "$W/$P/BazisVirtualCDBus.sys" ]; then
    bash "$R/sdk/driversign/sign-driver.sh" "$W/BazisVirtualCDBus.cat" "$W/BazisVirtualCDBus.inf" "$W/$P/BazisVirtualCDBus.sys" > /dev/null || die "the catalog of WinCDEmu was not made"
    printf '@echo off\r\nrem Installs WinCDEmu: the virtual CD drive bus, the Explorer menu and the image file types\r\nrem (wcdsetup /uninstall removes them). Run as an administrator; it takes two or three minutes.\r\necho Installing WinCDEmu ...\r\n"%%~dp0wcdsetup.exe" /install\r\nif errorlevel 1 goto failed\r\necho WinCDEmu is installed. Double-click an image file (.iso, .cue, .img, .nrg, .mds, .ccd) to mount it.\r\ngoto end\r\n:failed\r\necho WinCDEmu was not installed: error %%errorlevel%%.\r\n:end\r\npause\r\n' > "$W/install.cmd"
    note "WinCDEmu with install.cmd and a signed catalog of its driver"
fi

# ------------------------------------------------------------------------------------------- 7. the image
[ ! -e "$T.copyfailed" ] || die "copies onto the card failed (above, and $LOG): no image. A full disk? (PIXP_CARD_TMP)"
# (what is not on this card, in one line: each has its own line above)
n=$(grep -c "not on the card\|without the bundled programs\|not on the card yet" "$LOG" 2>/dev/null); [ "${n:-0}" = 0 ] || note "$n things are not on this card (the lines above that say so)"
say ">> assembling $IMG"
mkdir -p "$(dirname "$IMG")"
case $P in
arm)
    # MBR and one FAT32 partition, formatted for a card of GROW_GB (the firmware grows the volume into the card
    # at the first start, config.txt grow_volume=1) and cut to what its files take and SLACK_MB more (1024:
    # Windows warns of a full C: under 200 MB free, and a volume that was not grown must stay well clear of
    # that; with more the image passes 2 GB, which zstd --patch-from does not take, and new cards go out as
    # deltas)
    truncate -s ${GROW_GB:-32}G "$T.part"
    mkfs.vfat -F 32 -s $(( ${CLUSTER_KB:-4} * 2 )) -n $LABEL "$T.part" > /dev/null || exit 1
    (cd "$T" && mcopy -s -i "$T.part" ./* ::) || die "the files were not copied into the volume"
    SIZE_MB=${SIZE_MB:-}
    if [ -z "$SIZE_MB" ]; then
        need=$(perl "$R/tools/xpfatfit.pl" "$T.part" need) || exit 1
        SIZE_MB=$(( ((need + 2047) / 2048 + 1 + 16 + ${SLACK_MB:-1024} + 31) / 32 * 32 ))
        note "the files take $(( (need + 2047) / 2048 )) MB with the tables: an image of $SIZE_MB MB (${SLACK_MB:-1024} MB free)"
    fi
    truncate -s 0 "$IMG"; truncate -s ${SIZE_MB}M "$IMG"
    printf "label: dos\nstart=2048, type=0c, bootable\n" | sfdisk "$IMG" > /dev/null || exit 1
    perl "$R/tools/xpfatfit.pl" "$T.part" $(( SIZE_MB * 2048 - 2048 )) || exit 1
    dd if="$T.part" of="$IMG" bs=1M seek=1 count=$(( SIZE_MB - 1 )) conv=notrunc,sparse status=none || exit 1
    rm -f "$T.part"
    # (the environment of the ARC firmware, in the image: it starts the setup loader by itself)
    A="scsi(0)disk(0)rdisk(0)partition(1)"
    perl "$R/sdcard/arcenv.pl" "$IMG" "SYSTEMPARTITION=$A" "OSLOADER=$A\\$SRCDIR\\$SETUPLDR_AS" "OSLOADPARTITION=$A" \
        "OSLOADFILENAME=\\$SRCDIR" "OSLOADOPTIONS=" "LOADIDENTIFIER=Windows XP Setup" "FWSEARCHPATH=$A\\" \
        "AUTOLOAD=YES" "COUNTDOWN=1" || exit 1
    ;;
arm64)
    # MBR and one FAT32 partition as large as its files and SPARE_MB more (1224: this volume stays drive C: of
    # the installed system, which warns of a full disk under 200 MB free; 1 GB above that): text setup makes
    # the partition for Windows of the rest of the card. The firmware starts \EFI\BOOT\BOOTAA64.EFI by itself.
    kb=$(find "$T" -type f -printf '%s\n' | awk '{ n += int(($1 + 4095) / 4096) * 4 } END { print n }')
    MB=$(( kb / 1024 + kb / 1024 / 50 + 12 + ${SPARE_MB:-1224} ))
    note "$((kb / 1024)) MB of files, a partition of $MB MB"
    SECTORS=$((MB * 2048)); [ -n "$DISK_MB" ] || DISK_MB=$((MB + 2))
    [ "$DISK_MB" -ge $((MB + 2)) ] || die "--disk-mb is less than the partition and its table ($((MB + 2)))"
    rm -f "$IMG"; truncate -s ${DISK_MB}M "$IMG" || exit 1
    printf 'label: dos\nlabel-id: 0x50695854\nstart=2048, size=%s, type=c, bootable\n' $SECTORS | sfdisk -q "$IMG" >> "$LOG" 2>&1 || die "sfdisk failed ($LOG)"
    mformat -i "$IMG@@1M" -F -T $SECTORS -c 8 -h 255 -s 63 -H 2048 -v $LABEL :: && (cd "$T" && mcopy -s -i "$IMG@@1M" ./* ::) || die "the files were not copied into the volume"
    for f in ntkrnlmp.exe ntoskrnl.exe nt5.cat; do mcopy -i "$IMG@@1M" "::/$SRCDIR/$f" - | cmp -s - "$S/$f" || die "$SRCDIR/$f on the card differs from the signed source"; done
    ;;
esac
note "wrote $IMG ($(du -h "$IMG" | cut -f1) on disk, $(( $(stat -c %s "$IMG") / 1048576 )) MB as a card)"

# ------------------------------------------------------------------------ the card against the manifest; copies
if [ $VERIFY = 1 ]; then
    python3 "$R/tools/manifest.py" verify "$P" "$IMG" 2>&1 | tee -a "$LOG" | tail -6 | cut -c1-220
    [ "${PIPESTATUS[0]}" = 0 ] || { say ">> make-card: the card is not what the manifest says ($LOG)"; exit 1; }
fi
if [ -n "$OUT" ]; then
    mkdir -p "$(dirname "$OUT")"; cp --sparse=always "$IMG" "$OUT" || exit 1
    if [ $STRIP = 1 ]; then bash "$R/tools/strip-product-key.sh" "$OUT" | tee -a "$LOG" | tail -2; [ "${PIPESTATUS[0]}" = 0 ] || exit 1; fi
    note "$OUT: $(sha256sum "$OUT" | cut -c1-64)"
fi
# (what was left off for unresolved names, as one line: the lines above it scroll past in a stage's last lines)
n=$(grep -c "not on the card (unresolved names)" "$LOG")
[ "$n" = 0 ] || say "   $n files left off the card, their images have unresolved names (each in the log; gaps of the manifest)"
say ">> make-card: done (log $LOG)"
