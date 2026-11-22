#!/usr/bin/env bash
# Resource-only DLLs of the XP SP1 CD that no tree has the source of, for ARM: each a DLL of no code
# (no entry point, no imports) whose only section is its resources, as on the CD, with the resources
# of the CD's image (tools/xpres.pl: data, the same on every processor) linked for ARM, as
# mergedcomponents\xpsp1res builds xpsp1res.dll, with the versions of every image of the port (msvc.sh ntver). The list is build/cdresdlls.txt; an image of it that
# is not resource-only on the CD is refused.
#
# Usage:  build/make-xpcdresdlls.sh        # -> obj/xp/image/NAME for each NAME of cdresdlls.txt
# Needs:  the ISO (XPISO=, the NAS's by default, as build/make-xpcddata.sh) and 7z: the images are taken
#         from its I386 into pixp-build/xpcd/cdres, expanded
set -uo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
W="$(cd ../.. && pwd)"
ISO=${XPISO:-"/run/user/1000/gvfs/smb-share:server=daninas.local,share=software/Operating Systems/Windows/Windows XP/32-bit/Windows XP.ver.SP1.English.iso"}
CDRES=$W/../xpcd/cdres; mkdir -p $CDRES
# (each image of the list not taken yet: I386\NAME, or I386\NAM_ expanded)
while read -r name rest; do
    case $name in ""|\#*) continue ;; esac
    ls "$CDRES" | grep -qix "$name" && continue
    [ -f "$ISO" ] || { echo "make-xpcdresdlls: no $ISO (XPISO=)"; exit 1; }
    z=${name%?}_; rm -rf $CDRES/.x; mkdir -p $CDRES/.x
    7z e -y -o$CDRES/.x "$ISO" "I386/$name" "I386/$(echo $name | tr a-z A-Z)" "I386/$(echo $z | tr a-z A-Z)" > /dev/null 2>&1
    for g in $CDRES/.x/*; do [ -f "$g" ] || continue; case $g in *_) 7z e -y -o$CDRES "$g" > /dev/null ;; *) cp "$g" $CDRES/ ;; esac; done
done < cdresdlls.txt
rm -rf $CDRES/.x
O=$W/RASPI/obj/xp/cdres; mkdir -p $O
n=0; bad=0
while read -r name rest; do
    case $name in ""|\#*) continue ;; esac
    f=$(ls "$CDRES" | grep -ix "$name" | head -1)
    [ -n "$f" ] || { echo "   not on the CD: $name"; bad=$((bad + 1)); continue; }
    p=$(objdump -p "$CDRES/$f")
    ep=$(echo "$p" | awk '/AddressOfEntryPoint/{print $2}'); imp=$(echo "$p" | awk '/Entry 1 /{print $4}')
    exp=$(echo "$p" | awk '/Entry 0 /{print $4}')
    [ "$ep" = 00000000 ] && [ "$imp" = 00000000 ] && [ "$exp" = 00000000 ] || { echo "   not resource-only on the CD: $name"; bad=$((bad + 1)); continue; }
    perl ../tools/xpres.pl "$CDRES/$f" $O/$(echo $name | tr A-Z a-z).res || { bad=$((bad + 1)); continue; }
    n=$((n + 1))
done < cdresdlls.txt
docker run --rm -v "$W/../nt35/msvc":/opt/msvc -v "$W":/work -w /work/RASPI/build --entrypoint bash tenox7/msvc-arm32 -c '
. ./msvc.sh > /dev/null
O=/work/RASPI/obj/xp/cdres IMG=/work/RASPI/obj/xp/image
while read -r name rest; do
    case $name in ""|\#*) continue ;; esac
    b=$(echo $name | tr A-Z a-z); [ -f $O/$b.res ] || continue
    link -nologo -dll -noentry -machine:arm -nodefaultlib $LINKVER -out:$IMG/$b $O/$b.res > $O/$b.link.log 2>&1 && ntver $IMG/$b \
        && echo "   wrote obj/xp/image/$b" || { echo "   LINK FAILED $b: $(grep -m1 -i error $O/$b.link.log)"; }
done < cdresdlls.txt' | tee $O/link.txt | tail -3
echo "   $n resource-only DLLs of the CD, $(grep -c wrote $O/link.txt) linked, $bad refused"
