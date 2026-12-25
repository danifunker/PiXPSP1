#!/usr/bin/env bash
# Make the setup INFs of text setup for ARM, LAYOUT.INF and TXTSETUP.SIF (and GUI setup's SYSSETUP.INF), as XP's
# mergedcomponents\setupinfs\makefile.inc makes them for its platforms: each .inx and its English
# strings (usa\*.txt) through the C preprocessor (LANGUAGE_ID 0x409), then filtered by XP's prodfilt
# (tools/make-tools.sh XPPRODFILT), layout.inf by the product (w, Professional) and then the platform,
# txtsetup.sif by the platform and then the product, and txtsetup.sif is layout.inf followed by its
# own sections. The platform of ARM is the port's letter r (prodfilt.c.ntdiff, among the 32-bit
# platforms with i), whose lines txtsetup.inx.ntdiff and layout.inx.ntdiff add: the Pi's machine,
# HAL, display, SD card, USB keyboard and mouse, the setup source in \arm, and the PC's buses, input
# and the drivers not built for ARM yet left out.
#
# Usage:  build/make-xptxtsetup.sh          # -> obj/xp/setup/layout.inf, obj/xp/setup/txtsetup.sif
#         PIXPSETUP=1 build/make-xptxtsetup.sh   # the setup pass of the port, pixpsetup, in place of GUI setup
set -uo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. ./arch.sh
W="$(cd ../.. && pwd)"

docker run --rm -e PIXPSETUP="${PIXPSETUP:-0}" -v "$W/../nt35/msvc":/opt/msvc -v "$W/../nt35":/nt35:ro -v "$W/../XPSP1":/XPSP1:ro -v "$W":/work \
    -v "$W/../nt40/private":/work/private:ro -v "$W/../nt40/public":/work/public:ro -v "$W/../XPSP1":/work/nt:ro -v "$W/../w2k":/work/w2k:ro -v "$W/../ws03":/work/ws03:ro \
    -w /work/RASPI/build --entrypoint bash tenox7/msvc-arm32 -c '
set -u
. ./msvc.sh
V=$(bash xptree.sh) || exit 1
S=$V/mergedcomponents/setupinfs L=$V/mergedcomponents/setupinfs/usa
O=/work/RASPI/obj/xp/setup T=/tmp/xptxt
rm -rf $T; mkdir -p $O $T
HOST="bash /work/RASPI/tools/host.sh"
cpp() { cl -nologo -EP -DLANGUAGE_ID=0x0409 -Tc "$1" 2> $T/cpp.err > "$2" || { cat $T/cpp.err; exit 1; }; }
filt() { $HOST xpprodfilt -s "$1" "$2" +$3 > $T/filt.log 2>&1 && [ -s "$2" ] || { cat $T/filt.log; exit 1; }; }

# layout.inf: the files of the setup source, by product then platform (its strings with the names and
# tag files of the media, mednames.txt)
cpp $S/layout.inx $T/layout.inx
cpp $L/layout.txt $T/layout.txt
cpp $L/mednames.txt $T/mednames.txt
cat $T/layout.inx $T/layout.txt $T/mednames.txt > $T/layout.tmp1
filt $T/layout.tmp1 $T/layout.tmp2 w
filt $T/layout.tmp2 $O/layout.inf r
# (usbd.sys copied by text setup, as bcmusb.sys is: the helper library of the USB client drivers of XP, which
# on a PC comes with the driver of a host controller (usb.inf) and is marked not to be copied. The host of
# the Pi is bcmusb.sys; without usbd.sys in place usbccgp.sys, the parent of a composite device, whose
# section of usb.inf copies nothing else, was installed and did not load: problem code 39. GAPS.md.)
sed -i -e "s/^\(usbd\.sys *= *1,,,,,,4_,4,1\),3,/\1,0,/" $O/layout.inf
grep -q "^usbd\.sys *= *1,,,,,,4_,4,1,0," $O/layout.inf || echo "   usbd.sys: its line of layout.inf is not as expected, text setup will not copy it"
# (left out by the user, 2026-12-11, on both ports: what the port built of NetWare, the client parts XP has on its
# 32-bit platforms (the lines marked 3 of layout.inx: the redirector and the workstation service themselves are
# x86 only there, so none of this ever had a server to talk to), the NetWare 3.12 and NDS providers of ADSI and the help
# of the client; and the camera driver of the Toshiba Tecra 750, an x86 laptop. Their components are out of
# build/xp-components.lst; setup neither copies nor registers them. txtsetup.sif is made of this file below. GAPS.md.)
sed -i -e "/^ads\(nw\|nds\)\.dll *=/d" -e "/^nwapi\(16\|32\)\.dll *=/d" -e "/^nwc\.cpl *=/d" -e "/^nwcfg\.dll *=/d" -e "/^nwevent\.dll *=/d" \
    -e "/^perfnw\.dll *=/d" -e "/^nwdoc[A-Za-z]*\.\(chm\|hlp\) *=/d" -e "/^tsbvcap\.\(sys\|inf\) *=/d" $O/layout.inf

# txtsetup.sif: layout.inf and the sections of text setup, by platform then product
cpp $S/txtsetup.inx $T/txtsetup.inx
cpp $L/txtsetup.txt $T/txtsetup.txt
cpp $L/dskspace.txt $T/dskspace.txt
cat $T/txtsetup.inx $T/txtsetup.txt $T/dskspace.txt > $T/txtsetup.tmp1
filt $T/txtsetup.tmp1 $T/txtsetup.tmp2 r
filt $T/txtsetup.tmp2 $T/txtsetup.tmp1 w
cat $O/layout.inf $T/txtsetup.tmp1 > $O/txtsetup.sif
# (the command of the second stage of setup is that of XP, "setup -newsetup": GUI setup, with its wizard.
# PIXPSETUP=1 leaves the line of txtsetup.inx.ntdiff that puts the setup step of the port in front of it,
# pixpsetup.exe, which does a part of GUI setup without its pages: the card as it was until 2026-11-23)
[ "$PIXPSETUP" = 1 ] || sed -i "/^SetupCmdlinePrepend *=/d" $O/txtsetup.sif

