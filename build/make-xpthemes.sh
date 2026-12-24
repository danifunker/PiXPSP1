#!/usr/bin/env bash
# The visual style of Windows XP, luna.msstyles (luna.mst on the CD), of the sources of the tree
# (shell\themes\themedir\luna: the .ini files of its three colour schemes and their bitmaps), as its
# makefile.inc makes it: "packthem /o $(O)\luna.mst /k .". packthem.exe is a tool of the tree
# (tools\x86, an x86 program: it runs under the Wine of the host, as tracewpp does, make-xpwpp.sh):
# it writes the resource script of the style, has it compiled by the rc.exe of the tree, and would
# link it with "link /machine:ix86 /dll /noentry": a library of resources and no code. That link is
# done here with the linker of the build, for ARM (the style is loaded as data either way), and the
# file is then signed by packthem (-s) with the key of the tree, which uxtheme.dll of the tree
# checks (CheckThemeSignature, through the RSA provider: rsaenh.dll).
#
# Usage:  build/make-xpthemes.sh        (NTROOT=: the XP tree, the root above nt/)
#         -> obj/xp/image/luna.mst, which the setup card takes before the file of the CD
set -euo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. ./arch.sh
R="$(cd .. && pwd)"
W="$(cd ../.. && pwd)"
NT=${NTROOT:-$(cd ../../.. && pwd)/scratch/ntroot}/nt
X=$NT/tools/x86
for f in packthem.exe rc.exe rcdll.dll; do [ -f $X/$f ] || { echo "make-xpthemes: no $X/$f (NTROOT=)"; exit 1; }; done
command -v wine > /dev/null || { echo "make-xpthemes: no wine on this host"; exit 1; }
export WINEDEBUG=-all
O=$R/obj/xp/themes
# (emptied, not removed: in the ARM64 mirror obj/xp belongs to the build container and the directory is made for the user once)
mkdir -p $O; find $O -mindepth 1 -delete; mkdir -p $O/luna
cp -r $NT/shell/themes/themedir/luna/. $O/luna/; chmod -R u+w $O/luna; mkdir -p $O/luna/out
# the resource script and the compiled resources (kept: /k); its own link fails, there being no
# link.exe it can run, which is not an error here
(cd $O/luna && WINEPATH="$(winepath -w $X)" wine $X/packthem.exe /o 'out\luna.mst' /k /d . > $O/packthem.log 2>&1) || true
RES=$(ls $O/luna/out/luna.[Rr][Ee][Ss] 2>/dev/null | head -1)
[ -s "$RES" ] || { cat $O/packthem.log; echo "make-xpthemes: packthem made no luna.res"; exit 1; }
cp "$RES" $O/luna.res
docker run --rm -v "$W/../nt35/msvc":/opt/msvc -v "$W":/work -w /work/RASPI/build --entrypoint bash tenox7/msvc-arm32 -c '
. ./msvc.sh > /dev/null 2>&1
cd /work/RASPI/obj/xp/themes
link -nologo -dll -noentry -machine:arm -out:luna.mst luna.res < /dev/null > link.log 2>&1 || { cat link.log; exit 1; }
chmod 666 luna.mst
'
# the signature (appended to the file), and its check
(cd $O && wine $X/packthem.exe -s luna.mst > $O/sign.log 2>&1 && wine $X/packthem.exe -c luna.mst >> $O/sign.log 2>&1) || { cat $O/sign.log; echo "make-xpthemes: not signed"; exit 1; }
grep -q "signature is valid" $O/sign.log || { cat $O/sign.log; echo "make-xpthemes: the signature does not check"; exit 1; }
# (the directory of the images is written by the container of the build)
# (and the style recorded as the build's own, obj/xp/cache/owner: the 32-bit card takes a data file of the build
# in place of the CD's only when it has an owner. Without the record card 91 and card 92 carried the luna.mst of
# the CD, whose signature the uxtheme.dll of the tree does not accept: no visual style, the classic look,
# 2026-12-24.)
docker run --rm -v "$W":/work --entrypoint sh tenox7/msvc-arm32 -c "cp /work/RASPI/obj/xp/themes/luna.mst /work/RASPI/obj/xp/image/luna.mst && mkdir -p /work/RASPI/obj/xp/cache/owner && echo build/make-xpthemes.sh > /work/RASPI/obj/xp/cache/owner/luna.mst"
echo "   wrote obj/xp/image/luna.mst ($(stat -c %s $O/luna.mst) bytes, signed)"
