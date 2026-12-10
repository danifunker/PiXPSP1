#!/bin/bash
# vfw32.lib of Video for Windows for a build that has none from an SDK (ARM64): the one library the SDK gives
# for the functions of msvfw32.dll, avifil32.dll and avicap32.dll (the tree says "vfw32.lib is built in the
# avi\vfwlib directory", multimedia\media\avi\video\sources, and has no such directory; its public\sdk\lib
# carries the library made elsewhere, for x86, IA64 and AMD64). Here: the import libraries of the three
# DLLs as this build linked them, put together by the librarian. The 32-bit build takes vfw32.lib of the
# NT 4.0 SDK (build/make-sdk.sh).
#
# Usage:  build/make-xpvfw32.sh        -> obj/xp/lib/vfw32.lib
set -euo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. ./arch.sh
W="$(cd ../.. && pwd)"
for l in msvfw32 avifil32 avicap32; do
    [ -f "$W/RASPI/obj/xp/lib/$l.lib" ] || { echo "make-xpvfw32: no obj/xp/lib/$l.lib yet (multimedia/media/avi)"; exit 1; }
done
docker run --rm -v "$W/../nt35/msvc":/opt/msvc -v "$W":/work -w /work/RASPI/build --entrypoint bash tenox7/msvc-arm32 -c '
set -u
. ./msvc.sh
cd /work/RASPI/obj/xp/lib && lib -nologo -out:vfw32.lib msvfw32.lib avifil32.lib avicap32.lib > /tmp/lib.log 2>&1 || { cat /tmp/lib.log; exit 1; }'
echo "   wrote obj/xp/lib/vfw32.lib"