# syssetup.inf, the INF of GUI setup (its registrations, its INFs to install, its product catalogs), by
# product then platform: that of the CD is the x86 one (the same lines as this one made for i), with the x86
# catalogs, optional components and PC devices ARM has none of
cpp $S/syssetup.inx $T/syssetup.inx
cpp $L/syssetup.txt $T/syssetup.txt
cat $T/syssetup.inx $T/syssetup.txt > $T/syssetup.tmp1
filt $T/syssetup.tmp1 $T/syssetup.tmp2 w
filt $T/syssetup.tmp2 $O/syssetup.inf r
# sysoc.inf, the optional components GUI setup installs (and Add or Remove Windows Components lists), the same
# way: that of the CD is the x86 one
cpp $S/sysoc.inx $T/sysoc.inx
cpp $L/sysoc.txt $T/sysoc.txt
cat $T/sysoc.inx $T/sysoc.txt > $T/sysoc.tmp1
filt $T/sysoc.tmp1 $T/sysoc.tmp2 w
filt $T/sysoc.tmp2 $O/sysoc.inf r
# sti.inf, the Still Image class (the INFs GUI setup installs, [Infs.Always]), as makefile.inc makes it: its strings
# through the preprocessor, then by platform only; for ARM without WIA (the user, 2026-11-22), whose service,
# drivers and AutoPlay handler sti.inx.ntdiff leaves to x86: that of the CD is the x86 one
cpp $L/sti.txt $T/sti.txt
cat $S/sti.inx $T/sti.txt > $T/sti.tmp1
filt $T/sti.tmp1 $O/sti.inf r
# mchgr.inf, the medium changer class, the same way: for ARM without its class co-installer mchgrcoi.dll, which no
# tree has the source of (the user left it out, 2026-11-23)
cpp $L/mchgr.txt $T/mchgr.txt
cat $S/mchgr.inx $T/mchgr.txt > $T/mchgr.tmp1
filt $T/mchgr.tmp1 $O/mchgr.inf r
# games.inf and communic.inf, optional components of the accessories (Parent = AccessUtil of accessor.inf), as
# makefile.inc makes them, by platform then product: for ARM without Spider, which no tree has the source of, and
# without Chat, Phone Dialer and HyperTerminal, which the user left out (2026-11-23): their *.inx.ntdiff tag them
# @i in [Optional Components], so the OC manager never sees them; those of the CD are the x86 ones
# (and wbemoc.inf, the optional component of WMI, which the port builds: for ARM without licwmi.dll, which XP itself
# installs on x86 only (@i of wbemoc.inx) and no tree has the source of; that of the CD asked for it as GUI setup began)
# (and cdrom.inf, the class INF of CD-ROM drives, which makefile.inc makes without any filter: here by platform, for
# ARM without imapi.sys, which cdrom.inx.ntdiff tags @i; that of the CD made the installation of a drive ask for it)
cpp $L/cdrom.txt $T/cdrom.txt
cat $S/cdrom.inx $T/cdrom.txt > $T/cdrom.tmp1
filt $T/cdrom.tmp1 $O/cdrom.inf r
for c in games communic wbemoc; do
    cpp $L/$c.txt $T/$c.txt
    cat $S/$c.inx $T/$c.txt > $T/$c.tmp1
    filt $T/$c.tmp1 $T/$c.tmp2 r
    filt $T/$c.tmp2 $O/$c.inf w
done

