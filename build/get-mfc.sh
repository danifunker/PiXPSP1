#!/usr/bin/env bash
# The source of the MFC library, version 4.2, which XP's own MFC programs are written with (mmc,
# mspaint, wordpad, mshearts, magnify, ntbackup): no Windows source tree has it, only its headers
# (public\sdk\inc\mfc42). It is on the Visual C++ 6.0 CD (VC98\MFC\SRC), from which this takes it:
#
#   build/get-mfc.sh /path/to/visual-c++-6.0.iso
#
# into pixp-build/work/vc6 (beside the build mirror, where every build container sees it as
# /work/vc6): VC98/MFC and VC98/ATL. Never in this repository: the port's files of it
# (ported/enduser/mfc42) are edit scripts over it, as those over the NT trees are.
set -euo pipefail
ISO=${1:?usage: get-mfc.sh VC6.iso}
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
W="$(cd ../.. && pwd)"
mkdir -p "$W/vc6"
7z x -y -o"$W/vc6" "$ISO" 'VC98/MFC/*' 'VC98/ATL/*' 'VC98/INCLUDE/*DAO*' 'VC98/INCLUDE/_DBDAO.H' > /dev/null
echo "   $(find "$W/vc6/VC98/MFC/SRC" -maxdepth 1 -type f | wc -l) files of the MFC library in $W/vc6/VC98/MFC/SRC"
