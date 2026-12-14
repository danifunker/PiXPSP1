#!/usr/bin/env bash
# Sign the modules of the Terminal Services stack, as the post build step of XP does
# (tools\postbuildscripts\tscert.cmd): Terminal Services loads a WinStation extension, a WinStation
# driver, a transport driver or a display driver of a connection only when the file carries the
# signature tscrtadd.exe gives it (termsrv\winsta\server\winsta.c, _VerifyStackModules; the keys are
# those of termsrv\tscert\inc). Without it the service logs "Cannot load illegal module:
# ...\rdpwsx.DLL" (event 1014) and the listener of Remote Desktop stays down: nothing answers on 3389.
#
# The two tools are XP's own, built for ARM and run on the ARM Wine of the build image as the other
# host tools that are XP images are (build/make-xplib.sh termsrv/tscert/tscrtadd, .../tscrtvfy:
# obj/host/TSCRTADD.EXE, TSCRTVFY.EXE), with the imagehlp.dll of XP and its msdbi60l.dll beside them
# (sdktools/debuggers/imagehlp/imagehlp, enduser/stuff/msdbi60l): the digest of an image is the one
# ImageGetDigestStream of XP computes, in the tool that signs as in the service that checks; the
# imagehlp of Wine computes another. The signature itself is the RSA provider of Wine at work, which the
# prefix of the build image does not have registered: its two registry keys are written here first.
# A file that is already signed is left as it is.
#
# Usage:  build/make-xptscert.sh           # every module of the list that obj/xp/image has
#         TSCERT_DIR=dir build/make-xptscert.sh   # ... that dir has (the ARM64 images)
set -uo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. ./arch.sh
W="$(cd ../.. && pwd)"
for t in TSCRTADD.EXE TSCRTVFY.EXE imagehlp.dll msdbi60l.dll; do
    [ -f "$W/RASPI/obj/host/$t" ] || { echo "make-xptscert: no obj/host/$t (build/make-xplib.sh termsrv/tscert/tscrtadd, .../tscrtvfy, sdktools/debuggers/imagehlp/imagehlp, enduser/stuff/msdbi60l)"; exit 1; }
done

# (TSCERT_DIR: another directory of images to sign in place of obj/xp/image of this tree: the images of
# the ARM64 mirror, which has no tools of its own. The tools are 32-bit ARM programs and the digest and
# the signature are of the file, so they sign an image of either port.)
TSCERT_DIR=${TSCERT_DIR:-}
[ -z "$TSCERT_DIR" ] || [ -d "$TSCERT_DIR" ] || { echo "make-xptscert: no directory $TSCERT_DIR"; exit 1; }

docker run --rm -v "$W/../nt35/msvc":/opt/msvc -v "$W":/work ${TSCERT_DIR:+-v "$TSCERT_DIR":/images -e I=/images} -w /work/RASPI/build --entrypoint bash tenox7/msvc-arm32 -c '
set -u
I=${I:-/work/RASPI/obj/xp/image}
fail=0
export WINEPREFIX=/opt/wine32 WINEDEBUG=-all WINEDLLOVERRIDES=imagehlp=n
/usr/lib/wine/wineserver32 -p > /dev/null 2>&1
# (the RSA provider the tools ask for by name, and the default of its type)
K="HKLM\\Software\\Microsoft\\Cryptography\\Defaults"; P="Microsoft Base Cryptographic Provider v1.0"
/usr/lib/wine/wine reg add "$K\\Provider\\$P" /v "Image Path" /t REG_SZ /d rsaenh.dll /f > /dev/null 2>&1
/usr/lib/wine/wine reg add "$K\\Provider\\$P" /v Type /t REG_DWORD /d 1 /f > /dev/null 2>&1
/usr/lib/wine/wine reg add "$K\\Provider\\$P" /v SigInFile /t REG_DWORD /d 0 /f > /dev/null 2>&1
/usr/lib/wine/wine reg add "$K\\Provider Types\\Type 001" /v Name /t REG_SZ /d "$P" /f > /dev/null 2>&1
# (the list of tscert.cmd)
for n in termdd.sys tdasync.sys tdipx.sys tdnetb.sys tdpipe.sys tdspx.sys tdtcp.sys tsddd.dll rdpdd.dll rdpwd.sys rdpwsx.dll; do
    f=$(find $I -maxdepth 1 -iname "$n" | head -1)
    [ -n "$f" ] && [ -s "$f" ] || continue
    if bash /work/RASPI/tools/host.sh tscrtvfy "$f" > /tmp/tscert.out 2>&1; then
        echo "   $(basename $f): signed already"
        continue
    fi
    if bash /work/RASPI/tools/host.sh tscrtadd "$f" > /tmp/tscert.out 2>&1 && bash /work/RASPI/tools/host.sh tscrtvfy "$f" >> /tmp/tscert.out 2>&1; then
        echo "   $(basename $f): signed"
    else
        echo ">> $(basename $f): NOT signed"; tr -d "\r" < /tmp/tscert.out | head -5; fail=1
    fi
done
/usr/lib/wine/wineserver32 -k > /dev/null 2>&1
exit $fail
'