# The ARM64 mirror: the same INFs, with the sections of the source disks under the name setupapi looks them up by
# on ARM64 (.arm64, DISTR_INF_SRCDISK_SUFFIX_ARM64) and the source in \arm64. GUI setup asks layout.inf where
# shell32.dll comes from before it installs the side by side assemblies, and stops when no section answers.
# (The lines of the Pi stay as they are for now: the machine, its HAL and its devices are those of text setup,
# which the ARM64 port does not run yet. ARCH-CASES.md.)
if [ "${PIXP_ARCH:-arm}" = arm64 ]; then
    for f in layout.inf txtsetup.sif; do
        sed -i -e "s/^\[SourceDisksNames\.arm\]/[SourceDisksNames.arm64]/" -e "s/^\[SourceDisksFiles\.arm\]/[SourceDisksFiles.arm64]/" \
            -e "/^[0-9][0-9]* *= *%[a-z]*%,/s/,\\\\arm\(,\|\r\|\$\)/,\\\\arm64\1/" $O/$f
    done
    # (the optional component of the x86 programs, arm32.inf, was taken out of sysoc.inf here while the ARM64
    # port had no x86 side. Since 2026-12-16 the ARM64 port has its x86 side, the WOW64 of XP with Box64 as the processor: the
    # component stays, and its a32setup.exe expands the x86 files into SysWOW64. The three DLLs of WOW64
    # itself are files of system32 that the lists of the x86 CD do not have. (xmllite.dll, which the
    # script component run-time of Wine reads a .wsc with, is in the layout of both ports since 2026-12-24.)
    for f in layout.inf txtsetup.sif; do
        for w in wow64cpu.dll wow64win.dll wow64.dll; do
            grep -qi "^$w *=" $O/$f || sed -i "0,/^a32setup\.exe *=.*/s//&\n$w = 1,,,,,,,2,0,0\r/" $O/$f
        done
    done
    # (and without two files XP itself has on its 32-bit platforms only (the lines marked 3 of layout.inx and
    # syssetup.inx) that the port has not brought to 64 bits. Not msxml.dll: on ARM64 it is the module of Wine,
    # which registers the classes MMC asks for and hands them to msxml3.dll, GAPS.md; iasrecst.dll, "32 bits only" in the tree, the Jet
    # record set of IAS; and dx7vb.dll. Setup neither copies nor registers them. GAPS.md.)
    for f in layout.inf txtsetup.sif; do
        sed -i -e "/^iasrecst\.dll *=/d" -e "/^dx7vb\.dll *=/d" -e "/^msxml\.dll *=/d" $O/$f
    done
    sed -i -e "/^11,,iasrecst\.dll,1/d" -e "/^11,,dx7vb\.dll,1/d" -e "/^11,,msxml\.dll,1/d" $O/syssetup.inf
    # (msxml.dll, 2026-12-24: no native msxml.dll, as on the 64-bit editions of XP, where msxml3.dll serves the
    # classes of MSXML 2 (read from the hive of XP x64). Until then the ARM64 card had the msxml.dll of Wine, a
    # module that registers those classes and forwards to msxml3; msxml3 registers them itself now,
    # third_party/wine/patches/msxml3-legacy-classes.patch.)
    # (and with the network adapter the port has a driver for where the CD has only binaries of Intel: the 8255x
    # of a PCI bus, which is the adapter of the QEMU virt machine. drivers\inf\arm64\nete100x.inf and e100bex.sys of
    # drivers\net\ms\e100bex, with lines of the layout as the INFs and drivers of the Pi have them, so that text
    # setup copies them and the catalogs of the source hold them.)
    cp /work/RASPI/drivers/inf/arm64/*.inf $O/
    # (and the INFs of the Pi, which the layout names: the board is one of the machines of the ARM64 port, and
    # its devices are installed from these, out of the signed catalog of the source, as on the 32-bit port)
    cp /work/RASPI/drivers/inf/raspi*.inf $O/
    for f in layout.inf txtsetup.sif; do
        grep -qi "^nete100x\.inf *=" $O/$f || sed -i "0,/^raspinet\.inf *=.*/s//&\nnete100x.inf = 1,,,,,,,20,0,0\r\ne100bex.sys  = 1,,,,,,,4,0,0,,1,4\r/" $O/$f
        grep -qi "^nete100x\.inf *=" $O/$f || { echo "   no line of raspinet.inf in $f to put nete100x.inf after"; exit 1; }
    done
    # (and the network adapter of VMware Fusion on Apple silicon, which QEMU and UTM offer too: the Intel 82574,
    # e1000e, with the own miniport of the port, drivers\pixpe1k, and drivers\inf\arm64\pixpe1k.inf)
    for f in layout.inf txtsetup.sif; do
        grep -qi "^pixpe1k\.inf *=" $O/$f || sed -i "0,/^nete100x\.inf *=.*/s//&\npixpe1k.inf = 1,,,,,,,20,0,0\r\npixpe1k.sys  = 1,,,,,,,4,0,0,,1,4\r/" $O/$f
        grep -qi "^pixpe1k\.inf *=" $O/$f || { echo "   no line of nete100x.inf in $f to put pixpe1k.inf after"; exit 1; }
    done
    # (and the Serial ATA controller that carries the CD drive of that machine: AHCI, with the own miniport
    # of the port for the ATAPI devices on it, drivers\pixpahci, and drivers\inf\arm64\pixpahci.inf)
    for f in layout.inf txtsetup.sif; do
        grep -qi "^pixpahci\.inf *=" $O/$f || sed -i "0,/^pixpe1k\.inf *=.*/s//&\npixpahci.inf = 1,,,,,,,20,0,0\r\npixpahci.sys = 1,,,,,,,4,0,0,,1,4\r/" $O/$f
        grep -qi "^pixpahci\.inf *=" $O/$f || { echo "   no line of pixpe1k.inf in $f to put pixpahci.inf after"; exit 1; }
    done
    # (and what a VMware machine has beside its devices, which only the ARM64 port runs on: the guest service,
    # sdktools\pixpvmt, the file system driver of the shared folders of the host, drivers\pixphgfs, and its
    # network provider)
    for f in layout.inf txtsetup.sif; do
        grep -qi "^pixpvmt\.exe *=" $O/$f || sed -i "0,/^pixpahci\.inf *=.*/s//&\npixpvmt.exe = 1,,,,,,,2,0,0\r\npixphgnp.dll = 1,,,,,,,2,0,0\r\npixphgfs.sys = 1,,,,,,,4,0,0\r/" $O/$f
        grep -qi "^pixpvmt\.exe *=" $O/$f || { echo "   no line of pixpahci.inf in $f to put pixpvmt.exe after"; exit 1; }
    done
    # (and the camera of that machine: the capture driver, drivers\pixpuvc, whose INF names the virtual camera of
    # VMware alone, with Camera Settings and the capture test. Until 2026-12-24 these lines were in the layout of
    # both ports and the 32-bit card listed a driver that was never built for it.)
    for f in layout.inf txtsetup.sif; do
        grep -qi "^pixpuvc\.inf *=" $O/$f || sed -i "0,/^pixpvmt\.exe *=.*/s//&\ncamtest.exe  = 1,,,,,,,2,0,0\r\ncamset.exe   = 1,,,,,,,2,0,0\r\npixpuvc.inf  = 1,,,,,,,20,0,0\r\npixpuvc.sys  = 1,,,,,,,4,0,0\r/" $O/$f
        grep -qi "^pixpuvc\.inf *=" $O/$f || { echo "   no line of pixpvmt.exe in $f to put pixpuvc.inf after"; exit 1; }
    done
    # (and the sound card of that machine, the AC97 of an Intel ICH, with the WDM sample driver of the DDK,
    # drivers\ddk\wdmaudio\ac97\driver: wdma_a97.inf of drivers\inf\arm64, made of ac97smpl.inf of the sample.
    # The rest of the WDM audio stack has its lines in the layout of XP already.)
    for f in layout.inf txtsetup.sif; do
        grep -qi "^wdma_a97\.inf *=" $O/$f || sed -i "0,/^nete100x\.inf *=.*/s//&\nwdma_a97.inf = 1,,,,,,,20,0,0\r\nac97smpl.sys = 1,,,,,,,4,0,0\r/" $O/$f
        grep -qi "^wdma_a97\.inf *=" $O/$f || { echo "   no line of nete100x.inf in $f to put wdma_a97.inf after"; exit 1; }
    done
    # (and the computer of the ARM64 port that is no Raspberry Pi: a machine with UEFI, QEMU virt. One HAL
    # for both; the setup loader finds the Pi by the name its firmware gives the system, [Map.Computer], and
    # takes arm64_mp for any other, boot\lib\haldtect.c)
    sed -i -e "s/^\(raspi_mp *= *hal\.dll *,2,hal\.dll.*\)$/\1\narm64_mp        = hal.dll     ,2,hal.dll\r/" \
           -e "s/^\(raspi_mp *= *hal\.dll\r*\)$/\1\narm64_mp        = hal.dll\r/" \
           -e "s/^\(raspi_mp *= *\"Raspberry Pi\",files\.none.*\)$/\1\narm64_mp    = \"ARM64 computer with UEFI\",files.none\r/" $O/txtsetup.sif
    grep -q "^arm64_mp *= *\"ARM64 computer" $O/txtsetup.sif || { echo "   arm64_mp not put into txtsetup.sif"; exit 1; }
    # (and the drivers text setup loads on a machine with a PCI bus and UEFI, beside those of the Pi: tools/xptxt64.pl)
    perl /work/RASPI/tools/xptxt64.pl $O/txtsetup.sif $O/layout.inf || exit 1
    # (and the High Definition Audio device of VMware Fusion, which QEMU and UTM offer too, with the own
    # driver of the port, drivers\pixphda, and drivers\inf\arm64\pixphda.inf)
    for f in layout.inf txtsetup.sif; do
        grep -qi "^pixphda\.inf *=" $O/$f || sed -i "0,/^wdma_a97\.inf *=.*/s//&\npixphda.inf = 1,,,,,,,20,0,0\r\npixphda.sys = 1,,,,,,,4,0,0\r/" $O/$f
        grep -qi "^pixphda\.inf *=" $O/$f || { echo "   no line of wdma_a97.inf in $f to put pixphda.inf after"; exit 1; }
    done
    # (and virtnone.inf, which installs the VirtIO disk of that machine with no driver: the firmware boots from
    # it, Windows has none for it, and not installed it brought a Found New Hardware wizard at every logon)
    for f in layout.inf txtsetup.sif; do
        grep -qi "^virtnone\.inf *=" $O/$f || sed -i "0,/^wdma_a97\.inf *=.*/s//&\nvirtnone.inf = 1,,,,,,,20,0,0\r/" $O/$f
    done
    # (and a64hal.inf, the computer: the device of the HAL, which was an unknown device without it)
    for f in layout.inf txtsetup.sif; do
        grep -qi "^a64hal\.inf *=" $O/$f || sed -i "0,/^virtnone\.inf *=.*/s//&\na64hal.inf = 1,,,,,,,20,0,0\r/" $O/$f
    done
