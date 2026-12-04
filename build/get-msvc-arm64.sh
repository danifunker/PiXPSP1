#!/usr/bin/env bash
# The Microsoft C of the ARM64 build (ARM64.md): MSVC 14.44 for ARM64, the x64-hosted compiler, assembler
# (armasm64), librarian and linker, added to the MSVC directory the ARM32 build already has (the image
# tenox7/msvc-arm32 installed its ARM32 toolset there; its fetch-msvc.sh does the download here too).
#
#   <msvc>/VC/Tools/MSVC/<version>/bin/Hostx64/arm64    the tools
#   <msvc>/VC/Tools/MSVC/<version>/lib/arm64            the compiler's own libraries
#
# Downloading accepts the Visual Studio Build Tools license (https://go.microsoft.com/fwlink/?LinkId=2179911):
# run with ACCEPT_MSVC_LICENSE=yes. Nothing of the Windows SDK is taken: the port builds its own libraries.
set -uo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
[ "${ACCEPT_MSVC_LICENSE:-}" = yes ] || { echo "get-msvc-arm64: set ACCEPT_MSVC_LICENSE=yes (the Visual Studio Build Tools license)"; exit 2; }
. ./local.conf 2> /dev/null || true
M=$(readlink -f "${PIXP_BUILD:-$(cd ../../.. && pwd)}/nt35/msvc")
[ -d "$M/VC/Tools/MSVC" ] || { echo "get-msvc-arm64: no MSVC directory at $M"; exit 1; }
if ls -d "$M"/VC/Tools/MSVC/*/bin/Hostx64/arm64/cl.exe > /dev/null 2>&1 && [ "${FORCE:-0}" != 1 ]; then
    echo ">> MSVC for ARM64 (there already)"; exit 0
fi
C=$M/.vsix-cache; mkdir -p "$C"
docker run --rm --user "$(id -u):$(id -g)" -e HOME=/tmp -v "$M":/opt/msvc -v "$C":/cache --entrypoint sh tenox7/msvc-arm32 -c '
set -eu
V=${MSVC_VERSION:-14.44.17.14}
curl -sSfL https://aka.ms/vs/17/release/channel -o /cache/channel.json
curl -sSfL "$(jq -r ".channelItems[] | select(.type == \"Manifest\") | .payloads[0].url" /cache/channel.json)" -o /cache/vs.json
CACHE=/cache/vsix fetch-msvc.sh /cache/vs.json /opt/msvc \
    Microsoft.VC.$V.Tools.HostX64.TargetARM64.base Microsoft.VC.$V.Tools.HostX64.TargetARM64.Res.base \
    Microsoft.VC.$V.CRT.ARM64.Desktop.base
' || exit 1
rm -rf "$C"
ls -d "$M"/VC/Tools/MSVC/*/bin/Hostx64/arm64/cl.exe
