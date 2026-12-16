#!/usr/bin/env bash
# The Microsoft C for x86, for the x86 side of the ARM64 port's WOW64 (PLAN-ARM64.md, stage W6: the DLLs XP
# builds for it from its own tree, ntdll, kernel32, user32, gdi32 and the rest of the wow6432 directories):
# MSVC 14.44 for x86, the x64-hosted compiler, the assembler (ml), librarian and linker, added to the MSVC
# directory the ARM builds already have, as build/get-msvc-arm64.sh adds the ARM64 one. The user's word for the
# download: 2026-12-16.
#
#   <msvc>/VC/Tools/MSVC/<version>/bin/Hostx64/x86    the tools
#   <msvc>/VC/Tools/MSVC/<version>/lib/x86            the compiler's own libraries
#
# Downloading accepts the Visual Studio Build Tools license (https://go.microsoft.com/fwlink/?LinkId=2179911):
# run with ACCEPT_MSVC_LICENSE=yes. Nothing of the Windows SDK is taken: the port builds its own libraries.
# The packages fetched stay in <msvc>/.vsix-cache-x86 (delete it to have the space back).
set -uo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
[ "${ACCEPT_MSVC_LICENSE:-}" = yes ] || { echo "get-msvc-x86: set ACCEPT_MSVC_LICENSE=yes (the Visual Studio Build Tools license)"; exit 2; }
. ./local.conf 2> /dev/null || true
M=$(readlink -f "${PIXP_BUILD:-$(cd ../../.. && pwd)}/nt35/msvc")
[ -d "$M/VC/Tools/MSVC" ] || { echo "get-msvc-x86: no MSVC directory at $M"; exit 1; }
if ls -d "$M"/VC/Tools/MSVC/*/bin/Hostx64/x86/cl.exe > /dev/null 2>&1 && [ "${FORCE:-0}" != 1 ]; then
    echo ">> MSVC for x86 (there already)"; exit 0
fi
C=$M/.vsix-cache-x86; mkdir -p "$C"
docker run --rm --user "$(id -u):$(id -g)" -e HOME=/tmp -v "$M":/opt/msvc -v "$C":/cache --entrypoint sh tenox7/msvc-arm32 -c '
set -eu
V=${MSVC_VERSION:-14.44.17.14}
curl -sSfL https://aka.ms/vs/17/release/channel -o /cache/channel.json
curl -sSfL "$(jq -r ".channelItems[] | select(.type == \"Manifest\") | .payloads[0].url" /cache/channel.json)" -o /cache/vs.json
CACHE=/cache/vsix fetch-msvc.sh /cache/vs.json /opt/msvc \
    Microsoft.VC.$V.Tools.HostX64.TargetX86.base Microsoft.VC.$V.Tools.HostX64.TargetX86.Res.base \
    Microsoft.VC.$V.CRT.x86.Desktop.base
' || exit 1
ls -d "$M"/VC/Tools/MSVC/*/bin/Hostx64/x86/cl.exe "$M"/VC/Tools/MSVC/*/bin/Hostx64/x86/ml.exe