fi

# the registry of the new system, which text setup makes of the hive INFs of its source (makefile.inc
# of setupinfs: the INX and the strings of the language, by product then platform; the tokens of
# hivesft.inx, token.per, are the build and version numbers of ntverp.h)
printf "#include \"%s/public/sdk/inc/ntverp.h\"\nB VER_PRODUCTBUILD\nQ VER_PRODUCTBUILD_QFE\nJ VER_MAJOR_PRODUCTVER\nN VER_MINOR_PRODUCTVER\n" $V > $T/ver.c
cpp $T/ver.c $T/ver.txt
tok() { grep "^$1 " $T/ver.txt | tr -d "\r" | cut -d" " -f2; }
B=$(tok B) Q=$(tok Q) J=$(tok J) N=$(tok N); X=$(printf "%04x" $B)
for h in hivesys hivesft hivedef hivecls hiveusd; do
    cpp $L/$h.txt $T/$h.txt
    cat $S/$h.inx $T/$h.txt > $T/$h.tmp1
    case $h in hivedef|hiveusd) ;; *) cpp $T/$h.tmp1 $T/$h.tmp0; mv $T/$h.tmp0 $T/$h.tmp1 ;; esac
    filt $T/$h.tmp1 $T/$h.tmp2 w
    filt $T/$h.tmp2 $T/$h.tmp3 r
    sed -e "s/TOK_BLDNUMSTR/${X:0:2},${X:2:2}/g" -e "s/TOK_BUILDNUM/$B/g" -e "s/TOK_FULLQFE/.$Q/g" -e "s/TOK_QFE/$Q/g" \
        -e "s/TOK_MAJOR_NUM/$J/g" -e "s/TOK_MINOR_NUM/$N/g" $T/$h.tmp3 > $O/$h.inf
done
# (and the classes of the two NetWare providers of ADSI, adsnw.dll and adsnds.dll, which are not built: see layout.inf
# above. Every line of a class whose server is one of them goes, by its identifier)
for g in $(grep -i "InprocServer32.*\"ads\(nw\|nds\)\.dll\"" $O/hivecls.inf | grep -o "{[0-9a-fA-F-]*}" | sort -u); do sed -i "/$g/d" $O/hivecls.inf; done
sed -i -e "/^\(NWCOMPAT\|NDS\)_\(NAMESPACE\|PROVIDER\)_OBJECT=/d" $O/hivecls.inf
sed -i -e "/SOFTWARE.Microsoft.ADs.Providers.\(NWCOMPAT\|NDS\)\"/d" $O/hivesft.inf
if [ "${PIXP_ARCH:-arm}" = arm64 ]; then
    # (the registry of the x86 programs, as makefile.inc makes it on a 64-bit platform: hivcls32.inf and
    # hivsft32.inf, the class and software hives by product and then the x86 platform, their keys moved
    # under Wow6432Node by hive32.pl of setupinfs; text setup adds them after the others ([HiveInfs.Fresh],
    # the lines marked 6 of txtsetup.inx and layout.inx, which the filter of the 32-bit platform r drops).
    # Without them the 32-bit view of the classes was all but empty, and the WOW64 registry code of XP, which
    # copies the values of a key an x86 program created over those of its 64-bit twin when the key is
    # closed, emptied the 64-bit one: the x86 query.dll, which setupqry.dll registers after every change of
    # the optional components, took the file type from .exe, .cpl, .bat and 106 more (card 22, 2026-12-17).)
    for h in hivecls hivesft; do
        n=hiv${h#hive}32
        filt $T/$h.tmp1 $T/$n.tmp2 w
        filt $T/$n.tmp2 $T/$n.tmp3 i
        perl $S/hive32.pl -input=$T/$n.tmp3 -output=$T/$n.tmp4 && [ -s $T/$n.tmp4 ] || { echo "hive32.pl: $n.inf was not made"; exit 1; }
        sed -e "s/TOK_BLDNUMSTR/${X:0:2},${X:2:2}/g" -e "s/TOK_BUILDNUM/$B/g" -e "s/TOK_FULLQFE/.$Q/g" -e "s/TOK_QFE/$Q/g" \
            -e "s/TOK_MAJOR_NUM/$J/g" -e "s/TOK_MINOR_NUM/$N/g" $T/$n.tmp4 > $O/$n.inf
    done
    for g in $(grep -i "InprocServer32.*\"ads\(nw\|nds\)\.dll\"" $O/hivcls32.inf | grep -o "{[0-9a-fA-F-]*}" | sort -u); do sed -i "/$g/d" $O/hivcls32.inf; done
    grep -q "^AddReg = hivcls32.inf,AddReg" $O/txtsetup.sif ||
        sed -i -e "s/^\(AddReg = hiveusd\.inf,AddReg\)\(\r*\)$/\1\2\nAddReg = hivsft32.inf,AddReg\2\nAddReg = hivcls32.inf,AddReg\2/" $O/txtsetup.sif
    for f in txtsetup.sif layout.inf; do
        grep -q "^hivcls32.inf " $O/$f ||
            sed -i -e "s/^\(hivecls\.inf  = 1,,,,,,_x,,3,3\)\(\r*\)$/\1\2\nhivcls32.inf  = 1,,,,,,_x,,3,3\2\nhivsft32.inf  = 1,,,,,,_x,,3,3\2/" $O/$f
    done
    [ "$(grep -c "^AddReg = hivcls32.inf,AddReg" $O/txtsetup.sif)" = 2 ] && grep -q "^hivsft32.inf " $O/txtsetup.sif && grep -q "^hivsft32.inf " $O/layout.inf ||
        { echo "hivcls32.inf and hivsft32.inf were not entered in txtsetup.sif and layout.inf"; exit 1; }
    echo "   wrote obj/xp/setup/hivcls32.inf ($(wc -l < $O/hivcls32.inf) lines), hivsft32.inf ($(wc -l < $O/hivsft32.inf) lines)"
    # (the inputs of wowlist for the x86 DLLs GUI setup registers, as setupinfs\makefile.inc makes them on WIN64:
    # the x86 syssetup.inf and layout.inf, wowlist.inf and the three header INFs. wowlist itself runs after this
    # container, on the host, below.)
    W6=$O/wow; rm -rf $W6; mkdir -p $W6
    cpp $L/wowlist.txt $T/wowlist.txt; cat $S/wowlist.inx $T/wowlist.txt > $W6/wowlist.inf
    for w in wowfrego wowfrege wowfregc; do
        cpp $L/$w.txt $T/$w.txt
        { printf "[OleControlDlls]\r\n"; cat $S/$w.inx $T/$w.txt; } > $W6/$w.inf
    done
    cat $T/syssetup.inx $T/syssetup.txt > $T/sysx86.tmp1
    filt $T/sysx86.tmp1 $T/sysx86.tmp2 w
    filt $T/sysx86.tmp2 $W6/sysx86.inf i
    filt $T/layout.tmp1 $T/layx86.tmp2 @
    filt $T/layx86.tmp2 $W6/layx86.inf i
    filt $T/wbemoc.tmp1 $T/wbemx86.tmp2 i
    filt $T/wbemx86.tmp2 $W6/wbemx86.inf @
    chmod -R a+rwX $W6; chmod a+w $O/syssetup.inf
fi
# canyon.mid of NT 4 in the Media directory, on both ports, where the owner of the build has put the file in
# xpcd/extra of the build directory: the card scripts copy it (tools/a64txt/mkdisk.sh, make-xpsetupcard.sh),
# and a card without it marks the line "not copied"
for f in layout.inf txtsetup.sif; do
    grep -qi "^canyon\.mid *=" $O/$f || sed -i "0,/^town\.mid *=.*/s//&\ncanyon.mid   = 1,,,,,,,26,0,0\r/" $O/$f
    grep -qi "^canyon\.mid *=" $O/$f || { echo "   no line of town.mid in $f to put canyon.mid after"; exit 1; }
done
AD=arm; [ "${PIXP_ARCH:-arm}" != arm64 ] || AD=arm64
if [ -f /work/RASPI/drivers/inf/$AD/hivesys.add ]; then
    # (the 32-bit port has such lists too since 2026-12-24, drivers\inf\arm: what the ARM64 port got there first)
    # (the base drivers of the ARM64 port in the registry of a new system: drivers\inf\arm64\hivesys.add and
    # hivesft.add, lines of [AddReg] of the two hive INFs. The Pi sound driver
    # keeps names of its own in Drivers32: the lines of hivesft.inx that give it wave, midi, aux and mixer,
    # which the WDM audio system takes on this port, go)
    for h in hivesys hivesft; do
        grep -v "^;" /work/RASPI/drivers/inf/$AD/$h.add | grep -v "^ *$" | sed "s/\r*$/\r/" > $T/$h.add
        if [ $h = hivesys ]; then
            # (at the end of its last [AddReg], before [Strings]: a line of the INF itself would undo one of
            # these that came before it: the PCI bus driver is disabled further down, and the system then
            # had no disk in QEMU, STOP 7B)
            n=$(grep -n "^\[Strings\]" $O/$h.inf | tail -1 | cut -d: -f1)
            [ -n "$n" ] || { echo "   no [Strings] in $h.inf"; exit 1; }
            sed -i "$((n - 1))r $T/$h.add" $O/$h.inf
        else
            sed -i "0,/^\[AddReg\]/{/^\[AddReg\]/r $T/$h.add
}" $O/$h.inf
        fi
        [ "$(grep -c -F -f <(tr -d "\r" < $T/$h.add) $O/$h.inf)" -ge "$(wc -l < $T/$h.add)" ] || { echo "   $h.add not put into $h.inf"; exit 1; }
    done
    [ $AD != arm64 ] || sed -i -e "/Drivers32\",\"\(wave\|midi\|aux\|mixer\)\",0x00000002,\"bcmsnd32\.dll\"/d" $O/hivesft.inf
fi
# ie.inf, the INF of Internet Explorer that GUI setup installs ([Infs.Always]), as makefile.inc makes it: the INX
# through the C preprocessor (NT5), the strings of the language, by product then platform, then the version
# tokens. That of the CD is the x86 one, with the lines XP has for the 32-bit x86 machine alone (@3): the text
# converters of WordPad and the two MSN security packages, which exist for no other processor (ie.inx.ntdiff
# tags them @i). With it GUI setup stopped at a Copy Error for msconv97.dll and at two RUNDLL boxes.
cl -nologo -EP -DLANGUAGE_ID=0x0409 -DNT5 -Tc $S/ie.inx 2> $T/cpp.err > $T/ie.inx || { cat $T/cpp.err; exit 1; }
cpp $L/ie.txt $T/ie.txt
cat $T/ie.inx $T/ie.txt > $T/ie.tmp1
filt $T/ie.tmp1 $T/ie.tmp2 w
filt $T/ie.tmp2 $T/ie.tmp3 r
# (its tokens are the version numbers of Internet Explorer: ntverp.h with NASHVILLE defined, 6.0.2800)
cl -nologo -EP -DNASHVILLE -I$V/public/sdk/inc -Tc $T/ver.c 2> $T/cpp.err > $T/iever.txt || { cat $T/cpp.err; exit 1; }
ietok() { grep "^$1 " $T/iever.txt | tr -d "\r" | cut -d" " -f2; }
IB=$(ietok B) IQ=$(ietok Q) IJ=$(ietok J) IN=$(ietok N)
sed -e "s/TOK_BUILDNUM/$IB/g" -e "s/TOK_FULLQFE/.$IQ/g" -e "s/TOK_QFE/$IQ/g" -e "s/TOK_MAJOR_NUM/$IJ/g" -e "s/TOK_MINOR_NUM/$IN/g" $T/ie.tmp3 > $O/ie.inf
echo "   wrote obj/xp/setup/hive{sys,sft,def,cls,usd}.inf (build $B.$Q)"
echo "   wrote obj/xp/setup/layout.inf ($(wc -l < $O/layout.inf) lines), obj/xp/setup/txtsetup.sif ($(wc -l < $O/txtsetup.sif) lines), obj/xp/setup/syssetup.inf, sysoc.inf, sti.inf, mchgr.inf, games.inf, communic.inf, wbemoc.inf, ie.inf"
'

# The x86 DLLs GUI setup registers on ARM64 (setupinfs\makefile.inc on WIN64): wowlist takes the registration lists
# of the x86 syssetup.inf, keeps the DLLs the x86 layout.inf has and wowlist.inx does not exclude, and writes them
# for SysWOW64 (16425); setupapi registers each through SysWOW64\wowreg32.exe. Until card 28 no x86 DLL was
# registered: the 32-bit view had 183 classes against 2,319 on XP x64 (x86 dialogs without "My Documents"; the
# classes of the shell missing to x86 programs). wowlist is XP's x86 program (base\ntsetup\inf\win4\tools\wowlist,
# built in the x86 mirror with XP's sputilsu.lib) and runs on the host's Wine with the setupapi.dll of the x86 CD:
# the ARM Wine of the build image has no setupapi with SetupGetInfSections, and the ARM setupapi of the 32-bit build
# imports Interlocked functions that Wine exports for i386 only.
# The x86 files reach SysWOW64 only with the component arm32 (a32setup.exe), which the OC manager installs before
# RegistrationPhase2 ([OleControlDlls]) but after RegistrationPhase1 ([EarlyOleControlDlls]) and RegistrationCrypto
# ([CryptoDlls]): the x86 lines of all three lists go to [OleControlDlls] (the header INFs above).
if [ "${PIXP_ARCH:-arm}" = arm64 ]; then
    O=$W/RASPI/obj/xp/setup; X=$O/wow
    WL=$W/../work86/RASPI/obj/xp/image/wowlist.exe
    SA=$(ls -d $W/../work/RASPI/obj/xp/x86sys/files/* 2>/dev/null | grep -i '/setupapi\.dll$' | head -1)
    [ -f "$WL" ] || { echo "make-xptxtsetup: no x86 wowlist.exe (lib.sh x86 base/ntsetup/inf/win4/tools/wowlist)"; exit 1; }
    [ -n "$SA" ] || { echo "make-xptxtsetup: no x86 setupapi.dll of the CD (build/make-arm32x86.sh in the 32-bit mirror)"; exit 1; }
    cp -p "$WL" $X/wowlist.exe && cp -p "$SA" $X/setupapi.dll || exit 1
    export WINEPREFIX=$W/../wine-x86tools WINEDEBUG=-all
    [ -d "$WINEPREFIX" ] || (unset WINEARCH; wine cmd /c exit > /dev/null 2>&1)
    : > $X/sysx86.reg; rm -f $X/dropped.txt
    # (in XP's order: the early list first, which has atl.dll, whose registrar the ATL DLLs of the main list register
    # themselves through; in the other order 27 x86 DLLs failed with 0x80040154 on card 28)
    for w in wowfrege:EarlyOleControlDlls wowfrego:OleControlDlls wowfregc:CryptoDlls; do
        (cd $X && WINEDLLOVERRIDES=setupapi=n wine wowlist.exe -i layx86.inf -c wowlist.inf -l sysx86.inf -s ${w#*:} -o ${w%%:*}.out -ao -h ${w%%:*}.inf -f w > wowlist.log 2>&1)
        [ -s $X/${w%%:*}.out ] || { tr -d '\r' < $X/wowlist.log | head -20; echo "wowlist: the x86 list of ${w#*:} was not made"; exit 1; }
        cat $X/${w%%:*}.out >> $X/sysx86.reg
    done
    # (and WMI's: wowlist -as over the x86 wbemoc.inf, as makefile.inc makes wbemoc.inf on WIN64, gives the x86 DLLs
    # of SysWOW64\wbem to register (its RegisterDlls) and where its x86 files go (its CopyFiles and DestinationDirs).
    # The registrations join [OleControlDlls] (WMI's component may install before arm32's); the places go to
    # wow/x86dirs.txt, which build/make-wow64x86.sh lays the x86 files out by. XP x64 has them in SysWOW64\wbem.)
    (cd $X && WINEDLLOVERRIDES=setupapi=n wine wowlist.exe -i wbemx86.inf -c wowlist.inf -g WbemOC -as -f w -d wbemoc.wow -o wbemoc.out > wowlist.log 2>&1)
    [ -s $X/wbemoc.out ] || { tr -d '\r' < $X/wowlist.log | head -20; echo "wowlist: the x86 sections of wbemoc.inf were not made"; exit 1; }
    perl -e '
        my (%sec, %dir, $s, @reg);
        open my $h, "<", $ARGV[0] or die; while (<$h>) { s/\r?\n//; next if /^\s*(;|$)/;
            if (/^\[(.+)\]$/) { $s = lc $1; next }
            if ($s eq "destinationdirs" && /^\s*(\S+)\s*=\s*16425\s*,\s*(.+?)\s*$/) { $dir{lc $1} = lc $2; next }
            if (/^16425,/) { push @reg, "$_\r\n"; next }
            push @{$sec{$s}}, (split /,/)[0] if defined $s }
        open my $r, ">>", $ARGV[1] or die; print $r "[OleControlDlls]\r\n", @reg;
        open my $m, ">", $ARGV[2] or die;
        for my $k (sort keys %dir) { (my $d = $dir{$k}) =~ s{\\}{/}g; print $m lc($_), "\t$d\n" for @{$sec{$k} || []} }
    ' $X/wbemoc.out $X/sysx86.reg $X/x86dirs.txt || exit 1
    # (not the DLLs that are not among the x86 files of SysWOW64 (build/make-wow64x86.sh): ntvdm64.dll, the 16-bit
    # side, left out; msjetoledb40.dll of MDAC, deferred; mpgcodec.ax, which the x86 CD does not have. GAPS.md.)
    XF=$W/../work86/RASPI/obj/xp/x86sys/files
    [ -d "$XF" ] || { echo "make-xptxtsetup: no $XF (build/make-wow64x86.sh in the x86 mirror)"; exit 1; }
    (cd "$XF" && find . -type f -printf "%P\n") | tr A-Z a-z > $X/x86files.txt
    # (wowlist runs under the host's Wine, which expands %11% in an argument to its own C:\windows\system32:
    # "regsvr32 /s C:\windows\system32\cmdlib.wsc" on card 29, where Windows is D:\WINDOWS. Written back as the
    # directory id of SysWOW64, which setupapi expands on the machine.)
    tr -d '\r' < $X/sysx86.reg | sed 's/[Cc]:\\[Ww][Ii][Nn][Dd][Oo][Ww][Ss]\\[Ss][Yy][Ss][Tt][Ee][Mm]32/%16425%/g' | while IFS= read -r l; do
        # (not imapi.exe: the IMAPI service is left out of the port (GAPS.md, no CD burning); its x86 registration made
        # an IMAPIService of SysWOW64\imapi.exe, where XP x64's is the 64-bit one)
        case $l in 16425,,imapi.exe,*) echo "imapi.exe (service left out)" >> $X/dropped.txt; continue ;; esac
        case $l in 16425,*) d=$(echo "$l" | cut -d, -f2 | tr "A-Z\\\\" "a-z/"); f=$(echo "$l" | cut -d, -f3 | tr A-Z a-z); [ -z "$d" ] || f=$d/$f; grep -qxF "$f" $X/x86files.txt || { echo "$f" >> $X/dropped.txt; continue; } ;; esac
        printf "%s\r\n" "$l"
    done > $X/sysx86.kept
    mv $X/sysx86.kept $X/sysx86.reg
    [ ! -s $X/dropped.txt ] || echo "   wowlist: not registered, not among the x86 files: $(sort -u $X/dropped.txt | tr '\n' ' ')"
    tr -d '\r' < $X/sysx86.reg | grep -qi "^16425,,shell32\.dll," || { tr -d '\r' < $X/sysx86.reg | head -20; echo "wowlist: no x86 shell32.dll among the registrations"; exit 1; }
    # (the native registration again, after the x86 one, of the files whose x86 build of XP SP1 writes the settings of
    # a service in HKLM\SYSTEM, which WOW64 does not redirect: the x86 es.dll made EventSystem's ServiceDll
    # SysWOW64\es.dll, which the 64-bit svchost cannot load (7023, error 193; event 4609 0x80080005 for every client of
    # COM+ events, card 29 and the user's board, 2026-12-19); tlntsvr.exe its service's ImagePath (imapi.exe's x86 registration is left out above),
    # the IAS DLLs RemoteAccess\Policy's ProductDir, msiexec and es.dll event log message files. XP x64 has Server
    # 2003's x86 builds of these, which skip the service settings under WOW64 (IsWow64Process); the end state is
    # the same when the native registration comes last. The lines are the native ones of syssetup.inf itself.)
    REREG="es.dll tlntsvr.exe msiexec.exe iassvcs.dll iasacct.dll iasads.dll iashlpr.dll iasnap.dll iaspolcy.dll iasrad.dll iassam.dll iassdo.dll"
    for f in $REREG; do
        n=$(tr -d '\r' < $O/syssetup.inf | grep -i -m1 "^11,,${f//./\\.},")
        [ -n "$n" ] || { echo "make-xptxtsetup: no native registration of $f in syssetup.inf to repeat"; exit 1; }
        printf "%s\r\n" "$n"
    done > $X/rereg.txt
    # (and the x86 ODBC drivers, as XP x64's mdacwx86.inf registers them: odbcconf of SysWOW64 over the response file
    # of the CD there (build/make-wow64x86.sh), in the x86 ODBCINST.INI of the 32-bit view. mdacwx86.inf does it from
    # RunOnce at the first logon; here in the same list as the x86 DLLs, run by setup. Without it Office 2003 setup
    # failed to make its x86 data sources: error 1919 five times on card 31, 2026-12-19.)
    grep -qxF odbcconf.rsp $X/x86files.txt && grep -qxF odbcconf.exe $X/x86files.txt || { echo "make-xptxtsetup: no x86 odbcconf.exe and odbcconf.rsp (build/make-wow64x86.sh)"; exit 1; }
    printf '16425,,odbcconf.exe,,,"/S @%%16425%%\\odbcconf.rsp"\r\n' >> $X/sysx86.reg
    # (the native Agent in %SystemRoot%\msagent64 and the x86 one in msagent, as XP's 64-bit setup has them
    # (ia64_wks.h: msagent64 the native files, msagent the x86 ones; XP x64 the same): the folders 52 and 24 of the
    # layout and of text setup, and the native registrations, which come before the x86 ones appended below. The
    # characters (53, msagent\chars) are shared. Until 2026-12-20 both were registered from msagent, whose files
    # were the native ones, and x86 programs had no Agent: Office 2003 asked for Microsoft Agent 2.0.)
    # (the folders 52 and 24: tools/xptxt64.pl, in the build image, whose files these are)
    perl -pe 's/^10,msagent,/10,msagent64,/i' $O/syssetup.inf > $X/syssetup.tmp && cat $X/syssetup.tmp > $O/syssetup.inf && rm -f $X/syssetup.tmp || exit 1
    # (and the x86 MDAC: the RegisterDlls of XP's mdacwx86.inf (ADO, RDS, OLE DB in Program Files (x86)\Common
    # Files\System, 16428), which XP x64's setup runs and nothing ran here: x86 database programs had no ADO.
    # Each line only where the file is among the x86 files, at its place there, @PFX86 (build/make-wow64x86.sh).)
    MI=$W/../XPSP1/mergedcomponents/setupinfs/mdacwx86.inx
    [ -f "$MI" ] || { echo "make-xptxtsetup: no $MI"; exit 1; }
    perl -ne 'BEGIN { %v = (MSADC => "msadc", ADO => "ado", OLDDB => "Ole DB") }
        if (/^\[(\w+)\.RegSvr\]/i) { $in = 1; next } if (/^\[/) { $in = 0 } next unless $in;
        s/;.*//; s/^\s*(\@[^:]*:)*//; s/\s+$//; next unless /\S/; s/%(\w+)%/$v{$1}/g;
        my @f = map { s/^\s+|\s+$//gr } split /,/; print join(",", @f), "\n"' "$MI" | while IFS=, read -r d sub file flag; do
        t=$(echo "@pfx86/common files/$sub/$file" | tr 'A-Z\\' 'a-z/')
        if grep -qxF "$t" $X/x86files.txt; then printf '%s,"%s",%s,%s\r\n' "$d" "$sub" "$file" "$flag"; else echo "$t" >> $X/dropped.txt; fi
    done > $X/mdacx86.reg
    [ -s $X/mdacx86.reg ] || { echo "make-xptxtsetup: no x86 MDAC registration (the files not placed: build/make-wow64x86.sh)"; exit 1; }
    cat $X/mdacx86.reg >> $X/sysx86.reg
    cat $X/sysx86.reg >> $O/syssetup.inf
    { printf "\r\n[OleControlDlls]\r\n"; cat $X/rereg.txt; } >> $O/syssetup.inf
    echo "   wrote obj/xp/setup/syssetup.inf with $(tr -d '\r' < $X/sysx86.reg | grep -ci '^16425,') x86 registrations (wowlist), $(wc -l < $X/mdacx86.reg) of x86 MDAC, then $(wc -l < $X/rereg.txt) native ones again"
fi

# The 32-bit port: Microsoft Agent is the x86 one of the CD (build/make-arm32x86.sh has why), in %SystemRoot%\msagent,
# which a32setup has expanded there before RegistrationPhase2 as it has the x86 files of SysX86. Its DLLs register
# themselves in the x86 regsvr32 (setup's own process is this machine's and cannot load them: the lines of XP
# failed with error 126 while the files were not there, and would with 193 now), the server by /regserver; and
# the x86 ODBC drivers over the CD's response file, as on the 64-bit port above (one registry here, with no
# ODBC drivers of this machine's code in it).
if [ "${PIXP_ARCH:-arm}" != arm64 ]; then
    O=$W/RASPI/obj/xp/setup
    XF=$W/RASPI/obj/xp/x86sys/files
    if [ -f "$XF/@WINDIR/msagent/agentsvr.exe" ] && [ -f "$XF/odbcconf.rsp" ]; then
        perl -e '
            my $n = 0; my $last = 0; my @l;
            open my $h, "<", $ARGV[0] or die; binmode $h; @l = <$h>; close $h;
            for my $i (0 .. $#l) {
                if ($l[$i] =~ /^10,msagent,([\w]+\.dll),1\s*$/i) {
                    $l[$i] = "10,sysx86,regsvr32.exe,,,\"/s %10%\\msagent\\$1\"\r\n"; $n++; $last = $i;
                }
            }
            die "no registration lines of Microsoft Agent in syssetup.inf\n" unless $n >= 7;
            splice @l, $last + 1, 0, "10,msagent,agentsvr.exe,,,\"/regserver\"\r\n",
                                     "10,sysx86,odbcconf.exe,,,\"/S \@%10%\\sysx86\\odbcconf.rsp\"\r\n";
            open my $o, ">", $ARGV[0] or die; binmode $o; print $o @l; print STDERR "   syssetup.inf: $n DLLs of the x86 Agent register in the x86 regsvr32, its server and the x86 ODBC drivers after them\n";
        ' $O/syssetup.inf || exit 1
    else
        echo "make-xptxtsetup: the x86 Agent and odbcconf.rsp are not among the x86 files (build/make-arm32x86.sh): Agent's lines left as they are"
    fi
fi
